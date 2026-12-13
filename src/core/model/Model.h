#pragma once

#include "../material/Material.h"
#include "../renderer/RenderAPI.h"
#include "../renderer/RenderSettings.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

namespace Metaphysics
{

struct Mesh {
    std::string name = "Mesh";
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::shared_ptr<Material> material;

    // Node hierarchy transform baked per mesh instance in model space
    glm::mat4 localTransform = glm::mat4(1.0f);

    // OpenGL GPU handles (owned/cleaned by OpenGLRenderer)
    uint32_t VAO = 0;
    uint32_t VBO = 0;
    uint32_t EBO = 0;

    // Local-space AABB
    glm::vec3 aabbMin = glm::vec3(0.0f);
    glm::vec3 aabbMax = glm::vec3(0.0f);
};

struct EmbeddedCamera {
    std::string name;
    glm::vec3 position = glm::vec3(0.0f, 1.5f, 3.0f);
    glm::vec3 target = glm::vec3(0.0f, 1.0f, 0.0f);
    float fovDeg = 45.0f;
};

using ModelProgressCallback = std::function<void(float progress, const std::string &stage)>;

class Model
{
public:
    Model() = default;
    ~Model() = default;

    bool LoadFromFile(const std::string &path,
                      const ModelProgressCallback &progressCallback = nullptr);

    // Procedural primitive generators for quick scene testing
    static std::shared_ptr<Model> CreateCube(float size = 1.0f);
    static std::shared_ptr<Model> CreateSphere(float radius = 0.8f,
                                               uint32_t stacks = 32,
                                               uint32_t slices = 48);
    static std::shared_ptr<Model> CreatePlane(float width = 10.0f, float depth = 10.0f);

    const std::vector<std::shared_ptr<Mesh>> &GetMeshes() const { return m_meshes_; }
    std::vector<std::shared_ptr<Mesh>> &GetMeshes() { return m_meshes_; }

    const std::vector<SceneLight> &GetEmbeddedLights() const { return m_embedded_lights_; }
    const std::vector<EmbeddedCamera> &GetEmbeddedCameras() const { return m_embedded_cameras_; }

    const std::string &GetName() const { return m_name_; }
    void SetName(const std::string &name) { m_name_ = name; }

    const std::string &GetPath() const { return m_path_; }

    void ComputeAABB(glm::vec3 &outMin, glm::vec3 &outMax) const;
    size_t GetTotalVertexCount() const;
    size_t GetTotalTriangleCount() const;

private:
    void processNode(const void *nodePtr,
                     const void *scenePtr,
                     const glm::mat4 &parentTransform,
                     size_t totalMeshes,
                     size_t &processedMeshes,
                     const ModelProgressCallback &progressCallback);
    std::shared_ptr<Mesh> processMesh(const void *meshPtr,
                                      const void *scenePtr,
                                      const glm::mat4 &nodeTransform,
                                      const std::string &nodeName);
    std::shared_ptr<Material> buildMaterial(const void *materialPtr, const void *scenePtr);
    std::shared_ptr<TextureData> loadMaterialTexture(const void *materialPtr,
                                                     const void *scenePtr,
                                                     int textureType,
                                                     bool isSrgb);
    void extractEmbeddedLights(const void *scenePtr);
    void extractEmbeddedCameras(const void *scenePtr);
    void computeMeshAABB(const std::shared_ptr<Mesh> &mesh);

private:
    std::vector<std::shared_ptr<Mesh>> m_meshes_;
    std::vector<SceneLight> m_embedded_lights_;
    std::vector<EmbeddedCamera> m_embedded_cameras_;
    std::string m_name_;
    std::string m_path_;
    std::string m_directory_;
};

} // namespace Metaphysics
