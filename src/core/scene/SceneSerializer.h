#pragma once

#include "../camera/Camera.h"
#include "../renderer/RenderSettings.h"
#include "../scene/Scene.h"

#include <memory>
#include <string>
#include <vector>

namespace Metaphysics
{

struct SerializedEntityRecord {
    std::string name;
    std::string modelPath;
    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 rotation = glm::vec3(0.0f);
    glm::vec3 scale = glm::vec3(1.0f);
    bool visible = true;
};

struct LoadedSceneDocument {
    std::string sceneName = "Studio Scene";
    glm::vec3 cameraPosition = glm::vec3(3.5f, 2.2f, 4.5f);
    glm::vec3 cameraTarget = glm::vec3(0.0f);
    float cameraZoom = 45.0f;
    RenderSettings renderSettings;
    std::vector<SerializedEntityRecord> entities;
};

class SceneSerializer
{
public:
    static bool SaveToFile(const std::string &filePath,
                           const std::shared_ptr<Scene> &scene,
                           const std::shared_ptr<Camera> &camera,
                           const RenderSettings &settings);

    static bool LoadFromFile(const std::string &filePath, LoadedSceneDocument &outDoc);
};

} // namespace Metaphysics
