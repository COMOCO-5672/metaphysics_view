#include "OpenGLRenderer.h"
#include "OpenGLShaders.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <vector>

namespace Metaphysics
{

namespace
{

const glm::mat4 kCaptureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);

const glm::mat4 kCaptureViews[6] = {
    glm::lookAt(glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
    glm::lookAt(glm::vec3(0.0f), glm::vec3(-1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
    glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)),
    glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f)),
    glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
    glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, -1.0f, 0.0f))
};

void appendLineBox(std::vector<float> &verts,
                   const glm::vec3 &mn,
                   const glm::vec3 &mx,
                   const glm::vec3 &color)
{
    const glm::vec3 c[8] = {
        { mn.x, mn.y, mn.z }, { mx.x, mn.y, mn.z }, { mx.x, mx.y, mn.z }, { mn.x, mx.y, mn.z },
        { mn.x, mn.y, mx.z }, { mx.x, mn.y, mx.z }, { mx.x, mx.y, mx.z }, { mn.x, mx.y, mx.z }
    };
    const int edges[12][2] = {
        { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },
        { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 },
        { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }
    };
    for (const auto &e : edges) {
        const glm::vec3 &a = c[e[0]];
        const glm::vec3 &b = c[e[1]];
        verts.insert(verts.end(), { a.x, a.y, a.z, color.r, color.g, color.b });
        verts.insert(verts.end(), { b.x, b.y, b.z, color.r, color.g, color.b });
    }
}

void appendLightDiamond(std::vector<float> &verts,
                        const glm::vec3 &pos,
                        float radius,
                        const glm::vec3 &color)
{
    const glm::vec3 top = pos + glm::vec3(0.0f, radius, 0.0f);
    const glm::vec3 bot = pos - glm::vec3(0.0f, radius, 0.0f);
    const glm::vec3 px = pos + glm::vec3(radius, 0.0f, 0.0f);
    const glm::vec3 nx = pos - glm::vec3(radius, 0.0f, 0.0f);
    const glm::vec3 pz = pos + glm::vec3(0.0f, 0.0f, radius);
    const glm::vec3 nz = pos - glm::vec3(0.0f, 0.0f, radius);

    auto addSeg = [&](const glm::vec3 &a, const glm::vec3 &b)
    {
        verts.insert(verts.end(), { a.x, a.y, a.z, color.r, color.g, color.b });
        verts.insert(verts.end(), { b.x, b.y, b.z, color.r, color.g, color.b });
    };

    addSeg(top, px); addSeg(top, nx); addSeg(top, pz); addSeg(top, nz);
    addSeg(bot, px); addSeg(bot, nx); addSeg(bot, pz); addSeg(bot, nz);
    addSeg(px, pz); addSeg(pz, nx); addSeg(nx, nz); addSeg(nz, px);
}

} // namespace

OpenGLRenderer::OpenGLRenderer() = default;

OpenGLRenderer::~OpenGLRenderer()
{
    Shutdown();
}

bool OpenGLRenderer::Init(void * /*window*/)
{
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    glEnable(GL_LINE_SMOOTH);

    if (!initShaders()) {
        return false;
    }
    if (!initPrimitives()) {
        return false;
    }
    if (!initShadowResources()) {
        return false;
    }
    if (!initIblResources()) {
        return false;
    }
    if (!createViewportFramebuffers(m_viewport_width_, m_viewport_height_)) {
        return false;
    }

    // Bake default procedural studio IBL immediately so metallic materials look great at frame 0
    EnvironmentSettings defaultEnv;
    rebuildProceduralIbl(defaultEnv);

    return true;
}

bool OpenGLRenderer::initShaders()
{
    auto loadShader = [](std::unique_ptr<Shader> &target,
                         const char *vs,
                         const char *fs,
                         const char *label) -> bool
    {
        target = std::make_unique<Shader>();
        if (!target->LoadFromSource(vs, fs)) {
            std::cerr << "OpenGLRenderer: failed to compile shader: " << label << std::endl;
            return false;
        }
        return true;
    };

    using namespace OpenGLShaders;
    return loadShader(m_pbr_shader_, kPbrVertexShader, kPbrFragmentShader, "PBR") &&
           loadShader(m_shadow_shader_, kShadowVertexShader, kShadowFragmentShader, "Shadow") &&
           loadShader(m_equirect_shader_, kCubemapVertexShader, kEquirectToCubemapFragmentShader, "EquirectToCube") &&
           loadShader(m_procedural_sky_shader_, kCubemapVertexShader, kProceduralSkyToCubemapFragmentShader, "ProceduralSky") &&
           loadShader(m_irradiance_shader_, kCubemapVertexShader, kIrradianceFragmentShader, "Irradiance") &&
           loadShader(m_prefilter_shader_, kCubemapVertexShader, kPrefilterFragmentShader, "Prefilter") &&
           loadShader(m_brdf_lut_shader_, kScreenQuadVertexShader, kBrdfLutFragmentShader, "BrdfLut") &&
           loadShader(m_skybox_shader_, kSkyboxVertexShader, kSkyboxFragmentShader, "Skybox") &&
           loadShader(m_blur_shader_, kScreenQuadVertexShader, kBlurFragmentShader, "BloomBlur") &&
           loadShader(m_post_process_shader_, kScreenQuadVertexShader, kPostProcessFragmentShader, "PostProcess") &&
           loadShader(m_wireframe_shader_, kWireframeVertexShader, kWireframeFragmentShader, "Wireframe") &&
           loadShader(m_grid_shader_, kLineVertexShader, kLineFragmentShader, "LineGrid") &&
           loadShader(m_ui_shader_, kUiVertexShader, kUiFragmentShader, "BlenderUI");
}

bool OpenGLRenderer::initPrimitives()
{
    // Unit cube for Skybox & IBL cubemap rendering
    static constexpr float kCubeVertices[] = {
        -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f,
         1.0f, -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,
        -1.0f,  1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f
    };

    glGenVertexArrays(1, &m_cube_vao_);
    glGenBuffers(1, &m_cube_vbo_);
    glBindVertexArray(m_cube_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, m_cube_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kCubeVertices), kCubeVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glBindVertexArray(0);

    // Fullscreen quad for BRDF LUT, Bloom Blur, and Post-Processing
    static constexpr float kQuadVertices[] = {
        -1.0f,  1.0f, 0.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
        -1.0f,  1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f
    };

    glGenVertexArrays(1, &m_quad_vao_);
    glGenBuffers(1, &m_quad_vbo_);
    glBindVertexArray(m_quad_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, m_quad_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuadVertices), kQuadVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          reinterpret_cast<void *>(2 * sizeof(float)));
    glBindVertexArray(0);

    // Dynamic line buffer for AABB / light gizmos
    glGenVertexArrays(1, &m_dynamic_line_vao_);
    glGenBuffers(1, &m_dynamic_line_vbo_);
    glBindVertexArray(m_dynamic_line_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, m_dynamic_line_vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          reinterpret_cast<void *>(3 * sizeof(float)));
    glBindVertexArray(0);

    // World axes
    constexpr float kAxisLen = 50.0f;
    const float axesData[] = {
        0.0f, 0.0f, 0.0f,     0.95f, 0.25f, 0.25f,
        kAxisLen, 0.0f, 0.0f, 0.95f, 0.25f, 0.25f,
        0.0f, 0.0f, 0.0f,     0.25f, 0.92f, 0.35f,
        0.0f, kAxisLen, 0.0f, 0.25f, 0.92f, 0.35f,
        0.0f, 0.0f, 0.0f,     0.30f, 0.55f, 1.00f,
        0.0f, 0.0f, kAxisLen, 0.30f, 0.55f, 1.00f
    };

    glGenVertexArrays(1, &m_axes_vao_);
    glGenBuffers(1, &m_axes_vbo_);
    glBindVertexArray(m_axes_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, m_axes_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(axesData), axesData, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          reinterpret_cast<void *>(3 * sizeof(float)));
    glBindVertexArray(0);

    return true;
}

bool OpenGLRenderer::initShadowResources()
{
    glGenFramebuffers(1, &m_shadow_fbo_);
    glGenTextures(1, &m_shadow_depth_tex_);
    glBindTexture(GL_TEXTURE_2D, m_shadow_depth_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShadowMapSize, kShadowMapSize, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);

    glBindFramebuffer(GL_FRAMEBUFFER, m_shadow_fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_shadow_depth_tex_, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    const bool ok = (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return ok;
}

bool OpenGLRenderer::initIblResources()
{
    glGenFramebuffers(1, &m_capture_fbo_);
    glGenRenderbuffers(1, &m_capture_rbo_);

    // Environment cubemap (512x512 RGB16F)
    glGenTextures(1, &m_env_cubemap_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_env_cubemap_);
    for (unsigned int i = 0; i < 6; ++i) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 512, 512, 0, GL_RGB,
                     GL_FLOAT, nullptr);
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Irradiance cubemap (32x32 RGB16F)
    glGenTextures(1, &m_irradiance_map_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_irradiance_map_);
    for (unsigned int i = 0; i < 6; ++i) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 32, 32, 0, GL_RGB,
                     GL_FLOAT, nullptr);
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Prefilter specular cubemap (128x128 RGB16F + 5 mip levels)
    glGenTextures(1, &m_prefilter_map_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_prefilter_map_);
    for (unsigned int i = 0; i < 6; ++i) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 128, 128, 0, GL_RGB,
                     GL_FLOAT, nullptr);
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

    generateBrdfLut();
    return true;
}

void OpenGLRenderer::generateBrdfLut()
{
    glGenTextures(1, &m_brdf_lut_tex_);
    glBindTexture(GL_TEXTURE_2D, m_brdf_lut_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, 512, 512, 0, GL_RG, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glBindFramebuffer(GL_FRAMEBUFFER, m_capture_fbo_);
    glBindRenderbuffer(GL_RENDERBUFFER, m_capture_rbo_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 512, 512);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_capture_rbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_brdf_lut_tex_, 0);
    const GLenum drawBuf = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &drawBuf);

    glViewport(0, 0, 512, 512);
    glDisable(GL_DEPTH_TEST);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    m_brdf_lut_shader_->Use();
    glBindVertexArray(m_quad_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void OpenGLRenderer::rebuildProceduralIbl(const EnvironmentSettings &env)
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_capture_fbo_);
    glBindRenderbuffer(GL_RENDERBUFFER, m_capture_rbo_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 512, 512);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_capture_rbo_);
    const GLenum drawBuf = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &drawBuf);

    m_procedural_sky_shader_->Use();
    m_procedural_sky_shader_->SetMat4("uProjection", kCaptureProjection);
    m_procedural_sky_shader_->SetVec3("uZenithColor", env.skyZenithColor);
    m_procedural_sky_shader_->SetVec3("uHorizonColor", env.skyHorizonColor);
    m_procedural_sky_shader_->SetVec3("uGroundColor", env.skyGroundColor);
    m_procedural_sky_shader_->SetInt("uStyle", env.skyboxMode == SkyboxMode::ProceduralNight ? 0 : 1);

    glViewport(0, 0, 512, 512);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(m_cube_vao_);
    for (unsigned int i = 0; i < 6; ++i) {
        m_procedural_sky_shader_->SetMat4("uView", kCaptureViews[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, m_env_cubemap_, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    glBindTexture(GL_TEXTURE_CUBE_MAP, m_env_cubemap_);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

    convolveEnvironmentCubemap();

    m_baked_sky_mode_ = env.skyboxMode;
    m_baked_zenith_ = env.skyZenithColor;
    m_baked_horizon_ = env.skyHorizonColor;
    m_baked_ground_ = env.skyGroundColor;
}

void OpenGLRenderer::rebuildHdriIbl(const std::shared_ptr<TextureData> &hdrTexture)
{
    if (!hdrTexture || !hdrTexture->IsValid() || !hdrTexture->isHdr) {
        return;
    }

    uint32_t equirectTex = 0;
    glGenTextures(1, &equirectTex);
    glBindTexture(GL_TEXTURE_2D, equirectTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, hdrTexture->width, hdrTexture->height, 0, GL_RGBA,
                 GL_FLOAT, hdrTexture->hdrPixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glBindFramebuffer(GL_FRAMEBUFFER, m_capture_fbo_);
    glBindRenderbuffer(GL_RENDERBUFFER, m_capture_rbo_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 512, 512);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_capture_rbo_);
    const GLenum drawBuf = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &drawBuf);

    m_equirect_shader_->Use();
    m_equirect_shader_->SetInt("uEquirectangularMap", 0);
    m_equirect_shader_->SetMat4("uProjection", kCaptureProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, equirectTex);

    glViewport(0, 0, 512, 512);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(m_cube_vao_);
    for (unsigned int i = 0; i < 6; ++i) {
        m_equirect_shader_->SetMat4("uView", kCaptureViews[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, m_env_cubemap_, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteTextures(1, &equirectTex);

    glBindTexture(GL_TEXTURE_CUBE_MAP, m_env_cubemap_);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

    convolveEnvironmentCubemap();
    m_has_hdri_env_ = true;
}

void OpenGLRenderer::convolveEnvironmentCubemap()
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_capture_fbo_);
    glBindRenderbuffer(GL_RENDERBUFFER, m_capture_rbo_);
    const GLenum drawBuf = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &drawBuf);
    glDisable(GL_CULL_FACE);

    // 1. Diffuse Irradiance Cubemap (32x32)
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 32, 32);
    m_irradiance_shader_->Use();
    m_irradiance_shader_->SetInt("uEnvironmentMap", 0);
    m_irradiance_shader_->SetMat4("uProjection", kCaptureProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_env_cubemap_);

    glViewport(0, 0, 32, 32);
    glBindVertexArray(m_cube_vao_);
    for (unsigned int i = 0; i < 6; ++i) {
        m_irradiance_shader_->SetMat4("uView", kCaptureViews[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, m_irradiance_map_, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 2. Specular Prefilter Cubemap (128x128, 5 mips)
    m_prefilter_shader_->Use();
    m_prefilter_shader_->SetInt("uEnvironmentMap", 0);
    m_prefilter_shader_->SetMat4("uProjection", kCaptureProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_env_cubemap_);

    constexpr unsigned int kMaxMipLevels = 5;
    for (unsigned int mip = 0; mip < kMaxMipLevels; ++mip) {
        const unsigned int mipSize = 128u >> mip;
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mipSize, mipSize);
        glViewport(0, 0, mipSize, mipSize);
        const float roughness = static_cast<float>(mip) / static_cast<float>(kMaxMipLevels - 1u);
        m_prefilter_shader_->SetFloat("uRoughness", roughness);

        for (unsigned int i = 0; i < 6; ++i) {
            m_prefilter_shader_->SetMat4("uView", kCaptureViews[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                   GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, m_prefilter_map_,
                                   static_cast<GLint>(mip));
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool OpenGLRenderer::createViewportFramebuffers(uint32_t width, uint32_t height)
{
    destroyViewportFramebuffers();

    m_viewport_width_ = std::max(width, 64u);
    m_viewport_height_ = std::max(height, 64u);
    m_bloom_width_ = std::max(m_viewport_width_ / 2u, 32u);
    m_bloom_height_ = std::max(m_viewport_height_ / 2u, 32u);

    // 1. HDR Scene FBO (Color + Bright MRT + Depth24Stencil8)
    glGenFramebuffers(1, &m_hdr_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, m_hdr_fbo_);

    auto makeHdrColorTex = [&](uint32_t &texId, GLenum attachment)
    {
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_2D, texId);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, static_cast<GLsizei>(m_viewport_width_),
                     static_cast<GLsizei>(m_viewport_height_), 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, texId, 0);
    };

    makeHdrColorTex(m_hdr_color_tex_, GL_COLOR_ATTACHMENT0);
    makeHdrColorTex(m_hdr_bright_tex_, GL_COLOR_ATTACHMENT1);

    glGenRenderbuffers(1, &m_hdr_depth_rbo_);
    glBindRenderbuffer(GL_RENDERBUFFER, m_hdr_depth_rbo_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8,
                          static_cast<GLsizei>(m_viewport_width_),
                          static_cast<GLsizei>(m_viewport_height_));
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                              m_hdr_depth_rbo_);

    const GLenum mrtAttachments[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    glDrawBuffers(2, mrtAttachments);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "OpenGLRenderer: HDR framebuffer incomplete!" << std::endl;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    // 2. Ping-pong Bloom FBOs (half-res)
    glGenFramebuffers(2, m_pingpong_fbo_);
    glGenTextures(2, m_pingpong_tex_);
    for (int i = 0; i < 2; ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_pingpong_fbo_[i]);
        glBindTexture(GL_TEXTURE_2D, m_pingpong_tex_[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, static_cast<GLsizei>(m_bloom_width_),
                     static_cast<GLsizei>(m_bloom_height_), 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                               m_pingpong_tex_[i], 0);
    }

    // 3. Final Tone-Mapped LDR Viewport FBO (RGBA8)
    glGenFramebuffers(1, &m_viewport_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, m_viewport_fbo_);
    glGenTextures(1, &m_viewport_color_tex_);
    glBindTexture(GL_TEXTURE_2D, m_viewport_color_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(m_viewport_width_),
                 static_cast<GLsizei>(m_viewport_height_), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           m_viewport_color_tex_, 0);

    const bool ok = (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return ok;
}

void OpenGLRenderer::destroyViewportFramebuffers()
{
    if (m_hdr_fbo_) { glDeleteFramebuffers(1, &m_hdr_fbo_); m_hdr_fbo_ = 0; }
    if (m_hdr_color_tex_) { glDeleteTextures(1, &m_hdr_color_tex_); m_hdr_color_tex_ = 0; }
    if (m_hdr_bright_tex_) { glDeleteTextures(1, &m_hdr_bright_tex_); m_hdr_bright_tex_ = 0; }
    if (m_hdr_depth_rbo_) { glDeleteRenderbuffers(1, &m_hdr_depth_rbo_); m_hdr_depth_rbo_ = 0; }

    if (m_pingpong_fbo_[0] || m_pingpong_fbo_[1]) {
        glDeleteFramebuffers(2, m_pingpong_fbo_);
        m_pingpong_fbo_[0] = m_pingpong_fbo_[1] = 0;
    }
    if (m_pingpong_tex_[0] || m_pingpong_tex_[1]) {
        glDeleteTextures(2, m_pingpong_tex_);
        m_pingpong_tex_[0] = m_pingpong_tex_[1] = 0;
    }

    if (m_viewport_fbo_) { glDeleteFramebuffers(1, &m_viewport_fbo_); m_viewport_fbo_ = 0; }
    if (m_viewport_color_tex_) { glDeleteTextures(1, &m_viewport_color_tex_); m_viewport_color_tex_ = 0; }
}

void OpenGLRenderer::Shutdown()
{
    destroyViewportFramebuffers();

    for (const auto &entry : m_gpu_textures_) {
        if (entry.second != 0) {
            glDeleteTextures(1, &entry.second);
        }
    }
    m_gpu_textures_.clear();

    if (m_shadow_fbo_) { glDeleteFramebuffers(1, &m_shadow_fbo_); m_shadow_fbo_ = 0; }
    if (m_shadow_depth_tex_) { glDeleteTextures(1, &m_shadow_depth_tex_); m_shadow_depth_tex_ = 0; }

    if (m_capture_fbo_) { glDeleteFramebuffers(1, &m_capture_fbo_); m_capture_fbo_ = 0; }
    if (m_capture_rbo_) { glDeleteRenderbuffers(1, &m_capture_rbo_); m_capture_rbo_ = 0; }
    if (m_env_cubemap_) { glDeleteTextures(1, &m_env_cubemap_); m_env_cubemap_ = 0; }
    if (m_irradiance_map_) { glDeleteTextures(1, &m_irradiance_map_); m_irradiance_map_ = 0; }
    if (m_prefilter_map_) { glDeleteTextures(1, &m_prefilter_map_); m_prefilter_map_ = 0; }
    if (m_brdf_lut_tex_) { glDeleteTextures(1, &m_brdf_lut_tex_); m_brdf_lut_tex_ = 0; }

    if (m_cube_vao_) { glDeleteVertexArrays(1, &m_cube_vao_); m_cube_vao_ = 0; }
    if (m_cube_vbo_) { glDeleteBuffers(1, &m_cube_vbo_); m_cube_vbo_ = 0; }
    if (m_quad_vao_) { glDeleteVertexArrays(1, &m_quad_vao_); m_quad_vao_ = 0; }
    if (m_quad_vbo_) { glDeleteBuffers(1, &m_quad_vbo_); m_quad_vbo_ = 0; }
    if (m_dynamic_line_vao_) { glDeleteVertexArrays(1, &m_dynamic_line_vao_); m_dynamic_line_vao_ = 0; }
    if (m_dynamic_line_vbo_) { glDeleteBuffers(1, &m_dynamic_line_vbo_); m_dynamic_line_vbo_ = 0; }

    if (m_grid_vao_) { glDeleteVertexArrays(1, &m_grid_vao_); m_grid_vao_ = 0; }
    if (m_grid_vbo_) { glDeleteBuffers(1, &m_grid_vbo_); m_grid_vbo_ = 0; }
    if (m_axes_vao_) { glDeleteVertexArrays(1, &m_axes_vao_); m_axes_vao_ = 0; }
    if (m_axes_vbo_) { glDeleteBuffers(1, &m_axes_vbo_); m_axes_vbo_ = 0; }
    if (m_ui_vao_) { glDeleteVertexArrays(1, &m_ui_vao_); m_ui_vao_ = 0; }
    if (m_ui_vbo_) { glDeleteBuffers(1, &m_ui_vbo_); m_ui_vbo_ = 0; }

    m_pbr_shader_.reset();
    m_shadow_shader_.reset();
    m_equirect_shader_.reset();
    m_procedural_sky_shader_.reset();
    m_irradiance_shader_.reset();
    m_prefilter_shader_.reset();
    m_brdf_lut_shader_.reset();
    m_skybox_shader_.reset();
    m_blur_shader_.reset();
    m_post_process_shader_.reset();
    m_wireframe_shader_.reset();
    m_grid_shader_.reset();
    m_ui_shader_.reset();
}

void OpenGLRenderer::BeginFrame(const glm::vec4 &clearColor)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, static_cast<GLsizei>(m_window_width_), static_cast<GLsizei>(m_window_height_));
    glClearColor(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void OpenGLRenderer::EndFrame() {}

void OpenGLRenderer::SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    m_window_width_ = std::max(width, 1u);
    m_window_height_ = std::max(height, 1u);
    glViewport(static_cast<GLint>(x), static_cast<GLint>(y),
               static_cast<GLsizei>(m_window_width_), static_cast<GLsizei>(m_window_height_));
}

void OpenGLRenderer::ResizeViewport(uint32_t width, uint32_t height)
{
    const uint32_t clampedW = std::max(width, 64u);
    const uint32_t clampedH = std::max(height, 64u);
    if (clampedW == m_viewport_width_ && clampedH == m_viewport_height_ && m_viewport_fbo_ != 0) {
        return;
    }
    createViewportFramebuffers(clampedW, clampedH);
}

void *OpenGLRenderer::GetViewportTextureID() const
{
    return reinterpret_cast<void *>(static_cast<uintptr_t>(m_viewport_color_tex_));
}

void OpenGLRenderer::SetEnvironmentMap(const std::shared_ptr<TextureData> &hdrTexture)
{
    if (hdrTexture && hdrTexture->IsValid() && hdrTexture->isHdr) {
        rebuildHdriIbl(hdrTexture);
    }
    else {
        m_has_hdri_env_ = false;
    }
}

bool OpenGLRenderer::CaptureViewportToPng(const std::string &filePath)
{
    if (m_viewport_fbo_ == 0 || m_viewport_width_ == 0 || m_viewport_height_ == 0) {
        return false;
    }

    std::vector<uint8_t> pixels(static_cast<size_t>(m_viewport_width_) *
                                static_cast<size_t>(m_viewport_height_) * 4u);

    glBindFramebuffer(GL_FRAMEBUFFER, m_viewport_fbo_);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, static_cast<GLsizei>(m_viewport_width_),
                 static_cast<GLsizei>(m_viewport_height_), GL_RGBA, GL_UNSIGNED_BYTE,
                 pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return TextureLoader::SaveRgbaPng(filePath,
                                      static_cast<int>(m_viewport_width_),
                                      static_cast<int>(m_viewport_height_),
                                      pixels.data(),
                                      true);
}

UIRendererContext OpenGLRenderer::GetUIContext() const
{
    UIRendererContext ctx;
    ctx.api = RendererAPIType::OpenGL;
    return ctx;
}

uint32_t OpenGLRenderer::getOrUploadTexture(const std::shared_ptr<TextureData> &texture)
{
    if (!texture || !texture->IsValid() || texture->isHdr) {
        return 0;
    }

    const auto it = m_gpu_textures_.find(texture->id);
    if (it != m_gpu_textures_.end()) {
        return it->second;
    }

    uint32_t texId = 0;
    glActiveTexture(GL_TEXTURE15);
    glGenTextures(1, &texId);
    glBindTexture(GL_TEXTURE_2D, texId);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    const GLint internalFormat = texture->isSrgb ? GL_SRGB8_ALPHA8 : GL_RGBA8;
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, texture->width, texture->height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, texture->ldrPixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glBindTexture(GL_TEXTURE_2D, 0);
    m_gpu_textures_[texture->id] = texId;
    return texId;
}

glm::mat4 OpenGLRenderer::renderShadowPass(const std::shared_ptr<Scene> &scene,
                                           const RenderSettings &settings,
                                           int shadowLightIndex)
{
    if (!settings.shadow.enabled || shadowLightIndex < 0 ||
        shadowLightIndex >= static_cast<int>(settings.lights.size())) {
        return glm::mat4(1.0f);
    }

    const SceneLight &sun = settings.lights[static_cast<size_t>(shadowLightIndex)];
    glm::vec3 sceneMin(-5.0f);
    glm::vec3 sceneMax(5.0f);
    scene->ComputeSceneWorldAABB(sceneMin, sceneMax);
    const glm::vec3 center = (sceneMin + sceneMax) * 0.5f;
    const float radius = std::min(glm::length(sceneMax - sceneMin) * 0.55f + 1.0f,
                                  settings.shadow.shadowDistance);

    const glm::vec3 lightDir =
        glm::length(sun.direction) > 1e-4f ? glm::normalize(sun.direction) : glm::vec3(0.0f, -1.0f, 0.0f);
    const glm::vec3 up =
        std::abs(lightDir.y) > 0.95f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::mat4 lightView = glm::lookAt(center - lightDir * (radius * 2.0f), center, up);
    const glm::mat4 lightProj =
        glm::ortho(-radius, radius, -radius, radius, 0.1f, radius * 5.0f);
    const glm::mat4 lightSpaceMatrix = lightProj * lightView;

    glBindFramebuffer(GL_FRAMEBUFFER, m_shadow_fbo_);
    glViewport(0, 0, kShadowMapSize, kShadowMapSize);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);

    m_shadow_shader_->Use();
    m_shadow_shader_->SetMat4("uLightSpaceMatrix", lightSpaceMatrix);

    for (const auto &entity : scene->GetEntities()) {
        if (!entity || !entity->IsVisible() || !entity->GetModel()) {
            continue;
        }
        const glm::mat4 entityTransform = entity->GetTransform();
        for (const auto &mesh : entity->GetModel()->GetMeshes()) {
            if (!mesh || mesh->indices.empty()) {
                continue;
            }
            if (mesh->material && mesh->material->GetAlphaMode() == MaterialAlphaMode::Blend) {
                continue;
            }
            if (mesh->VAO == 0) {
                setupMesh(mesh);
            }
            m_shadow_shader_->SetMat4("uModel", entityTransform * mesh->localTransform);
            renderMesh(mesh);
        }
    }

    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return lightSpaceMatrix;
}

void OpenGLRenderer::bindMaterialUniforms(const std::shared_ptr<Material> &material)
{
    if (!material) {
        return;
    }

    m_pbr_shader_->SetVec3("uAlbedoColor", material->GetAlbedoColor());
    m_pbr_shader_->SetFloat("uMetallic", material->GetMetallic());
    m_pbr_shader_->SetFloat("uRoughness", material->GetRoughness());
    m_pbr_shader_->SetFloat("uAo", material->GetAo());
    m_pbr_shader_->SetVec3("uEmissiveColor", material->GetEmissiveColor());
    m_pbr_shader_->SetFloat("uEmissiveStrength", material->GetEmissiveStrength());
    m_pbr_shader_->SetFloat("uNormalScale", material->GetNormalScale());
    m_pbr_shader_->SetFloat("uOpacity", material->GetOpacity());
    m_pbr_shader_->SetFloat("uAlphaCutoff", material->GetAlphaCutoff());
    m_pbr_shader_->SetInt("uAlphaMode", static_cast<int>(material->GetAlphaMode()));

    auto bindSlot = [&](int unit, const char *hasUniform, const char *samplerUniform,
                        const std::shared_ptr<TextureData> &texData)
    {
        const uint32_t glTex = getOrUploadTexture(texData);
        m_pbr_shader_->SetInt(hasUniform, glTex != 0 ? 1 : 0);
        m_pbr_shader_->SetInt(samplerUniform, unit);
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, glTex);
    };

    bindSlot(0, "uHasAlbedoMap", "uAlbedoMap", material->GetAlbedoMap());
    bindSlot(1, "uHasNormalMap", "uNormalMap", material->GetNormalMap());
    bindSlot(2, "uHasMetallicRoughnessMap", "uMetallicRoughnessMap",
             material->GetMetallicRoughnessMap());
    bindSlot(3, "uHasMetallicMap", "uMetallicMap", material->GetMetallicMap());
    bindSlot(4, "uHasRoughnessMap", "uRoughnessMap", material->GetRoughnessMap());
    bindSlot(5, "uHasAoMap", "uAoMap", material->GetAoMap());
    bindSlot(6, "uHasEmissiveMap", "uEmissiveMap", material->GetEmissiveMap());
}

void OpenGLRenderer::renderSkybox(const glm::mat4 &view,
                                  const glm::mat4 &projection,
                                  const RenderSettings &settings)
{
    if (!settings.environment.showSkybox ||
        settings.environment.skyboxMode == SkyboxMode::SolidColor) {
        return;
    }

    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    m_skybox_shader_->Use();
    m_skybox_shader_->SetMat4("uView", view);
    m_skybox_shader_->SetMat4("uProjection", projection);
    m_skybox_shader_->SetFloat("uExposure", settings.environment.skyboxExposure);
    m_skybox_shader_->SetFloat("uBlurLod", settings.environment.skyboxBlur);
    m_skybox_shader_->SetFloat("uRotationRad", glm::radians(settings.environment.skyboxRotationDeg));
    m_skybox_shader_->SetInt("uEnvironmentMap", 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_env_cubemap_);

    glBindVertexArray(m_cube_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);

    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}

void OpenGLRenderer::renderPostProcess(const RenderSettings &settings)
{
    const auto &pp = settings.postProcess;
    bool horizontal = true;
    uint32_t bloomResultTex = m_hdr_bright_tex_;

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    if (pp.bloomEnabled && pp.bloomBlurPasses > 0) {
        m_blur_shader_->Use();
        m_blur_shader_->SetInt("uImage", 0);
        glViewport(0, 0, static_cast<GLsizei>(m_bloom_width_), static_cast<GLsizei>(m_bloom_height_));

        bool firstIteration = true;
        const int passes = std::clamp(pp.bloomBlurPasses, 2, 12);
        glBindVertexArray(m_quad_vao_);
        for (int i = 0; i < passes; ++i) {
            glBindFramebuffer(GL_FRAMEBUFFER, m_pingpong_fbo_[horizontal ? 1 : 0]);
            m_blur_shader_->SetInt("uHorizontal", horizontal ? 1 : 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D,
                          firstIteration ? m_hdr_bright_tex_ : m_pingpong_tex_[horizontal ? 0 : 1]);
            glDrawArrays(GL_TRIANGLES, 0, 6);
            horizontal = !horizontal;
            if (firstIteration) {
                firstIteration = false;
            }
        }
        glBindVertexArray(0);
        bloomResultTex = m_pingpong_tex_[horizontal ? 0 : 1];
    }

    // Final composite into LDR Viewport FBO
    glBindFramebuffer(GL_FRAMEBUFFER, m_viewport_fbo_);
    glViewport(0, 0, static_cast<GLsizei>(m_viewport_width_), static_cast<GLsizei>(m_viewport_height_));
    glClear(GL_COLOR_BUFFER_BIT);

    m_post_process_shader_->Use();
    m_post_process_shader_->SetInt("uSceneTexture", 0);
    m_post_process_shader_->SetInt("uBloomTexture", 1);
    m_post_process_shader_->SetInt("uBloomEnabled", pp.bloomEnabled ? 1 : 0);
    m_post_process_shader_->SetFloat("uBloomIntensity", pp.bloomIntensity);
    m_post_process_shader_->SetFloat("uExposure", pp.exposure);
    m_post_process_shader_->SetFloat("uGamma", pp.gamma);
    m_post_process_shader_->SetInt("uToneMapMode", static_cast<int>(pp.toneMapMode));
    m_post_process_shader_->SetFloat("uVignetteStrength", pp.vignetteStrength);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_hdr_color_tex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomResultTex);

    glBindVertexArray(m_quad_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, static_cast<GLsizei>(m_window_width_), static_cast<GLsizei>(m_window_height_));
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
}

void OpenGLRenderer::RenderScene(std::shared_ptr<Scene> scene,
                                 std::shared_ptr<Camera> camera,
                                 const RenderSettings &settings)
{
    if (!scene || !camera) {
        return;
    }

    // Update procedural IBL if sky colors/mode changed and we aren't using an HDRI map
    const auto &env = settings.environment;
    if (env.skyboxMode != SkyboxMode::HdriEnvironment || !m_has_hdri_env_) {
        if (m_baked_sky_mode_ != env.skyboxMode || m_baked_zenith_ != env.skyZenithColor ||
            m_baked_horizon_ != env.skyHorizonColor || m_baked_ground_ != env.skyGroundColor) {
            rebuildProceduralIbl(env);
        }
    }

    // Reset frame stats
    m_stats_.drawCalls = 0;
    m_stats_.triangleCount = 0;
    m_stats_.vertexCount = 0;
    m_stats_.meshCount = 0;
    m_stats_.activeLights = 0;
    m_stats_.gpuTextureCount = static_cast<uint32_t>(m_gpu_textures_.size());

    // Find active shadow-casting directional light
    int shadowLightIndex = -1;
    int activeLightCount = 0;
    for (size_t i = 0; i < settings.lights.size() && activeLightCount < static_cast<int>(RenderSettings::kMaxLights); ++i) {
        if (!settings.lights[i].enabled) {
            continue;
        }
        if (settings.lights[i].type == LightType::Directional && settings.lights[i].castShadow &&
            shadowLightIndex < 0) {
            shadowLightIndex = activeLightCount;
        }
        ++activeLightCount;
    }

    // Find raw index for shadow pass
    int shadowSourceIndex = -1;
    for (size_t i = 0; i < settings.lights.size(); ++i) {
        if (settings.lights[i].enabled && settings.lights[i].type == LightType::Directional &&
            settings.lights[i].castShadow) {
            shadowSourceIndex = static_cast<int>(i);
            break;
        }
    }

    const glm::mat4 lightSpaceMatrix = renderShadowPass(scene, settings, shadowSourceIndex);

    // Bind HDR Offscreen FBO
    glBindFramebuffer(GL_FRAMEBUFFER, m_hdr_fbo_);
    glViewport(0, 0, static_cast<GLsizei>(m_viewport_width_), static_cast<GLsizei>(m_viewport_height_));
    const GLenum mrtAttachments[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    glDrawBuffers(2, mrtAttachments);

    glClearColor(settings.clearColor.r, settings.clearColor.g, settings.clearColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // Clear Bright attachment explicitly to black
    const float zeroColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    glClearBufferfv(GL_COLOR, 1, zeroColor);

    const float aspect = static_cast<float>(m_viewport_width_) / static_cast<float>(m_viewport_height_);
    const glm::mat4 view = camera->GetViewMatrix();
    const glm::mat4 projection = camera->GetProjectionMatrix(aspect);

    // 1. Opaque & Alpha-Masked PBR Pass
    const bool doSolid = (settings.renderMode != RenderMode::Wireframe);
    const bool doWire = (settings.renderMode != RenderMode::Solid);

    struct BlendedDrawItem {
        std::shared_ptr<Mesh> mesh;
        glm::mat4 worldTransform;
        float distSq;
    };
    std::vector<BlendedDrawItem> blendedQueue;

    if (doSolid) {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);

        m_pbr_shader_->Use();
        m_pbr_shader_->SetMat4("uView", view);
        m_pbr_shader_->SetMat4("uProjection", projection);
        m_pbr_shader_->SetMat4("uLightSpaceMatrix", lightSpaceMatrix);
        m_pbr_shader_->SetVec3("uViewPos", camera->GetPosition());
        m_pbr_shader_->SetInt("uShadingMode", static_cast<int>(settings.shadingMode));
        m_pbr_shader_->SetFloat("uIblIntensity", settings.environment.iblIntensity);
        m_pbr_shader_->SetFloat("uSkyboxRotationRad", glm::radians(settings.environment.skyboxRotationDeg));
        m_pbr_shader_->SetInt("uShadowEnabled", (settings.shadow.enabled && shadowLightIndex >= 0) ? 1 : 0);
        m_pbr_shader_->SetFloat("uShadowBias", settings.shadow.bias);
        m_pbr_shader_->SetFloat("uShadowSoftness", settings.shadow.softness);
        m_pbr_shader_->SetFloat("uShadowStrength", settings.shadow.strength);
        m_pbr_shader_->SetInt("uShadowLightIndex", shadowLightIndex);
        m_pbr_shader_->SetFloat("uBloomThreshold", settings.postProcess.bloomThreshold);

        // Bind IBL & Shadow textures on fixed units 7..10
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_irradiance_map_);
        m_pbr_shader_->SetInt("uIrradianceMap", 7);

        glActiveTexture(GL_TEXTURE8);
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_prefilter_map_);
        m_pbr_shader_->SetInt("uPrefilterMap", 8);

        glActiveTexture(GL_TEXTURE9);
        glBindTexture(GL_TEXTURE_2D, m_brdf_lut_tex_);
        m_pbr_shader_->SetInt("uBrdfLut", 9);

        glActiveTexture(GL_TEXTURE10);
        glBindTexture(GL_TEXTURE_2D, m_shadow_depth_tex_);
        m_pbr_shader_->SetInt("uShadowMap", 10);

        // Upload active lights
        int lightIdx = 0;
        for (const auto &l : settings.lights) {
            if (!l.enabled || lightIdx >= static_cast<int>(RenderSettings::kMaxLights)) {
                continue;
            }
            const std::string idx = "[" + std::to_string(lightIdx) + "]";
            m_pbr_shader_->SetInt("uLightTypes" + idx, static_cast<int>(l.type));
            m_pbr_shader_->SetVec3("uLightPositions" + idx, l.position);
            m_pbr_shader_->SetVec3("uLightDirections" + idx,
                                   glm::length(l.direction) > 1e-4f ? glm::normalize(l.direction)
                                                                    : glm::vec3(0.0f, -1.0f, 0.0f));
            m_pbr_shader_->SetVec3("uLightColors" + idx, l.color);
            m_pbr_shader_->SetFloat("uLightIntensities" + idx, l.intensity);
            m_pbr_shader_->SetFloat("uLightRanges" + idx, l.range);
            m_pbr_shader_->SetVec2("uLightCones" + idx,
                                   glm::vec2(std::cos(glm::radians(l.innerConeDeg)),
                                             std::cos(glm::radians(l.outerConeDeg))));
            ++lightIdx;
        }
        m_pbr_shader_->SetInt("uLightCount", lightIdx);
        m_stats_.activeLights = static_cast<uint32_t>(lightIdx);

        auto drawMeshItem = [&](const std::shared_ptr<Mesh> &mesh, const glm::mat4 &worldMat)
        {
            if (mesh->material && !mesh->material->IsDoubleSided() && settings.backfaceCulling) {
                glEnable(GL_CULL_FACE);
                glCullFace(GL_BACK);
            }
            else {
                glDisable(GL_CULL_FACE);
            }

            const glm::mat3 normalMat = glm::transpose(glm::inverse(glm::mat3(worldMat)));
            m_pbr_shader_->SetMat4("uModel", worldMat);
            m_pbr_shader_->SetMat3("uNormalMatrix", normalMat);
            bindMaterialUniforms(mesh->material);

            if (mesh->VAO == 0) {
                setupMesh(mesh);
            }
            renderMesh(mesh);
            ++m_stats_.drawCalls;
            ++m_stats_.meshCount;
            m_stats_.vertexCount += static_cast<uint32_t>(mesh->vertices.size());
            m_stats_.triangleCount += static_cast<uint32_t>(mesh->indices.size() / 3u);
        };

        for (const auto &entity : scene->GetEntities()) {
            if (!entity || !entity->IsVisible() || !entity->GetModel()) {
                continue;
            }
            const glm::mat4 entityTransform = entity->GetTransform();
            for (const auto &mesh : entity->GetModel()->GetMeshes()) {
                if (!mesh || mesh->indices.empty()) {
                    continue;
                }
                const glm::mat4 worldMat = entityTransform * mesh->localTransform;
                if (mesh->material && mesh->material->GetAlphaMode() == MaterialAlphaMode::Blend) {
                    const glm::vec3 center =
                        glm::vec3(worldMat * glm::vec4((mesh->aabbMin + mesh->aabbMax) * 0.5f, 1.0f));
                    const glm::vec3 diff = center - camera->GetPosition();
                    blendedQueue.push_back({ mesh, worldMat, glm::dot(diff, diff) });
                    continue;
                }
                drawMeshItem(mesh, worldMat);
            }
        }

        // 2. Skybox rendered after opaque geometry (early-Z) and before transparent geometry
        renderSkybox(view, projection, settings);

        // 3. Transparent / Alpha-Blended Meshes (back-to-front)
        if (!blendedQueue.empty()) {
            std::sort(blendedQueue.begin(), blendedQueue.end(),
                      [](const BlendedDrawItem &a, const BlendedDrawItem &b)
                      {
                          return a.distSq > b.distSq;
                      });

            m_pbr_shader_->Use();
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            for (const auto &item : blendedQueue) {
                const bool writeDepth =
                    item.mesh && item.mesh->material && item.mesh->material->GetOpacity() >= 0.95f;
                glDepthMask(writeDepth ? GL_TRUE : GL_FALSE);
                drawMeshItem(item.mesh, item.worldTransform);
            }
            glDepthMask(GL_TRUE);
        }

        m_pbr_shader_->Unbind();
    }
    else {
        renderSkybox(view, projection, settings);
    }

    // 4. Grid, Axes, Bounding Boxes & Light Gizmos
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (settings.showGrid) {
        renderGrid(view, projection, settings);
    }
    if (settings.showAxisX || settings.showAxisY || settings.showAxisZ) {
        renderAxes(view, projection, settings);
    }
    if (settings.showBoundingBox) {
        renderBoundingBoxes(scene, view, projection);
    }
    if (settings.showLightGizmos) {
        renderLightGizmos(settings, view, projection);
    }

    // 5. Wireframe Overlay (Wireframe / Solid+Wire / Selected)
    if (doWire || settings.showSelectionOutline) {
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glEnable(GL_POLYGON_OFFSET_LINE);
        glPolygonOffset(-1.0f, -1.0f);
        glLineWidth(1.25f);

        m_wireframe_shader_->Use();
        m_wireframe_shader_->SetMat4("uView", view);
        m_wireframe_shader_->SetMat4("uProjection", projection);

        for (const auto &entity : scene->GetEntities()) {
            if (!entity || !entity->IsVisible() || !entity->GetModel()) {
                continue;
            }
            const bool drawWire = doWire || (settings.showSelectionOutline && entity->IsSelected());
            if (!drawWire) {
                continue;
            }
            const glm::vec3 wc =
                entity->IsSelected() ? settings.wireColor : glm::vec3(0.55f, 0.58f, 0.64f);
            m_wireframe_shader_->SetVec3("uWireframeColor", wc);

            const glm::mat4 entityTransform = entity->GetTransform();
            for (const auto &mesh : entity->GetModel()->GetMeshes()) {
                if (!mesh || mesh->indices.empty()) {
                    continue;
                }
                if (mesh->VAO == 0) {
                    setupMesh(mesh);
                }
                m_wireframe_shader_->SetMat4("uModel", entityTransform * mesh->localTransform);
                renderMesh(mesh);
            }
        }

        glDisable(GL_POLYGON_OFFSET_LINE);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glLineWidth(1.0f);
        m_wireframe_shader_->Unbind();
    }

    // 6. Post-Processing (Bloom Blur + ACES/Reinhard Tone Mapping -> Final Viewport Texture)
    renderPostProcess(settings);
}

void OpenGLRenderer::setupMesh(const std::shared_ptr<Mesh> &mesh)
{
    glGenVertexArrays(1, &mesh->VAO);
    glGenBuffers(1, &mesh->VBO);
    glGenBuffers(1, &mesh->EBO);

    glBindVertexArray(mesh->VAO);

    glBindBuffer(GL_ARRAY_BUFFER, mesh->VBO);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh->vertices.size() * sizeof(Vertex)),
                 mesh->vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh->indices.size() * sizeof(uint32_t)),
                 mesh->indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void *>(offsetof(Vertex, position)));

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void *>(offsetof(Vertex, normal)));

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void *>(offsetof(Vertex, texCoords)));

    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void *>(offsetof(Vertex, tangent)));

    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void *>(offsetof(Vertex, bitangent)));

    glBindVertexArray(0);
}

void OpenGLRenderer::renderMesh(const std::shared_ptr<Mesh> &mesh)
{
    glBindVertexArray(mesh->VAO);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh->indices.size()), GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void OpenGLRenderer::setupGrid(float size,
                               float spacing,
                               bool colorNegativeAxes,
                               bool showAxisX,
                               bool showAxisZ)
{
    if (m_grid_vao_ && size == m_last_grid_size_ && spacing == m_last_grid_spacing_ &&
        colorNegativeAxes == m_last_grid_color_negative_axes_ &&
        showAxisX == m_last_show_axis_x_on_grid_ && showAxisZ == m_last_show_axis_z_on_grid_) {
        return;
    }

    if (m_grid_vao_) { glDeleteVertexArrays(1, &m_grid_vao_); m_grid_vao_ = 0; }
    if (m_grid_vbo_) { glDeleteBuffers(1, &m_grid_vbo_); m_grid_vbo_ = 0; }

    std::vector<float> verts;
    const glm::vec3 gridColor(0.32f, 0.34f, 0.38f);
    const glm::vec3 axisXColor(0.95f, 0.28f, 0.28f);
    const glm::vec3 axisZColor(0.30f, 0.55f, 1.00f);

    const float safeSpacing = std::max(spacing, 0.1f);
    const int halfCount = static_cast<int>(size / safeSpacing);
    for (int i = -halfCount; i <= halfCount; ++i) {
        const float pos = static_cast<float>(i) * safeSpacing;

        if (i == 0 && !colorNegativeAxes) {
            const glm::vec3 zPos = showAxisZ ? axisZColor : gridColor;
            const glm::vec3 xPos = showAxisX ? axisXColor : gridColor;
            verts.insert(verts.end(), { pos, 0.0f, -size, gridColor.r, gridColor.g, gridColor.b });
            verts.insert(verts.end(), { pos, 0.0f, 0.0f, gridColor.r, gridColor.g, gridColor.b });
            verts.insert(verts.end(), { pos, 0.0f, 0.0f, zPos.r, zPos.g, zPos.b });
            verts.insert(verts.end(), { pos, 0.0f, size, zPos.r, zPos.g, zPos.b });

            verts.insert(verts.end(), { -size, 0.0f, pos, gridColor.r, gridColor.g, gridColor.b });
            verts.insert(verts.end(), { 0.0f, 0.0f, pos, gridColor.r, gridColor.g, gridColor.b });
            verts.insert(verts.end(), { 0.0f, 0.0f, pos, xPos.r, xPos.g, xPos.b });
            verts.insert(verts.end(), { size, 0.0f, pos, xPos.r, xPos.g, xPos.b });
            continue;
        }

        const glm::vec3 cAlongZ = (i == 0) ? (showAxisZ ? axisZColor : gridColor) : gridColor;
        verts.insert(verts.end(), { pos, 0.0f, -size, cAlongZ.r, cAlongZ.g, cAlongZ.b });
        verts.insert(verts.end(), { pos, 0.0f, size, cAlongZ.r, cAlongZ.g, cAlongZ.b });

        const glm::vec3 cAlongX = (i == 0) ? (showAxisX ? axisXColor : gridColor) : gridColor;
        verts.insert(verts.end(), { -size, 0.0f, pos, cAlongX.r, cAlongX.g, cAlongX.b });
        verts.insert(verts.end(), { size, 0.0f, pos, cAlongX.r, cAlongX.g, cAlongX.b });
    }

    m_grid_vertex_count_ = static_cast<uint32_t>(verts.size() / 6);
    m_last_grid_size_ = size;
    m_last_grid_spacing_ = spacing;
    m_last_grid_color_negative_axes_ = colorNegativeAxes;
    m_last_show_axis_x_on_grid_ = showAxisX;
    m_last_show_axis_z_on_grid_ = showAxisZ;

    glGenVertexArrays(1, &m_grid_vao_);
    glGenBuffers(1, &m_grid_vbo_);
    glBindVertexArray(m_grid_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, m_grid_vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
                 verts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          reinterpret_cast<void *>(3 * sizeof(float)));
    glBindVertexArray(0);
}

void OpenGLRenderer::renderGrid(const glm::mat4 &view,
                                const glm::mat4 &projection,
                                const RenderSettings &settings)
{
    setupGrid(settings.gridSize, settings.gridSpacing, settings.gridColorNegativeAxes,
              settings.showAxisX, settings.showAxisZ);
    if (!m_grid_vao_) {
        return;
    }

    m_grid_shader_->Use();
    m_grid_shader_->SetMat4("uModel", glm::mat4(1.0f));
    m_grid_shader_->SetMat4("uView", view);
    m_grid_shader_->SetMat4("uProjection", projection);
    m_grid_shader_->SetFloat("uAlpha", 0.42f);

    glBindVertexArray(m_grid_vao_);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(m_grid_vertex_count_));
    glBindVertexArray(0);
}

void OpenGLRenderer::renderAxes(const glm::mat4 &view,
                                const glm::mat4 &projection,
                                const RenderSettings &settings)
{
    m_grid_shader_->Use();
    m_grid_shader_->SetMat4("uModel", glm::mat4(1.0f));
    m_grid_shader_->SetMat4("uView", view);
    m_grid_shader_->SetMat4("uProjection", projection);
    m_grid_shader_->SetFloat("uAlpha", 0.85f);

    glLineWidth(1.8f);
    glBindVertexArray(m_axes_vao_);
    if (settings.showAxisX && !settings.showGrid) {
        glDrawArrays(GL_LINES, 0, 2);
    }
    if (settings.showAxisY) {
        glDrawArrays(GL_LINES, 2, 2);
    }
    if (settings.showAxisZ && !settings.showGrid) {
        glDrawArrays(GL_LINES, 4, 2);
    }
    glBindVertexArray(0);
    glLineWidth(1.0f);
}

void OpenGLRenderer::renderBoundingBoxes(const std::shared_ptr<Scene> &scene,
                                         const glm::mat4 &view,
                                         const glm::mat4 &projection)
{
    std::vector<float> verts;
    for (const auto &entity : scene->GetEntities()) {
        if (!entity || !entity->IsVisible()) {
            continue;
        }
        glm::vec3 mn(0.0f);
        glm::vec3 mx(0.0f);
        entity->ComputeWorldAABB(mn, mx);
        const glm::vec3 col = entity->IsSelected() ? glm::vec3(1.0f, 0.72f, 0.22f)
                                                   : glm::vec3(0.45f, 0.65f, 0.85f);
        appendLineBox(verts, mn, mx, col);
    }
    if (verts.empty()) {
        return;
    }

    m_grid_shader_->Use();
    m_grid_shader_->SetMat4("uModel", glm::mat4(1.0f));
    m_grid_shader_->SetMat4("uView", view);
    m_grid_shader_->SetMat4("uProjection", projection);
    m_grid_shader_->SetFloat("uAlpha", 0.9f);

    glBindVertexArray(m_dynamic_line_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, m_dynamic_line_vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
                 verts.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(verts.size() / 6));
    glBindVertexArray(0);
}

void OpenGLRenderer::renderLightGizmos(const RenderSettings &settings,
                                       const glm::mat4 &view,
                                       const glm::mat4 &projection)
{
    std::vector<float> verts;
    for (const auto &l : settings.lights) {
        if (!l.enabled) {
            continue;
        }
        appendLightDiamond(verts, l.position, 0.14f, l.color);
        if (l.type == LightType::Directional || l.type == LightType::Spot) {
            const glm::vec3 dir =
                glm::length(l.direction) > 1e-4f ? glm::normalize(l.direction) : glm::vec3(0.0f, -1.0f, 0.0f);
            const glm::vec3 tip = l.position + dir * 0.75f;
            verts.insert(verts.end(), { l.position.x, l.position.y, l.position.z, l.color.r, l.color.g, l.color.b });
            verts.insert(verts.end(), { tip.x, tip.y, tip.z, l.color.r, l.color.g, l.color.b });
        }
    }
    if (verts.empty()) {
        return;
    }

    m_grid_shader_->Use();
    m_grid_shader_->SetMat4("uModel", glm::mat4(1.0f));
    m_grid_shader_->SetMat4("uView", view);
    m_grid_shader_->SetMat4("uProjection", projection);
    m_grid_shader_->SetFloat("uAlpha", 0.9f);

    glLineWidth(1.6f);
    glBindVertexArray(m_dynamic_line_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, m_dynamic_line_vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
                 verts.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(verts.size() / 6));
    glBindVertexArray(0);
    glLineWidth(1.0f);
}

std::shared_ptr<Entity> OpenGLRenderer::PickEntity(std::shared_ptr<Scene> scene,
                                                   std::shared_ptr<Camera> camera,
                                                   int mouseX,
                                                   int mouseY,
                                                   int screenWidth,
                                                   int screenHeight)
{
    return RayPicker::Pick(scene, camera, mouseX, mouseY, screenWidth, screenHeight).entity;
}

void OpenGLRenderer::ensureUIResources()
{
    if (m_ui_vao_ != 0 && m_ui_vbo_ != 0) {
        return;
    }
    glGenVertexArrays(1, &m_ui_vao_);
    glGenBuffers(1, &m_ui_vbo_);
    glBindVertexArray(m_ui_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, m_ui_vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          reinterpret_cast<void *>(2 * sizeof(float)));
    glBindVertexArray(0);
}

void OpenGLRenderer::RenderBlenderUI(const BlenderDrawList &drawList)
{
    if (drawList.commands.empty()) {
        return;
    }

    ensureUIResources();

    const glm::mat4 projection =
        glm::ortho(0.0f, static_cast<float>(m_window_width_), static_cast<float>(m_window_height_), 0.0f);

    auto appendQuad = [](std::vector<float> &verts, const BlenderRect &rect, const BlenderColor &color)
    {
        const float x0 = rect.x;
        const float y0 = rect.y;
        const float x1 = rect.x + rect.width;
        const float y1 = rect.y + rect.height;
        const float quad[] = {
            x0, y0, color.r, color.g, color.b, color.a,
            x1, y0, color.r, color.g, color.b, color.a,
            x1, y1, color.r, color.g, color.b, color.a,
            x0, y0, color.r, color.g, color.b, color.a,
            x1, y1, color.r, color.g, color.b, color.a,
            x0, y1, color.r, color.g, color.b, color.a
        };
        verts.insert(verts.end(), std::begin(quad), std::end(quad));
    };

    std::vector<float> triVerts;
    std::vector<float> lineVerts;

    for (const BlenderDrawCommand &cmd : drawList.commands) {
        if (cmd.type == BlenderDrawCommandType::FillRect) {
            appendQuad(triVerts, cmd.rect, cmd.color);
        }
        else if (cmd.type == BlenderDrawCommandType::StrokeRect) {
            const float x0 = cmd.rect.x;
            const float y0 = cmd.rect.y;
            const float x1 = cmd.rect.x + cmd.rect.width;
            const float y1 = cmd.rect.y + cmd.rect.height;
            const float lines[] = {
                x0, y0, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a,
                x1, y0, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a,
                x1, y0, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a,
                x1, y1, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a,
                x1, y1, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a,
                x0, y1, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a,
                x0, y1, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a,
                x0, y0, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a
            };
            lineVerts.insert(lineVerts.end(), std::begin(lines), std::end(lines));
        }
        else if (cmd.type == BlenderDrawCommandType::Text) {
            BlenderRect textBar { cmd.rect.x, cmd.rect.y, static_cast<float>(cmd.text.size()) * 6.5f,
                                  cmd.fontSize * 0.65f };
            appendQuad(triVerts, textBar, { cmd.color.r, cmd.color.g, cmd.color.b, 0.22f });
        }
    }

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    m_ui_shader_->Use();
    m_ui_shader_->SetMat4("uProjection", projection);
    glBindVertexArray(m_ui_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, m_ui_vbo_);

    if (!triVerts.empty()) {
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(triVerts.size() * sizeof(float)),
                     triVerts.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(triVerts.size() / 6));
    }
    if (!lineVerts.empty()) {
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lineVerts.size() * sizeof(float)),
                     lineVerts.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVerts.size() / 6));
    }

    glBindVertexArray(0);
    m_ui_shader_->Unbind();
    glEnable(GL_DEPTH_TEST);
}

} // namespace Metaphysics
