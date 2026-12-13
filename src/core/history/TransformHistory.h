#pragma once

#include "../scene/Scene.h"

#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <vector>

namespace Metaphysics
{

struct TransformSnapshot {
    uint32_t entityId = 0;
    glm::vec3 beforePosition = glm::vec3(0.0f);
    glm::vec3 beforeRotation = glm::vec3(0.0f);
    glm::vec3 beforeScale = glm::vec3(1.0f);
    glm::vec3 afterPosition = glm::vec3(0.0f);
    glm::vec3 afterRotation = glm::vec3(0.0f);
    glm::vec3 afterScale = glm::vec3(1.0f);
};

class TransformHistory
{
public:
    explicit TransformHistory(size_t maxEntries = 100);

    void Push(const TransformSnapshot &entry);
    bool Undo(const std::shared_ptr<Scene> &scene);
    bool Redo(const std::shared_ptr<Scene> &scene);
    void Clear();

    bool CanUndo() const { return !m_undo_stack_.empty(); }
    bool CanRedo() const { return !m_redo_stack_.empty(); }
    size_t GetUndoCount() const { return m_undo_stack_.size(); }
    size_t GetRedoCount() const { return m_redo_stack_.size(); }

private:
    size_t m_max_entries_ = 100;
    std::vector<TransformSnapshot> m_undo_stack_;
    std::vector<TransformSnapshot> m_redo_stack_;
};

} // namespace Metaphysics
