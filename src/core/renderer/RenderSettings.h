#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace Metaphysics
{

enum class RenderMode {
    Solid = 0,
    Wireframe = 1,
    SolidWireframe = 2
};

enum class ShadingMode {
    PBR = 0,
    BlinnPhong = 1,
    Unlit = 2,
    Normals = 3,
    MetallicRoughness = 4
};

enum class LightType {
    Directional = 0,
    Point = 1,
    Spot = 2
};

enum class ToneMapMode {
    ACESFilmic = 0,
    Reinhard = 1,
    Neutral = 2
};

enum class SkyboxMode {
    ProceduralNight = 0,
    StudioGradient = 1,
    HdriEnvironment = 2,
    SolidColor = 3
};

enum class GizmoMode {
    Select = 0,
    Translate = 1,
    Rotate = 2,
    Scale = 3
};

enum class GizmoSpace {
    World = 0,
    Local = 1
};

enum class LightingPreset {
    StudioThreePoint = 0,
    CyberpunkNeon = 1,
    DaylightOutdoor = 2,
    DramaticRim = 3
};

// Kept for backward compatibility with legacy BlenderUI & existing code
struct LightSettings {
    glm::vec3 position = glm::vec3(5.0f, 8.0f, 5.0f);
    glm::vec3 color = glm::vec3(1.0f, 1.0f, 1.0f);
    float ambientStrength = 0.3f;
    float diffuseStrength = 1.0f;
    float specularStrength = 0.5f;
};

struct SceneLight {
    std::string name = "Key Light";
    LightType type = LightType::Directional;
    bool enabled = true;
    bool castShadow = false;
    glm::vec3 position = glm::vec3(4.0f, 6.0f, 4.0f);
    glm::vec3 direction = glm::vec3(-0.5f, -0.8f, -0.4f);
    glm::vec3 color = glm::vec3(1.0f, 0.96f, 0.90f);
    float intensity = 2.6f;
    float range = 18.0f;
    float innerConeDeg = 20.0f;
    float outerConeDeg = 35.0f;
};

struct EnvironmentSettings {
    SkyboxMode skyboxMode = SkyboxMode::StudioGradient;
    std::string hdriPath;
    float iblIntensity = 0.85f;
    float skyboxExposure = 1.0f;
    float skyboxBlur = 0.15f;
    float skyboxRotationDeg = 0.0f;
    glm::vec3 skyZenithColor = glm::vec3(0.08f, 0.11f, 0.17f);
    glm::vec3 skyHorizonColor = glm::vec3(0.18f, 0.21f, 0.27f);
    glm::vec3 skyGroundColor = glm::vec3(0.05f, 0.05f, 0.07f);
    bool showSkybox = true;
};

struct ShadowSettings {
    bool enabled = true;
    float bias = 0.0025f;
    float normalBias = 0.02f;
    float softness = 1.0f;
    float shadowDistance = 12.0f;
    float strength = 0.85f;
};

struct PostProcessSettings {
    ToneMapMode toneMapMode = ToneMapMode::ACESFilmic;
    float exposure = 1.15f;
    float gamma = 2.2f;
    bool bloomEnabled = true;
    float bloomThreshold = 1.05f;
    float bloomIntensity = 0.45f;
    int bloomBlurPasses = 6;
    float vignetteStrength = 0.18f;
    bool fxaaEnabled = false;
};

struct RenderStats {
    float fps = 0.0f;
    float frameTimeMs = 0.0f;
    uint32_t drawCalls = 0;
    uint32_t triangleCount = 0;
    uint32_t vertexCount = 0;
    uint32_t meshCount = 0;
    uint32_t activeLights = 0;
    uint32_t gpuTextureCount = 0;
};

struct RenderSettings {
    static constexpr size_t kMaxLights = 16;

    LightSettings light;
    std::vector<SceneLight> lights;
    EnvironmentSettings environment;
    ShadowSettings shadow;
    PostProcessSettings postProcess;

    RenderMode renderMode = RenderMode::Solid;
    ShadingMode shadingMode = ShadingMode::PBR;
    glm::vec4 clearColor = glm::vec4(0.11f, 0.12f, 0.14f, 1.0f);
    glm::vec3 wireColor = glm::vec3(1.0f, 0.55f, 0.12f);

    bool showGrid = true;
    bool showAxisX = true;
    bool showAxisY = false;
    bool showAxisZ = true;
    bool gridColorNegativeAxes = true;
    bool showSelectionOutline = true;
    bool showBoundingBox = false;
    bool showLightGizmos = false;
    bool showViewportStats = true;
    bool backfaceCulling = false;
    bool turntableEnabled = false;
    float turntableSpeedDegPerSec = 24.0f;
    float gridSize = 16.0f;
    float gridSpacing = 1.0f;

    GizmoMode gizmoMode = GizmoMode::Translate;
    GizmoSpace gizmoSpace = GizmoSpace::World;

    RenderSettings() { ApplyLightingPreset(LightingPreset::StudioThreePoint); }

    void ApplyLightingPreset(LightingPreset preset)
    {
        lights.clear();
        switch (preset) {
            case LightingPreset::StudioThreePoint:
            {
                SceneLight key;
                key.name = "Key Directional";
                key.type = LightType::Directional;
                key.castShadow = true;
                key.position = glm::vec3(4.0f, 7.0f, 5.0f);
                key.direction = glm::normalize(glm::vec3(-0.55f, -0.82f, -0.45f));
                key.color = glm::vec3(1.0f, 0.96f, 0.91f);
                key.intensity = 2.8f;

                SceneLight fill;
                fill.name = "Fill Cool";
                fill.type = LightType::Point;
                fill.position = glm::vec3(-4.5f, 3.0f, 3.0f);
                fill.color = glm::vec3(0.60f, 0.78f, 1.0f);
                fill.intensity = 18.0f;
                fill.range = 18.0f;

                SceneLight rim;
                rim.name = "Rim Warm";
                rim.type = LightType::Point;
                rim.position = glm::vec3(1.5f, 4.0f, -5.0f);
                rim.color = glm::vec3(1.0f, 0.78f, 0.58f);
                rim.intensity = 22.0f;
                rim.range = 18.0f;

                lights.push_back(key);
                lights.push_back(fill);
                lights.push_back(rim);

                environment.skyboxMode = environment.hdriPath.empty()
                                             ? SkyboxMode::StudioGradient
                                             : SkyboxMode::HdriEnvironment;
                environment.iblIntensity = 0.85f;
                postProcess.exposure = 1.15f;
                postProcess.bloomIntensity = 0.35f;
                break;
            }
            case LightingPreset::CyberpunkNeon:
            {
                SceneLight key;
                key.name = "Hero Key Soft";
                key.type = LightType::Point;
                key.position = glm::vec3(-0.85f, 1.85f, 2.25f);
                key.color = glm::vec3(1.0f, 0.88f, 0.84f);
                key.intensity = 15.0f;
                key.range = 14.0f;

                SceneLight rimCyan;
                rimCyan.name = "Neon Cyan Rim";
                rimCyan.type = LightType::Point;
                rimCyan.position = glm::vec3(1.65f, 1.95f, 0.95f);
                rimCyan.color = glm::vec3(0.12f, 0.85f, 1.0f);
                rimCyan.intensity = 12.0f;
                rimCyan.range = 13.0f;

                SceneLight topMagenta;
                topMagenta.name = "Top Sign Magenta";
                topMagenta.type = LightType::Point;
                topMagenta.position = glm::vec3(-0.95f, 2.95f, 0.35f);
                topMagenta.color = glm::vec3(1.0f, 0.14f, 0.56f);
                topMagenta.intensity = 14.0f;
                topMagenta.range = 13.0f;

                SceneLight alleyAmber;
                alleyAmber.name = "Alley Warm Amber";
                alleyAmber.type = LightType::Point;
                alleyAmber.position = glm::vec3(-3.0f, 2.3f, 2.4f);
                alleyAmber.color = glm::vec3(1.0f, 0.48f, 0.16f);
                alleyAmber.intensity = 12.0f;
                alleyAmber.range = 15.0f;

                SceneLight moonDir;
                moonDir.name = "Alley Overhead Shadow";
                moonDir.type = LightType::Directional;
                moonDir.castShadow = true;
                moonDir.position = glm::vec3(-2.0f, 5.5f, 3.0f);
                moonDir.direction = glm::normalize(glm::vec3(0.30f, -0.82f, -0.48f));
                moonDir.color = glm::vec3(0.50f, 0.62f, 1.0f);
                moonDir.intensity = 1.45f;

                lights.push_back(moonDir);
                lights.push_back(key);
                lights.push_back(rimCyan);
                lights.push_back(topMagenta);
                lights.push_back(alleyAmber);

                environment.skyboxMode = environment.hdriPath.empty()
                                             ? SkyboxMode::ProceduralNight
                                             : SkyboxMode::HdriEnvironment;
                environment.iblIntensity = 0.80f;
                postProcess.exposure = 1.25f;
                postProcess.bloomEnabled = true;
                postProcess.bloomThreshold = 1.05f;
                postProcess.bloomIntensity = 0.42f;
                break;
            }
            case LightingPreset::DaylightOutdoor:
            {
                SceneLight sun;
                sun.name = "Sun Directional";
                sun.type = LightType::Directional;
                sun.castShadow = true;
                sun.position = glm::vec3(8.0f, 12.0f, 6.0f);
                sun.direction = glm::normalize(glm::vec3(-0.6f, -0.78f, -0.35f));
                sun.color = glm::vec3(1.0f, 0.97f, 0.90f);
                sun.intensity = 3.8f;

                SceneLight skyFill;
                skyFill.name = "Sky Bounce";
                skyFill.type = LightType::Directional;
                skyFill.direction = glm::normalize(glm::vec3(0.3f, 0.9f, 0.2f));
                skyFill.color = glm::vec3(0.55f, 0.72f, 0.98f);
                skyFill.intensity = 0.7f;

                lights.push_back(sun);
                lights.push_back(skyFill);

                environment.skyZenithColor = glm::vec3(0.18f, 0.42f, 0.82f);
                environment.skyHorizonColor = glm::vec3(0.68f, 0.80f, 0.92f);
                environment.skyGroundColor = glm::vec3(0.24f, 0.22f, 0.20f);
                environment.iblIntensity = 1.1f;
                postProcess.exposure = 1.0f;
                postProcess.bloomIntensity = 0.22f;
                break;
            }
            case LightingPreset::DramaticRim:
            {
                SceneLight key;
                key.name = "Hard Key";
                key.type = LightType::Directional;
                key.castShadow = true;
                key.position = glm::vec3(3.0f, 5.0f, 2.0f);
                key.direction = glm::normalize(glm::vec3(-0.65f, -0.65f, -0.40f));
                key.color = glm::vec3(1.0f, 0.92f, 0.85f);
                key.intensity = 3.2f;

                SceneLight strongRim;
                strongRim.name = "Back Rim";
                strongRim.type = LightType::Point;
                strongRim.position = glm::vec3(-2.5f, 2.5f, -3.5f);
                strongRim.color = glm::vec3(0.28f, 0.65f, 1.0f);
                strongRim.intensity = 30.0f;
                strongRim.range = 16.0f;

                lights.push_back(key);
                lights.push_back(strongRim);

                environment.iblIntensity = 0.35f;
                postProcess.exposure = 1.10f;
                postProcess.bloomIntensity = 0.45f;
                break;
            }
        }

        if (!lights.empty()) {
            light.position = lights[0].position;
            light.color = lights[0].color;
        }
    }
};

} // namespace Metaphysics
