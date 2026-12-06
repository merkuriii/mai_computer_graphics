// Лаба №3: текстурирование. Вариант 12: правильный гексаэдр (куб).
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lab {

constexpr float kPi = 3.14159265358979f;
constexpr float kDeg2Rad = kPi / 180.f;

// Three textured cubes, a floor and a back wall.
constexpr uint32_t kCubeCount = 3;
constexpr uint32_t kFloorModelIndex = kCubeCount;
constexpr uint32_t kWallModelIndex = kCubeCount + 1;
constexpr uint32_t kModelCount = kCubeCount + 2;

// Albedo textures: checker, wood, water and concrete for the floor.
constexpr uint32_t kTextureCount = 4;
constexpr const char* kTextureNames[kTextureCount] = {
	"checker", "wood", "water", "concrete"
};

struct Mat4 { float m[16]; };

inline Mat4 identity() { Mat4 r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.f; return r; }

inline Mat4 mul(const Mat4& a, const Mat4& b) {   // a * b
	Mat4 r{};
	for (int c = 0; c < 4; ++c)
		for (int row = 0; row < 4; ++row) {
			float s = 0.f;
			for (int k = 0; k < 4; ++k) s += a.m[k * 4 + row] * b.m[c * 4 + k];
			r.m[c * 4 + row] = s;
		}
	return r;
}

inline Mat4 transpose(const Mat4& a) {
	Mat4 r{};
	for (int c = 0; c < 4; ++c)
		for (int row = 0; row < 4; ++row) r.m[c * 4 + row] = a.m[row * 4 + c];
	return r;
}

inline Mat4 translate(float x, float y, float z) {
	Mat4 r = identity(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r;
}
inline Mat4 scale(float x, float y, float z) {
	Mat4 r = identity(); r.m[0] = x; r.m[5] = y; r.m[10] = z; return r;
}
inline Mat4 rotateX(float a) {
	Mat4 r = identity(); float c = std::cos(a), s = std::sin(a);
	r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r;
}
inline Mat4 rotateY(float a) {
	Mat4 r = identity(); float c = std::cos(a), s = std::sin(a);
	r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r;
}
inline Mat4 rotateZ(float a) {
	Mat4 r = identity(); float c = std::cos(a), s = std::sin(a);
	r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r;
}

inline Mat4 perspective(float fovY, float aspect, float zn, float zf) {
	Mat4 r{}; float f = 1.f / std::tan(fovY * 0.5f);
	r.m[0] = f / aspect;
	r.m[5] = -f;
	r.m[10] = zf / (zn - zf);
	r.m[11] = -1.f;
	r.m[14] = zn * zf / (zn - zf);
	return r;
}

struct Vertex { float position[3]; float normal[3]; float uv[2]; };

struct Mesh {
	std::vector<Vertex> vertices;
	std::vector<uint32_t> indices;
};

inline Mesh makeHexahedron() {
	Mesh mesh;
	for (int axis = 0; axis < 3; ++axis) {
		for (int sign = -1; sign <= 1; sign += 2) {
			const int ua = (axis + 1) % 3, va = (axis + 2) % 3;
			const float su[4] = {-1.f,  1.f, 1.f, -1.f};
			const float sv[4] = {-1.f, -1.f, 1.f,  1.f};
			const uint32_t base = uint32_t(mesh.vertices.size());

			Vertex v[4]{};
			for (int k = 0; k < 4; ++k) {
				v[k].position[axis] = 0.5f * float(sign);
				v[k].position[ua] = 0.5f * su[k];
				v[k].position[va] = 0.5f * sv[k];
				v[k].uv[0] = 0.5f * (su[k] + 1.f);
				v[k].uv[1] = 0.5f * (sv[k] + 1.f);
			}

			const uint32_t cw_pos[6] = {0, 2, 1, 0, 3, 2};
			const uint32_t cw_neg[6] = {0, 1, 2, 0, 2, 3};
			const uint32_t* idx = sign > 0 ? cw_pos : cw_neg;

			const float* a = v[idx[0]].position;
			const float* b = v[idx[1]].position;
			const float* c = v[idx[2]].position;
			const float e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
			const float e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
			float n[3] = {
				-(e1[1] * e2[2] - e1[2] * e2[1]),
				-(e1[2] * e2[0] - e1[0] * e2[2]),
				-(e1[0] * e2[1] - e1[1] * e2[0]),
			};
			const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
			for (float& x : n) x /= len;

			for (int k = 0; k < 4; ++k) {
				for (int i = 0; i < 3; ++i) v[k].normal[i] = n[i];
				mesh.vertices.push_back(v[k]);
			}
			for (int i = 0; i < 6; ++i) mesh.indices.push_back(base + idx[i]);
		}
	}
	return mesh;
}

// Large horizontal plane. The UV range is intentionally larger than [0, 1]
// so the sampler's REPEAT addressing tiles the concrete texture.
inline Mesh makePlane(float half_extent = 12.f, float uv_repeat = 10.f) {
	Mesh mesh;
	mesh.vertices = {
		{{-half_extent, 0.f, -half_extent}, {0.f, 1.f, 0.f}, {0.f, 0.f}},
		{{-half_extent, 0.f,  half_extent}, {0.f, 1.f, 0.f}, {0.f, uv_repeat}},
		{{ half_extent, 0.f,  half_extent}, {0.f, 1.f, 0.f}, {uv_repeat, uv_repeat}},
		{{ half_extent, 0.f, -half_extent}, {0.f, 1.f, 0.f}, {uv_repeat, 0.f}},
	};

	// Same front-face convention as the top face of makeHexahedron().
	mesh.indices = {0, 2, 1, 0, 3, 2};
	return mesh;
}

// Vertical backdrop plane. Its normal points toward the camera (+Z),
// and its UVs repeat the same concrete texture used by the floor.
inline Mesh makeWall(float half_width = 12.f, float height = 7.f,
					 float uv_repeat_x = 10.f, float uv_repeat_y = 3.f) {
	Mesh mesh;
	mesh.vertices = {
		{{-half_width, 0.f, 0.f}, {0.f, 0.f, 1.f}, {0.f, 0.f}},
		{{-half_width, height, 0.f}, {0.f, 0.f, 1.f}, {0.f, uv_repeat_y}},
		{{ half_width, height, 0.f}, {0.f, 0.f, 1.f}, {uv_repeat_x, uv_repeat_y}},
		{{ half_width, 0.f, 0.f}, {0.f, 0.f, 1.f}, {uv_repeat_x, 0.f}},
	};
	// Reverse the floor winding: the visible side of this vertical plane
	// faces +Z (toward the camera), while the pipeline uses clockwise fronts.
	mesh.indices = {0, 1, 2, 0, 2, 3};
	return mesh;
}

struct Camera {
	float position[3] = {0.f, 2.5f, 7.f};
	float yaw = 0.f;      // градусы
	float pitch = -18.f;  // градусы, отрицательный — смотрим вниз
	float fov = 60.f;     // вертикальный угол обзора, градусы
	float z_near = 0.1f;
	float z_far = 100.f;
};

struct DirectionalLight {
	float direction[3] = {-0.4f, -1.f, -0.6f};   // куда светит
	float color[3] = {1.f, 1.f, 1.f};
	float intensity = 1.f;
};

struct Model {
    const char* name = "Model";
    float position[3] = {0.f, 0.f, 0.f};
    float rotation[3] = {0.f, 0.f, 0.f};
    float scale[3] = {1.f, 1.f, 1.f};

    float specular[3] = {0.6f, 0.6f, 0.6f};
    float shininess = 32.f;

    float specular_strength = 1.0f;
    float emissive_strength = 1.0f;

    int texture = 0;
    bool spin = false;
    bool effect = false;
};

struct Scene {
	Camera camera;
	float ambient[3] = {0.12f, 0.12f, 0.14f};
	DirectionalLight light;
	Model models[kModelCount];
};

struct SceneUniforms {
	float view_projection[4][4];
	float camera_position[3];
	float light_intensity;
	float light_direction[3];
	float _pad0;
	float light_color[3];
	float _pad1;
	float ambient_light[3];
	float _pad2;
	float light_view_projection[4][4];
};

struct ModelUniforms {
    float model[4][4];
    float specular[3];
    float shininess;

    float specular_strength;
    float emissive_strength;
    float padding[2];
};

struct PushConstants {
	uint32_t effect_enabled;
	float time;
	uint32_t shadow_pass;
	uint32_t padding;
};

static_assert(sizeof(SceneUniforms) == 192, "SceneUniforms must match std140 layout");
static_assert(offsetof(SceneUniforms, camera_position) == 64, "std140 offset");
static_assert(offsetof(SceneUniforms, light_intensity) == 76, "std140 offset");
static_assert(offsetof(SceneUniforms, light_direction) == 80, "std140 offset");
static_assert(offsetof(SceneUniforms, light_color) == 96, "std140 offset");
static_assert(offsetof(SceneUniforms, ambient_light) == 112, "std140 offset");
static_assert(offsetof(SceneUniforms, light_view_projection) == 128, "std140 offset");
static_assert(sizeof(ModelUniforms) == 96, "ModelUniforms must match std140 layout");
static_assert(offsetof(ModelUniforms, specular) == 64, "std140 offset");
static_assert(offsetof(ModelUniforms, shininess) == 76, "std140 offset");
static_assert(offsetof(ModelUniforms, specular_strength) == 80, "std140 offset");
static_assert(offsetof(ModelUniforms, emissive_strength) == 84, "std140 offset");
static_assert(sizeof(PushConstants) == 16, "PushConstants layout");

inline Mat4 viewMatrix(const Camera& c) {
	const Mat4 r = mul(rotateY(c.yaw * kDeg2Rad), rotateX(c.pitch * kDeg2Rad));
	return mul(transpose(r), translate(-c.position[0], -c.position[1], -c.position[2]));
}

inline Mat4 modelMatrix(const Model& o) {
	const Mat4 r = mul(rotateZ(o.rotation[2] * kDeg2Rad),
					   mul(rotateY(o.rotation[1] * kDeg2Rad), rotateX(o.rotation[0] * kDeg2Rad)));
	return mul(translate(o.position[0], o.position[1], o.position[2]),
			   mul(r, scale(o.scale[0], o.scale[1], o.scale[2])));
}

inline Mat4 lightViewMatrix(const DirectionalLight& light) {
	float f[3] = { light.direction[0], light.direction[1], light.direction[2] };
	float f_len = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
	if (f_len < 1e-6f) {
		f[0] = -0.4f; f[1] = -1.f; f[2] = -0.6f;
		f_len = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
	}
	for (float& v : f) v /= f_len;

	float up[3] = { 0.f, 1.f, 0.f };
	if (std::fabs(f[1]) > 0.98f) {
		up[0] = 0.f; up[1] = 0.f; up[2] = 1.f;
	}

	float side[3] = {
		f[1] * up[2] - f[2] * up[1],
		f[2] * up[0] - f[0] * up[2],
		f[0] * up[1] - f[1] * up[0],
	};
	const float side_len = std::sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
	for (float& v : side) v /= side_len;

	const float real_up[3] = {
		side[1] * f[2] - side[2] * f[1],
		side[2] * f[0] - side[0] * f[2],
		side[0] * f[1] - side[1] * f[0],
	};

	// The virtual light camera is placed opposite to the ray direction.
	constexpr float light_distance = 15.f;
	const float eye[3] = { -f[0] * light_distance, -f[1] * light_distance, -f[2] * light_distance };

	Mat4 view{};
	view.m[0] = side[0]; view.m[1] = real_up[0]; view.m[2] = -f[0]; view.m[3] = 0.f;
	view.m[4] = side[1]; view.m[5] = real_up[1]; view.m[6] = -f[1]; view.m[7] = 0.f;
	view.m[8] = side[2]; view.m[9] = real_up[2]; view.m[10] = -f[2]; view.m[11] = 0.f;
	view.m[12] = -(side[0] * eye[0] + side[1] * eye[1] + side[2] * eye[2]);
	view.m[13] = -(real_up[0] * eye[0] + real_up[1] * eye[1] + real_up[2] * eye[2]);
	view.m[14] = f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2];
	view.m[15] = 1.f;
	return view;
}

inline Mat4 lightOrthographic(float half_extent = 10.f, float near_plane = 0.1f, float far_plane = 40.f) {
	Mat4 r{};
	r.m[0] = 1.f / half_extent;
	r.m[5] = -1.f / half_extent; // Vulkan framebuffer Y points down.
	r.m[10] = -1.f / (far_plane - near_plane);
	r.m[14] = -near_plane / (far_plane - near_plane);
	r.m[15] = 1.f;
	return r;
}

inline Mat4 lightViewProjection(const DirectionalLight& light) {
	return mul(lightOrthographic(), lightViewMatrix(light));
}

inline SceneUniforms makeSceneUniforms(const Scene& s, float aspect) {
	SceneUniforms u{};
	const Mat4 vp = mul(perspective(s.camera.fov * kDeg2Rad, aspect, s.camera.z_near, s.camera.z_far),
						viewMatrix(s.camera));
	for (int i = 0; i < 16; ++i) (&u.view_projection[0][0])[i] = vp.m[i];
	for (int i = 0; i < 3; ++i) {
		u.camera_position[i] = s.camera.position[i];
		u.light_direction[i] = s.light.direction[i];
		u.light_color[i] = s.light.color[i];
		u.ambient_light[i] = s.ambient[i];
	}
	u.light_intensity = s.light.intensity;
	const Mat4 light_vp = lightViewProjection(s.light);
	for (int i = 0; i < 16; ++i) (&u.light_view_projection[0][0])[i] = light_vp.m[i];
	return u;
}

inline ModelUniforms makeModelUniforms(const Model& o) {
	ModelUniforms u{};
	const Mat4 m = modelMatrix(o);
	for (int i = 0; i < 16; ++i) (&u.model[0][0])[i] = m.m[i];
	for (int i = 0; i < 3; ++i) u.specular[i] = o.specular[i];
	u.shininess = o.shininess;
	u.specular_strength = o.specular_strength;
	u.emissive_strength = o.emissive_strength;
	return u;
}

} // namespace lab