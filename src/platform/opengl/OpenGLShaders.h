#pragma once

namespace Metaphysics::OpenGLShaders
{

// ============================================================================
// PBR Cook-Torrance GGX + IBL + Multi-Light + Shadow Mapping (MRT for Bloom)
// ============================================================================
inline constexpr const char *kPbrVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;
layout (location = 3) in vec3 aTangent;
layout (location = 4) in vec3 aBitangent;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoords;
out mat3 vTBN;
out vec4 vLightSpacePos;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat3 uNormalMatrix;
uniform mat4 uLightSpaceMatrix;

void main()
{
    vec4 worldPos = uModel * vec4(aPos, 1.0);
    vWorldPos = worldPos.xyz;
    vTexCoords = aTexCoords;

    vec3 N = normalize(uNormalMatrix * aNormal);
    vec3 T = uNormalMatrix * aTangent;
    vec3 orthoT = T - dot(T, N) * N;
    if (length(orthoT) > 1e-4) {
        T = normalize(orthoT);
        vec3 B = cross(N, T);
        vec3 rawB = uNormalMatrix * aBitangent;
        if (dot(B, rawB) < 0.0) {
            B = -B;
        }
        vTBN = mat3(T, B, N);
    } else {
        vec3 up = abs(N.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        vec3 fallbackT = normalize(cross(up, N));
        vec3 fallbackB = cross(N, fallbackT);
        vTBN = mat3(fallbackT, fallbackB, N);
    }

    vNormal = N;
    vLightSpacePos = uLightSpaceMatrix * worldPos;
    gl_Position = uProjection * uView * worldPos;
}
)";

inline constexpr const char *kPbrFragmentShader = R"(
#version 330 core
layout (location = 0) out vec4 FragColor;
layout (location = 1) out vec4 BrightColor;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoords;
in mat3 vTBN;
in vec4 vLightSpacePos;

const float PI = 3.14159265359;
const int MAX_LIGHTS = 16;

// Camera & Shading
uniform vec3 uViewPos;
uniform int uShadingMode; // 0=PBR, 1=BlinnPhong, 2=Unlit, 3=Normals, 4=MetallicRoughness

// Material parameters
uniform vec3 uAlbedoColor;
uniform float uMetallic;
uniform float uRoughness;
uniform float uAo;
uniform vec3 uEmissiveColor;
uniform float uEmissiveStrength;
uniform float uNormalScale;
uniform float uOpacity;
uniform float uAlphaCutoff;
uniform int uAlphaMode; // 0=Opaque, 1=Mask, 2=Blend

// Material textures
uniform int uHasAlbedoMap;
uniform int uHasNormalMap;
uniform int uHasMetallicRoughnessMap;
uniform int uHasMetallicMap;
uniform int uHasRoughnessMap;
uniform int uHasAoMap;
uniform int uHasEmissiveMap;

uniform sampler2D uAlbedoMap;
uniform sampler2D uNormalMap;
uniform sampler2D uMetallicRoughnessMap;
uniform sampler2D uMetallicMap;
uniform sampler2D uRoughnessMap;
uniform sampler2D uAoMap;
uniform sampler2D uEmissiveMap;

// IBL & Shadow
uniform samplerCube uIrradianceMap;
uniform samplerCube uPrefilterMap;
uniform sampler2D uBrdfLut;
uniform sampler2D uShadowMap;
uniform float uIblIntensity;
uniform float uSkyboxRotationRad;
uniform int uShadowEnabled;
uniform float uShadowBias;
uniform float uShadowSoftness;
uniform float uShadowStrength;

// Multi-light uniforms
uniform int uLightCount;
uniform int uLightTypes[MAX_LIGHTS];       // 0=Dir, 1=Point, 2=Spot
uniform vec3 uLightPositions[MAX_LIGHTS];
uniform vec3 uLightDirections[MAX_LIGHTS];
uniform vec3 uLightColors[MAX_LIGHTS];
uniform float uLightIntensities[MAX_LIGHTS];
uniform float uLightRanges[MAX_LIGHTS];
uniform vec2 uLightCones[MAX_LIGHTS];      // cos(inner), cos(outer)
uniform int uShadowLightIndex;

// Post-process bloom threshold
uniform float uBloomThreshold;

vec3 rotateY(vec3 v, float rad)
{
    float c = cos(rad);
    float s = sin(rad);
    return vec3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z);
}

float distributionGGX(vec3 N, vec3 H, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;
    return a2 / max(denom, 1e-6);
}

float geometrySchlickGGX(float NdotV, float roughness)
{
    float r = (roughness + 1.0);
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 1e-6);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return geometrySchlickGGX(NdotV, roughness) * geometrySchlickGGX(NdotL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 fresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float computeShadowFactor(vec4 lightSpacePos, vec3 N, vec3 L)
{
    if (uShadowEnabled == 0) {
        return 0.0;
    }

    vec3 projCoords = lightSpacePos.xyz / lightSpacePos.w;
    projCoords = projCoords * 0.5 + 0.5;
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0) {
        return 0.0;
    }

    float currentDepth = projCoords.z;
    float bias = max(uShadowBias * (1.0 - dot(N, L)), uShadowBias * 0.25);

    float shadow = 0.0;
    vec2 texelSize = (1.0 / vec2(textureSize(uShadowMap, 0))) * max(uShadowSoftness, 0.5);
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(uShadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (currentDepth - bias > pcfDepth) ? 1.0 : 0.0;
        }
    }
    shadow /= 9.0;
    return shadow * uShadowStrength;
}

void main()
{
    // Sample base color & alpha
    vec4 albedoSample = (uHasAlbedoMap != 0) ? texture(uAlbedoMap, vTexCoords) : vec4(1.0);
    vec3 albedo = albedoSample.rgb * uAlbedoColor;
    float alpha = albedoSample.a * uOpacity;

    if (uAlphaMode == 1 && alpha < uAlphaCutoff) {
        discard;
    }
    if (uAlphaMode == 2 && alpha < 0.02) {
        discard;
    }

    // Normal mapping
    vec3 N = normalize(vNormal);
    if (uHasNormalMap != 0) {
        vec3 tangentNormal = texture(uNormalMap, vTexCoords).xyz * 2.0 - 1.0;
        tangentNormal.xy *= uNormalScale;
        N = normalize(vTBN * tangentNormal);
    }
    if (!gl_FrontFacing) {
        N = -N;
    }

    // Metallic / Roughness / AO
    float metallic = uMetallic;
    float roughness = uRoughness;
    float ao = uAo;

    if (uHasMetallicRoughnessMap != 0) {
        vec3 mr = texture(uMetallicRoughnessMap, vTexCoords).rgb;
        roughness *= mr.g;
        metallic *= mr.b;
    } else {
        if (uHasMetallicMap != 0) {
            metallic *= texture(uMetallicMap, vTexCoords).r;
        }
        if (uHasRoughnessMap != 0) {
            roughness *= texture(uRoughnessMap, vTexCoords).r;
        }
    }
    if (uHasAoMap != 0) {
        ao *= texture(uAoMap, vTexCoords).r;
    }

    metallic = clamp(metallic, 0.0, 1.0);
    roughness = clamp(roughness, 0.04, 1.0);

    // Emissive
    vec3 emissive = uEmissiveColor * uEmissiveStrength;
    if (uHasEmissiveMap != 0) {
        vec3 emTex = texture(uEmissiveMap, vTexCoords).rgb;
        vec3 emScale = (length(uEmissiveColor) > 1e-4) ? uEmissiveColor : vec3(1.0);
        emissive = emTex * emScale * uEmissiveStrength;
    }

    // Debug shading modes
    if (uShadingMode == 2) {
        vec3 unlit = albedo + emissive;
        FragColor = vec4(unlit, (uAlphaMode == 2) ? alpha : 1.0);
        BrightColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    if (uShadingMode == 3) {
        FragColor = vec4(N * 0.5 + 0.5, 1.0);
        BrightColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    if (uShadingMode == 4) {
        FragColor = vec4(ao, roughness, metallic, 1.0);
        BrightColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    vec3 V = normalize(uViewPos - vWorldPos);
    vec3 color = vec3(0.0);

    if (uShadingMode == 1) {
        // Blinn-Phong mode
        vec3 ambient = 0.25 * albedo * ao;
        vec3 lit = vec3(0.0);
        float shininess = mix(128.0, 8.0, roughness);
        for (int i = 0; i < uLightCount && i < MAX_LIGHTS; ++i) {
            vec3 L;
            float attenuation = 1.0;
            if (uLightTypes[i] == 0) {
                L = normalize(-uLightDirections[i]);
            } else {
                vec3 toLight = uLightPositions[i] - vWorldPos;
                float dist = length(toLight);
                L = toLight / max(dist, 1e-4);
                float rangeFactor = clamp(1.0 - pow(dist / max(uLightRanges[i], 0.1), 4.0), 0.0, 1.0);
                attenuation = (rangeFactor * rangeFactor) / (dist * dist + 1.0);
            }
            float shadow = (i == uShadowLightIndex) ? computeShadowFactor(vLightSpacePos, N, L) : 0.0;
            float diff = max(dot(N, L), 0.0);
            vec3 H = normalize(L + V);
            float spec = pow(max(dot(N, H), 0.0), shininess);
            vec3 radiance = uLightColors[i] * uLightIntensities[i] * attenuation;
            lit += (1.0 - shadow) * (diff * albedo + spec * mix(vec3(0.25), albedo, metallic)) * radiance;
        }
        color = ambient + lit + emissive;
    } else {
        // Cook-Torrance GGX PBR + IBL
        vec3 F0 = mix(vec3(0.04), albedo, metallic);
        vec3 Lo = vec3(0.0);

        for (int i = 0; i < uLightCount && i < MAX_LIGHTS; ++i) {
            vec3 L;
            float attenuation = 1.0;

            if (uLightTypes[i] == 0) {
                L = normalize(-uLightDirections[i]);
            } else {
                vec3 toLight = uLightPositions[i] - vWorldPos;
                float dist = length(toLight);
                L = toLight / max(dist, 1e-4);
                float ratio = dist / max(uLightRanges[i], 0.1);
                float window = clamp(1.0 - ratio * ratio * ratio * ratio, 0.0, 1.0);
                attenuation = (window * window) / (dist * dist + 1.0);

                if (uLightTypes[i] == 2) {
                    float theta = dot(L, normalize(-uLightDirections[i]));
                    float epsilon = max(uLightCones[i].x - uLightCones[i].y, 0.001);
                    float spot = clamp((theta - uLightCones[i].y) / epsilon, 0.0, 1.0);
                    attenuation *= spot;
                }
            }

            vec3 H = normalize(V + L);
            vec3 radiance = uLightColors[i] * uLightIntensities[i] * attenuation;

            float NDF = distributionGGX(N, H, roughness);
            float G = geometrySmith(N, V, L, roughness);
            vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

            vec3 numerator = NDF * G * F;
            float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
            vec3 specular = numerator / denominator;

            vec3 kS = F;
            vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);
            float NdotL = max(dot(N, L), 0.0);

            float shadow = (i == uShadowLightIndex) ? computeShadowFactor(vLightSpacePos, N, L) : 0.0;
            Lo += (1.0 - shadow) * (kD * albedo / PI + specular) * radiance * NdotL;
        }

        // Image-Based Lighting (Diffuse Irradiance + Specular Prefilter + BRDF LUT)
        float NdotV = max(dot(N, V), 0.0);
        vec3 F = fresnelSchlickRoughness(NdotV, F0, roughness);
        vec3 kS = F;
        vec3 kD = (1.0 - kS) * (1.0 - metallic);

        vec3 envN = rotateY(N, uSkyboxRotationRad);
        vec3 R = rotateY(reflect(-V, N), uSkyboxRotationRad);

        vec3 irradiance = texture(uIrradianceMap, envN).rgb;
        vec3 diffuseIBL = irradiance * albedo;

        const float MAX_REFLECTION_LOD = 4.0;
        vec3 prefilteredColor = textureLod(uPrefilterMap, R, roughness * MAX_REFLECTION_LOD).rgb;
        vec2 brdf = texture(uBrdfLut, vec2(NdotV, roughness)).rg;
        vec3 specularIBL = prefilteredColor * (F * brdf.x + brdf.y);

        vec3 ambient = (kD * diffuseIBL + specularIBL) * ao * uIblIntensity;
        color = ambient + Lo + emissive;
    }

    FragColor = vec4(color, (uAlphaMode == 2) ? alpha : 1.0);

    // Bright-pass output for Bloom
    float brightness = dot(color, vec3(0.2126, 0.7152, 0.0722));
    if (brightness > uBloomThreshold) {
        BrightColor = vec4(color - vec3(uBloomThreshold * 0.5), 1.0);
    } else {
        BrightColor = vec4(0.0, 0.0, 0.0, 1.0);
    }
}
)";

// ============================================================================
// Shadow Depth Pass
// ============================================================================
inline constexpr const char *kShadowVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;

uniform mat4 uLightSpaceMatrix;
uniform mat4 uModel;

void main()
{
    gl_Position = uLightSpaceMatrix * uModel * vec4(aPos, 1.0);
}
)";

inline constexpr const char *kShadowFragmentShader = R"(
#version 330 core
void main() {}
)";

// ============================================================================
// IBL Cubemap Generation Shaders (Equirectangular / Procedural / Irradiance / Prefilter / BRDF)
// ============================================================================
inline constexpr const char *kCubemapVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
out vec3 vLocalPos;

uniform mat4 uProjection;
uniform mat4 uView;

void main()
{
    vLocalPos = aPos;
    gl_Position = uProjection * uView * vec4(aPos, 1.0);
}
)";

inline constexpr const char *kEquirectToCubemapFragmentShader = R"(
#version 330 core
out vec4 FragColor;
in vec3 vLocalPos;

uniform sampler2D uEquirectangularMap;

const vec2 invAtan = vec2(0.1591, 0.3183);

vec2 sampleSphericalMap(vec3 v)
{
    vec2 uv = vec2(atan(v.z, v.x), asin(clamp(v.y, -1.0, 1.0)));
    uv *= invAtan;
    uv += 0.5;
    return uv;
}

void main()
{
    vec2 uv = sampleSphericalMap(normalize(vLocalPos));
    vec3 color = texture(uEquirectangularMap, uv).rgb;
    color = clamp(color, vec3(0.0), vec3(32.0));
    FragColor = vec4(color, 1.0);
}
)";

inline constexpr const char *kProceduralSkyToCubemapFragmentShader = R"(
#version 330 core
out vec4 FragColor;
in vec3 vLocalPos;

uniform vec3 uZenithColor;
uniform vec3 uHorizonColor;
uniform vec3 uGroundColor;
uniform int uStyle; // 0 = night cyberpunk, 1 = studio softbox

void main()
{
    vec3 dir = normalize(vLocalPos);
    float y = dir.y;
    vec3 col;
    if (y >= 0.0) {
        col = mix(uHorizonColor, uZenithColor, pow(y, 0.55));
    } else {
        col = mix(uHorizonColor * 0.65, uGroundColor, pow(-y, 0.45));
    }

    if (uStyle == 1) {
        // Overhead studio softbox highlights for crisp metallic reflections
        float topBox = smoothstep(0.65, 0.92, y);
        float rimLeft = smoothstep(0.75, 0.96, dot(dir, normalize(vec3(-0.7, 0.45, 0.5))));
        float rimRight = smoothstep(0.78, 0.97, dot(dir, normalize(vec3(0.8, 0.35, -0.45))));
        col += vec3(1.8, 1.85, 2.0) * topBox;
        col += vec3(0.9, 1.25, 1.7) * rimLeft;
        col += vec3(1.6, 1.1, 0.85) * rimRight;
    } else {
        // Cyberpunk neon reflections
        float cyanGlow = smoothstep(0.65, 0.96, dot(dir, normalize(vec3(0.75, 0.25, 0.55))));
        float magentaGlow = smoothstep(0.65, 0.96, dot(dir, normalize(vec3(-0.75, 0.35, 0.45))));
        float warmGlow = smoothstep(0.72, 0.96, dot(dir, normalize(vec3(-0.3, 0.15, -0.9))));
        col += vec3(0.15, 1.6, 2.1) * cyanGlow;
        col += vec3(2.1, 0.22, 1.15) * magentaGlow;
        col += vec3(1.5, 0.72, 0.25) * warmGlow;
    }

    FragColor = vec4(col, 1.0);
}
)";

inline constexpr const char *kIrradianceFragmentShader = R"(
#version 330 core
out vec4 FragColor;
in vec3 vLocalPos;

uniform samplerCube uEnvironmentMap;
const float PI = 3.14159265359;

void main()
{
    vec3 N = normalize(vLocalPos);
    vec3 irradiance = vec3(0.0);

    vec3 up = abs(N.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 right = normalize(cross(up, N));
    up = normalize(cross(N, right));

    float sampleDelta = 0.05;
    float nrSamples = 0.0;
    for (float phi = 0.0; phi < 2.0 * PI; phi += sampleDelta) {
        for (float theta = 0.0; theta < 0.5 * PI; theta += sampleDelta) {
            vec3 tangentSample = vec3(sin(theta) * cos(phi), sin(theta) * sin(phi), cos(theta));
            vec3 sampleVec = tangentSample.x * right + tangentSample.y * up + tangentSample.z * N;
            irradiance += texture(uEnvironmentMap, sampleVec).rgb * cos(theta) * sin(theta);
            nrSamples += 1.0;
        }
    }
    irradiance = PI * irradiance * (1.0 / max(nrSamples, 1.0));
    FragColor = vec4(irradiance, 1.0);
}
)";

inline constexpr const char *kPrefilterFragmentShader = R"(
#version 330 core
out vec4 FragColor;
in vec3 vLocalPos;

uniform samplerCube uEnvironmentMap;
uniform float uRoughness;

const float PI = 3.14159265359;

float radicalInverseVdC(uint bits)
{
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}

vec2 hammersley(uint i, uint N)
{
    return vec2(float(i) / float(N), radicalInverseVdC(i));
}

vec3 importanceSampleGGX(vec2 Xi, vec3 N, float roughness)
{
    float a = roughness * roughness;
    float phi = 2.0 * PI * Xi.x;
    float cosTheta = sqrt((1.0 - Xi.y) / (1.0 + (a * a - 1.0) * Xi.y));
    float sinTheta = sqrt(max(1.0 - cosTheta * cosTheta, 0.0));

    vec3 H = vec3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta);
    vec3 up = abs(N.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, N));
    vec3 bitangent = cross(N, tangent);
    return normalize(tangent * H.x + bitangent * H.y + N * H.z);
}

void main()
{
    vec3 N = normalize(vLocalPos);
    vec3 R = N;
    vec3 V = R;

    const uint SAMPLE_COUNT = 256u;
    vec3 prefilteredColor = vec3(0.0);
    float totalWeight = 0.0;

    for (uint i = 0u; i < SAMPLE_COUNT; ++i) {
        vec2 Xi = hammersley(i, SAMPLE_COUNT);
        vec3 H = importanceSampleGGX(Xi, N, uRoughness);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);

        float NdotL = max(dot(N, L), 0.0);
        if (NdotL > 0.0) {
            prefilteredColor += texture(uEnvironmentMap, L).rgb * NdotL;
            totalWeight += NdotL;
        }
    }

    prefilteredColor /= max(totalWeight, 1e-4);
    FragColor = vec4(prefilteredColor, 1.0);
}
)";

inline constexpr const char *kScreenQuadVertexShader = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoords;

out vec2 vTexCoords;

void main()
{
    vTexCoords = aTexCoords;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

inline constexpr const char *kBrdfLutFragmentShader = R"(
#version 330 core
out vec2 FragColor;
in vec2 vTexCoords;

const float PI = 3.14159265359;

float radicalInverseVdC(uint bits)
{
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}

vec2 hammersley(uint i, uint N)
{
    return vec2(float(i) / float(N), radicalInverseVdC(i));
}

vec3 importanceSampleGGX(vec2 Xi, vec3 N, float roughness)
{
    float a = roughness * roughness;
    float phi = 2.0 * PI * Xi.x;
    float cosTheta = sqrt((1.0 - Xi.y) / (1.0 + (a * a - 1.0) * Xi.y));
    float sinTheta = sqrt(max(1.0 - cosTheta * cosTheta, 0.0));

    vec3 H = vec3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta);
    vec3 up = abs(N.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, N));
    vec3 bitangent = cross(N, tangent);
    return normalize(tangent * H.x + bitangent * H.y + N * H.z);
}

float geometrySchlickGGX(float NdotV, float roughness)
{
    float k = (roughness * roughness) / 2.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 1e-6);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    return geometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           geometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

void main()
{
    float NdotV = max(vTexCoords.x, 0.001);
    float roughness = max(vTexCoords.y, 0.001);

    vec3 V = vec3(sqrt(max(1.0 - NdotV * NdotV, 0.0)), 0.0, NdotV);
    float A = 0.0;
    float B = 0.0;
    vec3 N = vec3(0.0, 0.0, 1.0);

    const uint SAMPLE_COUNT = 256u;
    for (uint i = 0u; i < SAMPLE_COUNT; ++i) {
        vec2 Xi = hammersley(i, SAMPLE_COUNT);
        vec3 H = importanceSampleGGX(Xi, N, roughness);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);

        float NdotL = max(L.z, 0.0);
        float NdotH = max(H.z, 0.0);
        float VdotH = max(dot(V, H), 0.0);

        if (NdotL > 0.0) {
            float G = geometrySmith(N, V, L, roughness);
            float GVis = (G * VdotH) / max(NdotH * NdotV, 1e-5);
            float Fc = pow(1.0 - VdotH, 5.0);
            A += (1.0 - Fc) * GVis;
            B += Fc * GVis;
        }
    }

    FragColor = vec2(A, B) / float(SAMPLE_COUNT);
}
)";

// ============================================================================
// Skybox Shader
// ============================================================================
inline constexpr const char *kSkyboxVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
out vec3 vTexCoords;

uniform mat4 uProjection;
uniform mat4 uView;

void main()
{
    vTexCoords = aPos;
    mat4 rotView = mat4(mat3(uView));
    vec4 clipPos = uProjection * rotView * vec4(aPos, 1.0);
    gl_Position = clipPos.xyww;
}
)";

inline constexpr const char *kSkyboxFragmentShader = R"(
#version 330 core
layout (location = 0) out vec4 FragColor;
layout (location = 1) out vec4 BrightColor;

in vec3 vTexCoords;

uniform samplerCube uEnvironmentMap;
uniform float uExposure;
uniform float uBlurLod;
uniform float uRotationRad;

vec3 rotateY(vec3 v, float rad)
{
    float c = cos(rad);
    float s = sin(rad);
    return vec3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z);
}

void main()
{
    vec3 dir = rotateY(normalize(vTexCoords), uRotationRad);
    vec3 envColor = textureLod(uEnvironmentMap, dir, uBlurLod * 4.0).rgb * uExposure;
    FragColor = vec4(envColor, 1.0);
    BrightColor = vec4(0.0, 0.0, 0.0, 1.0);
}
)";

// ============================================================================
// Bloom Blur & Post-Processing Composite (ACES / Reinhard / Neutral + Vignette)
// ============================================================================
inline constexpr const char *kBlurFragmentShader = R"(
#version 330 core
out vec4 FragColor;
in vec2 vTexCoords;

uniform sampler2D uImage;
uniform int uHorizontal;

const float weights[5] = float[](0.2270270270, 0.1945945946, 0.1216216216, 0.0540540541, 0.0162162162);

void main()
{
    vec2 texOffset = 1.0 / vec2(textureSize(uImage, 0));
    vec3 result = texture(uImage, vTexCoords).rgb * weights[0];
    if (uHorizontal != 0) {
        for (int i = 1; i < 5; ++i) {
            result += texture(uImage, vTexCoords + vec2(texOffset.x * float(i), 0.0)).rgb * weights[i];
            result += texture(uImage, vTexCoords - vec2(texOffset.x * float(i), 0.0)).rgb * weights[i];
        }
    } else {
        for (int i = 1; i < 5; ++i) {
            result += texture(uImage, vTexCoords + vec2(0.0, texOffset.y * float(i))).rgb * weights[i];
            result += texture(uImage, vTexCoords - vec2(0.0, texOffset.y * float(i))).rgb * weights[i];
        }
    }
    FragColor = vec4(result, 1.0);
}
)";

inline constexpr const char *kPostProcessFragmentShader = R"(
#version 330 core
out vec4 FragColor;
in vec2 vTexCoords;

uniform sampler2D uSceneTexture;
uniform sampler2D uBloomTexture;
uniform int uBloomEnabled;
uniform float uBloomIntensity;
uniform float uExposure;
uniform float uGamma;
uniform int uToneMapMode; // 0=ACES, 1=Reinhard, 2=Neutral
uniform float uVignetteStrength;

vec3 toneMapACES(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 toneMapReinhard(vec3 x)
{
    return x / (x + vec3(1.0));
}

void main()
{
    vec3 hdrColor = texture(uSceneTexture, vTexCoords).rgb;
    if (uBloomEnabled != 0) {
        hdrColor += texture(uBloomTexture, vTexCoords).rgb * uBloomIntensity;
    }

    hdrColor *= uExposure;

    vec3 mapped;
    if (uToneMapMode == 0) {
        mapped = toneMapACES(hdrColor);
    } else if (uToneMapMode == 1) {
        mapped = toneMapReinhard(hdrColor);
    } else {
        mapped = clamp(hdrColor, 0.0, 1.0);
    }

    // Subtle cinematic vignette
    if (uVignetteStrength > 0.001) {
        vec2 centered = vTexCoords * 2.0 - 1.0;
        float dist2 = dot(centered, centered);
        float vignette = clamp(1.0 - dist2 * uVignetteStrength * 0.45, 0.0, 1.0);
        mapped *= vignette;
    }

    mapped = pow(max(mapped, vec3(0.0)), vec3(1.0 / max(uGamma, 0.1)));
    FragColor = vec4(mapped, 1.0);
}
)";

// ============================================================================
// Utility Line / Wireframe / UI Shaders
// ============================================================================
inline constexpr const char *kLineVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aColor;

out vec3 vColor;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;

void main()
{
    vColor = aColor;
    gl_Position = uProjection * uView * uModel * vec4(aPos, 1.0);
}
)";

inline constexpr const char *kLineFragmentShader = R"(
#version 330 core
layout (location = 0) out vec4 FragColor;
layout (location = 1) out vec4 BrightColor;

in vec3 vColor;
uniform float uAlpha;

void main()
{
    FragColor = vec4(vColor, uAlpha);
    BrightColor = vec4(0.0, 0.0, 0.0, 1.0);
}
)";

inline constexpr const char *kWireframeVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;

void main()
{
    gl_Position = uProjection * uView * uModel * vec4(aPos, 1.0);
}
)";

inline constexpr const char *kWireframeFragmentShader = R"(
#version 330 core
layout (location = 0) out vec4 FragColor;
layout (location = 1) out vec4 BrightColor;

uniform vec3 uWireframeColor;

void main()
{
    FragColor = vec4(uWireframeColor, 1.0);
    BrightColor = vec4(0.0, 0.0, 0.0, 1.0);
}
)";

inline constexpr const char *kUiVertexShader = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec4 aColor;

out vec4 vColor;
uniform mat4 uProjection;

void main()
{
    vColor = aColor;
    gl_Position = uProjection * vec4(aPos, 0.0, 1.0);
}
)";

inline constexpr const char *kUiFragmentShader = R"(
#version 330 core
in vec4 vColor;
out vec4 FragColor;

void main()
{
    FragColor = vColor;
}
)";

} // namespace Metaphysics::OpenGLShaders
