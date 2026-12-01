#include "Projection.h"

/*
 * ProjectionBase
 */

glm::vec3 ProjectionBase::apply(glm::mat4 A, glm::vec3 v) {
	// TODO get rid of unnecesary dot prod on fourth row
	glm::vec4 u = A * glm::vec4(v.x, v.y, v.z, 1);
	return glm::vec3(u.x, u.y, u.z);
}

glm::vec3 ProjectionBase::applyHomo(glm::mat4 A, glm::vec3 v) {
	glm::vec4 u = A * glm::vec4(v.x, v.y, v.z, 1);
	return glm::vec3(u.x, u.y, u.z) / u.w;
}

glm::mat4 ProjectionBase::ortho(float l, float r, float b, float t, float n, float f) {
	return glm::mat4(
		2 / (r-l), 0, 0, 0, // 1st col 
		0, 2 / (t-b), 0, 0, // 2nd col
		0, 0, -1 / (f-n), 0, // 3rd col
		(r+l)/(r-l), -(t+b)/(b-t), -n/(f-n), 1); // 4th col
}

/*
 * Presumes p in view space, and therefore camera at origin pointing toward -z
 * plane is distance along camera forward vector
 * if point is behind near plane, it is brought just to the near plane
 */
glm::vec2 ProjectionBase::projectIntoCameraPlane(glm::vec3 p, float plane) {
	if (p.z > -plane) p.z = -plane;
	return -plane / p.z * glm::vec2(p.x, p.y);
}

/*
 * PositionalProjectionBase
 */

void PositionalProjectionBase::setPos(const glm::vec3& p) {
	position = p;
}

/*
 * DirectionalProjectionBase
 */

void DirectionalProjectionBase::setForward(const glm::vec3& f) {
#ifdef VKH_DEBUG
	if (glm::length(f) != 1)
		FatalError("setForward given unnormalized vector").raise();
#endif
	forward = f;
}

/*
 * PerspectiveProjectionBase
 */

/*
 * Camera
 */

// -- Public --

Camera::Camera(const CameraInitInfo& ii) :
	PerspectiveProjectionBase(ii.perspective_super),
	PositionalProjectionBase(ii.positional_super),
	DirectionalProjectionBase(ii.directional_super) {
	updateView();
	updateProj();
}

void Camera::updateView() {
	view = glm::lookAt<float>(position, position + forward, glm::vec3(0, 1, 0));
	vp = projection * view;
}

void Camera::updateProj() {
	projection = glm::perspectiveRH_ZO<float>(fov_y, aspect_ratio, near_clip, far_clip); 
	projection[1][1] *= -1;
	vp = projection * view;
}

/*
 * LightSMData
 */

void LightSMData::addVecToFocus(const glm::vec3& v) {
	for (uint8_t i = 0; i < 3; i++) {
		focus[0][i] = std::min(focus[0][i], v[i]);
		focus[1][i] = std::max(focus[1][i], v[i]);
	}
}

void LightSMData::clearFocus() {
	focus[0] = glm::vec3(std::numeric_limits<float>::infinity());
	focus[1] = -glm::vec3(std::numeric_limits<float>::infinity());
}

/*
 * Light
 */

Light::Light(const LightInitInfo& i) : color(i.c) {}

void swap(Light& lhs, Light& rhs) {
	std::swap(lhs.color, rhs.color);
	std::swap(lhs.sm_data, rhs.sm_data);
}

void Light::addVecToFocus(const glm::vec3& v, size_t i) {
	sm_data[i].addVecToFocus(v);
}

/*
 * DirectionalLight
 */

/*
DirectionalLight& DirectionalLight::operator=(DirectionalLight&& rhs) {
	swap(*this, rhs);
	return *this;
}
*/

void swap(DirectionalLight& lhs, DirectionalLight& rhs) {
	swap(static_cast<Light&>(lhs), static_cast<Light&>(rhs));
}

Light* DirectionalLight::clone() const {
	return new DirectionalLight(*this);
}

LightAddr DirectionalLight::getLUBDataSize() const {
	return 8 + sm_data.size() * 20; // type + color + forward + n sm + uv ext & off and vp for each sm
}

void DirectionalLight::updateLUB(const BufferInfo& lub, size_t offset) const {
	std::cout << "writing LUB at offset " << offset << std::endl;
	size_t offset_scan = offset;
	float type_temp = 0;
	GH::updateBuffer(lub, &type_temp, sizeof(float), offset_scan); 
	offset_scan += sizeof(float);
	GH::updateBuffer(lub, &getCol(), 3 * sizeof(float), offset_scan);
	offset_scan += 3 * sizeof(float);
	GH::updateBuffer(lub, &forward, 3 * sizeof(float), offset_scan);
	offset_scan += 3 * sizeof(float);
	float n_sm_temp = 1;
	GH::updateBuffer(lub, &n_sm_temp, sizeof(float), offset_scan);
	offset_scan += sizeof(float);
	for (uint8_t sm_i = 0; sm_i < sm_data.size(); sm_i++) {
		glm::vec4 os(
			(float)sm_data[sm_i].getExtent().width / 2048.f,
			(float)sm_data[sm_i].getExtent().height / 2048.f,
			sm_data[sm_i].getOffset().width,
			sm_data[sm_i].getOffset().height);
		GH::updateBuffer(lub, &os, 4 * sizeof(float), offset_scan);
		offset_scan += 4 * sizeof(float);
		GH::updateBuffer(lub, &sm_data[sm_i].getVP(), 16 * sizeof(float), offset_scan);
		offset_scan += 16 * sizeof(float);
	}
}

void DirectionalLight::updateSMDatum(size_t sm_i, glm::vec3 up, glm::vec3* cam_AABB) {
	glm::mat4 view = glm::lookAt<float>(glm::vec3(0), forward, up);

	sm_data[sm_i].setView(view);

	glm::vec3 temp = ProjectionBase::apply(view, sm_data[sm_i].getFocus()[0]);
	glm::vec3 ls_aabb[2] = {temp, temp};
	for (uint8_t i = 1; i < 8; i++) {
		temp = ProjectionBase::apply(view, glm::vec3(
					sm_data[sm_i].getFocus()[i % 2].x, 
					sm_data[sm_i].getFocus()[(uint8_t)floor(i/2) % 2].y, 
					sm_data[sm_i].getFocus()[(uint8_t)floor(i/4) % 2].z));
		for (uint8_t j = 0; j < 3; j++) {
			if (temp[j] < ls_aabb[0][j]) ls_aabb[0][j] = temp[j];
			if (temp[j] > ls_aabb[1][j]) ls_aabb[1][j] = temp[j];
		}
	}
	if (cam_AABB) {
		temp = ProjectionBase::apply(view, cam_AABB[0]);
		glm::vec3 ls_cam_aabb[2] = {temp, temp};
		for (uint8_t i = 1; i < 8; i++) {
			temp = ProjectionBase::apply(view, cam_AABB[i]);
			for (uint8_t j = 0; j < 3; j++) {
				if (temp[j] < ls_cam_aabb[0][j]) ls_cam_aabb[0][j] = temp[j];
				if (temp[j] > ls_cam_aabb[1][j]) ls_cam_aabb[1][j] = temp[j];
			}
		}
		// TODO: could just use minimum of the two here
		ls_aabb[0].x = ls_cam_aabb[0].x;
		ls_aabb[1].x = ls_cam_aabb[1].x;
		ls_aabb[0].y = ls_cam_aabb[0].y;
		ls_aabb[1].y = ls_cam_aabb[1].y;
	}
	/*
	sm_data[sm_i].setProj(glm::orthoRH_ZO<float>(
		ls_aabb[0].x, ls_aabb[1].x,
		ls_aabb[1].y, ls_aabb[0].y,
		ls_aabb[0].z, ls_aabb[1].z));
		*/
	// sm_data[sm_i].setProj(ProjectionBase::ortho(
	sm_data[sm_i].setProj(glm::orthoRH_ZO<float>(
		ls_aabb[0].x, ls_aabb[1].x,
		ls_aabb[1].y, ls_aabb[0].y,
		// 1 - ls_aabb[0].z, 1 - ls_aabb[1].z));
		// 1 - ls_aabb[1].z, 1 - ls_aabb[0].z));
		-ls_aabb[1].z, -ls_aabb[0].z));
	/*
	 * Why we flip and negate z here:
	 * We calculate a light-space z range.
	 * View transforms to look from origin toward -z.
	 * Ortho's near and far are positive numbers along this -z.
	 * So, we flip and negate to convert from +z to -z.
	 */

	sm_data[sm_i].updateProj();
}

void swap(SpotLight& lhs, SpotLight& rhs) {
	swap(static_cast<Light&>(lhs), static_cast<Light&>(rhs));
}

void SpotLight::updateSMDatum(size_t sm_i, glm::vec3 up, glm::vec3* cam_AABB) {
	glm::mat4 view = glm::lookAt<float>(position, position + forward, up);

	sm_data[sm_i].setView(view);

	glm::vec3 temp = ProjectionBase::apply(view, sm_data[sm_i].getFocus()[0]);		// create a view-space AABB around scene
	glm::vec3 ls_aabb[2] = {temp, temp};
	for (uint8_t i = 1; i < 8; i++) {
		temp = ProjectionBase::apply(view, glm::vec3(
					sm_data[sm_i].getFocus()[i % 2].x, 
					sm_data[sm_i].getFocus()[(uint8_t)floor(i/2) % 2].y, 
					sm_data[sm_i].getFocus()[(uint8_t)floor(i/4) % 2].z));
		for (uint8_t j = 0; j < 3; j++) {
			if (temp[j] < ls_aabb[0][j]) ls_aabb[0][j] = temp[j];
			if (temp[j] > ls_aabb[1][j]) ls_aabb[1][j] = temp[j];
		}
	}
	if (cam_AABB) {																																// if desired, create a view-space AABB around camera frust
		temp = ProjectionBase::apply(view, cam_AABB[0]);
		glm::vec3 ls_cam_aabb[2] = {temp, temp};
		for (uint8_t i = 1; i < 8; i++) {
			temp = ProjectionBase::apply(view, cam_AABB[i]);
			for (uint8_t j = 0; j < 3; j++) {
				if (temp[j] < ls_cam_aabb[0][j]) ls_cam_aabb[0][j] = temp[j];
				if (temp[j] > ls_cam_aabb[1][j]) ls_cam_aabb[1][j] = temp[j];
			}
		}
		// TODO: could just use minimum of the two here
		ls_aabb[0].x = ls_cam_aabb[0].x;
		ls_aabb[1].x = ls_cam_aabb[1].x;
		ls_aabb[0].y = ls_cam_aabb[0].y;
		ls_aabb[1].y = ls_cam_aabb[1].y;
	}		

	glm::vec2 temp2d = ProjectionBase::projectIntoCameraPlane(ls_aabb[0], near_clip);
	glm::vec2 temp_aabb[2] = {temp2d, temp2d};
	for (uint8_t i = 1; i < 8; i++) {																						// create a 2D AABB using the z-divide
		temp = glm::vec3(
					ls_aabb[i % 2].x, 
					ls_aabb[(uint8_t)floor(i/2) % 2].y, 
					ls_aabb[(uint8_t)floor(i/4) % 2].z);
		temp2d = ProjectionBase::projectIntoCameraPlane(temp, near_clip);
		for (uint8_t j = 0; j < 2; j++) {
			if (temp2d[j] < temp_aabb[0][j]) temp_aabb[0][j] = temp2d[j];
			if (temp2d[j] > temp_aabb[1][j]) temp_aabb[1][j] = temp2d[j];
		}
	}

	// clamp aabb so that it cant artificially raise the fov
	float v_max = near_clip * tan(fov_y / 2);
	float h_max = v_max * aspect_ratio;

/*
	temp_aabb[0].x = fmax(-h_max, temp_aabb[0].x);
	temp_aabb[1].x = fmin(h_max, temp_aabb[1].x);
	temp_aabb[0].y = fmax(-v_max, temp_aabb[0].y);
	temp_aabb[1].y = fmin(v_max, temp_aabb[1].y);
*/


	sm_data[sm_i].setProj(glm::frustumRH_ZO<float>(
		temp_aabb[0].x, temp_aabb[1].x,
		temp_aabb[1].y, temp_aabb[0].y,
		near_clip, far_clip));

	// glm::mat4 ptemp = glm::perspectiveRH_ZO<float>(fov_y, aspect_ratio, near_clip, far_clip);

	// sm_data[sm_i].setProj(ptemp);

	sm_data[sm_i].updateProj();
}

void swap(PointLight& lhs, PointLight& rhs) {
	swap(static_cast<Light&>(lhs), static_cast<Light&>(rhs));
}

ProjectionHandler::ProjectionHandler() : 
		camera(), 
		occupied_slots(0),
		next_light_data(0),
		lub((BufferInfo){}),
		shadow_atlas((ImageInfo){}) {
	lub.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
	lub.size = PROJ_MAX_LIGHTS * sizeof(LightAddr) + LUB_DATA_BLOCK_SIZE * sizeof(float);
	GH::createBuffer(lub);

	shadow_atlas.extent = {2048, 2048};
	shadow_atlas.format = LIGHT_SHADOW_MAP_FORMAT;
	shadow_atlas.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	shadow_atlas.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	vkCreateSampler(GH::getLD(), &Light::defaultshadowsamplerci, nullptr, &shadow_atlas.sampler); 
	GH::createImage(shadow_atlas);
	GH_LOG_RESOURCE_SIZE(shadow_atlas, (shadow_atlas.extent.width * shadow_atlas.extent.height * shadow_atlas.getPixelSize()))
}

LightIndex ProjectionHandler::addLight(const Light& l) {
	// lights[n_lights] = l.clone();	
	// Light& added = *lights[n_lights];

#ifdef VKH_DEBUG
	if (next_light_data + l.getLUBDataSize() >= LUB_DATA_BLOCK_SIZE)
		FatalError("Ran out of space in LUB").raise();
#endif

	LightIndex idx = getNextLightIndex();
	std::cout << "giving offset as " << next_light_data << std::endl;
	
	GH::updateBuffer(lub, &next_light_data, sizeof(LightIndex), idx * sizeof(LightIndex));
	l.updateLUB(lub, PROJ_MAX_LIGHTS * sizeof(LightAddr) + next_light_data * sizeof(float));	
	
	next_light_data += l.getLUBDataSize();

	return idx;
}

/*
void ProjectionHandler::removeLight(LightIndex i) {
	uint32_t offset = light_offsets[i], size = lights[i].get;
	size_t shift_buf_size = 0;
	std::set<LightIndex> to_shift;
	for (LightIndex l_i = 0; l_i < PROJ_MAX_LIGHTS; l_i++) {
		if (light_offsets[l_i] > offset) {
			light_offsets[l_i] -= size;
			shift_buf_size += light_sizes[l_i];
			to_shift.insert(l_i);
		}
	}
	if (shift_buf_size) {
		void* shift_buf = ::operator new(shift_buf_size);
		for (LightIndex l_i : to_shift)
			memcpy(shift_buf, lights[l_i]->getLUBData(), light_sizes[l_i]);

		GH::updateBuffer(lub, shift_buf, shift_buf_size, offset);
	}

	next_light_data -= size;
	light_offsetsz[i] = 0;

	delete lights[i];
}
*/

LightIndex ProjectionHandler::getNextLightIndex() {
	LightIndex i = 0;
	for (; i < PROJ_MAX_LIGHTS; i++) {
		if (!(occupied_slots & (1 << i))) {
			occupied_slots &= (1 << i);
			return i;
		}		
	}
	FatalError("Didn't find any free space in light indexes").raise();
	return (LightIndex)-1;
}


