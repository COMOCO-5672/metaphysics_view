#pragma once

#include <GL/glew.h>

#include "../../core/renderer/ISceneRenderer.h"
#include "Shader.h"

#include <cstdint>
#include <memory>
#include <unordered_map>

namespace Metaphysics
{

class OpenGLRenderer : public ISceneRenderer
{
public:
    OpenGLRenderer();
    ~OpenGLRenderer() override;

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

    void SetEnvironmentMap(const std::shared_ptr<TextureData> &hdrTexture) override;
    bool HasEnvironmentMap() const override { return m_has_hdri_env_; }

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
    bool initShaders();
    bool initPrimitives();
    bool initShadowResources();
    bool initIblResources();
    bool createViewportFramebuffers(uint32_t width, uint32_t height);
    void destroyViewportFramebuffers();

    void rebuildProceduralIbl(const EnvironmentSettings &env);
    void rebuildHdriIbl(const std::shared_ptr<TextureData> &hdrTexture);
    void convolveEnvironmentCubemap();
    void generateBrdfLut();

    void setupMesh(const std::shared_ptr<Mesh> &mesh);
    void renderMesh(const std::shared_ptr<Mesh> &mesh);
    uint32_t getOrUploadTexture(const std::shared_ptr<TextureData> &texture);

    glm::mat4 renderShadowPass(const std::shared_ptr<Scene> &scene,
                               const RenderSettings &settings,
                               int shadowLightIndex);
    void bindMaterialUniforms(const std::shared_ptr<Material> &material);
    void renderSkybox(const glm::mat4 &view,
                      const glm::mat4 &projection,
                      const RenderSettings &settings);
    void renderPostProcess(const RenderSettings &settings);

    void setupGrid(float size,
                   float spacing,
                   bool colorNegativeAxes,
                   bool showAxisX,
                   bool showAxisZ);
    void renderGrid(const glm::mat4 &view,
                    const glm::mat4 &projection,
                    const RenderSettings &settings);
    void renderAxes(const glm::mat4 &view,
                    const glm::mat4 &projection,
                    const RenderSettings &settings);
    void renderBoundingBoxes(const std::shared_ptr<Scene> &scene,
                             const glm::mat4 &view,
                             const glm::mat4 &projection);
    void renderLightGizmos(const RenderSettings &settings,
                           const glm::mat4 &view,
                           const glm::mat4 &projection);
    void ensureUIResources();

private:
    // Shaders
    std::unique_ptr<Shader> m_pbr_shader_;
    std::unique_ptr<Shader> m_shadow_shader_;
    std::unique_ptr<Shader> m_equirect_shader_;
    std::unique_ptr<Shader> m_procedural_sky_shader_;
    std::unique_ptr<Shader> m_irradiance_shader_;
    std::unique_ptr<Shader> m_prefilter_shader_;
    std::unique_ptr<Shader> m_brdf_lut_shader_;
    std::unique_ptr<Shader> m_skybox_shader_;
    std::unique_ptr<Shader> m_blur_shader_;
    std::unique_ptr<Shader> m_post_process_shader_;
    std::unique_ptr<Shader> m_wireframe_shader_;
    std::unique_ptr<Shader> m_grid_shader_;
    std::unique_ptr<Shader> m_ui_shader_;

    // Offscreen HDR + Bloom + Final LDR Viewport FBOs
    uint32_t m_hdr_fbo_ = 0;
    uint32_t m_hdr_color_tex_ = 0;
    uint32_t m_hdr_bright_tex_ = 0;
    uint32_t m_hdr_depth_rbo_ = 0;

    uint32_t m_pingpong_fbo_[2] = { 0, 0 };
    uint32_t m_pingpong_tex_[2] = { 0, 0 };
    uint32_t m_bloom_width_ = 0;
    uint32_t m_bloom_height_ = 0;

    uint32_t m_viewport_fbo_ = 0;
    uint32_t m_viewport_color_tex_ = 0;

    // Shadow Map FBO
    static constexpr uint32_t kShadowMapSize = 2048;
    uint32_t m_shadow_fbo_ = 0;
    uint32_t m_shadow_depth_tex_ = 0;

    // IBL Resources
    uint32_t m_capture_fbo_ = 0;
    uint32_t m_capture_rbo_ = 0;
    uint32_t m_env_cubemap_ = 0;
    uint32_t m_irradiance_map_ = 0;
    uint32_t m_prefilter_map_ = 0;
    uint32_t m_brdf_lut_tex_ = 0;
    bool m_has_hdri_env_ = false;
    SkyboxMode m_baked_sky_mode_ = SkyboxMode::SolidColor;
    glm::vec3 m_baked_zenith_ = glm::vec3(-1.0f);
    glm::vec3 m_baked_horizon_ = glm::vec3(-1.0f);
    glm::vec3 m_baked_ground_ = glm::vec3(-1.0f);

    // Primitives
    uint32_t m_cube_vao_ = 0;
    uint32_t m_cube_vbo_ = 0;
    uint32_t m_quad_vao_ = 0;
    uint32_t m_quad_vbo_ = 0;
    uint32_t m_dynamic_line_vao_ = 0;
    uint32_t m_dynamic_line_vbo_ = 0;

    // Grid & Axes & Legacy BlenderUI
    uint32_t m_grid_vao_ = 0;
    uint32_t m_grid_vbo_ = 0;
    uint32_t m_grid_vertex_count_ = 0;
    float m_last_grid_size_ = 0.0f;
    float m_last_grid_spacing_ = 0.0f;
    bool m_last_grid_color_negative_axes_ = true;
    bool m_last_show_axis_x_on_grid_ = true;
    bool m_last_show_axis_z_on_grid_ = true;

    uint32_t m_axes_vao_ = 0;
    uint32_t m_axes_vbo_ = 0;
    uint32_t m_ui_vao_ = 0;
    uint32_t m_ui_vbo_ = 0;

    // Texture GPU Cache (TextureData::id -> GLuint)
    std::unordered_map<uint64_t, uint32_t> m_gpu_textures_;

    // Viewport dimensions
    uint32_t m_window_width_ = 1280;
    uint32_t m_window_height_ = 720;
    uint32_t m_viewport_width_ = 1280;
    uint32_t m_viewport_height_ = 720;

    RenderStats m_stats_;
};

} // namespace Metaphysics
