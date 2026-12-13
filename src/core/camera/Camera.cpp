#include "Camera.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace Metaphysics
{

Camera::Camera(const glm::vec3 &position, const glm::vec3 &up, float yaw, float pitch)
    : m_position_(position)
    , m_target_(0.0f)
    , m_world_up_(glm::normalize(up))
    , m_yaw_(yaw)
    , m_pitch_(pitch)
    , m_distance_(glm::max(glm::length(position), 0.5f))
    , m_movement_speed_(4.5f)
    , m_mouse_sensitivity_(0.18f)
    , m_orbit_sensitivity_(0.35f)
    , m_zoom_(45.0f)
    , m_near_(0.05f)
    , m_far_(500.0f)
{
    updateCameraVectors();
    m_target_ = m_position_ + m_front_ * m_distance_;
}

glm::mat4 Camera::GetViewMatrix() const
{
    return glm::lookAt(m_position_, m_position_ + m_front_, m_up_);
}

glm::mat4 Camera::GetProjectionMatrix(float aspectRatio) const
{
    const float safeAspect = (aspectRatio > 0.0001f) ? aspectRatio : 1.0f;
    return glm::perspective(glm::radians(m_zoom_), safeAspect, m_near_, m_far_);
}

void Camera::ProcessKeyboard(CameraMovement direction, float deltaTime, bool speedBoost)
{
    const float multiplier = speedBoost ? 2.5f : 1.0f;
    const float velocity = m_movement_speed_ * multiplier * deltaTime;
    glm::vec3 delta(0.0f);

    switch (direction) {
        case CameraMovement::FORWARD:
            delta = m_front_ * velocity;
            break;
        case CameraMovement::BACKWARD:
            delta = -m_front_ * velocity;
            break;
        case CameraMovement::LEFT:
            delta = -m_right_ * velocity;
            break;
        case CameraMovement::RIGHT:
            delta = m_right_ * velocity;
            break;
        case CameraMovement::UP:
            delta = m_world_up_ * velocity;
            break;
        case CameraMovement::DOWN:
            delta = -m_world_up_ * velocity;
            break;
    }

    m_position_ += delta;
    m_target_ += delta;
}

void Camera::ProcessMouseMovement(float xoffset, float yoffset, bool constrainPitch)
{
    xoffset *= m_mouse_sensitivity_;
    yoffset *= m_mouse_sensitivity_;

    m_yaw_ += xoffset;
    m_pitch_ += yoffset;

    if (constrainPitch) {
        m_pitch_ = glm::clamp(m_pitch_, -89.0f, 89.0f);
    }

    updateCameraVectors();
    m_target_ = m_position_ + m_front_ * m_distance_;
}

void Camera::ProcessMouseScroll(float yoffset)
{
    Dolly(yoffset);
}

void Camera::Orbit(float deltaX, float deltaY)
{
    m_yaw_ += deltaX * m_orbit_sensitivity_;
    m_pitch_ = glm::clamp(m_pitch_ - deltaY * m_orbit_sensitivity_, -89.0f, 89.0f);

    updateCameraVectors();
    updatePositionFromOrbit();
}

void Camera::Pan(float deltaX, float deltaY)
{
    const float panSpeed = std::max(0.002f * m_distance_, 0.002f);
    const glm::vec3 offset = (-m_right_ * deltaX + m_up_ * deltaY) * panSpeed;
    m_position_ += offset;
    m_target_ += offset;
}

void Camera::Dolly(float scrollDelta)
{
    const float factor = std::pow(0.88f, scrollDelta);
    m_distance_ = glm::clamp(m_distance_ * factor, 0.15f, 300.0f);
    updatePositionFromOrbit();
}

void Camera::FocusOnBounds(const glm::vec3 &boundsMin, const glm::vec3 &boundsMax)
{
    const glm::vec3 center = (boundsMin + boundsMax) * 0.5f;
    const glm::vec3 extent = boundsMax - boundsMin;
    const float radius = std::max({ extent.x, extent.y, extent.z, 0.5f }) * 0.5f;

    m_target_ = center;
    const float fovRad = glm::radians(m_zoom_);
    m_distance_ = std::max(radius / std::tan(fovRad * 0.5f) * 1.45f, 1.0f);
    m_near_ = std::max(0.01f, m_distance_ * 0.002f);
    m_far_ = std::max(250.0f, m_distance_ * 40.0f);
    updatePositionFromOrbit();
}

void Camera::SetViewPreset(CameraViewPreset preset)
{
    switch (preset) {
        case CameraViewPreset::Front:
            m_yaw_ = -90.0f;
            m_pitch_ = 0.0f;
            break;
        case CameraViewPreset::Back:
            m_yaw_ = 90.0f;
            m_pitch_ = 0.0f;
            break;
        case CameraViewPreset::Left:
            m_yaw_ = 0.0f;
            m_pitch_ = 0.0f;
            break;
        case CameraViewPreset::Right:
            m_yaw_ = 180.0f;
            m_pitch_ = 0.0f;
            break;
        case CameraViewPreset::Top:
            m_yaw_ = -90.0f;
            m_pitch_ = -88.5f;
            break;
        case CameraViewPreset::Bottom:
            m_yaw_ = -90.0f;
            m_pitch_ = 88.5f;
            break;
        case CameraViewPreset::ThreeQuarter:
            m_yaw_ = -125.0f;
            m_pitch_ = -20.0f;
            break;
    }

    updateCameraVectors();
    updatePositionFromOrbit();
}

void Camera::SetPosition(const glm::vec3 &position)
{
    m_position_ = position;
    m_distance_ = std::max(glm::length(m_target_ - m_position_), 0.15f);
}

void Camera::SetTarget(const glm::vec3 &target)
{
    m_target_ = target;
    LookAt(target);
}

void Camera::LookAt(const glm::vec3 &target)
{
    const glm::vec3 toTarget = target - m_position_;
    const float len = glm::length(toTarget);
    if (len < 1e-5f) {
        return;
    }

    m_target_ = target;
    m_distance_ = len;
    const glm::vec3 dir = toTarget / len;
    m_pitch_ = glm::clamp(glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f))), -89.0f, 89.0f);
    m_yaw_ = glm::degrees(std::atan2(dir.z, dir.x));
    updateCameraVectors();
}

void Camera::SetZoom(float zoom)
{
    m_zoom_ = glm::clamp(zoom, 15.0f, 90.0f);
}

void Camera::SetNearFar(float nearPlane, float farPlane)
{
    m_near_ = std::max(nearPlane, 0.001f);
    m_far_ = std::max(farPlane, m_near_ + 1.0f);
}

void Camera::SetMovementSpeed(float speed)
{
    m_movement_speed_ = glm::clamp(speed, 0.2f, 50.0f);
}

void Camera::updateCameraVectors()
{
    glm::vec3 front;
    front.x = std::cos(glm::radians(m_yaw_)) * std::cos(glm::radians(m_pitch_));
    front.y = std::sin(glm::radians(m_pitch_));
    front.z = std::sin(glm::radians(m_yaw_)) * std::cos(glm::radians(m_pitch_));
    m_front_ = glm::normalize(front);

    m_right_ = glm::normalize(glm::cross(m_front_, m_world_up_));
    m_up_ = glm::normalize(glm::cross(m_right_, m_front_));
}

void Camera::updatePositionFromOrbit()
{
    m_position_ = m_target_ - m_front_ * m_distance_;
}

} // namespace Metaphysics
