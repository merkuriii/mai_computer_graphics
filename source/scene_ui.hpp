// Элементы управления ImGui: камера, свет, модели (в том числе выбор текстуры).
#pragma once

#include "imgui.h"
#include "scene.hpp"

namespace lab {

inline void drawCameraUI(Camera& c) {
	ImGui::DragFloat3("Position", c.position, 0.05f);
	ImGui::SliderFloat("Yaw (deg)", &c.yaw, -180.f, 180.f);
	ImGui::SliderFloat("Pitch (deg)", &c.pitch, -89.f, 89.f);
	ImGui::SliderFloat("FOV (deg)", &c.fov, 20.f, 120.f);
}

inline void drawLightUI(Scene& s) {
	ImGui::ColorEdit3("Ambient", s.ambient);
	ImGui::DragFloat3("Direction", s.light.direction, 0.01f);
	ImGui::ColorEdit3("Light color", s.light.color);
	ImGui::SliderFloat("Intensity", &s.light.intensity, 0.f, 3.f);
}

inline void drawModelUI(Model& o) {
	if (!ImGui::CollapsingHeader(o.name, ImGuiTreeNodeFlags_DefaultOpen)) return;
	ImGui::PushID(&o);
	ImGui::DragFloat3("Position", o.position, 0.02f);
	ImGui::DragFloat3("Rotation (deg)", o.rotation, 0.5f);
	ImGui::DragFloat3("Scale", o.scale, 0.01f, 0.05f, 20.f);
	ImGui::Checkbox("Spin", &o.spin);

	// Выбор текстуры (альбедо) из выпадающего списка
	ImGui::Combo("Texture", &o.texture, kTextureNames, int(kTextureCount));

	// Нетривиальное сэмплирование: включается push-константой
	ImGui::Checkbox("Animated sampling", &o.effect);

	ImGui::ColorEdit3("Specular color", o.specular);
	ImGui::SliderFloat("Shininess", &o.shininess, 1.f, 256.f);
	ImGui::PopID();
}

} // namespace lab