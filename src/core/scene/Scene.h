#pragma once

#include "../model/Model.h"

#include <atomic>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

namespace Metaphysics
{

class Entity
{
public:
    Entity(const std::string &name, std::shared_ptr<Model> model);

    void SetPosition(const glm::vec3 &position)
    {
        m_position_ = position;
        updateTransform();
    }
    void SetRotation(const glm::vec3 &rotation)
    {
        m_rotation_ = rotation;
        updateTransform();
    }
    void SetScale(const glm::vec3 &scale)
    {
        m_scale_ = scale;
        updateTransform();
    }
    void ResetTransform();

    const glm::vec3 &GetPosition() const { return m_position_; }
    const glm::vec3 &GetRotation() const { return m_rotation_; }
    const glm::vec3 &GetScale() const { return m_scale_; }
    const glm::mat4 &GetTransform() const { return m_transform_; }

    std::shared_ptr<Model> GetModel() const { return m_model_; }

    const std::string &GetName() const { return m_name_; }
    void SetName(const std::string &name) { m_name_ = name; }

    bool IsVisible() const { return m_visible_; }
    void SetVisible(bool visible) { m_visible_ = visible; }

    bool IsSelected() const { return m_selected_; }
    void SetSelected(bool selected) { m_selected_ = selected; }

    uint32_t GetID() const { return m_id_; }

    void ComputeWorldAABB(glm::vec3 &outMin, glm::vec3 &outMax) const;

private:
    void updateTransform();

private:
    static std::atomic<uint32_t> s_next_id_;
    uint32_t m_id_ = 0;

    std::string m_name_;
    std::shared_ptr<Model> m_model_;

    glm::vec3 m_position_ = glm::vec3(0.0f);
    glm::vec3 m_rotation_ = glm::vec3(0.0f);
    glm::vec3 m_scale_ = glm::vec3(1.0f);
    glm::mat4 m_transform_ = glm::mat4(1.0f);

    bool m_visible_ = true;
    bool m_selected_ = false;
};

class Scene
{
public:
    explicit Scene(const std::string &name = "Untitled Scene");

    std::shared_ptr<Entity> CreateEntity(const std::string &name, std::shared_ptr<Model> model);
    std::shared_ptr<Entity> DuplicateEntity(const std::shared_ptr<Entity> &source);
    void RemoveEntity(uint32_t entityID);
    void RemoveEntity(const std::shared_ptr<Entity> &entity);
    void Clear();

    std::shared_ptr<Entity> GetEntity(uint32_t entityID) const;
    const std::vector<std::shared_ptr<Entity>> &GetEntities() const { return m_entities_; }

    const std::string &GetName() const { return m_name_; }
    void SetName(const std::string &name) { m_name_ = name; }

    bool ComputeSceneWorldAABB(glm::vec3 &outMin, glm::vec3 &outMax) const;

private:
    std::string m_name_;
    std::vector<std::shared_ptr<Entity>> m_entities_;
};

} // namespace Metaphysics
