#include "RayPicker.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Metaphysics
{

Ray RayPicker::ScreenPointToRay(const std::shared_ptr<Camera> &camera,
                                int mouseX,
                                int mouseY,
                                int viewportWidth,
                                int viewportHeight)
{
    Ray ray;
    if (!camera || viewportWidth <= 0 || viewportHeight <= 0) {
        return ray;
    }

    const float ndcX = (2.0f * static_cast<float>(mouseX)) / static_cast<float>(viewportWidth) - 1.0f;
    const float ndcY = 1.0f - (2.0f * static_cast<float>(mouseY)) / static_cast<float>(viewportHeight);
    const glm::vec4 rayClip(ndcX, ndcY, -1.0f, 1.0f);

    const float aspect = static_cast<float>(viewportWidth) / static_cast<float>(viewportHeight);
    const glm::mat4 invProj = glm::inverse(camera->GetProjectionMatrix(aspect));
    glm::vec4 rayEye = invProj * rayClip;
    rayEye = glm::vec4(rayEye.x, rayEye.y, -1.0f, 0.0f);

    const glm::mat4 invView = glm::inverse(camera->GetViewMatrix());
    const glm::vec3 rayWorld = glm::normalize(glm::vec3(invView * rayEye));

    ray.origin = camera->GetPosition();
    ray.direction = rayWorld;
    return ray;
}

bool RayPicker::IntersectsAABB(const Ray &ray,
                               const glm::vec3 &aabbMin,
                               const glm::vec3 &aabbMax,
                               float &outDistance)
{
    float tMin = 0.0f;
    float tMax = std::numeric_limits<float>::max();

    for (int axis = 0; axis < 3; ++axis) {
        const float dir = ray.direction[axis];
        const float orig = ray.origin[axis];
        if (std::abs(dir) < 1e-7f) {
            if (orig < aabbMin[axis] || orig > aabbMax[axis]) {
                return false;
            }
        }
        else {
            const float invD = 1.0f / dir;
            float t0 = (aabbMin[axis] - orig) * invD;
            float t1 = (aabbMax[axis] - orig) * invD;
            if (t0 > t1) {
                std::swap(t0, t1);
            }
            tMin = std::max(tMin, t0);
            tMax = std::min(tMax, t1);
            if (tMax < tMin) {
                return false;
            }
        }
    }

    outDistance = tMin;
    return true;
}

bool RayPicker::IntersectsTriangle(const Ray &ray,
                                   const glm::vec3 &v0,
                                   const glm::vec3 &v1,
                                   const glm::vec3 &v2,
                                   float &outDistance)
{
    constexpr float kEpsilon = 1e-7f;
    const glm::vec3 edge1 = v1 - v0;
    const glm::vec3 edge2 = v2 - v0;
    const glm::vec3 h = glm::cross(ray.direction, edge2);
    const float a = glm::dot(edge1, h);

    if (a > -kEpsilon && a < kEpsilon) {
        return false;
    }

    const float f = 1.0f / a;
    const glm::vec3 s = ray.origin - v0;
    const float u = f * glm::dot(s, h);
    if (u < 0.0f || u > 1.0f) {
        return false;
    }

    const glm::vec3 q = glm::cross(s, edge1);
    const float v = f * glm::dot(ray.direction, q);
    if (v < 0.0f || (u + v) > 1.0f) {
        return false;
    }

    const float t = f * glm::dot(edge2, q);
    if (t > kEpsilon) {
        outDistance = t;
        return true;
    }
    return false;
}

PickResult RayPicker::Pick(const std::shared_ptr<Scene> &scene,
                           const std::shared_ptr<Camera> &camera,
                           int mouseX,
                           int mouseY,
                           int viewportWidth,
                           int viewportHeight)
{
    PickResult best;
    if (!scene || !camera || viewportWidth <= 0 || viewportHeight <= 0) {
        return best;
    }

    const Ray worldRay = ScreenPointToRay(camera, mouseX, mouseY, viewportWidth, viewportHeight);
    float closestDistance = std::numeric_limits<float>::max();

    for (const auto &entity : scene->GetEntities()) {
        if (!entity || !entity->IsVisible()) {
            continue;
        }
        auto model = entity->GetModel();
        if (!model) {
            continue;
        }

        // Fast entity-level world AABB reject
        glm::vec3 entityMin(0.0f);
        glm::vec3 entityMax(0.0f);
        entity->ComputeWorldAABB(entityMin, entityMax);
        float aabbHit = 0.0f;
        if (!IntersectsAABB(worldRay, entityMin, entityMax, aabbHit) || aabbHit > closestDistance) {
            continue;
        }

        const glm::mat4 entityTransform = entity->GetTransform();

        for (const auto &mesh : model->GetMeshes()) {
            if (!mesh || mesh->indices.empty()) {
                continue;
            }

            const glm::mat4 meshWorld = entityTransform * mesh->localTransform;
            const glm::mat4 invMeshWorld = glm::inverse(meshWorld);

            // Transform ray into mesh local space for fast AABB + triangle intersection
            Ray localRay;
            localRay.origin = glm::vec3(invMeshWorld * glm::vec4(worldRay.origin, 1.0f));
            const glm::vec3 localDirRaw = glm::vec3(invMeshWorld * glm::vec4(worldRay.direction, 0.0f));
            const float localDirLen = glm::length(localDirRaw);
            if (localDirLen < 1e-7f) {
                continue;
            }
            localRay.direction = localDirRaw / localDirLen;

            float meshAabbT = 0.0f;
            if (!IntersectsAABB(localRay, mesh->aabbMin, mesh->aabbMax, meshAabbT)) {
                continue;
            }

            for (size_t i = 0; i + 2 < mesh->indices.size(); i += 3) {
                const glm::vec3 &v0 = mesh->vertices[mesh->indices[i]].position;
                const glm::vec3 &v1 = mesh->vertices[mesh->indices[i + 1]].position;
                const glm::vec3 &v2 = mesh->vertices[mesh->indices[i + 2]].position;

                float localT = 0.0f;
                if (IntersectsTriangle(localRay, v0, v1, v2, localT)) {
                    const glm::vec3 localHit = localRay.origin + localRay.direction * localT;
                    const glm::vec3 worldHit = glm::vec3(meshWorld * glm::vec4(localHit, 1.0f));
                    const float worldT = glm::length(worldHit - worldRay.origin);
                    if (worldT < closestDistance) {
                        closestDistance = worldT;
                        best.entity = entity;
                        best.mesh = mesh;
                        best.distance = worldT;
                        best.hitPoint = worldHit;
                    }
                }
            }
        }
    }

    return best;
}

} // namespace Metaphysics
