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
    ImGui::DragFloat3("Sun direction", s.light.direction, 0.01f);
    ImGui::ColorEdit3("Sun color", s.light.color);
    ImGui::SliderFloat("Sun intensity", &s.light.intensity, 0.f, 3.f);
}

inline void drawShadowUI(ShadowSettings& settings) {
    ImGui::SeparatorText("Directional shadow map");
    ImGui::SliderFloat("Orthographic half-extent", &settings.ortho_half_extent,
                       5.f, 40.f, "%.1f");
    ImGui::SliderFloat("Depth bias constant", &settings.depth_bias_constant,
                       0.f, 4.f, "%.2f");
    ImGui::SliderFloat("Depth bias slope", &settings.depth_bias_slope,
                       0.f, 5.f, "%.2f");
}

inline void drawSpotLightUI(SpotLight& spot) {
    ImGui::SeparatorText("Spotlight (extra task)");
    ImGui::DragFloat3("Spot position", spot.position, 0.05f);
    ImGui::DragFloat3("Spot direction", spot.direction, 0.01f);
    ImGui::ColorEdit3("Spot color", spot.color);
    ImGui::SliderFloat("Spot intensity", &spot.intensity, 0.f, 20.f);
    ImGui::SliderFloat("Inner cone angle", &spot.inner_angle, 5.f, 55.f, "%.1f deg");
    ImGui::SliderFloat("Outer cone angle", &spot.outer_angle,
                       spot.inner_angle + 1.f, 65.f, "%.1f deg");
    ImGui::SliderFloat("Spot range", &spot.range, 5.f, 60.f, "%.1f");
}

inline void drawModelUI(Model& o) {
    if (!ImGui::CollapsingHeader(o.name, ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::PushID(&o);
    ImGui::DragFloat3("Position", o.position, 0.02f);
    ImGui::DragFloat3("Rotation (deg)", o.rotation, 0.5f);
    ImGui::DragFloat3("Scale", o.scale, 0.01f, 0.05f, 20.f);
    ImGui::Checkbox("Spin", &o.spin);
    ImGui::Combo("Texture", &o.texture, kTextureNames, int(kTextureCount));
    ImGui::Checkbox("Animated sampling", &o.effect);
    ImGui::ColorEdit3("Specular color", o.specular);
    ImGui::SliderFloat("Shininess", &o.shininess, 1.f, 256.f);
    ImGui::SliderFloat("Specular strength", &o.specular_strength, 0.f, 3.f);
    ImGui::SliderFloat("Emissive strength", &o.emissive_strength, 0.f, 5.f);
    ImGui::PopID();
}

} // namespace lab
