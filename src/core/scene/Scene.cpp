#include "Scene.h"

#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>
#include <limits>

namespace Metaphysics
{

std::atomic<uint32_t> Entity::s_next_id_ { 1 };

Entity::Entity(const std::string &name, std::shared_ptr<Model> model)
    : m_id_(s_next_id_.fetch_add(1, std::memory_order_relaxed))
    , m_name_(name)
    , m_model_(std::move(model))
    , m_position_(0.0f)
    , m_rotation_(0.0f)
    , m_scale_(1.0f)
    , m_transform_(1.0f)
    , m_visible_(true)
    , m_selected_(false)
{
    updateTransform();
}

void Entity::ResetTransform()
{
    m_position_ = glm::vec3(0.0f);
    m_rotation_ = glm::vec3(0.0f);
    m_scale_ = glm::vec3(1.0f);
    updateTransform();
}

void Entity::ComputeWorldAABB(glm::vec3 &outMin, glm::vec3 &outMax) const
{
    if (!m_model_) {
        outMin = m_position_ - glm::vec3(0.5f);
        outMax = m_position_ + glm::vec3(0.5f);
        return;
    }

    glm::vec3 localMin(0.0f);
    glm::vec3 localMax(0.0f);
    m_model_->ComputeAABB(localMin, localMax);

    const glm::vec3 corners[8] = {
        glm::vec3(localMin.x, localMin.y, localMin.z),
        glm::vec3(localMax.x, localMin.y, localMin.z),
        glm::vec3(localMin.x, localMax.y, localMin.z),
        glm::vec3(localMax.x, localMax.y, localMin.z),
        glm::vec3(localMin.x, localMin.y, localMax.z),
        glm::vec3(localMax.x, localMin.y, localMax.z),
        glm::vec3(localMin.x, localMax.y, localMax.z),
        glm::vec3(localMax.x, localMax.y, localMax.z),
    };

    glm::vec3 worldMin(std::numeric_limits<float>::max());
    glm::vec3 worldMax(std::numeric_limits<float>::lowest());
    for (const auto &c : corners) {
        const glm::vec3 w = glm::vec3(m_transform_ * glm::vec4(c, 1.0f));
        worldMin = glm::min(worldMin, w);
        worldMax = glm::max(worldMax, w);
    }

    outMin = worldMin;
    outMax = worldMax;
}

void Entity::updateTransform()
{
    m_transform_ = glm::mat4(1.0f);
    m_transform_ = glm::translate(m_transform_, m_position_);
    m_transform_ = glm::rotate(m_transform_, glm::radians(m_rotation_.x), glm::vec3(1.0f, 0.0f, 0.0f));
    m_transform_ = glm::rotate(m_transform_, glm::radians(m_rotation_.y), glm::vec3(0.0f, 1.0f, 0.0f));
    m_transform_ = glm::rotate(m_transform_, glm::radians(m_rotation_.z), glm::vec3(0.0f, 0.0f, 1.0f));
    m_transform_ = glm::scale(m_transform_, m_scale_);
}

Scene::Scene(const std::string &name)
    : m_name_(name)
{
}

std::shared_ptr<Entity> Scene::CreateEntity(const std::string &name, std::shared_ptr<Model> model)
{
    auto entity = std::make_shared<Entity>(name, std::move(model));
    m_entities_.push_back(entity);
    return entity;
}

std::shared_ptr<Entity> Scene::DuplicateEntity(const std::shared_ptr<Entity> &source)
{
    if (!source) {
        return nullptr;
    }
    auto copy = CreateEntity(source->GetName() + " (Copy)", source->GetModel());
    copy->SetPosition(source->GetPosition() + glm::vec3(1.0f, 0.0f, 0.0f));
    copy->SetRotation(source->GetRotation());
    copy->SetScale(source->GetScale());
    copy->SetVisible(source->IsVisible());
    return copy;
}

void Scene::RemoveEntity(uint32_t entityID)
{
    m_entities_.erase(
        std::remove_if(m_entities_.begin(),
                       m_entities_.end(),
                       [entityID](const std::shared_ptr<Entity> &entity)
                       {
                           return entity && entity->GetID() == entityID;
                       }),
        m_entities_.end());
}

void Scene::RemoveEntity(const std::shared_ptr<Entity> &entity)
{
    if (entity) {
        RemoveEntity(entity->GetID());
    }
}

void Scene::Clear()
{
    m_entities_.clear();
}

std::shared_ptr<Entity> Scene::GetEntity(uint32_t entityID) const
{
    for (const auto &entity : m_entities_) {
        if (entity && entity->GetID() == entityID) {
            return entity;
        }
    }
    return nullptr;
}

bool Scene::ComputeSceneWorldAABB(glm::vec3 &outMin, glm::vec3 &outMax) const
{
    bool hasAny = false;
    glm::vec3 minBounds(std::numeric_limits<float>::max());
    glm::vec3 maxBounds(std::numeric_limits<float>::lowest());

    for (const auto &entity : m_entities_) {
        if (!entity || !entity->IsVisible() || !entity->GetModel()) {
            continue;
        }
        glm::vec3 eMin(0.0f);
        glm::vec3 eMax(0.0f);
        entity->ComputeWorldAABB(eMin, eMax);
        minBounds = glm::min(minBounds, eMin);
        maxBounds = glm::max(maxBounds, eMax);
        hasAny = true;
    }

    if (hasAny) {
        outMin = minBounds;
        outMax = maxBounds;
    }
    return hasAny;
}

} // namespace Metaphysics
