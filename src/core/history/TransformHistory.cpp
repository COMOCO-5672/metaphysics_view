#include "TransformHistory.h"

#include <glm/gtc/epsilon.hpp>

namespace Metaphysics
{

TransformHistory::TransformHistory(size_t maxEntries)
    : m_max_entries_(maxEntries > 0 ? maxEntries : 100)
{
}

void TransformHistory::Push(const TransformSnapshot &entry)
{
    const bool unchanged =
        glm::all(glm::epsilonEqual(entry.beforePosition, entry.afterPosition, 1e-4f)) &&
        glm::all(glm::epsilonEqual(entry.beforeRotation, entry.afterRotation, 1e-4f)) &&
        glm::all(glm::epsilonEqual(entry.beforeScale, entry.afterScale, 1e-4f));
    if (unchanged || entry.entityId == 0) {
        return;
    }

    m_undo_stack_.push_back(entry);
    if (m_undo_stack_.size() > m_max_entries_) {
        m_undo_stack_.erase(m_undo_stack_.begin());
    }
    m_redo_stack_.clear();
}

bool TransformHistory::Undo(const std::shared_ptr<Scene> &scene)
{
    if (!scene || m_undo_stack_.empty()) {
        return false;
    }

    const TransformSnapshot entry = m_undo_stack_.back();
    m_undo_stack_.pop_back();

    if (auto entity = scene->GetEntity(entry.entityId)) {
        entity->SetPosition(entry.beforePosition);
        entity->SetRotation(entry.beforeRotation);
        entity->SetScale(entry.beforeScale);
        m_redo_stack_.push_back(entry);
        return true;
    }
    return false;
}

bool TransformHistory::Redo(const std::shared_ptr<Scene> &scene)
{
    if (!scene || m_redo_stack_.empty()) {
        return false;
    }

    const TransformSnapshot entry = m_redo_stack_.back();
    m_redo_stack_.pop_back();

    if (auto entity = scene->GetEntity(entry.entityId)) {
        entity->SetPosition(entry.afterPosition);
        entity->SetRotation(entry.afterRotation);
        entity->SetScale(entry.afterScale);
        m_undo_stack_.push_back(entry);
        return true;
    }
    return false;
}

void TransformHistory::Clear()
{
    m_undo_stack_.clear();
    m_redo_stack_.clear();
}

} // namespace Metaphysics
