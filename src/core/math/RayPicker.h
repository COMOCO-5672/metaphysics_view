#pragma once

#include "../camera/Camera.h"
#include "../scene/Scene.h"

#include <glm/glm.hpp>
#include <memory>

namespace Metaphysics
{

struct Ray {
    glm::vec3 origin = glm::vec3(0.0f);
    glm::vec3 direction = glm::vec3(0.0f, 0.0f, -1.0f);
};

struct PickResult {
    std::shared_ptr<Entity> entity;
    std::shared_ptr<Mesh> mesh;
    float distance = 0.0f;
    glm::vec3 hitPoint = glm::vec3(0.0f);

    [[nodiscard]] bool IsHit() const { return entity != nullptr; }
};

class RayPicker
{
public:
    static Ray ScreenPointToRay(const std::shared_ptr<Camera> &camera,
                                int mouseX,
                                int mouseY,
                                int viewportWidth,
                                int viewportHeight);

    static PickResult Pick(const std::shared_ptr<Scene> &scene,
                           const std::shared_ptr<Camera> &camera,
                           int mouseX,
                           int mouseY,
                           int viewportWidth,
                           int viewportHeight);

    static bool IntersectsAABB(const Ray &ray,
                               const glm::vec3 &aabbMin,
                               const glm::vec3 &aabbMax,
                               float &outDistance);

    static bool IntersectsTriangle(const Ray &ray,
                                   const glm::vec3 &v0,
                                   const glm::vec3 &v1,
                                   const glm::vec3 &v2,
                                   float &outDistance);
};

} // namespace Metaphysics
