#version 450 core

layout(location = 0) in vec3 in_world_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in vec4 in_directional_shadow_position;
layout(location = 4) in vec4 in_spot_shadow_position;

layout(location = 0) out vec4 out_color;

layout(std140, set = 0, binding = 0) uniform SceneUniforms {
    mat4 view_projection;
    vec3 camera_position;
    float light_intensity;
    vec3 light_direction;
    float _pad0;
    vec3 light_color;
    float _pad1;
    vec3 ambient_light;
    float _pad2;
    mat4 light_view_projection;
    vec3 spot_position;
    float spot_intensity;
    vec3 spot_direction;
    float spot_inner_cos;
    vec3 spot_color;
    float spot_outer_cos;
    mat4 spot_view_projection;
    float ortho_half_extent;
    float depth_bias_constant;
    float depth_bias_slope;
    float spot_range;
} scene_uniforms;

layout(set = 0, binding = 1) uniform sampler2DShadow directional_shadow_map;
layout(set = 0, binding = 2) uniform sampler2DShadow spot_shadow_map;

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
    uint shadow_pass;
    uint light_index;
} push_constants;

// Returns 1 for a lit fragment and 0 for a fully shadowed fragment.
// The comparison itself is performed by sampler2DShadow / VkSampler.
float shadow_visibility(sampler2DShadow shadow_map, vec4 shadow_position,
                        vec3 normal, vec3 light_direction) {
    if (shadow_position.w <= 0.0) return 1.0;

    vec3 projected = shadow_position.xyz / shadow_position.w;
    vec2 shadow_uv = projected.xy * 0.5 + 0.5;

    if (shadow_uv.x < 0.0 || shadow_uv.x > 1.0 ||
        shadow_uv.y < 0.0 || shadow_uv.y > 1.0 ||
        projected.z <= 0.0 || projected.z >= 1.0) {
        return 1.0;
    }

    float receiver_bias = max(0.0007 * (1.0 - dot(normal, light_direction)), 0.00015);
    vec2 texel_size = 1.0 / vec2(textureSize(shadow_map, 0));
    float visibility = 0.0;

    // 3x3 PCF: several depth comparisons soften shadow edges.
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            vec2 sample_uv = shadow_uv + vec2(float(x), float(y)) * texel_size;
            visibility += texture(shadow_map, vec3(sample_uv, projected.z - receiver_bias));
        }
    }

    return visibility / 9.0;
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
    vec3 L_directional = normalize(-scene_uniforms.light_direction);
    vec3 H_directional = normalize(L_directional + V);

    vec3 ambient = scene_uniforms.ambient_light * albedo;

    // Directional light (sun).
    float diffuse_directional_factor = max(dot(N, L_directional), 0.0);
    vec3 diffuse_directional = albedo * diffuse_directional_factor;
    float specular_directional_factor = 0.0;
    if (diffuse_directional_factor > 0.0) {
        specular_directional_factor = pow(
            max(dot(N, H_directional), 0.0), model_uniforms.shininess
        );
    }
    vec3 specular_directional = model_uniforms.specular * specular_map
        * model_uniforms.specular_strength * specular_directional_factor;
    float directional_visibility = shadow_visibility(
        directional_shadow_map, in_directional_shadow_position, N, L_directional
    );
    vec3 directional_radiance = scene_uniforms.light_color * scene_uniforms.light_intensity;

    // Spotlight, including its own shadow map.
    vec3 to_spot = scene_uniforms.spot_position - in_world_position;
    float spot_distance = length(to_spot);
    vec3 L_spot = spot_distance > 0.0001 ? to_spot / spot_distance : vec3(0.0, 1.0, 0.0);
    vec3 spot_ray_direction = normalize(scene_uniforms.spot_direction);
    float cone_cos = dot(-L_spot, spot_ray_direction);
    float cone_factor = smoothstep(scene_uniforms.spot_outer_cos,
                                   scene_uniforms.spot_inner_cos, cone_cos);
    float range_factor = clamp(1.0 - spot_distance / max(scene_uniforms.spot_range, 0.001), 0.0, 1.0);
    float distance_attenuation = 1.0 / (1.0 + 0.06 * spot_distance + 0.015 * spot_distance * spot_distance);
    float spot_attenuation = cone_factor * range_factor * range_factor * distance_attenuation;

    float diffuse_spot_factor = max(dot(N, L_spot), 0.0);
    vec3 diffuse_spot = albedo * diffuse_spot_factor;
    vec3 H_spot = normalize(L_spot + V);
    float specular_spot_factor = 0.0;
    if (diffuse_spot_factor > 0.0) {
        specular_spot_factor = pow(max(dot(N, H_spot), 0.0), model_uniforms.shininess);
    }
    vec3 specular_spot = model_uniforms.specular * specular_map
        * model_uniforms.specular_strength * specular_spot_factor;
    float spot_visibility = shadow_visibility(
        spot_shadow_map, in_spot_shadow_position, N, L_spot
    );
    vec3 spot_radiance = scene_uniforms.spot_color * scene_uniforms.spot_intensity;

    vec3 final_color = ambient
        + directional_radiance * directional_visibility
            * (diffuse_directional + specular_directional)
        + spot_radiance * spot_attenuation * spot_visibility
            * (diffuse_spot + specular_spot)
        + emissive;

    out_color = vec4(final_color, 1.0);
}
