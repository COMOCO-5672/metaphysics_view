#pragma once

#include "../../ui/blender_ui/BlenderUI.h"
#include "../camera/Camera.h"
#include "../math/RayPicker.h"
#include "../scene/Scene.h"
#include "../texture/Texture.h"
#include "RenderAPI.h"
#include "RenderSettings.h"

#include <cstdint>
#include <memory>
#include <string>

namespace Metaphysics
{

struct UIRendererContext {
    RendererAPIType api = RendererAPIType::None;
    void *device = nullptr;
    void *deviceContext = nullptr;
};

class ISceneRenderer
{
public:
    virtual ~ISceneRenderer() = default;

    virtual bool Init(void *window) = 0;
    virtual void Shutdown() = 0;

    virtual void BeginFrame(const glm::vec4 &clearColor) = 0;
    virtual void EndFrame() = 0;

    virtual void RenderScene(std::shared_ptr<Scene> scene,
                             std::shared_ptr<Camera> camera,
                             const RenderSettings &settings) = 0;

    virtual void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) = 0;
    virtual void ResizeViewport(uint32_t width, uint32_t height)
    {
        SetViewport(0, 0, width, height);
    }

    // Returns backend-specific texture handle suitable for ImGui::Image (GLuint cast or ID3D11ShaderResourceView*)
    virtual void *GetViewportTextureID() const { return nullptr; }
    virtual bool UsesOffscreenViewport() const { return false; }

    virtual void SetEnvironmentMap(const std::shared_ptr<TextureData> & /*hdrTexture*/) {}
    virtual bool HasEnvironmentMap() const { return false; }

    virtual bool CaptureViewportToPng(const std::string & /*filePath*/) { return false; }
    virtual RenderStats GetRenderStats() const { return RenderStats {}; }

    virtual std::shared_ptr<Entity> PickEntity(std::shared_ptr<Scene> scene,
                                               std::shared_ptr<Camera> camera,
                                               int mouseX,
                                               int mouseY,
                                               int screenWidth,
                                               int screenHeight) = 0;

    virtual PickResult PickMesh(std::shared_ptr<Scene> scene,
                                std::shared_ptr<Camera> camera,
                                int mouseX,
                                int mouseY,
                                int viewportWidth,
                                int viewportHeight)
    {
        return RayPicker::Pick(scene, camera, mouseX, mouseY, viewportWidth, viewportHeight);
    }

    virtual void RenderBlenderUI(const BlenderDrawList &drawList) = 0;

    virtual UIRendererContext GetUIContext() const = 0;
};

} // namespace Metaphysics
