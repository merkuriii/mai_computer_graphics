// Лаба №1, вариант 12: правильный гексаэдр (куб).
// Математика и геометрия без Vulkan.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

namespace lab {

// Матрицы column-major: элемент строки row столбца col лежит в m[col*4 + row] (как в GLSL)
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

inline Mat4 translate(float x, float y, float z) {
	Mat4 r = identity(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r;
}

inline Mat4 rotateX(float a) {
	Mat4 r = identity(); float c = std::cos(a), s = std::sin(a);
	r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r;
}

inline Mat4 rotateY(float a) {
	Mat4 r = identity(); float c = std::cos(a), s = std::sin(a);
	r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r;
}

// Перспективная проекция под Vulkan: глубина [0, 1], ось Y NDC направлена вниз (минус у f).
inline Mat4 perspective(float fovY, float aspect, float zn, float zf) {
	Mat4 r{}; float f = 1.f / std::tan(fovY * 0.5f);
	r.m[0] = f / aspect;
	r.m[5] = -f;
	r.m[10] = zf / (zn - zf);
	r.m[11] = -1.f;
	r.m[14] = zn * zf / (zn - zf);
	return r;
}

struct Vertex { float position[3]; float color[3]; };

struct Mesh {
	std::vector<Vertex> vertices;
	std::vector<uint32_t> indices;
};

// Правильный гексаэдр: 8 вершин, 12 треугольников (36 индексов)
inline Mesh makeHexahedron() {
	Mesh mesh;
	mesh.vertices = {
		// вершина i: бит0 = +X, бит1 = +Y, бит2 = +Z
		{{-0.5f, -0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}},  // 0 красный
		{{ 0.5f, -0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}},  // 1 зелёный
		{{-0.5f,  0.5f, -0.5f}, {0.0f, 0.0f, 1.0f}},  // 2 синий
		{{ 0.5f,  0.5f, -0.5f}, {1.0f, 1.0f, 0.0f}},  // 3 жёлтый
		{{-0.5f, -0.5f,  0.5f}, {1.0f, 0.0f, 1.0f}},  // 4 пурпурный
		{{ 0.5f, -0.5f,  0.5f}, {0.0f, 1.0f, 1.0f}},  // 5 голубой
		{{-0.5f,  0.5f,  0.5f}, {1.0f, 0.5f, 0.0f}},  // 6 оранжевый
		{{ 0.5f,  0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}},  // 7 белый
	};
	// Порядок обхода — по часовой стрелке при взгляде на грань снаружи
	// (в пайплайне VK_FRONT_FACE_CLOCKWISE + отсечение задних граней)
	mesh.indices = {
		1,7,3, 1,5,7,   // +X
		0,6,4, 0,2,6,   // -X
		2,7,6, 2,3,7,   // +Y
		0,5,1, 0,4,5,   // -Y
		4,7,5, 4,6,7,   // +Z
		0,3,2, 0,1,3    // -Z
	};
	return mesh;
}

} // namespace lab