#ifndef PROJECTION_H
#define PROJECTION_H

#include "GraphicsHandler.h"

typedef uint32_t LightIndex;
typedef uint32_t LightAddr;
typedef uint32_t LightBits;
#define PROJ_MAX_LIGHTS ((LightIndex)16)
#define LUB_DATA_BLOCK_SIZE ((LightAddr)256)

typedef enum ProjectionType {
	PROJECTION_TYPE_ORTHO,
	PROJECTION_TYPE_PERSP
} DirectionalLightType;

class ProjectionBase {
public:
	const glm::mat4& getVP() const {return vp;}
	const glm::mat4& getView() const {return view;}
	const glm::mat4& getProj() const {return projection;}

	void setVP(glm::mat4 m) {vp = m;}

	static glm::vec3 apply(glm::mat4 A, glm::vec3 v);
	static glm::vec3 applyHomo(glm::mat4 A, glm::vec3 v);
	static glm::mat4 ortho(float l, float r, float b, float t, float n, float f);
	static glm::vec2 projectIntoCameraPlane(glm::vec3 p, float plane);

	virtual void updateView() = 0;
	virtual void updateProj() = 0;

protected:
	glm::mat4 view, projection, vp;
};

typedef struct PositionalProjectionBaseInitInfo {
	glm::vec3 position = glm::vec3(0);
} PositionalProjectionBaseInitInfo;

class PositionalProjectionBase {
public:
	PositionalProjectionBase() : PositionalProjectionBase((PositionalProjectionBaseInitInfo){}) {}
	PositionalProjectionBase(const PositionalProjectionBaseInitInfo& ii) : position(ii.position) {}

	const glm::vec3& getPos() const {return position;}

	void setPos(const glm::vec3& p);

protected:
	glm::vec3 position;
};

typedef struct DirectionalProjectionBaseInitInfo {
	glm::vec3 f;
} DirectionalProjectionBaseInitInfo;

class DirectionalProjectionBase {
public:
	DirectionalProjectionBase() : forward(glm::vec3(0, 0, -1)) {}
	DirectionalProjectionBase(const glm::vec3& f) : forward(f) {}
	DirectionalProjectionBase(const DirectionalProjectionBaseInitInfo& ii) : forward(ii.f) {}

	const glm::vec3& getForward() const {return forward;}

	void setForward(const glm::vec3& f);

protected:
	glm::vec3 forward;
};

typedef struct PerspectiveProjectionBaseInitInfo {
	float fov_y = 1.57, 
				aspect_ratio = 1, 
				near_clip = 1, 
				far_clip = 100;
} PerspectiveProjectionBaseInitInfo;

class PerspectiveProjectionBase {
public:
	PerspectiveProjectionBase() : PerspectiveProjectionBase((PerspectiveProjectionBaseInitInfo){}) {}
	PerspectiveProjectionBase(PerspectiveProjectionBaseInitInfo ii) :
		fov_y(ii.fov_y),
		aspect_ratio(ii.aspect_ratio),
		near_clip(ii.near_clip),
		far_clip(ii.far_clip) {}

	float getFOVY() const {return fov_y;}
	float getNearClip() const {return near_clip;}
	float getFarClip() const {return far_clip;}

	void setFOVY(float f) {fov_y = f;}
	void setAspectRatio(float ar) {aspect_ratio = ar;}
	void setNearClip(float n) {near_clip = n;}
	void setFarClip(float f) {far_clip = f;}

protected:
	float fov_y, aspect_ratio, near_clip, far_clip;
};

typedef struct CameraInitInfo {
	PerspectiveProjectionBase perspective_super = {};
	PositionalProjectionBase positional_super = {};
	DirectionalProjectionBase directional_super = {};
} CameraInitInfo;

class Camera : 
	public ProjectionBase, 
	public PerspectiveProjectionBase, 
	public PositionalProjectionBase, 
	public DirectionalProjectionBase {
public:
	Camera() : Camera((CameraInitInfo){}) {}
	Camera(const CameraInitInfo& ii);
	~Camera() = default;

	void updateView();
	void updateProj();
};

#define LIGHT_SHADOW_MAP_FORMAT VK_FORMAT_D32_SFLOAT // consider more efficient formats...
#define LIGHT_SHADOW_AABB_FUDGE 0.f

// simple uniform vs cascade is manipulated by various focusses and numbers of sm data
class LightSMData : public ProjectionBase {
public:
	LightSMData() :
		extent({0, 0}),
		offset({0, 0}),
		sm(nullptr) {
		focus[0] = glm::vec3(std::numeric_limits<float>::infinity());
		focus[1] = -glm::vec3(std::numeric_limits<float>::infinity());
	}
	LightSMData(const LightSMData& lvalue) :
			extent(lvalue.extent),
			offset(lvalue.offset),
			sm(lvalue.sm) {
		focus[0] = lvalue.focus[0];
		focus[1] = lvalue.focus[1];
	}

	void addVecToFocus(const glm::vec3& v);
	void clearFocus();

	const VkExtent2D& getExtent() const {return extent;}
	const VkExtent2D& getOffset() const {return offset;}
	VkViewport getViewport() const {return {(float)offset.width, (float)offset.height, (float)extent.width, (float)extent.height, 0, 1};}
	VkRect2D getScissor() const {return {{(int32_t)offset.width, (int32_t)offset.height}, extent};}
	glm::vec4 getUVExtOff(const VkExtent2D& sa_ext) const {return glm::vec4(
			(float)extent.width/(float)sa_ext.width,
			(float)extent.height/(float)sa_ext.height,
			(float)offset.width/(float)sa_ext.width,
			(float)offset.height/(float)sa_ext.height);}
	const ImageInfo* getSM() const {return sm;}
	const glm::vec3* getFocus() const {return &focus[0];}

	void setView(const glm::mat4& v) {view = v;}
	void setProj(const glm::mat4& p) {projection = p;}
	void setExtent(const VkExtent2D& e) {extent = e;}
	void setOffset(const VkExtent2D& o) {offset = o;}
	void setSM(ImageInfo* s) {sm = s;}

	void updateView() {vp = projection * view;}
	void updateProj() {vp = projection * view;}

private:
	// offset for location in atlas if being used
	VkExtent2D extent, offset;
	ImageInfo* sm;
	glm::vec3 focus[2];
};

typedef struct LightInitInfo {
	glm::vec3 c = glm::vec3(1);
} LightInitInfo;

class Light {
public:
	Light() : Light((LightInitInfo){}) {}
	Light(const Light& lvalue) : color(lvalue.color), sm_data(lvalue.sm_data) {}
	Light(const LightInitInfo& i);

	friend void swap(Light& lhs, Light& rhs);

	virtual Light* clone() const = 0;
	virtual LightAddr getLUBDataSize() const = 0;
	virtual void updateLUB(const BufferInfo& lub, size_t offset) const = 0;

	const glm::vec3& getCol() const {return color;}
	const std::vector<LightSMData>& getSMData() const {return sm_data;}
	LightSMData& getSMDatum(size_t i) {return sm_data[i];}

	void addSMData(const LightSMData& d) {sm_data.push_back(d);}

	void setCol(glm::vec3 c) {color = c;}

	void addVecToFocus(const glm::vec3& v, size_t i);

	virtual void updateSMDatum(size_t sm_i, glm::vec3 up, glm::vec3* cam_AABB) = 0;

	static const glm::mat4 constexpr smadjmat = glm::mat4(
		0.5f, 0.f,  0.f, 0.f,
		0.f,  0.5f, 0.f, 0.f,
		0.f,  0.f,  1.f, 0.f,
		0.5f, 0.5f, 0.f, 1.f
	);

	static constexpr VkSamplerCreateInfo defaultshadowsamplerci {
		VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
		nullptr,
		0,
		VK_FILTER_LINEAR, VK_FILTER_LINEAR,
		VK_SAMPLER_MIPMAP_MODE_NEAREST,
		VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
		VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
		VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
		0.,
		VK_FALSE, 0.,
		// VK_TRUE, VK_COMPARE_OP_LESS,
		VK_FALSE, VK_COMPARE_OP_LESS,
		0., 0., 
		VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE,
		VK_FALSE
	};

protected:
	std::vector<LightSMData> sm_data;

private:
	glm::vec3 color; // intensity baked-in to color, this is not normalized in the shader
};

typedef struct DirectionalLightInitInfo {
	LightInitInfo super_light = {};
	DirectionalProjectionBaseInitInfo super_directional = {};
} DirectionalLightInitInfo;

class DirectionalLight : public Light, public DirectionalProjectionBase {
public:
	DirectionalLight() : DirectionalLight((DirectionalLightInitInfo){}) {}
	DirectionalLight(const DirectionalLightInitInfo& ii) : 
		Light(ii.super_light), 
		DirectionalProjectionBase(ii.super_directional) {}
	~DirectionalLight() = default;

	friend void swap(DirectionalLight& lhs, DirectionalLight& rhs);

	Light* clone() const;
	LightIndex getLUBDataSize() const;
	void updateLUB(const BufferInfo& lub, size_t offset) const;

	void updateSMDatum(size_t sm_i, glm::vec3 up, glm::vec3* cam_AABB);

private:
};

typedef struct SpotLightInitInfo {
	LightInitInfo super_light = {};
	PositionalProjectionBaseInitInfo super_positional = {};
	DirectionalProjectionBaseInitInfo super_directional = {};
	PerspectiveProjectionBaseInitInfo super_perspective = {};
} SpotLightInitInfo;

class SpotLight : 
	public Light, 
	public PositionalProjectionBase, 
	public DirectionalProjectionBase, 
	public PerspectiveProjectionBase {
public:
	SpotLight() : SpotLight((SpotLightInitInfo){}) {}
	SpotLight(const SpotLightInitInfo& ii) :
		Light(ii.super_light),
		PositionalProjectionBase(ii.super_positional),
		DirectionalProjectionBase(ii.super_directional),
		PerspectiveProjectionBase(ii.super_perspective) {}
	~SpotLight() = default;

	friend void swap(SpotLight& lhs, SpotLight& rhs);

	void updateSMDatum(size_t sm_i, glm::vec3 up, glm::vec3* cam_AABB);
};

typedef struct PointLightInitInfo {
	LightInitInfo super_light = {};
	PositionalProjectionBaseInitInfo super_positional = {};
} PointLightInitInfo;

class PointLight : public Light, public PositionalProjectionBase {
public:
	PointLight() : PointLight((PointLightInitInfo){}) {}
	PointLight(const PointLightInitInfo& ii) :
		Light(ii.super_light),
		PositionalProjectionBase(ii.super_positional) {}
	~PointLight() = default;	

	friend void swap(PointLight& lhs, PointLight& rhs);

	void updateSMDatum(size_t sm_i, glm::vec3 up, glm::vec3* cam_AABB) {}
};

typedef struct SMEntry {
	glm::mat4 vp;
	glm::vec4 uv_ext_off;
} SMEntry;

class ProjectionHandler {
public:
	ProjectionHandler();

	LightIndex addLight(const Light& l);
	void removeLight(LightIndex i);

	// TODO: consider making these const
	BufferInfo& getLUB() {return lub;}
	ImageInfo& getShadowAtlas() {return shadow_atlas;}

private:
	LightIndex getNextLightIndex();

	Camera camera;
	Light* lights[PROJ_MAX_LIGHTS];	

	LightBits occupied_slots;
	LightAddr light_offsets[PROJ_MAX_LIGHTS];
	LightAddr next_light_data;

	BufferInfo lub;
	ImageInfo shadow_atlas;
};
#endif
