#pragma once

#include "../../core/renderer/ISceneRenderer.h"

#ifdef TARGET_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <d3d11.h>
#include <dxgi.h>
#include <unordered_map>
#include <vector>
#include <wrl/client.h>

namespace Metaphysics
{

class DirectX11Renderer : public ISceneRenderer
{
public:
    DirectX11Renderer();
    ~DirectX11Renderer() override;

    bool Init(void *window) override;
    void Shutdown() override;

    void BeginFrame(const glm::vec4 &clearColor) override;
    void EndFrame() override;

    void RenderScene(std::shared_ptr<Scene> scene,
                     std::shared_ptr<Camera> camera,
                     const RenderSettings &settings) override;

    void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) override;
    void ResizeViewport(uint32_t width, uint32_t height) override;

    void *GetViewportTextureID() const override;
    bool UsesOffscreenViewport() const override { return true; }

    bool CaptureViewportToPng(const std::string &filePath) override;
    RenderStats GetRenderStats() const override { return m_stats_; }

    std::shared_ptr<Entity> PickEntity(std::shared_ptr<Scene> scene,
                                       std::shared_ptr<Camera> camera,
                                       int mouseX,
                                       int mouseY,
                                       int screenWidth,
                                       int screenHeight) override;

    void RenderBlenderUI(const BlenderDrawList &drawList) override;
    UIRendererContext GetUIContext() const override;

private:
    struct MeshGpuResources {
        Microsoft::WRL::ComPtr<ID3D11Buffer> vertexBuffer;
        Microsoft::WRL::ComPtr<ID3D11Buffer> indexBuffer;
        uint32_t indexCount = 0;
    };

    struct LineVertex {
        glm::vec3 pos;
        glm::vec3 color;
    };

    struct DxLightData {
        glm::vec4 positionType;    // xyz = pos, w = type (0=Dir,1=Point,2=Spot)
        glm::vec4 directionRange;  // xyz = dir, w = range
        glm::vec4 colorIntensity;  // xyz = color, w = intensity
        glm::vec4 coneParams;      // x = cosInner, y = cosOuter, z = unused, w = unused
    };

    struct SceneConstants {
        glm::mat4 view;
        glm::mat4 projection;
        glm::vec4 viewPos;
        glm::vec4 envParams;       // x = iblIntensity, y = exposure, z = gamma, w = toneMapMode
        glm::vec4 skyZenith;
        glm::vec4 skyHorizon;
        glm::vec4 skyGround;
        glm::vec4 shadingMeta;     // x = shadingMode, y = lightCount, z = unused, w = unused
        DxLightData lights[16];
    };

    struct ObjectConstants {
        glm::mat4 model;
        glm::mat4 normalMatrix;
        glm::vec4 albedoOpacity;   // rgb = albedo, a = opacity
        glm::vec4 pbrParams;       // x = metallic, y = roughness, z = ao, w = normalScale
        glm::vec4 emissiveStrength;// rgb = emissiveColor, w = emissiveStrength
        glm::vec4 textureFlags;    // x = hasAlbedo, y = hasNormal, z = hasMR, w = hasEmissive
        glm::vec4 alphaParams;     // x = alphaMode, y = alphaCutoff, z = isWireOverride, w = 0
    };

    struct LineConstants {
        glm::mat4 model;
        glm::mat4 view;
        glm::mat4 projection;
        glm::vec4 alpha;
    };

    struct UIVertex {
        glm::vec2 pos;
        glm::vec4 color;
    };

    struct UIConstants {
        glm::mat4 projection;
    };

private:
    bool createDeviceAndSwapChain(HWND hwnd);
    bool createSwapChainRenderTargets();
    bool createOffscreenViewportTargets(uint32_t width, uint32_t height);
    bool createShaders();
    bool createStates();
    bool createConstantBuffers();
    bool createFallbackTextures();

    void recreateSwapChainResources();
    void ensureMeshResources(const std::shared_ptr<Mesh> &mesh);
    ID3D11ShaderResourceView *getOrUploadTexture(const std::shared_ptr<TextureData> &texture);

    void buildGrid(const RenderSettings &settings);
    void renderGridAndAxes(const glm::mat4 &view,
                           const glm::mat4 &projection,
                           const RenderSettings &settings);
    void ensureUIBufferSize(uint32_t requiredBytes);

private:
    void *m_window_ = nullptr;

    Microsoft::WRL::ComPtr<ID3D11Device> m_device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain> m_swap_chain_;

    // Backbuffer targets (for ImGui presentation)
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_rtv_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_depth_stencil_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_dsv_;

    // Offscreen viewport targets (rendered into ImGui central Viewport)
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_viewport_tex_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_viewport_rtv_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_viewport_srv_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_viewport_depth_tex_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_viewport_dsv_;

    // Shaders & layouts
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_mesh_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_mesh_ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_mesh_layout_;

    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_line_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_line_ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_line_layout_;

    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_ui_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_ui_ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_ui_layout_;

    // Constant buffers
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_scene_cb_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_object_cb_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_line_cb_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ui_cb_;

    // States & samplers
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_raster_solid_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_raster_wire_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_raster_no_cull_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depth_state_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depth_read_only_state_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_ui_depth_state_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_blend_state_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_linear_sampler_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_white_srv_;

    // Geometry & textures
    std::unordered_map<const Mesh *, MeshGpuResources> m_mesh_resources_;
    std::unordered_map<uint64_t, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> m_gpu_textures_;

    Microsoft::WRL::ComPtr<ID3D11Buffer> m_grid_vb_;
    uint32_t m_grid_vertex_count_ = 0;
    float m_last_grid_size_ = 0.0f;
    float m_last_grid_spacing_ = 0.0f;
    bool m_last_grid_color_negative_axes_ = true;
    bool m_last_show_axis_x_ = true;
    bool m_last_show_axis_y_ = true;
    bool m_last_show_axis_z_ = true;

    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ui_vb_;
    uint32_t m_ui_vb_capacity_ = 0;

    uint32_t m_window_width_ = 1280;
    uint32_t m_window_height_ = 720;
    uint32_t m_viewport_width_ = 1280;
    uint32_t m_viewport_height_ = 720;
    RenderStats m_stats_;
};

} // namespace Metaphysics

#endif
