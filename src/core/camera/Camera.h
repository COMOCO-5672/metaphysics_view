#pragma once

#include <glm/glm.hpp>

namespace Metaphysics
{

enum class CameraMovement {
    FORWARD,
    BACKWARD,
    LEFT,
    RIGHT,
    UP,
    DOWN
};

enum class CameraViewPreset {
    Front = 0,
    Back,
    Left,
    Right,
    Top,
    Bottom,
    ThreeQuarter
};

class Camera
{
public:
    Camera(const glm::vec3 &position = glm::vec3(0.0f, 1.5f, 4.0f),
           const glm::vec3 &up = glm::vec3(0.0f, 1.0f, 0.0f),
           float yaw = -90.0f,
           float pitch = -15.0f);

    glm::mat4 GetViewMatrix() const;
    glm::mat4 GetProjectionMatrix(float aspectRatio) const;

    // Navigation modes
    void ProcessKeyboard(CameraMovement direction, float deltaTime, bool speedBoost = false);
    void ProcessMouseMovement(float xoffset, float yoffset, bool constrainPitch = true);
    void ProcessMouseScroll(float yoffset);

    // Blender-style orbit / pan / dolly around focal target
    void Orbit(float deltaX, float deltaY);
    void Pan(float deltaX, float deltaY);
    void Dolly(float scrollDelta);
    void FocusOnBounds(const glm::vec3 &boundsMin, const glm::vec3 &boundsMax);
    void SetViewPreset(CameraViewPreset preset);

    // Getters
    const glm::vec3 &GetPosition() const { return m_position_; }
    const glm::vec3 &GetTarget() const { return m_target_; }
    const glm::vec3 &GetFront() const { return m_front_; }
    const glm::vec3 &GetUp() const { return m_up_; }
    const glm::vec3 &GetRight() const { return m_right_; }
    float GetDistance() const { return m_distance_; }
    float GetYaw() const { return m_yaw_; }
    float GetPitch() const { return m_pitch_; }
    float GetZoom() const { return m_zoom_; }
    float GetNearPlane() const { return m_near_; }
    float GetFarPlane() const { return m_far_; }
    float GetMovementSpeed() const { return m_movement_speed_; }

    // Setters
    void SetPosition(const glm::vec3 &position);
    void SetTarget(const glm::vec3 &target);
    void LookAt(const glm::vec3 &target);
    void SetZoom(float zoom);
    void SetNearFar(float nearPlane, float farPlane);
    void SetMovementSpeed(float speed);

private:
    void updateCameraVectors();
    void updatePositionFromOrbit();

private:
    glm::vec3 m_position_ = glm::vec3(0.0f, 1.5f, 4.0f);
    glm::vec3 m_target_ = glm::vec3(0.0f, 0.0f, 0.0f);
    glm::vec3 m_front_ = glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 m_up_ = glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 m_right_ = glm::vec3(1.0f, 0.0f, 0.0f);
    glm::vec3 m_world_up_ = glm::vec3(0.0f, 1.0f, 0.0f);

    float m_yaw_ = -90.0f;
    float m_pitch_ = 0.0f;
    float m_distance_ = 4.0f;
    float m_movement_speed_ = 4.5f;
    float m_mouse_sensitivity_ = 0.18f;
    float m_orbit_sensitivity_ = 0.35f;
    float m_zoom_ = 45.0f;
    float m_near_ = 0.05f;
    float m_far_ = 500.0f;
};

} // namespace Metaphysics
