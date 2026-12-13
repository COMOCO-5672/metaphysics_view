#include "DirectX11Renderer.h"

#ifdef TARGET_WINDOWS

#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <d3dcompiler.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <iterator>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace Metaphysics
{

namespace
{

constexpr const char *kPbrHlslShader = R"(
struct LightData {
    float4 positionType;
    float4 directionRange;
    float4 colorIntensity;
    float4 coneParams;
};

cbuffer SceneCB : register(b0)
{
    matrix view;
    matrix projection;
    float4 viewPos;
    float4 envParams;
    float4 skyZenith;
    float4 skyHorizon;
    float4 skyGround;
    float4 shadingMeta;
    LightData lights[16];
};

cbuffer ObjectCB : register(b1)
{
    matrix model;
    matrix normalMatrix;
    float4 albedoOpacity;
    float4 pbrParams;
    float4 emissiveStrength;
    float4 textureFlags;
    float4 alphaParams;
};

Texture2D gAlbedoMap : register(t0);
Texture2D gNormalMap : register(t1);
Texture2D gMrMap     : register(t2);
Texture2D gEmissiveMap : register(t3);
SamplerState gSampler : register(s0);

static const float PI = 3.14159265359;

struct VSInput {
    float3 pos       : POSITION;
    float3 normal    : NORMAL;
    float2 uv        : TEXCOORD0;
    float3 tangent   : TANGENT;
    float3 bitangent : BINORMAL;
};

struct VSOutput {
    float4 pos       : SV_POSITION;
    float3 worldPos  : TEXCOORD0;
    float3 normal    : TEXCOORD1;
    float2 uv        : TEXCOORD2;
    float3 tangent   : TEXCOORD3;
    float3 bitangent : TEXCOORD4;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    float4 wpos = mul(float4(input.pos, 1.0f), model);
    output.worldPos = wpos.xyz;
    output.normal = normalize(mul(float4(input.normal, 0.0f), normalMatrix).xyz);
    output.tangent = normalize(mul(float4(input.tangent, 0.0f), normalMatrix).xyz);
    output.bitangent = normalize(mul(float4(input.bitangent, 0.0f), normalMatrix).xyz);
    output.uv = input.uv;
    output.pos = mul(mul(wpos, view), projection);
    return output;
}

float distributionGGX(float3 N, float3 H, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0f);
    float denom = (NdotH * NdotH * (a2 - 1.0f) + 1.0f);
    return a2 / max(PI * denom * denom, 1e-6f);
}

float geometrySchlickGGX(float NdotV, float roughness)
{
    float r = roughness + 1.0f;
    float k = (r * r) / 8.0f;
    return NdotV / max(NdotV * (1.0f - k) + k, 1e-6f);
}

float geometrySmith(float3 N, float3 V, float3 L, float roughness)
{
    return geometrySchlickGGX(max(dot(N, V), 0.0f), roughness) *
           geometrySchlickGGX(max(dot(N, L), 0.0f), roughness);
}

float3 fresnelSchlick(float cosTheta, float3 F0)
{
    return F0 + (1.0f - F0) * pow(clamp(1.0f - cosTheta, 0.0f, 1.0f), 5.0f);
}

float3 toneMapACES(float3 x)
{
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float4 PSMain(VSOutput input, bool isFrontFace : SV_IsFrontFace) : SV_TARGET
{
    if (alphaParams.z > 0.5f) {
        return float4(albedoOpacity.rgb, 1.0f);
    }

    float4 texAlbedo = (textureFlags.x > 0.5f) ? gAlbedoMap.Sample(gSampler, input.uv) : float4(1.0f, 1.0f, 1.0f, 1.0f);
    float3 albedo = pow(max(texAlbedo.rgb, 0.0f), 2.2f) * albedoOpacity.rgb;
    float alpha = texAlbedo.a * albedoOpacity.a;

    if (alphaParams.x > 0.5f && alphaParams.x < 1.5f && alpha < alphaParams.y) {
        discard;
    }

    float3 N = normalize(input.normal);
    if (textureFlags.y > 0.5f) {
        float3 tNorm = gNormalMap.Sample(gSampler, input.uv).xyz * 2.0f - 1.0f;
        tNorm.xy *= pbrParams.w;
        float3 T = normalize(input.tangent - dot(input.tangent, N) * N);
        float3 B = normalize(cross(N, T));
        N = normalize(tNorm.x * T + tNorm.y * B + tNorm.z * N);
    }
    if (!isFrontFace) {
        N = -N;
    }

    float metallic = pbrParams.x;
    float roughness = pbrParams.y;
    float ao = pbrParams.z;
    if (textureFlags.z > 0.5f) {
        float3 mr = gMrMap.Sample(gSampler, input.uv).rgb;
        roughness *= mr.g;
        metallic *= mr.b;
    }
    metallic = saturate(metallic);
    roughness = clamp(roughness, 0.04f, 1.0f);

    float3 emissive = emissiveStrength.rgb * emissiveStrength.w;
    if (textureFlags.w > 0.5f) {
        float3 emTex = pow(max(gEmissiveMap.Sample(gSampler, input.uv).rgb, 0.0f), 2.2f);
        float3 emScale = (length(emissiveStrength.rgb) > 1e-4f) ? emissiveStrength.rgb : float3(1.0f, 1.0f, 1.0f);
        emissive = emTex * emScale * emissiveStrength.w;
    }

    int shadingMode = (int)round(shadingMeta.x);
    if (shadingMode == 2) {
        return float4(pow(saturate(albedo + emissive), 1.0f / 2.2f), alpha);
    }
    if (shadingMode == 3) {
        return float4(N * 0.5f + 0.5f, 1.0f);
    }
    if (shadingMode == 4) {
        return float4(ao, roughness, metallic, 1.0f);
    }

    float3 V = normalize(viewPos.xyz - input.worldPos);
    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);
    float3 Lo = float3(0.0f, 0.0f, 0.0f);

    int lightCount = min((int)round(shadingMeta.y), 16);
    for (int i = 0; i < lightCount; ++i) {
        int lType = (int)round(lights[i].positionType.w);
        float3 L;
        float attenuation = 1.0f;
        if (lType == 0) {
            L = normalize(-lights[i].directionRange.xyz);
        } else {
            float3 toLight = lights[i].positionType.xyz - input.worldPos;
            float dist = length(toLight);
            L = toLight / max(dist, 1e-4f);
            float ratio = dist / max(lights[i].directionRange.w, 0.1f);
            float w = saturate(1.0f - ratio * ratio * ratio * ratio);
            attenuation = (w * w) / (dist * dist + 1.0f);
            if (lType == 2) {
                float theta = dot(L, normalize(-lights[i].directionRange.xyz));
                float eps = max(lights[i].coneParams.x - lights[i].coneParams.y, 0.001f);
                attenuation *= saturate((theta - lights[i].coneParams.y) / eps);
            }
        }

        float3 H = normalize(V + L);
        float3 radiance = lights[i].colorIntensity.rgb * lights[i].colorIntensity.w * attenuation;

        float NDF = distributionGGX(N, H, roughness);
        float G = geometrySmith(N, V, L, roughness);
        float3 F = fresnelSchlick(max(dot(H, V), 0.0f), F0);
        float3 spec = (NDF * G * F) / max(4.0f * max(dot(N, V), 0.0f) * max(dot(N, L), 0.0f), 0.0001f);
        float3 kD = (1.0f - F) * (1.0f - metallic);
        float NdotL = max(dot(N, L), 0.0f);
        Lo += (kD * albedo / PI + spec) * radiance * NdotL;
    }

    // Hemisphere ambient IBL approximation
    float hemi = N.y * 0.5f + 0.5f;
    float3 envDiff = lerp(skyGround.rgb, lerp(skyHorizon.rgb, skyZenith.rgb, hemi), hemi);
    float3 R = reflect(-V, N);
    float rHemi = R.y * 0.5f + 0.5f;
    float3 envSpec = lerp(skyGround.rgb, skyZenith.rgb * 2.2f, rHemi);
    float3 F_env = fresnelSchlick(max(dot(N, V), 0.0f), F0);
    float3 ambient = ((1.0f - metallic) * envDiff * albedo + F_env * envSpec * (1.0f - roughness * 0.7f)) *
                     ao * envParams.x;

    float3 hdr = (ambient + Lo + emissive) * envParams.y;
    int tm = (int)round(envParams.w);
    float3 mapped = (tm == 0) ? toneMapACES(hdr) : ((tm == 1) ? (hdr / (hdr + 1.0f)) : saturate(hdr));
    float3 srgb = pow(max(mapped, 0.0f), 1.0f / max(envParams.z, 0.1f));
    return float4(srgb, (alphaParams.x > 1.5f) ? alpha : 1.0f);
}
)";

constexpr const char *kLineShader = R"(
cbuffer LineCB : register(b0)
{
    matrix model;
    matrix view;
    matrix projection;
    float4 alpha;
};

struct VSInput {
    float3 pos : POSITION;
    float3 color : COLOR0;
};

struct VSOutput {
    float4 pos : SV_POSITION;
    float3 color : COLOR0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    float4 p = mul(float4(input.pos, 1.0f), model);
    p = mul(p, view);
    p = mul(p, projection);
    output.pos = p;
    output.color = input.color;
    return output;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    return float4(input.color, alpha.x);
}
)";

constexpr const char *kUiShader = R"(
cbuffer UIConstants : register(b0)
{
    matrix projection;
};

struct VSInput {
    float2 pos : POSITION;
    float4 color : COLOR0;
};

struct VSOutput {
    float4 pos : SV_POSITION;
    float4 color : COLOR0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.pos = mul(float4(input.pos, 0.0f, 1.0f), projection);
    output.color = input.color;
    return output;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    return input.color;
}
)";

bool compileHlsl(const char *source,
                 const char *entry,
                 const char *target,
                 Microsoft::WRL::ComPtr<ID3DBlob> &outBlob)
{
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#ifdef _DEBUG
    flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

    Microsoft::WRL::ComPtr<ID3DBlob> errBlob;
    const HRESULT hr = D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr, entry,
                                  target, flags, 0, outBlob.GetAddressOf(), errBlob.GetAddressOf());
    if (FAILED(hr)) {
        if (errBlob) {
            std::cerr << "D3DCompile failed: "
                      << static_cast<const char *>(errBlob->GetBufferPointer()) << std::endl;
        }
        return false;
    }
    return true;
}

glm::mat4 toDxProjection(const glm::mat4 &glProjection)
{
    const glm::mat4 clip(1.0f, 0.0f, 0.0f, 0.0f,
                         0.0f, 1.0f, 0.0f, 0.0f,
                         0.0f, 0.0f, 0.5f, 0.0f,
                         0.0f, 0.0f, 0.5f, 1.0f);
    return clip * glProjection;
}

} // namespace

DirectX11Renderer::DirectX11Renderer() = default;

DirectX11Renderer::~DirectX11Renderer()
{
    Shutdown();
}

bool DirectX11Renderer::Init(void *window)
{
    m_window_ = window;
    HWND hwnd = glfwGetWin32Window(static_cast<GLFWwindow *>(window));
    if (!hwnd) {
        std::cerr << "DirectX11Renderer: failed to obtain HWND" << std::endl;
        return false;
    }

    if (!createDeviceAndSwapChain(hwnd)) return false;
    if (!createSwapChainRenderTargets()) return false;
    if (!createOffscreenViewportTargets(m_window_width_, m_window_height_)) return false;
    if (!createShaders()) return false;
    if (!createStates()) return false;
    if (!createConstantBuffers()) return false;
    if (!createFallbackTextures()) return false;

    SetViewport(0, 0, m_window_width_, m_window_height_);
    return true;
}

void DirectX11Renderer::Shutdown()
{
    m_mesh_resources_.clear();
    m_gpu_textures_.clear();
    m_grid_vb_.Reset();
    m_ui_vb_.Reset();
    m_white_srv_.Reset();
    m_linear_sampler_.Reset();

    m_blend_state_.Reset();
    m_ui_depth_state_.Reset();
    m_depth_read_only_state_.Reset();
    m_depth_state_.Reset();
    m_raster_no_cull_.Reset();
    m_raster_wire_.Reset();
    m_raster_solid_.Reset();

    m_ui_cb_.Reset();
    m_line_cb_.Reset();
    m_object_cb_.Reset();
    m_scene_cb_.Reset();

    m_ui_layout_.Reset();
    m_ui_ps_.Reset();
    m_ui_vs_.Reset();
    m_line_layout_.Reset();
    m_line_ps_.Reset();
    m_line_vs_.Reset();
    m_mesh_layout_.Reset();
    m_mesh_ps_.Reset();
    m_mesh_vs_.Reset();

    m_viewport_dsv_.Reset();
    m_viewport_depth_tex_.Reset();
    m_viewport_srv_.Reset();
    m_viewport_rtv_.Reset();
    m_viewport_tex_.Reset();

    m_dsv_.Reset();
    m_depth_stencil_.Reset();
    m_rtv_.Reset();

    if (m_context_) {
        m_context_->ClearState();
    }

    m_swap_chain_.Reset();
    m_context_.Reset();
    m_device_.Reset();
}

void DirectX11Renderer::BeginFrame(const glm::vec4 &clearColor)
{
    if (!m_context_ || !m_rtv_) {
        return;
    }

    const float color[4] = { clearColor.r, clearColor.g, clearColor.b, clearColor.a };
    m_context_->ClearRenderTargetView(m_rtv_.Get(), color);
    m_context_->ClearDepthStencilView(m_dsv_.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    ID3D11RenderTargetView *rtvs[] = { m_rtv_.Get() };
    m_context_->OMSetRenderTargets(1, rtvs, m_dsv_.Get());

    const float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    m_context_->OMSetBlendState(m_blend_state_.Get(), blendFactor, 0xFFFFFFFF);
    m_context_->OMSetDepthStencilState(m_depth_state_.Get(), 0);
}

void DirectX11Renderer::EndFrame()
{
    if (m_swap_chain_) {
        m_swap_chain_->Present(1, 0);
    }
}

void DirectX11Renderer::SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    const uint32_t safeW = std::max(width, 1u);
    const uint32_t safeH = std::max(height, 1u);
    if (safeW != m_window_width_ || safeH != m_window_height_) {
        m_window_width_ = safeW;
        m_window_height_ = safeH;
        if (m_swap_chain_) {
            recreateSwapChainResources();
        }
    }

    if (m_context_) {
        D3D11_VIEWPORT vp {};
        vp.TopLeftX = static_cast<float>(x);
        vp.TopLeftY = static_cast<float>(y);
        vp.Width = static_cast<float>(m_window_width_);
        vp.Height = static_cast<float>(m_window_height_);
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;
        m_context_->RSSetViewports(1, &vp);
    }
}

void DirectX11Renderer::ResizeViewport(uint32_t width, uint32_t height)
{
    const uint32_t safeW = std::max(width, 64u);
    const uint32_t safeH = std::max(height, 64u);
    if (safeW == m_viewport_width_ && safeH == m_viewport_height_ && m_viewport_srv_) {
        return;
    }
    createOffscreenViewportTargets(safeW, safeH);
}

void *DirectX11Renderer::GetViewportTextureID() const
{
    return m_viewport_srv_.Get();
}

bool DirectX11Renderer::CaptureViewportToPng(const std::string &filePath)
{
    if (!m_device_ || !m_context_ || !m_viewport_tex_) {
        return false;
    }

    D3D11_TEXTURE2D_DESC desc {};
    m_viewport_tex_->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
    if (FAILED(m_device_->CreateTexture2D(&desc, nullptr, staging.GetAddressOf()))) {
        return false;
    }

    m_context_->CopyResource(staging.Get(), m_viewport_tex_.Get());

    D3D11_MAPPED_SUBRESOURCE mapped {};
    if (FAILED(m_context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
        return false;
    }

    std::vector<uint8_t> pixels(static_cast<size_t>(desc.Width) * desc.Height * 4u);
    for (UINT row = 0; row < desc.Height; ++row) {
        const uint8_t *srcRow = static_cast<const uint8_t *>(mapped.pData) + row * mapped.RowPitch;
        std::memcpy(&pixels[static_cast<size_t>(row) * desc.Width * 4u], srcRow, desc.Width * 4u);
    }
    m_context_->Unmap(staging.Get(), 0);

    return TextureLoader::SaveRgbaPng(filePath, static_cast<int>(desc.Width),
                                      static_cast<int>(desc.Height), pixels.data(), false);
}

ID3D11ShaderResourceView *DirectX11Renderer::getOrUploadTexture(
    const std::shared_ptr<TextureData> &texture)
{
    if (!texture || !texture->IsValid() || texture->isHdr) {
        return m_white_srv_.Get();
    }

    const auto it = m_gpu_textures_.find(texture->id);
    if (it != m_gpu_textures_.end()) {
        return it->second.Get();
    }

    D3D11_TEXTURE2D_DESC desc {};
    desc.Width = static_cast<UINT>(texture->width);
    desc.Height = static_cast<UINT>(texture->height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData {};
    initData.pSysMem = texture->ldrPixels.data();
    initData.SysMemPitch = static_cast<UINT>(texture->width * 4);

    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex2d;
    if (FAILED(m_device_->CreateTexture2D(&desc, &initData, tex2d.GetAddressOf()))) {
        return m_white_srv_.Get();
    }

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    if (FAILED(m_device_->CreateShaderResourceView(tex2d.Get(), nullptr, srv.GetAddressOf()))) {
        return m_white_srv_.Get();
    }

    ID3D11ShaderResourceView *rawPtr = srv.Get();
    m_gpu_textures_[texture->id] = std::move(srv);
    return rawPtr;
}

void DirectX11Renderer::RenderScene(std::shared_ptr<Scene> scene,
                                    std::shared_ptr<Camera> camera,
                                    const RenderSettings &settings)
{
    if (!scene || !camera || !m_viewport_rtv_) {
        return;
    }

    // Bind Offscreen Viewport RTV/DSV
    ID3D11RenderTargetView *offscreenRtv[] = { m_viewport_rtv_.Get() };
    m_context_->OMSetRenderTargets(1, offscreenRtv, m_viewport_dsv_.Get());

    D3D11_VIEWPORT vp {};
    vp.TopLeftX = 0.0f;
    vp.TopLeftY = 0.0f;
    vp.Width = static_cast<float>(m_viewport_width_);
    vp.Height = static_cast<float>(m_viewport_height_);
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    m_context_->RSSetViewports(1, &vp);

    const float clearColor[4] = { settings.clearColor.r, settings.clearColor.g, settings.clearColor.b, 1.0f };
    m_context_->ClearRenderTargetView(m_viewport_rtv_.Get(), clearColor);
    m_context_->ClearDepthStencilView(m_viewport_dsv_.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    m_stats_.drawCalls = 0;
    m_stats_.triangleCount = 0;
    m_stats_.vertexCount = 0;
    m_stats_.meshCount = 0;
    m_stats_.gpuTextureCount = static_cast<uint32_t>(m_gpu_textures_.size());

    const glm::mat4 view = camera->GetViewMatrix();
    const glm::mat4 projGl = camera->GetProjectionMatrix(
        static_cast<float>(m_viewport_width_) / static_cast<float>(m_viewport_height_));
    const glm::mat4 projDx = toDxProjection(projGl);

    SceneConstants sc {};
    sc.view = glm::transpose(view);
    sc.projection = glm::transpose(projDx);
    sc.viewPos = glm::vec4(camera->GetPosition(), 1.0f);
    sc.envParams = glm::vec4(settings.environment.iblIntensity,
                             settings.postProcess.exposure,
                             settings.postProcess.gamma,
                             static_cast<float>(settings.postProcess.toneMapMode));
    sc.skyZenith = glm::vec4(settings.environment.skyZenithColor, 1.0f);
    sc.skyHorizon = glm::vec4(settings.environment.skyHorizonColor, 1.0f);
    sc.skyGround = glm::vec4(settings.environment.skyGroundColor, 1.0f);

    int lightCount = 0;
    for (const auto &l : settings.lights) {
        if (!l.enabled || lightCount >= 16) {
            continue;
        }
        auto &dst = sc.lights[lightCount++];
        dst.positionType = glm::vec4(l.position, static_cast<float>(l.type));
        dst.directionRange = glm::vec4(
            glm::length(l.direction) > 1e-4f ? glm::normalize(l.direction) : glm::vec3(0.0f, -1.0f, 0.0f),
            l.range);
        dst.colorIntensity = glm::vec4(l.color, l.intensity);
        dst.coneParams = glm::vec4(std::cos(glm::radians(l.innerConeDeg)),
                                   std::cos(glm::radians(l.outerConeDeg)), 0.0f, 0.0f);
    }
    sc.shadingMeta = glm::vec4(static_cast<float>(settings.shadingMode),
                               static_cast<float>(lightCount), 0.0f, 0.0f);
    m_stats_.activeLights = static_cast<uint32_t>(lightCount);
    m_context_->UpdateSubresource(m_scene_cb_.Get(), 0, nullptr, &sc, 0, 0);

    const bool doSolid = (settings.renderMode != RenderMode::Wireframe);
    const bool doWire = (settings.renderMode != RenderMode::Solid);

    const UINT stride = sizeof(Vertex);
    const UINT offset = 0;

    m_context_->IASetInputLayout(m_mesh_layout_.Get());
    m_context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context_->VSSetShader(m_mesh_vs_.Get(), nullptr, 0);
    m_context_->PSSetShader(m_mesh_ps_.Get(), nullptr, 0);

    ID3D11Buffer *sceneCB[] = { m_scene_cb_.Get() };
    ID3D11Buffer *objCB[] = { m_object_cb_.Get() };
    m_context_->VSSetConstantBuffers(0, 1, sceneCB);
    m_context_->PSSetConstantBuffers(0, 1, sceneCB);
    m_context_->VSSetConstantBuffers(1, 1, objCB);
    m_context_->PSSetConstantBuffers(1, 1, objCB);

    ID3D11SamplerState *samplers[] = { m_linear_sampler_.Get() };
    m_context_->PSSetSamplers(0, 1, samplers);

    if (doSolid) {
        m_context_->RSSetState(settings.backfaceCulling ? m_raster_solid_.Get() : m_raster_no_cull_.Get());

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

                ObjectConstants oc {};
                oc.model = glm::transpose(worldMat);
                oc.normalMatrix = glm::transpose(glm::inverse(worldMat));
                if (mesh->material) {
                    const auto &m = mesh->material;
                    oc.albedoOpacity = glm::vec4(m->GetAlbedoColor(), m->GetOpacity());
                    oc.pbrParams = glm::vec4(m->GetMetallic(), m->GetRoughness(), m->GetAo(), m->GetNormalScale());
                    oc.emissiveStrength = glm::vec4(m->GetEmissiveColor(), m->GetEmissiveStrength());
                    oc.textureFlags = glm::vec4(
                        m->GetAlbedoMap() ? 1.0f : 0.0f,
                        m->GetNormalMap() ? 1.0f : 0.0f,
                        m->GetMetallicRoughnessMap() ? 1.0f : 0.0f,
                        m->GetEmissiveMap() ? 1.0f : 0.0f);
                    oc.alphaParams = glm::vec4(static_cast<float>(m->GetAlphaMode()), m->GetAlphaCutoff(), 0.0f, 0.0f);

                    ID3D11ShaderResourceView *srvs[4] = {
                        getOrUploadTexture(m->GetAlbedoMap()),
                        getOrUploadTexture(m->GetNormalMap()),
                        getOrUploadTexture(m->GetMetallicRoughnessMap()),
                        getOrUploadTexture(m->GetEmissiveMap())
                    };
                    m_context_->PSSetShaderResources(0, 4, srvs);
                }

                m_context_->UpdateSubresource(m_object_cb_.Get(), 0, nullptr, &oc, 0, 0);
                ensureMeshResources(mesh);

                const auto it = m_mesh_resources_.find(mesh.get());
                if (it == m_mesh_resources_.end()) {
                    continue;
                }

                ID3D11Buffer *vb = it->second.vertexBuffer.Get();
                ID3D11Buffer *ib = it->second.indexBuffer.Get();
                m_context_->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
                m_context_->IASetIndexBuffer(ib, DXGI_FORMAT_R32_UINT, 0);
                m_context_->DrawIndexed(it->second.indexCount, 0, 0);

                ++m_stats_.drawCalls;
                ++m_stats_.meshCount;
                m_stats_.vertexCount += static_cast<uint32_t>(mesh->vertices.size());
                m_stats_.triangleCount += static_cast<uint32_t>(mesh->indices.size() / 3u);
            }
        }
    }

    if (doWire || settings.showSelectionOutline) {
        m_context_->RSSetState(m_raster_wire_.Get());
        for (const auto &entity : scene->GetEntities()) {
            if (!entity || !entity->IsVisible() || !entity->GetModel()) {
                continue;
            }
            if (!(doWire || (settings.showSelectionOutline && entity->IsSelected()))) {
                continue;
            }
            const glm::mat4 entityTransform = entity->GetTransform();
            const glm::vec3 color = entity->IsSelected() ? settings.wireColor : glm::vec3(0.6f);

            for (const auto &mesh : entity->GetModel()->GetMeshes()) {
                if (!mesh || mesh->indices.empty()) {
                    continue;
                }
                const glm::mat4 worldMat = entityTransform * mesh->localTransform;
                ObjectConstants oc {};
                oc.model = glm::transpose(worldMat);
                oc.normalMatrix = glm::transpose(glm::inverse(worldMat));
                oc.albedoOpacity = glm::vec4(color, 1.0f);
                oc.alphaParams = glm::vec4(0.0f, 0.0f, 1.0f, 0.0f);
                m_context_->UpdateSubresource(m_object_cb_.Get(), 0, nullptr, &oc, 0, 0);

                ensureMeshResources(mesh);
                const auto it = m_mesh_resources_.find(mesh.get());
                if (it == m_mesh_resources_.end()) {
                    continue;
                }
                ID3D11Buffer *vb = it->second.vertexBuffer.Get();
                ID3D11Buffer *ib = it->second.indexBuffer.Get();
                m_context_->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
                m_context_->IASetIndexBuffer(ib, DXGI_FORMAT_R32_UINT, 0);
                m_context_->DrawIndexed(it->second.indexCount, 0, 0);
            }
        }
    }

    m_context_->RSSetState(m_raster_no_cull_.Get());
    renderGridAndAxes(view, projDx, settings);

    // Restore main backbuffer RTV & window viewport for ImGui
    ID3D11RenderTargetView *mainRtv[] = { m_rtv_.Get() };
    m_context_->OMSetRenderTargets(1, mainRtv, m_dsv_.Get());
    D3D11_VIEWPORT winVp {};
    winVp.Width = static_cast<float>(m_window_width_);
    winVp.Height = static_cast<float>(m_window_height_);
    winVp.MaxDepth = 1.0f;
    m_context_->RSSetViewports(1, &winVp);
}

std::shared_ptr<Entity> DirectX11Renderer::PickEntity(std::shared_ptr<Scene> scene,
                                                      std::shared_ptr<Camera> camera,
                                                      int mouseX,
                                                      int mouseY,
                                                      int screenWidth,
                                                      int screenHeight)
{
    return RayPicker::Pick(scene, camera, mouseX, mouseY, screenWidth, screenHeight).entity;
}

UIRendererContext DirectX11Renderer::GetUIContext() const
{
    UIRendererContext ctx;
    ctx.api = RendererAPIType::DirectX11;
    ctx.device = m_device_.Get();
    ctx.deviceContext = m_context_.Get();
    return ctx;
}

void DirectX11Renderer::RenderBlenderUI(const BlenderDrawList &drawList)
{
    if (drawList.commands.empty()) {
        return;
    }

    auto appendQuad = [](std::vector<UIVertex> &verts, const BlenderRect &rect, const BlenderColor &color)
    {
        const float x0 = rect.x;
        const float y0 = rect.y;
        const float x1 = rect.x + rect.width;
        const float y1 = rect.y + rect.height;
        const glm::vec4 c(color.r, color.g, color.b, color.a);
        verts.push_back({ { x0, y0 }, c });
        verts.push_back({ { x1, y0 }, c });
        verts.push_back({ { x1, y1 }, c });
        verts.push_back({ { x0, y0 }, c });
        verts.push_back({ { x1, y1 }, c });
        verts.push_back({ { x0, y1 }, c });
    };

    std::vector<UIVertex> triVerts;
    std::vector<UIVertex> lineVerts;

    for (const BlenderDrawCommand &cmd : drawList.commands) {
        if (cmd.type == BlenderDrawCommandType::FillRect) {
            appendQuad(triVerts, cmd.rect, cmd.color);
        }
        else if (cmd.type == BlenderDrawCommandType::StrokeRect) {
            const float x0 = cmd.rect.x;
            const float y0 = cmd.rect.y;
            const float x1 = cmd.rect.x + cmd.rect.width;
            const float y1 = cmd.rect.y + cmd.rect.height;
            const glm::vec4 c(cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a);
            lineVerts.push_back({ { x0, y0 }, c }); lineVerts.push_back({ { x1, y0 }, c });
            lineVerts.push_back({ { x1, y0 }, c }); lineVerts.push_back({ { x1, y1 }, c });
            lineVerts.push_back({ { x1, y1 }, c }); lineVerts.push_back({ { x0, y1 }, c });
            lineVerts.push_back({ { x0, y1 }, c }); lineVerts.push_back({ { x0, y0 }, c });
        }
        else if (cmd.type == BlenderDrawCommandType::Text) {
            BlenderRect textBar { cmd.rect.x, cmd.rect.y,
                                  static_cast<float>(cmd.text.size()) * 6.5f, cmd.fontSize * 0.65f };
            appendQuad(triVerts, textBar, { cmd.color.r, cmd.color.g, cmd.color.b, 0.22f });
        }
    }

    const uint32_t totalVertexCount = static_cast<uint32_t>(triVerts.size() + lineVerts.size());
    if (totalVertexCount == 0) {
        return;
    }

    ensureUIBufferSize(totalVertexCount * static_cast<uint32_t>(sizeof(UIVertex)));
    if (!m_ui_vb_) {
        return;
    }

    D3D11_MAPPED_SUBRESOURCE mapped {};
    if (FAILED(m_context_->Map(m_ui_vb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        return;
    }
    UIVertex *dst = static_cast<UIVertex *>(mapped.pData);
    const uint32_t triCount = static_cast<uint32_t>(triVerts.size());
    const uint32_t lineCount = static_cast<uint32_t>(lineVerts.size());
    if (triCount > 0) {
        std::memcpy(dst, triVerts.data(), triCount * sizeof(UIVertex));
        dst += triCount;
    }
    if (lineCount > 0) {
        std::memcpy(dst, lineVerts.data(), lineCount * sizeof(UIVertex));
    }
    m_context_->Unmap(m_ui_vb_.Get(), 0);

    UIConstants constants {};
    constants.projection = glm::transpose(
        glm::ortho(0.0f, static_cast<float>(m_window_width_), static_cast<float>(m_window_height_), 0.0f));
    m_context_->UpdateSubresource(m_ui_cb_.Get(), 0, nullptr, &constants, 0, 0);

    ID3D11RenderTargetView *rtvs[] = { m_rtv_.Get() };
    m_context_->OMSetRenderTargets(1, rtvs, m_dsv_.Get());
    m_context_->OMSetDepthStencilState(m_ui_depth_state_.Get(), 0);
    m_context_->RSSetState(m_raster_no_cull_.Get());

    const UINT stride = sizeof(UIVertex);
    const UINT offset = 0;
    ID3D11Buffer *vb = m_ui_vb_.Get();
    ID3D11Buffer *cb[] = { m_ui_cb_.Get() };
    m_context_->IASetInputLayout(m_ui_layout_.Get());
    m_context_->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    m_context_->VSSetShader(m_ui_vs_.Get(), nullptr, 0);
    m_context_->PSSetShader(m_ui_ps_.Get(), nullptr, 0);
    m_context_->VSSetConstantBuffers(0, 1, cb);

    if (triCount > 0) {
        m_context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_context_->Draw(triCount, 0);
    }
    if (lineCount > 0) {
        m_context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        m_context_->Draw(lineCount, triCount);
    }

    m_context_->OMSetDepthStencilState(m_depth_state_.Get(), 0);
    m_context_->RSSetState(m_raster_solid_.Get());
}

bool DirectX11Renderer::createDeviceAndSwapChain(HWND hwnd)
{
    RECT rc {};
    GetClientRect(hwnd, &rc);
    m_window_width_ = std::max<uint32_t>(static_cast<uint32_t>(rc.right - rc.left), 64u);
    m_window_height_ = std::max<uint32_t>(static_cast<uint32_t>(rc.bottom - rc.top), 64u);

    DXGI_SWAP_CHAIN_DESC sd {};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = m_window_width_;
    sd.BufferDesc.Height = m_window_height_;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
    };
    D3D_FEATURE_LEVEL selected {};

    UINT flags = 0;
#ifdef _DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                               levels, static_cast<UINT>(std::size(levels)),
                                               D3D11_SDK_VERSION, &sd, m_swap_chain_.GetAddressOf(),
                                               m_device_.GetAddressOf(), &selected,
                                               m_context_.GetAddressOf());
    if (FAILED(hr) && (flags & D3D11_CREATE_DEVICE_DEBUG)) {
        // Retry without debug layer if Windows SDK Graphics Tools are absent
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
                                           levels, static_cast<UINT>(std::size(levels)),
                                           D3D11_SDK_VERSION, &sd, m_swap_chain_.GetAddressOf(),
                                           m_device_.GetAddressOf(), &selected,
                                           m_context_.GetAddressOf());
    }
    return SUCCEEDED(hr);
}

bool DirectX11Renderer::createSwapChainRenderTargets()
{
    Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;
    if (FAILED(m_swap_chain_->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf())))) {
        return false;
    }
    if (FAILED(m_device_->CreateRenderTargetView(backBuffer.Get(), nullptr, m_rtv_.GetAddressOf()))) {
        return false;
    }

    D3D11_TEXTURE2D_DESC depthDesc {};
    depthDesc.Width = m_window_width_;
    depthDesc.Height = m_window_height_;
    depthDesc.MipLevels = 1;
    depthDesc.ArraySize = 1;
    depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.Usage = D3D11_USAGE_DEFAULT;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    if (FAILED(m_device_->CreateTexture2D(&depthDesc, nullptr, m_depth_stencil_.GetAddressOf()))) {
        return false;
    }
    return SUCCEEDED(m_device_->CreateDepthStencilView(m_depth_stencil_.Get(), nullptr,
                                                       m_dsv_.GetAddressOf()));
}

bool DirectX11Renderer::createOffscreenViewportTargets(uint32_t width, uint32_t height)
{
    m_viewport_dsv_.Reset();
    m_viewport_depth_tex_.Reset();
    m_viewport_srv_.Reset();
    m_viewport_rtv_.Reset();
    m_viewport_tex_.Reset();

    m_viewport_width_ = std::max(width, 64u);
    m_viewport_height_ = std::max(height, 64u);

    D3D11_TEXTURE2D_DESC colorDesc {};
    colorDesc.Width = m_viewport_width_;
    colorDesc.Height = m_viewport_height_;
    colorDesc.MipLevels = 1;
    colorDesc.ArraySize = 1;
    colorDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    colorDesc.SampleDesc.Count = 1;
    colorDesc.Usage = D3D11_USAGE_DEFAULT;
    colorDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(m_device_->CreateTexture2D(&colorDesc, nullptr, m_viewport_tex_.GetAddressOf()))) {
        return false;
    }
    if (FAILED(m_device_->CreateRenderTargetView(m_viewport_tex_.Get(), nullptr,
                                                 m_viewport_rtv_.GetAddressOf()))) {
        return false;
    }
    if (FAILED(m_device_->CreateShaderResourceView(m_viewport_tex_.Get(), nullptr,
                                                   m_viewport_srv_.GetAddressOf()))) {
        return false;
    }

    D3D11_TEXTURE2D_DESC depthDesc {};
    depthDesc.Width = m_viewport_width_;
    depthDesc.Height = m_viewport_height_;
    depthDesc.MipLevels = 1;
    depthDesc.ArraySize = 1;
    depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.Usage = D3D11_USAGE_DEFAULT;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    if (FAILED(m_device_->CreateTexture2D(&depthDesc, nullptr, m_viewport_depth_tex_.GetAddressOf()))) {
        return false;
    }
    return SUCCEEDED(m_device_->CreateDepthStencilView(m_viewport_depth_tex_.Get(), nullptr,
                                                       m_viewport_dsv_.GetAddressOf()));
}

bool DirectX11Renderer::createShaders()
{
    Microsoft::WRL::ComPtr<ID3DBlob> vsBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> psBlob;

    if (!compileHlsl(kPbrHlslShader, "VSMain", "vs_5_0", vsBlob)) return false;
    if (!compileHlsl(kPbrHlslShader, "PSMain", "ps_5_0", psBlob)) return false;
    if (FAILED(m_device_->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(),
                                             nullptr, m_mesh_vs_.GetAddressOf()))) return false;
    if (FAILED(m_device_->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(),
                                            nullptr, m_mesh_ps_.GetAddressOf()))) return false;

    D3D11_INPUT_ELEMENT_DESC meshElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, texCoords), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TANGENT", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, tangent), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "BINORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, bitangent), D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    if (FAILED(m_device_->CreateInputLayout(meshElements, static_cast<UINT>(std::size(meshElements)),
                                            vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(),
                                            m_mesh_layout_.GetAddressOf()))) return false;

    if (!compileHlsl(kLineShader, "VSMain", "vs_5_0", vsBlob)) return false;
    if (!compileHlsl(kLineShader, "PSMain", "ps_5_0", psBlob)) return false;
    if (FAILED(m_device_->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(),
                                             nullptr, m_line_vs_.GetAddressOf()))) return false;
    if (FAILED(m_device_->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(),
                                            nullptr, m_line_ps_.GetAddressOf()))) return false;

    D3D11_INPUT_ELEMENT_DESC lineElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(LineVertex, pos), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(LineVertex, color), D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    if (FAILED(m_device_->CreateInputLayout(lineElements, static_cast<UINT>(std::size(lineElements)),
                                            vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(),
                                            m_line_layout_.GetAddressOf()))) return false;

    if (!compileHlsl(kUiShader, "VSMain", "vs_5_0", vsBlob)) return false;
    if (!compileHlsl(kUiShader, "PSMain", "ps_5_0", psBlob)) return false;
    if (FAILED(m_device_->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(),
                                             nullptr, m_ui_vs_.GetAddressOf()))) return false;
    if (FAILED(m_device_->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(),
                                            nullptr, m_ui_ps_.GetAddressOf()))) return false;

    D3D11_INPUT_ELEMENT_DESC uiElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(UIVertex, pos), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(UIVertex, color), D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    return SUCCEEDED(m_device_->CreateInputLayout(uiElements, static_cast<UINT>(std::size(uiElements)),
                                                  vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(),
                                                  m_ui_layout_.GetAddressOf()));
}

bool DirectX11Renderer::createStates()
{
    D3D11_RASTERIZER_DESC rs {};
    rs.FillMode = D3D11_FILL_SOLID;
    rs.CullMode = D3D11_CULL_BACK;
    rs.FrontCounterClockwise = TRUE;
    rs.DepthClipEnable = TRUE;
    if (FAILED(m_device_->CreateRasterizerState(&rs, m_raster_solid_.GetAddressOf()))) return false;

    rs.CullMode = D3D11_CULL_NONE;
    if (FAILED(m_device_->CreateRasterizerState(&rs, m_raster_no_cull_.GetAddressOf()))) return false;

    rs.FillMode = D3D11_FILL_WIREFRAME;
    rs.CullMode = D3D11_CULL_NONE;
    if (FAILED(m_device_->CreateRasterizerState(&rs, m_raster_wire_.GetAddressOf()))) return false;

    D3D11_DEPTH_STENCIL_DESC ds {};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    if (FAILED(m_device_->CreateDepthStencilState(&ds, m_depth_state_.GetAddressOf()))) return false;

    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    if (FAILED(m_device_->CreateDepthStencilState(&ds, m_depth_read_only_state_.GetAddressOf()))) return false;

    ds.DepthEnable = FALSE;
    if (FAILED(m_device_->CreateDepthStencilState(&ds, m_ui_depth_state_.GetAddressOf()))) return false;

    D3D11_BLEND_DESC bs {};
    bs.RenderTarget[0].BlendEnable = TRUE;
    bs.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bs.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bs.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bs.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bs.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bs.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bs.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(m_device_->CreateBlendState(&bs, m_blend_state_.GetAddressOf()))) return false;

    D3D11_SAMPLER_DESC samp {};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    samp.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    samp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    samp.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    return SUCCEEDED(m_device_->CreateSamplerState(&samp, m_linear_sampler_.GetAddressOf()));
}

bool DirectX11Renderer::createConstantBuffers()
{
    auto createCb = [&](UINT byteWidth, Microsoft::WRL::ComPtr<ID3D11Buffer> &out) -> bool
    {
        D3D11_BUFFER_DESC bd {};
        bd.ByteWidth = (byteWidth + 15u) & ~15u;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        return SUCCEEDED(m_device_->CreateBuffer(&bd, nullptr, out.GetAddressOf()));
    };

    return createCb(sizeof(SceneConstants), m_scene_cb_) &&
           createCb(sizeof(ObjectConstants), m_object_cb_) &&
           createCb(sizeof(LineConstants), m_line_cb_) &&
           createCb(sizeof(UIConstants), m_ui_cb_);
}

bool DirectX11Renderer::createFallbackTextures()
{
    const uint8_t whitePixel[4] = { 255, 255, 255, 255 };
    D3D11_TEXTURE2D_DESC desc {};
    desc.Width = 1;
    desc.Height = 1;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA data {};
    data.pSysMem = whitePixel;
    data.SysMemPitch = 4;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
    if (FAILED(m_device_->CreateTexture2D(&desc, &data, tex.GetAddressOf()))) {
        return false;
    }
    return SUCCEEDED(m_device_->CreateShaderResourceView(tex.Get(), nullptr, m_white_srv_.GetAddressOf()));
}

void DirectX11Renderer::recreateSwapChainResources()
{
    m_context_->OMSetRenderTargets(0, nullptr, nullptr);
    m_rtv_.Reset();
    m_dsv_.Reset();
    m_depth_stencil_.Reset();
    m_swap_chain_->ResizeBuffers(0, m_window_width_, m_window_height_, DXGI_FORMAT_UNKNOWN, 0);
    createSwapChainRenderTargets();
}

void DirectX11Renderer::ensureMeshResources(const std::shared_ptr<Mesh> &mesh)
{
    if (!mesh || m_mesh_resources_.count(mesh.get()) > 0) {
        return;
    }

    MeshGpuResources res {};
    res.indexCount = static_cast<uint32_t>(mesh->indices.size());

    D3D11_BUFFER_DESC vbd {};
    vbd.ByteWidth = static_cast<UINT>(mesh->vertices.size() * sizeof(Vertex));
    vbd.Usage = D3D11_USAGE_IMMUTABLE;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vInit { mesh->vertices.data(), 0, 0 };
    if (FAILED(m_device_->CreateBuffer(&vbd, &vInit, res.vertexBuffer.GetAddressOf()))) {
        return;
    }

    D3D11_BUFFER_DESC ibd {};
    ibd.ByteWidth = static_cast<UINT>(mesh->indices.size() * sizeof(uint32_t));
    ibd.Usage = D3D11_USAGE_IMMUTABLE;
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iInit { mesh->indices.data(), 0, 0 };
    if (FAILED(m_device_->CreateBuffer(&ibd, &iInit, res.indexBuffer.GetAddressOf()))) {
        return;
    }

    m_mesh_resources_[mesh.get()] = std::move(res);
}

void DirectX11Renderer::buildGrid(const RenderSettings &settings)
{
    if (m_grid_vb_ && m_last_grid_size_ == settings.gridSize &&
        m_last_grid_spacing_ == settings.gridSpacing &&
        m_last_grid_color_negative_axes_ == settings.gridColorNegativeAxes &&
        m_last_show_axis_x_ == settings.showAxisX && m_last_show_axis_y_ == settings.showAxisY &&
        m_last_show_axis_z_ == settings.showAxisZ) {
        return;
    }

    m_grid_vb_.Reset();
    std::vector<LineVertex> verts;
    const glm::vec3 gridColor(0.32f, 0.34f, 0.38f);
    const glm::vec3 axisXColor(0.95f, 0.28f, 0.28f);
    const glm::vec3 axisYColor(0.25f, 0.92f, 0.35f);
    const glm::vec3 axisZColor(0.30f, 0.55f, 1.00f);

    if (settings.showGrid) {
        const float size = settings.gridSize;
        const float spacing = std::max(settings.gridSpacing, 0.1f);
        const int halfCount = static_cast<int>(size / spacing);
        for (int i = -halfCount; i <= halfCount; ++i) {
            const float pos = static_cast<float>(i) * spacing;
            const glm::vec3 cZ = (i == 0 && settings.showAxisZ) ? axisZColor : gridColor;
            const glm::vec3 cX = (i == 0 && settings.showAxisX) ? axisXColor : gridColor;
            verts.push_back({ { pos, 0.0f, -size }, cZ });
            verts.push_back({ { pos, 0.0f, size }, cZ });
            verts.push_back({ { -size, 0.0f, pos }, cX });
            verts.push_back({ { size, 0.0f, pos }, cX });
        }
    }
    if (settings.showAxisY) {
        verts.push_back({ { 0.0f, 0.0f, 0.0f }, axisYColor });
        verts.push_back({ { 0.0f, 50.0f, 0.0f }, axisYColor });
    }

    m_grid_vertex_count_ = static_cast<uint32_t>(verts.size());
    m_last_grid_size_ = settings.gridSize;
    m_last_grid_spacing_ = settings.gridSpacing;
    m_last_grid_color_negative_axes_ = settings.gridColorNegativeAxes;
    m_last_show_axis_x_ = settings.showAxisX;
    m_last_show_axis_y_ = settings.showAxisY;
    m_last_show_axis_z_ = settings.showAxisZ;

    if (verts.empty()) {
        return;
    }

    D3D11_BUFFER_DESC bd {};
    bd.ByteWidth = static_cast<UINT>(verts.size() * sizeof(LineVertex));
    bd.Usage = D3D11_USAGE_IMMUTABLE;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA initData { verts.data(), 0, 0 };
    m_device_->CreateBuffer(&bd, &initData, m_grid_vb_.GetAddressOf());
}

void DirectX11Renderer::renderGridAndAxes(const glm::mat4 &view,
                                          const glm::mat4 &projection,
                                          const RenderSettings &settings)
{
    buildGrid(settings);
    if (!m_grid_vb_ || m_grid_vertex_count_ == 0) {
        return;
    }

    LineConstants lc {};
    lc.model = glm::transpose(glm::mat4(1.0f));
    lc.view = glm::transpose(view);
    lc.projection = glm::transpose(projection);
    lc.alpha = glm::vec4(0.45f, 0.0f, 0.0f, 0.0f);
    m_context_->UpdateSubresource(m_line_cb_.Get(), 0, nullptr, &lc, 0, 0);

    const UINT stride = sizeof(LineVertex);
    const UINT offset = 0;
    ID3D11Buffer *vb = m_grid_vb_.Get();
    ID3D11Buffer *cb[] = { m_line_cb_.Get() };

    m_context_->IASetInputLayout(m_line_layout_.Get());
    m_context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    m_context_->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    m_context_->VSSetShader(m_line_vs_.Get(), nullptr, 0);
    m_context_->PSSetShader(m_line_ps_.Get(), nullptr, 0);
    m_context_->VSSetConstantBuffers(0, 1, cb);
    m_context_->PSSetConstantBuffers(0, 1, cb);
    m_context_->Draw(m_grid_vertex_count_, 0);
}

void DirectX11Renderer::ensureUIBufferSize(uint32_t requiredBytes)
{
    if (requiredBytes <= m_ui_vb_capacity_ && m_ui_vb_) {
        return;
    }

    m_ui_vb_.Reset();
    m_ui_vb_capacity_ = std::max(requiredBytes, 65536u);
    D3D11_BUFFER_DESC bd {};
    bd.ByteWidth = m_ui_vb_capacity_;
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    m_device_->CreateBuffer(&bd, nullptr, m_ui_vb_.GetAddressOf());
}

} // namespace Metaphysics

#endif
