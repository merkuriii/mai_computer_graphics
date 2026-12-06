#version 450 core

layout(location = 0) in vec3 in_world_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in vec4 in_shadow_position;

layout(location = 0) out vec4 out_color;

layout(std140, set = 0, binding = 0) uniform SceneUniforms {
    mat4 view_projection;
    vec3 camera_position;
    float light_intensity;
    vec3 light_direction;
    vec3 light_color;
    vec3 ambient_light;
    mat4 light_view_projection;
} scene_uniforms;

layout(set = 0, binding = 1) uniform sampler2D shadow_map;

layout(std140, set = 1, binding = 0) uniform ModelUniforms {
    mat4 model;
    vec3 specular;
    float shininess;
    float specular_strength;
    float emissive_strength;
    vec2 padding;
} model_uniforms;

layout(set = 1, binding = 1) uniform sampler2D albedo_texture;
layout(set = 1, binding = 2) uniform sampler2D specular_texture;
layout(set = 1, binding = 3) uniform sampler2D emissive_texture;

layout(push_constant) uniform PushConstants {
    uint effect_enabled;
    float time;
} push_constants;

float calculate_shadow(vec4 shadow_position, vec3 normal, vec3 light_direction) {
    vec3 projected = shadow_position.xyz / shadow_position.w;
    vec2 shadow_uv = projected.xy * 0.5 + 0.5;

    if (shadow_uv.x < 0.0 || shadow_uv.x > 1.0 ||
        shadow_uv.y < 0.0 || shadow_uv.y > 1.0 ||
        projected.z <= 0.0 || projected.z >= 1.0) {
        return 0.0;
    }

    float bias = max(0.0007 * (1.0 - dot(normal, light_direction)), 0.00015);
    vec2 texel_size = 1.0 / vec2(textureSize(shadow_map, 0));
    float shadow = 0.0;
    const float filter_radius = 3.5;

    // 7x7 percentage-closer filtering spreads the transition over a wider area.
    for (int x = -3; x <= 3; ++x) {
        for (int y = -3; y <= 3; ++y) {
            vec2 sample_uv = shadow_uv
                + vec2(float(x), float(y)) * texel_size * filter_radius;
            float closest_depth = texture(shadow_map, sample_uv).r;
            shadow += (projected.z - bias > closest_depth) ? 1.0 : 0.0;
        }
    }

    return shadow / 49.0;
}

void main() {
    vec3 albedo;

    if (push_constants.effect_enabled == 0u) {
        albedo = texture(albedo_texture, in_uv).rgb;
    } else {
        float t = push_constants.time;
        vec2 uv_a = in_uv + vec2(0.15 * t, 0.05 * t);
        vec2 uv_b = in_uv * 2.0 + 0.04 * vec2(
            sin(t * 2.0 + in_uv.y * 12.0),
            cos(t * 1.5 + in_uv.x * 12.0)
        );
        vec3 a = texture(albedo_texture, uv_a).rgb;
        vec3 b = texture(albedo_texture, uv_b).rgb;
        vec3 mixed = mix(a, b, 0.5 + 0.5 * sin(t));
        vec3 tint = 0.75 + 0.25 * vec3(
            sin(t),
            sin(t + 2.1),
            sin(t + 4.2)
        );
        albedo = mixed * tint;
    }

    float specular_map = texture(specular_texture, in_uv).r;
    vec3 emissive = texture(emissive_texture, in_uv).rgb * model_uniforms.emissive_strength;

    vec3 N = normalize(in_normal);
    vec3 V = normalize(scene_uniforms.camera_position - in_world_position);
    vec3 L = normalize(-scene_uniforms.light_direction);
    vec3 H = normalize(L + V);

    vec3 ambient = scene_uniforms.ambient_light * albedo;
    float diffuse_factor = max(dot(N, L), 0.0);
    vec3 diffuse = albedo * diffuse_factor;

    float specular_factor = 0.0;
    if (diffuse_factor > 0.0) {
        specular_factor = pow(max(dot(N, H), 0.0), model_uniforms.shininess);
    }

    vec3 specular = model_uniforms.specular
                    * specular_map
                    * model_uniforms.specular_strength
                    * specular_factor;

    float shadow = calculate_shadow(in_shadow_position, N, L);
    // Keep a little direct illumination in full shadow for a less harsh studio look.
    float visibility = 1.0 - shadow * 0.82;
    vec3 radiance = scene_uniforms.light_color * scene_uniforms.light_intensity;

    // Direct light is shadowed; ambient and emissive light remain visible.
    vec3 final_color = ambient
                       + radiance * visibility * (diffuse + specular)
                       + emissive;
    out_color = vec4(final_color, 1.0);
}
