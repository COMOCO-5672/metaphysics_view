#pragma once

#include "../../core/camera/Camera.h"
#include "../../core/history/TransformHistory.h"
#include "../../core/renderer/RenderSettings.h"
#include "../../core/scene/Scene.h"

#include <glm/glm.hpp>
#include <imgui.h>
#include <memory>

namespace Metaphysics
{

class TransformGizmo
{
public:
    TransformGizmo() = default;

    // Draws and updates the 3D transform gizmo inside the given ImGui viewport rectangle.
    // Returns true if the gizmo modified the entity's transform this frame.
    bool Manipulate(const std::shared_ptr<Entity> &entity,
                    const std::shared_ptr<Camera> &camera,
                    GizmoMode mode,
                    GizmoSpace space,
                    const ImVec2 &viewportPos,
                    const ImVec2 &viewportSize,
                    TransformHistory *history = nullptr);

    // Draws a Blender-style 3D orientation axis widget in the top-right corner of the viewport.
    // Returns true if the user clicked an axis to snap the camera.
    bool DrawOrientationWidget(const std::shared_ptr<Camera> &camera,
                               const ImVec2 &viewportPos,
                               const ImVec2 &viewportSize);

    bool IsUsing() const { return m_active_axis_ >= 0; }
    bool IsHovered() const { return m_hovered_axis_ >= 0 || m_orientation_hovered_; }

private:
    bool projectWorldToScreen(const glm::vec3 &worldPos,
                              const glm::mat4 &viewProj,
                              const ImVec2 &viewportPos,
                              const ImVec2 &viewportSize,
                              ImVec2 &outScreen) const;

    float distancePointToSegment(const ImVec2 &p, const ImVec2 &a, const ImVec2 &b) const;
    glm::vec3 getAxisDirection(const std::shared_ptr<Entity> &entity,
                               int axisIndex,
                               GizmoSpace space) const;

private:
    int m_active_axis_ = -1;
    int m_hovered_axis_ = -1;
    bool m_orientation_hovered_ = false;

    ImVec2 m_drag_start_mouse_ = ImVec2(0.0f, 0.0f);
    ImVec2 m_drag_axis_screen_dir_ = ImVec2(1.0f, 0.0f);
    float m_drag_pixels_per_unit_ = 80.0f;

    glm::vec3 m_start_position_ = glm::vec3(0.0f);
    glm::vec3 m_start_rotation_ = glm::vec3(0.0f);
    glm::vec3 m_start_scale_ = glm::vec3(1.0f);
};

} // namespace Metaphysics
