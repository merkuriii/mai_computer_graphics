#version 450 core

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;

layout(location = 0) out vec3 out_world_position;
layout(location = 1) out vec3 out_normal;

layout(std140, set = 0, binding = 0) uniform Uniforms {
	mat4 view_projection;
	mat4 model;
	vec3 camera_position;
	float light_intensity;
	vec3 light_direction;
	float shininess;
	vec3 light_color;
	vec3 ambient_light;
	vec3 albedo;
	vec3 specular_color;
} uniforms;

void main() {
	vec4 world_position = uniforms.model * vec4(in_position, 1.0);

	gl_Position = uniforms.view_projection * world_position;

	out_world_position = world_position.xyz;

	// Матрица нормалей: transpose(inverse(M)). Верна и при неравномерном масштабе.
	out_normal = transpose(inverse(mat3(uniforms.model))) * in_normal;
}
