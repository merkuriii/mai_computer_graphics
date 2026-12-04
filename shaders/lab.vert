#version 450 core

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;

layout(location = 0) out vec3 out_world_position;
layout(location = 1) out vec3 out_normal;
layout(location = 2) out vec2 out_uv;

// set = 0: общие данные сцены
layout(std140, set = 0, binding = 0) uniform SceneUniforms {
	mat4 view_projection;
	vec3 camera_position;
	float light_intensity;
	vec3 light_direction;
	vec3 light_color;
	vec3 ambient_light;
} scene_uniforms;

// set = 1: данные модели. Это динамический uniform-буфер: смещение к своему элементу
// массива структур задаётся в vkCmdBindDescriptorSets.
layout(std140, set = 1, binding = 0) uniform ModelUniforms {
	mat4 model;
	vec3 specular;
	float shininess;
} model_uniforms;

void main() {
	vec4 world_position = model_uniforms.model * vec4(in_position, 1.0);

	gl_Position = scene_uniforms.view_projection * world_position;

	out_world_position = world_position.xyz;
	out_normal = transpose(inverse(mat3(model_uniforms.model))) * in_normal;
	out_uv = in_uv;
}