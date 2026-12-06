#version 450 core

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;

layout(location = 0) out vec3 out_world_position;
layout(location = 1) out vec3 out_normal;
layout(location = 2) out vec2 out_uv;
layout(location = 3) out vec4 out_shadow_position;

layout(std140, set = 0, binding = 0) uniform SceneUniforms {
    mat4 view_projection;
    vec3 camera_position;
    float light_intensity;
    vec3 light_direction;
    vec3 light_color;
    vec3 ambient_light;
    mat4 light_view_projection;
} scene_uniforms;

layout(std140, set = 1, binding = 0) uniform ModelUniforms {
    mat4 model;
    vec3 specular;
    float shininess;
    float specular_strength;
    float emissive_strength;
    vec2 padding;
} model_uniforms;

layout(push_constant) uniform PushConstants {
    uint effect_enabled;
    float time;
    uint shadow_pass;
    uint padding;
} push_constants;

void main() {
    vec4 world_position = model_uniforms.model * vec4(in_position, 1.0);
    out_world_position = world_position.xyz;
    out_normal = normalize(mat3(transpose(inverse(model_uniforms.model))) * in_normal);
    out_uv = in_uv;
    out_shadow_position = scene_uniforms.light_view_projection * world_position;

    if (push_constants.shadow_pass != 0u) {
        gl_Position = out_shadow_position;
    } else {
        gl_Position = scene_uniforms.view_projection * world_position;
    }
}
