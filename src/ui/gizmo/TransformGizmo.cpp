#include "TransformGizmo.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace Metaphysics
{

namespace
{

constexpr float kPi = 3.14159265358979323846f;

ImU32 axisColor(int axis, bool highlighted)
{
    if (highlighted) {
        return IM_COL32(255, 224, 92, 255);
    }
    switch (axis) {
        case 0: return IM_COL32(235, 78, 78, 240);
        case 1: return IM_COL32(82, 214, 104, 240);
        case 2: return IM_COL32(82, 148, 250, 240);
        default: return IM_COL32(240, 240, 240, 240);
    }
}

} // namespace

bool TransformGizmo::projectWorldToScreen(const glm::vec3 &worldPos,
                                          const glm::mat4 &viewProj,
                                          const ImVec2 &viewportPos,
                                          const ImVec2 &viewportSize,
                                          ImVec2 &outScreen) const
{
    const glm::vec4 clip = viewProj * glm::vec4(worldPos, 1.0f);
    if (clip.w <= 1e-4f) {
        return false;
    }
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    outScreen.x = viewportPos.x + (ndc.x * 0.5f + 0.5f) * viewportSize.x;
    outScreen.y = viewportPos.y + (0.5f - ndc.y * 0.5f) * viewportSize.y;
    return true;
}

float TransformGizmo::distancePointToSegment(const ImVec2 &p,
                                             const ImVec2 &a,
                                             const ImVec2 &b) const
{
    const float abx = b.x - a.x;
    const float aby = b.y - a.y;
    const float apx = p.x - a.x;
    const float apy = p.y - a.y;
    const float abLenSq = abx * abx + aby * aby;
    if (abLenSq < 1e-5f) {
        return std::hypot(apx, apy);
    }
    const float t = std::clamp((apx * abx + apy * aby) / abLenSq, 0.0f, 1.0f);
    const float cx = a.x + abx * t;
    const float cy = a.y + aby * t;
    return std::hypot(p.x - cx, p.y - cy);
}

glm::vec3 TransformGizmo::getAxisDirection(const std::shared_ptr<Entity> &entity,
                                           int axisIndex,
                                           GizmoSpace space) const
{
    glm::vec3 base(0.0f);
    base[axisIndex] = 1.0f;
    if (space == GizmoSpace::World || !entity) {
        return base;
    }

    glm::mat4 rot(1.0f);
    const glm::vec3 r = entity->GetRotation();
    rot = glm::rotate(rot, glm::radians(r.x), glm::vec3(1.0f, 0.0f, 0.0f));
    rot = glm::rotate(rot, glm::radians(r.y), glm::vec3(0.0f, 1.0f, 0.0f));
    rot = glm::rotate(rot, glm::radians(r.z), glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::normalize(glm::vec3(rot * glm::vec4(base, 0.0f)));
}

bool TransformGizmo::Manipulate(const std::shared_ptr<Entity> &entity,
                                const std::shared_ptr<Camera> &camera,
                                GizmoMode mode,
                                GizmoSpace space,
                                const ImVec2 &viewportPos,
                                const ImVec2 &viewportSize,
                                TransformHistory *history)
{
    m_hovered_axis_ = -1;
    if (!entity || !camera || mode == GizmoMode::Select || viewportSize.x < 16.0f ||
        viewportSize.y < 16.0f) {
        m_active_axis_ = -1;
        return false;
    }

    const float aspect = viewportSize.x / viewportSize.y;
    const glm::mat4 view = camera->GetViewMatrix();
    const glm::mat4 proj = camera->GetProjectionMatrix(aspect);
    const glm::mat4 viewProj = proj * view;

    // Anchor gizmo at the entity's visual center or origin
    glm::vec3 worldMin(0.0f);
    glm::vec3 worldMax(0.0f);
    entity->ComputeWorldAABB(worldMin, worldMax);
    const glm::vec3 origin = (worldMin + worldMax) * 0.5f;

    ImVec2 originScreen;
    if (!projectWorldToScreen(origin, viewProj, viewportPos, viewportSize, originScreen)) {
        m_active_axis_ = -1;
        return false;
    }

    const float distToCam = std::max(glm::length(camera->GetPosition() - origin), 0.25f);
    const float worldAxisLen = distToCam * 0.16f;

    ImDrawList *drawList = ImGui::GetWindowDrawList();
    drawList->PushClipRect(viewportPos,
                           ImVec2(viewportPos.x + viewportSize.x, viewportPos.y + viewportSize.y),
                           true);

    const ImVec2 mousePos = ImGui::GetIO().MousePos;
    const bool mouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    const bool mouseClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool viewportHovered = ImGui::IsWindowHovered();

    ImVec2 axisEnds[3];
    bool axisVisible[3] = { false, false, false };
    float axisScreenLens[3] = { 1.0f, 1.0f, 1.0f };
    float bestHoverDist = 14.0f;

    for (int i = 0; i < 3; ++i) {
        const glm::vec3 dir = getAxisDirection(entity, i, space);
        axisVisible[i] =
            projectWorldToScreen(origin + dir * worldAxisLen, viewProj, viewportPos, viewportSize, axisEnds[i]);
        if (axisVisible[i]) {
            const float dx = axisEnds[i].x - originScreen.x;
            const float dy = axisEnds[i].y - originScreen.y;
            axisScreenLens[i] = std::max(std::hypot(dx, dy), 1.0f);

            if (viewportHovered && m_active_axis_ < 0 && mode != GizmoMode::Rotate) {
                const float d = distancePointToSegment(mousePos, originScreen, axisEnds[i]);
                if (d < bestHoverDist) {
                    bestHoverDist = d;
                    m_hovered_axis_ = i;
                }
            }
        }
    }

    // Rotate mode hit testing on projected circles
    if (mode == GizmoMode::Rotate) {
        constexpr int kSegments = 48;
        for (int axis = 0; axis < 3; ++axis) {
            const glm::vec3 n = getAxisDirection(entity, axis, space);
            const glm::vec3 up =
                std::abs(n.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 u = glm::normalize(glm::cross(up, n));
            const glm::vec3 v = glm::normalize(glm::cross(n, u));

            ImVec2 prevPt;
            bool hasPrev = false;
            for (int s = 0; s <= kSegments; ++s) {
                const float angle = (static_cast<float>(s) / static_cast<float>(kSegments)) * kPi * 2.0f;
                const glm::vec3 p = origin + (u * std::cos(angle) + v * std::sin(angle)) * (worldAxisLen * 0.85f);
                ImVec2 curPt;
                if (projectWorldToScreen(p, viewProj, viewportPos, viewportSize, curPt)) {
                    if (hasPrev && viewportHovered && m_active_axis_ < 0) {
                        const float d = distancePointToSegment(mousePos, prevPt, curPt);
                        if (d < bestHoverDist) {
                            bestHoverDist = d;
                            m_hovered_axis_ = axis;
                        }
                    }
                    prevPt = curPt;
                    hasPrev = true;
                }
            }
        }
    }

    // Start / update / end drag
    bool modified = false;
    if (m_active_axis_ < 0 && m_hovered_axis_ >= 0 && mouseClicked) {
        m_active_axis_ = m_hovered_axis_;
        m_drag_start_mouse_ = mousePos;
        m_start_position_ = entity->GetPosition();
        m_start_rotation_ = entity->GetRotation();
        m_start_scale_ = entity->GetScale();

        if (axisVisible[m_active_axis_]) {
            const float dx = axisEnds[m_active_axis_].x - originScreen.x;
            const float dy = axisEnds[m_active_axis_].y - originScreen.y;
            const float len = std::max(std::hypot(dx, dy), 1.0f);
            m_drag_axis_screen_dir_ = ImVec2(dx / len, dy / len);
            m_drag_pixels_per_unit_ = std::max(len / worldAxisLen, 10.0f);
        }
        else {
            m_drag_axis_screen_dir_ = ImVec2(1.0f, 0.0f);
            m_drag_pixels_per_unit_ = 80.0f;
        }
    }

    if (m_active_axis_ >= 0) {
        if (!mouseDown) {
            if (history && entity) {
                TransformSnapshot snap;
                snap.entityId = entity->GetID();
                snap.beforePosition = m_start_position_;
                snap.beforeRotation = m_start_rotation_;
                snap.beforeScale = m_start_scale_;
                snap.afterPosition = entity->GetPosition();
                snap.afterRotation = entity->GetRotation();
                snap.afterScale = entity->GetScale();
                history->Push(snap);
            }
            m_active_axis_ = -1;
        }
        else {
            const float dx = mousePos.x - m_drag_start_mouse_.x;
            const float dy = mousePos.y - m_drag_start_mouse_.y;
            const float projectedPixels =
                dx * m_drag_axis_screen_dir_.x + dy * m_drag_axis_screen_dir_.y;

            if (mode == GizmoMode::Translate) {
                const float worldDelta = projectedPixels / m_drag_pixels_per_unit_;
                const glm::vec3 dir = getAxisDirection(entity, m_active_axis_, space);
                entity->SetPosition(m_start_position_ + dir * worldDelta);
                modified = true;
            }
            else if (mode == GizmoMode::Scale) {
                const float scaleDelta = projectedPixels / std::max(m_drag_pixels_per_unit_ * 1.5f, 40.0f);
                glm::vec3 newScale = m_start_scale_;
                newScale[m_active_axis_] = std::max(0.01f, m_start_scale_[m_active_axis_] + scaleDelta);
                entity->SetScale(newScale);
                modified = true;
            }
            else if (mode == GizmoMode::Rotate) {
                const float angleDelta = (dx - dy) * 0.45f;
                glm::vec3 newRot = m_start_rotation_;
                newRot[m_active_axis_] = m_start_rotation_[m_active_axis_] + angleDelta;
                entity->SetRotation(newRot);
                modified = true;
            }
        }
    }

    // Draw gizmo geometry
    const char *labels[3] = { "X", "Y", "Z" };
    if (mode == GizmoMode::Rotate) {
        constexpr int kSegments = 48;
        for (int axis = 0; axis < 3; ++axis) {
            const bool hl = (m_active_axis_ == axis || m_hovered_axis_ == axis);
            const ImU32 col = axisColor(axis, hl);
            const glm::vec3 n = getAxisDirection(entity, axis, space);
            const glm::vec3 up =
                std::abs(n.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 u = glm::normalize(glm::cross(up, n));
            const glm::vec3 v = glm::normalize(glm::cross(n, u));

            ImVec2 prevPt;
            bool hasPrev = false;
            for (int s = 0; s <= kSegments; ++s) {
                const float angle = (static_cast<float>(s) / static_cast<float>(kSegments)) * kPi * 2.0f;
                const glm::vec3 p = origin + (u * std::cos(angle) + v * std::sin(angle)) * (worldAxisLen * 0.85f);
                ImVec2 curPt;
                if (projectWorldToScreen(p, viewProj, viewportPos, viewportSize, curPt)) {
                    if (hasPrev) {
                        drawList->AddLine(prevPt, curPt, col, hl ? 3.2f : 2.0f);
                    }
                    prevPt = curPt;
                    hasPrev = true;
                }
            }
        }
        drawList->AddCircleFilled(originScreen, 4.5f, IM_COL32(245, 245, 245, 220));
    }
    else {
        for (int i = 0; i < 3; ++i) {
            if (!axisVisible[i]) {
                continue;
            }
            const bool hl = (m_active_axis_ == i || m_hovered_axis_ == i);
            const ImU32 col = axisColor(i, hl);
            const float thickness = hl ? 3.5f : 2.4f;
            drawList->AddLine(originScreen, axisEnds[i], col, thickness);

            const float dx = (axisEnds[i].x - originScreen.x) / axisScreenLens[i];
            const float dy = (axisEnds[i].y - originScreen.y) / axisScreenLens[i];
            const float px = -dy;
            const float py = dx;

            if (mode == GizmoMode::Translate) {
                const float tipLen = 11.0f;
                const float tipW = 5.0f;
                const ImVec2 tip(axisEnds[i].x + dx * 4.0f, axisEnds[i].y + dy * 4.0f);
                const ImVec2 baseL(axisEnds[i].x - dx * tipLen + px * tipW,
                                   axisEnds[i].y - dy * tipLen + py * tipW);
                const ImVec2 baseR(axisEnds[i].x - dx * tipLen - px * tipW,
                                   axisEnds[i].y - dy * tipLen - py * tipW);
                drawList->AddTriangleFilled(tip, baseL, baseR, col);
            }
            else if (mode == GizmoMode::Scale) {
                const float s = hl ? 5.5f : 4.5f;
                drawList->AddRectFilled(ImVec2(axisEnds[i].x - s, axisEnds[i].y - s),
                                        ImVec2(axisEnds[i].x + s, axisEnds[i].y + s), col, 1.5f);
            }

            drawList->AddText(ImVec2(axisEnds[i].x + dx * 12.0f - 4.0f,
                                     axisEnds[i].y + dy * 12.0f - 7.0f),
                              col, labels[i]);
        }

        drawList->AddCircleFilled(originScreen, 5.0f, IM_COL32(250, 250, 250, 235));
        drawList->AddCircle(originScreen, 5.0f, IM_COL32(25, 25, 28, 255), 16, 1.5f);
    }

    drawList->PopClipRect();
    return modified;
}

bool TransformGizmo::DrawOrientationWidget(const std::shared_ptr<Camera> &camera,
                                           const ImVec2 &viewportPos,
                                           const ImVec2 &viewportSize)
{
    m_orientation_hovered_ = false;
    if (!camera || viewportSize.x < 120.0f || viewportSize.y < 120.0f) {
        return false;
    }

    const float radius = 38.0f;
    const ImVec2 center(viewportPos.x + viewportSize.x - 54.0f, viewportPos.y + 54.0f);

    ImDrawList *drawList = ImGui::GetWindowDrawList();
    drawList->AddCircleFilled(center, radius + 6.0f, IM_COL32(22, 24, 29, 175), 32);
    drawList->AddCircle(center, radius + 6.0f, IM_COL32(72, 78, 90, 160), 32, 1.0f);

    const glm::mat3 viewRot = glm::mat3(camera->GetViewMatrix());
    struct AxisHandle {
        int index;
        glm::vec3 viewDir;
        const char *label;
        ImU32 color;
        CameraViewPreset preset;
    };

    AxisHandle handles[3] = {
        { 0, viewRot * glm::vec3(1.0f, 0.0f, 0.0f), "X", IM_COL32(232, 78, 78, 255), CameraViewPreset::Right },
        { 1, viewRot * glm::vec3(0.0f, 1.0f, 0.0f), "Y", IM_COL32(82, 212, 104, 255), CameraViewPreset::Top },
        { 2, viewRot * glm::vec3(0.0f, 0.0f, 1.0f), "Z", IM_COL32(82, 148, 250, 255), CameraViewPreset::Front }
    };

    // Sort back-to-front by view-space Z
    std::sort(std::begin(handles), std::end(handles),
              [](const AxisHandle &a, const AxisHandle &b)
              {
                  return a.viewDir.z < b.viewDir.z;
              });

    const ImVec2 mousePos = ImGui::GetIO().MousePos;
    const float distFromCenter = std::hypot(mousePos.x - center.x, mousePos.y - center.y);
    if (distFromCenter <= radius + 8.0f) {
        m_orientation_hovered_ = true;
    }

    bool clickedPreset = false;
    for (const auto &h : handles) {
        const ImVec2 end(center.x + h.viewDir.x * (radius - 10.0f),
                         center.y - h.viewDir.y * (radius - 10.0f));
        drawList->AddLine(center, end, h.color, 2.2f);

        const float knobDist = std::hypot(mousePos.x - end.x, mousePos.y - end.y);
        const bool knobHovered = (knobDist <= 10.0f);
        drawList->AddCircleFilled(end, knobHovered ? 10.0f : 8.5f, h.color, 20);
        drawList->AddText(ImVec2(end.x - 3.5f, end.y - 6.5f), IM_COL32(16, 18, 22, 255), h.label);

        if (knobHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            camera->SetViewPreset(h.preset);
            clickedPreset = true;
        }
    }

    return clickedPreset;
}

} // namespace Metaphysics
