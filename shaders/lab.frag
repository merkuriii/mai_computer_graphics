#version 450 core

layout(location = 0) in vec3 in_world_position;
layout(location = 1) in vec3 in_normal;

layout(location = 0) out vec4 out_color;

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
	vec3 N = normalize(in_normal);                                          
	vec3 V = normalize(uniforms.camera_position - in_world_position);       
	vec3 L = normalize(-uniforms.light_direction);                         
	vec3 H = normalize(L + V);                                             

	vec3 ambient = uniforms.ambient_light * uniforms.albedo;

	float diffuse_factor = max(dot(N, L), 0.0);
	vec3 diffuse = uniforms.albedo * diffuse_factor;

	float specular_factor = 0.0;
	if (diffuse_factor > 0.0) {
		specular_factor = pow(max(dot(N, H), 0.0), uniforms.shininess);
	}
	vec3 specular = uniforms.specular_color * specular_factor;

	vec3 radiance = uniforms.light_color * uniforms.light_intensity;

	out_color = vec4(ambient + radiance * (diffuse + specular), 1.0);
}