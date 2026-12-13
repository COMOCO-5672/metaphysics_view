#pragma once

#include "../texture/Texture.h"

#include <glm/glm.hpp>
#include <memory>
#include <string>

namespace Metaphysics
{

enum class MaterialAlphaMode {
    Opaque = 0,
    Mask = 1,
    Blend = 2
};

enum class MaterialPreset {
    Default = 0,
    PolishedGold,
    ChromeMetal,
    BrushedSteel,
    Copper,
    MattePlastic,
    RoughConcrete,
    NeonCyan,
    NeonMagenta
};

class Material
{
public:
    Material();
    Material(const glm::vec3 &ambient,
             const glm::vec3 &diffuse,
             const glm::vec3 &specular,
             float shininess);

    // Identity
    const std::string &GetName() const { return m_name_; }
    void SetName(const std::string &name) { m_name_ = name; }

    // PBR parameters
    const glm::vec3 &GetAlbedoColor() const { return m_albedo_color_; }
    void SetAlbedoColor(const glm::vec3 &color)
    {
        m_albedo_color_ = color;
        m_diffuse_ = color;
    }

    float GetMetallic() const { return m_metallic_; }
    void SetMetallic(float metallic) { m_metallic_ = glm::clamp(metallic, 0.0f, 1.0f); }

    float GetRoughness() const { return m_roughness_; }
    void SetRoughness(float roughness) { m_roughness_ = glm::clamp(roughness, 0.04f, 1.0f); }

    float GetAo() const { return m_ao_; }
    void SetAo(float ao) { m_ao_ = glm::clamp(ao, 0.0f, 1.0f); }

    const glm::vec3 &GetEmissiveColor() const { return m_emissive_color_; }
    void SetEmissiveColor(const glm::vec3 &color) { m_emissive_color_ = color; }

    float GetEmissiveStrength() const { return m_emissive_strength_; }
    void SetEmissiveStrength(float strength) { m_emissive_strength_ = glm::max(strength, 0.0f); }

    float GetNormalScale() const { return m_normal_scale_; }
    void SetNormalScale(float scale) { m_normal_scale_ = glm::clamp(scale, 0.0f, 4.0f); }

    float GetOpacity() const { return m_opacity_; }
    void SetOpacity(float opacity) { m_opacity_ = glm::clamp(opacity, 0.0f, 1.0f); }

    float GetAlphaCutoff() const { return m_alpha_cutoff_; }
    void SetAlphaCutoff(float cutoff) { m_alpha_cutoff_ = glm::clamp(cutoff, 0.0f, 1.0f); }

    bool IsDoubleSided() const { return m_double_sided_; }
    void SetDoubleSided(bool doubleSided) { m_double_sided_ = doubleSided; }

    MaterialAlphaMode GetAlphaMode() const { return m_alpha_mode_; }
    void SetAlphaMode(MaterialAlphaMode mode) { m_alpha_mode_ = mode; }

    // Texture maps
    const std::shared_ptr<TextureData> &GetAlbedoMap() const { return m_albedo_map_; }
    void SetAlbedoMap(std::shared_ptr<TextureData> tex) { m_albedo_map_ = std::move(tex); }

    const std::shared_ptr<TextureData> &GetNormalMap() const { return m_normal_map_; }
    void SetNormalMap(std::shared_ptr<TextureData> tex) { m_normal_map_ = std::move(tex); }

    const std::shared_ptr<TextureData> &GetMetallicRoughnessMap() const
    {
        return m_metallic_roughness_map_;
    }
    void SetMetallicRoughnessMap(std::shared_ptr<TextureData> tex)
    {
        m_metallic_roughness_map_ = std::move(tex);
    }

    const std::shared_ptr<TextureData> &GetMetallicMap() const { return m_metallic_map_; }
    void SetMetallicMap(std::shared_ptr<TextureData> tex) { m_metallic_map_ = std::move(tex); }

    const std::shared_ptr<TextureData> &GetRoughnessMap() const { return m_roughness_map_; }
    void SetRoughnessMap(std::shared_ptr<TextureData> tex) { m_roughness_map_ = std::move(tex); }

    const std::shared_ptr<TextureData> &GetAoMap() const { return m_ao_map_; }
    void SetAoMap(std::shared_ptr<TextureData> tex) { m_ao_map_ = std::move(tex); }

    const std::shared_ptr<TextureData> &GetEmissiveMap() const { return m_emissive_map_; }
    void SetEmissiveMap(std::shared_ptr<TextureData> tex) { m_emissive_map_ = std::move(tex); }

    bool HasAnyTexture() const;

    // Legacy Phong getters/setters kept synchronized with PBR state
    const glm::vec3 &GetAmbient() const { return m_ambient_; }
    const glm::vec3 &GetDiffuse() const { return m_diffuse_; }
    const glm::vec3 &GetSpecular() const { return m_specular_; }
    float GetShininess() const { return m_shininess_; }

    void SetAmbient(const glm::vec3 &ambient) { m_ambient_ = ambient; }
    void SetDiffuse(const glm::vec3 &diffuse)
    {
        m_diffuse_ = diffuse;
        m_albedo_color_ = diffuse;
    }
    void SetSpecular(const glm::vec3 &specular) { m_specular_ = specular; }
    void SetShininess(float shininess) { m_shininess_ = glm::max(shininess, 1.0f); }

    void ApplyPreset(MaterialPreset preset);

private:
    std::string m_name_ = "Default Material";

    glm::vec3 m_albedo_color_ = glm::vec3(0.8f);
    float m_metallic_ = 0.0f;
    float m_roughness_ = 0.5f;
    float m_ao_ = 1.0f;
    glm::vec3 m_emissive_color_ = glm::vec3(0.0f);
    float m_emissive_strength_ = 1.0f;
    float m_normal_scale_ = 1.0f;
    float m_opacity_ = 1.0f;
    float m_alpha_cutoff_ = 0.5f;
    bool m_double_sided_ = false;
    MaterialAlphaMode m_alpha_mode_ = MaterialAlphaMode::Opaque;

    // Legacy Phong fields
    glm::vec3 m_ambient_ = glm::vec3(0.2f);
    glm::vec3 m_diffuse_ = glm::vec3(0.8f);
    glm::vec3 m_specular_ = glm::vec3(1.0f);
    float m_shininess_ = 32.0f;

    // CPU-side texture assets
    std::shared_ptr<TextureData> m_albedo_map_;
    std::shared_ptr<TextureData> m_normal_map_;
    std::shared_ptr<TextureData> m_metallic_roughness_map_;
    std::shared_ptr<TextureData> m_metallic_map_;
    std::shared_ptr<TextureData> m_roughness_map_;
    std::shared_ptr<TextureData> m_ao_map_;
    std::shared_ptr<TextureData> m_emissive_map_;
};

} // namespace Metaphysics
