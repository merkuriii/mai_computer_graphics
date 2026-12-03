#pragma once
#include "imgui.h"
#include "scene.hpp"

namespace lab {

template <typename ObjectT>
inline void drawObjectUI(ObjectT& o) {
    if (!ImGui::CollapsingHeader(o.name, ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::PushID(&o);

    ImGui::DragFloat3("Position", o.position, 0.02f);
    ImGui::DragFloat3("Rotation (deg)", o.rotation, 0.5f);
    ImGui::DragFloat3("Scale", o.scale, 0.01f, 0.05f, 10.f);

    ImGui::ColorEdit3("Tint", o.tint);

    ImGui::Checkbox("Animate along trajectory", &o.animated);
    if (o.animated) {
        Trajectory& t = o.traj;
        if (ImGui::Button(t.playing ? "Pause" : "Play")) t.playing = !t.playing;
        ImGui::SameLine();
        if (ImGui::Button("Reset time")) t.time = 0.f;
        ImGui::SliderFloat("Speed", &t.speed, 0.f, 5.f);
        ImGui::SliderFloat("Radius X", &t.radiusX, 0.f, 5.f);
        ImGui::SliderFloat("Radius Y", &t.radiusY, 0.f, 5.f);
        ImGui::SliderFloat("Radius Z", &t.radiusZ, 0.f, 5.f);
        ImGui::SliderFloat("Freq Y", &t.freqY, 0.f, 6.f);
        ImGui::SliderFloat("Freq Z", &t.freqZ, 0.f, 6.f);
        ImGui::SliderFloat("Spin speed", &t.spinSpeed, 0.f, 6.f);
    }
    ImGui::PopID();
}

inline void drawCameraUI(Camera& c) {
    ImGui::RadioButton("Perspective", c.perspectiveProj);
    if (ImGui::IsItemClicked()) c.perspectiveProj = true;
    ImGui::SameLine();
    ImGui::RadioButton("Orthographic", !c.perspectiveProj);
    if (ImGui::IsItemClicked()) c.perspectiveProj = false;
    if (c.perspectiveProj) ImGui::SliderFloat("FOV (deg)", &c.fovDeg, 20.f, 120.f);
    else                   ImGui::SliderFloat("Ortho size", &c.orthoSize, 0.5f, 10.f);
    ImGui::SliderFloat("Camera distance", &c.distance, 1.f, 20.f);
}
}