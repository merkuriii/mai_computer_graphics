#version 450 core

layout(location = 0) in vec3 in_world_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;

layout(location = 0) out vec4 out_color;

layout(std140, set = 0, binding = 0) uniform SceneUniforms {
	mat4 view_projection;
	vec3 camera_position;
	float light_intensity;
	vec3 light_direction;
	vec3 light_color;
	vec3 ambient_light;
} scene_uniforms;

layout(std140, set = 1, binding = 0) uniform ModelUniforms {
	mat4 model;
	vec3 specular;
	float shininess;
} model_uniforms;

// Текстура (альбедо) материала: изображение + сэмплер
layout(set = 1, binding = 1) uniform sampler2D albedo_texture;

// Push-константы: включают нетривиальное сэмплирование и задают время
layout(push_constant) uniform PushConstants {
	uint effect_enabled;
	float time;
} push_constants;

void main() {
	vec3 albedo;

	if (push_constants.effect_enabled == 0u) {
		// Обычное сэмплирование
		albedo = texture(albedo_texture, in_uv).rgb;
	} else {
		float t = push_constants.time;

		// Первая выборка: изображение «течёт» по поверхности
		vec2 uv_a = in_uv + vec2(0.15 * t, 0.05 * t);

		// Вторая выборка того же изображения: другой масштаб и волнистое искажение координат
		vec2 uv_b = in_uv * 2.0 + 0.04 * vec2(sin(t * 2.0 + in_uv.y * 12.0),
		                                      cos(t * 1.5 + in_uv.x * 12.0));

		vec3 a = texture(albedo_texture, uv_a).rgb;
		vec3 b = texture(albedo_texture, uv_b).rgb;

		// Смешивание двух выборок, зависящее от времени
		vec3 mixed = mix(a, b, 0.5 + 0.5 * sin(t));

		// Модуляция цвета: оттенок плавно меняется со временем
		vec3 tint = 0.75 + 0.25 * vec3(sin(t), sin(t + 2.1), sin(t + 4.2));
		albedo = mixed * tint;
	}

	vec3 N = normalize(in_normal);
	vec3 V = normalize(scene_uniforms.camera_position - in_world_position);
	vec3 L = normalize(-scene_uniforms.light_direction);
	vec3 H = normalize(L + V);

	// Рассеянный свет
	vec3 ambient = scene_uniforms.ambient_light * albedo;

	// Диффузная составляющая
	float diffuse_factor = max(dot(N, L), 0.0);
	vec3 diffuse = albedo * diffuse_factor;

	// Блик по Блинну-Фонгу
	float specular_factor = 0.0;
	if (diffuse_factor > 0.0) {
		specular_factor = pow(max(dot(N, H), 0.0), model_uniforms.shininess);
	}
	vec3 specular = model_uniforms.specular * specular_factor;

	vec3 radiance = scene_uniforms.light_color * scene_uniforms.light_intensity;

	out_color = vec4(ambient + radiance * (diffuse + specular), 1.0);
}