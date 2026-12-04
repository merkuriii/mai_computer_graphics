// Лаба №2 
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lab {

constexpr float kPi = 3.14159265358979f;
constexpr float kDeg2Rad = kPi / 180.f;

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

struct Vertex { float position[3]; float normal[3]; };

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

struct Camera {
	float position[3] = {0.f, 2.f, 4.f};
	float yaw = 0.f;      // градусы
	float pitch = -20.f;  // градусы, отрицательный — смотрим вниз
	float fov = 60.f;     // вертикальный угол обзора, градусы
	float z_near = 0.1f;
	float z_far = 100.f;
};

struct DirectionalLight {
	float direction[3] = {-0.4f, -1.f, -0.6f};   // куда светит
	float color[3] = {1.f, 1.f, 1.f};
	float intensity = 1.f;
};

struct Material {
	float albedo[3] = {0.8f, 0.3f, 0.3f};     // цвет диффузного отражения
	float specular[3] = {1.f, 1.f, 1.f};      // цвет блика
	float shininess = 32.f;                   // коэффициент блика
};

struct Model {
	float position[3] = {0.f, 0.f, 0.f};
	float rotation[3] = {0.f, 30.f, 0.f};   // градусы
	float scale[3] = {1.f, 1.f, 1.f};
	bool spin = true;
	Material material;
};

struct Scene {
	Camera camera;
	float ambient[3] = {0.1f, 0.1f, 0.12f};   // рассеянный свет
	DirectionalLight light;
	Model model;
};


struct Uniforms {
	float view_projection[4][4];   
	float model[4][4];           
	float camera_position[3];      
	float light_intensity;        
	float light_direction[3];     
	float shininess;             
	float light_color[3];         
	float _pad0;
	float ambient_light[3];       
	float _pad1;
	float albedo[3];           
	float _pad2;
	float specular_color[3];   
	float _pad3;
};

static_assert(sizeof(Uniforms) == 224, "Uniforms must match std140 layout");
static_assert(offsetof(Uniforms, camera_position) == 128, "std140 offset");
static_assert(offsetof(Uniforms, light_intensity) == 140, "std140 offset");
static_assert(offsetof(Uniforms, light_direction) == 144, "std140 offset");
static_assert(offsetof(Uniforms, shininess) == 156, "std140 offset");
static_assert(offsetof(Uniforms, light_color) == 160, "std140 offset");
static_assert(offsetof(Uniforms, ambient_light) == 176, "std140 offset");
static_assert(offsetof(Uniforms, albedo) == 192, "std140 offset");
static_assert(offsetof(Uniforms, specular_color) == 208, "std140 offset");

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

inline Uniforms makeUniforms(const Scene& s, float aspect) {
	Uniforms u{};

	const Mat4 vp = mul(perspective(s.camera.fov * kDeg2Rad, aspect, s.camera.z_near, s.camera.z_far),
						viewMatrix(s.camera));
	const Mat4 m = modelMatrix(s.model);
	for (int i = 0; i < 16; ++i) {
		(&u.view_projection[0][0])[i] = vp.m[i];
		(&u.model[0][0])[i] = m.m[i];
	}

	for (int i = 0; i < 3; ++i) {
		u.camera_position[i] = s.camera.position[i];
		u.light_direction[i] = s.light.direction[i];
		u.light_color[i] = s.light.color[i];
		u.ambient_light[i] = s.ambient[i];
		u.albedo[i] = s.model.material.albedo[i];
		u.specular_color[i] = s.model.material.specular[i];
	}
	u.light_intensity = s.light.intensity;
	u.shininess = s.model.material.shininess;
	return u;
}

} // namespace lab