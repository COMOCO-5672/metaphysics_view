#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <string>

namespace Metaphysics
{

enum class RendererAPIType {
    None = 0,
    OpenGL,
    DirectX11,
    DirectX12
};

struct Vertex {
    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 normal = glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec2 texCoords = glm::vec2(0.0f);
    glm::vec3 tangent = glm::vec3(1.0f, 0.0f, 0.0f);
    glm::vec3 bitangent = glm::vec3(0.0f, 0.0f, 1.0f);
};

class RenderAPI
{
public:
    virtual ~RenderAPI() = default;

    virtual void Init() = 0;
    virtual void Clear(const glm::vec4 &color) = 0;
    virtual void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) = 0;

    virtual void DrawIndexed(uint32_t indexCount) = 0;
    virtual void DrawArrays(uint32_t vertexCount) = 0;

    static RendererAPIType GetAPI() { return s_api_; }
    static void SetAPI(RendererAPIType api) { s_api_ = api; }

private:
    static RendererAPIType s_api_;
};

} // namespace Metaphysics
