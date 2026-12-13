#include "Material.h"

namespace Metaphysics
{

Material::Material()
    : m_name_("Default Material")
    , m_albedo_color_(glm::vec3(0.8f))
    , m_metallic_(0.0f)
    , m_roughness_(0.5f)
    , m_ao_(1.0f)
    , m_emissive_color_(glm::vec3(0.0f))
    , m_emissive_strength_(1.0f)
    , m_normal_scale_(1.0f)
    , m_opacity_(1.0f)
    , m_alpha_cutoff_(0.5f)
    , m_double_sided_(false)
    , m_alpha_mode_(MaterialAlphaMode::Opaque)
    , m_ambient_(glm::vec3(0.2f))
    , m_diffuse_(glm::vec3(0.8f))
    , m_specular_(glm::vec3(1.0f))
    , m_shininess_(32.0f)
{
}

Material::Material(const glm::vec3 &ambient,
                   const glm::vec3 &diffuse,
                   const glm::vec3 &specular,
                   float shininess)
    : m_name_("Material")
    , m_albedo_color_(diffuse)
    , m_metallic_(0.0f)
    , m_roughness_(glm::clamp(1.0f - (shininess / 256.0f), 0.12f, 0.92f))
    , m_ao_(1.0f)
    , m_emissive_color_(glm::vec3(0.0f))
    , m_emissive_strength_(1.0f)
    , m_normal_scale_(1.0f)
    , m_opacity_(1.0f)
    , m_alpha_cutoff_(0.5f)
    , m_double_sided_(false)
    , m_alpha_mode_(MaterialAlphaMode::Opaque)
    , m_ambient_(ambient)
    , m_diffuse_(diffuse)
    , m_specular_(specular)
    , m_shininess_(shininess)
{
}

bool Material::HasAnyTexture() const
{
    return (m_albedo_map_ && m_albedo_map_->IsValid()) ||
           (m_normal_map_ && m_normal_map_->IsValid()) ||
           (m_metallic_roughness_map_ && m_metallic_roughness_map_->IsValid()) ||
           (m_metallic_map_ && m_metallic_map_->IsValid()) ||
           (m_roughness_map_ && m_roughness_map_->IsValid()) ||
           (m_ao_map_ && m_ao_map_->IsValid()) ||
           (m_emissive_map_ && m_emissive_map_->IsValid());
}

void Material::ApplyPreset(MaterialPreset preset)
{
    m_emissive_color_ = glm::vec3(0.0f);
    m_emissive_strength_ = 1.0f;

    switch (preset) {
        case MaterialPreset::Default:
            SetAlbedoColor(glm::vec3(0.8f, 0.8f, 0.8f));
            m_metallic_ = 0.0f;
            m_roughness_ = 0.5f;
            m_ao_ = 1.0f;
            break;
        case MaterialPreset::PolishedGold:
            SetAlbedoColor(glm::vec3(1.0f, 0.766f, 0.336f));
            m_metallic_ = 1.0f;
            m_roughness_ = 0.18f;
            m_ao_ = 1.0f;
            break;
        case MaterialPreset::ChromeMetal:
            SetAlbedoColor(glm::vec3(0.92f, 0.93f, 0.95f));
            m_metallic_ = 1.0f;
            m_roughness_ = 0.08f;
            m_ao_ = 1.0f;
            break;
        case MaterialPreset::BrushedSteel:
            SetAlbedoColor(glm::vec3(0.68f, 0.71f, 0.75f));
            m_metallic_ = 0.95f;
            m_roughness_ = 0.34f;
            m_ao_ = 1.0f;
            break;
        case MaterialPreset::Copper:
            SetAlbedoColor(glm::vec3(0.955f, 0.637f, 0.538f));
            m_metallic_ = 1.0f;
            m_roughness_ = 0.24f;
            m_ao_ = 1.0f;
            break;
        case MaterialPreset::MattePlastic:
            SetAlbedoColor(glm::vec3(0.22f, 0.26f, 0.32f));
            m_metallic_ = 0.0f;
            m_roughness_ = 0.48f;
            m_ao_ = 1.0f;
            break;
        case MaterialPreset::RoughConcrete:
            SetAlbedoColor(glm::vec3(0.45f, 0.45f, 0.44f));
            m_metallic_ = 0.0f;
            m_roughness_ = 0.88f;
            m_ao_ = 0.9f;
            break;
        case MaterialPreset::NeonCyan:
            SetAlbedoColor(glm::vec3(0.08f, 0.85f, 1.0f));
            m_metallic_ = 0.1f;
            m_roughness_ = 0.2f;
            m_emissive_color_ = glm::vec3(0.08f, 0.88f, 1.0f);
            m_emissive_strength_ = 4.5f;
            break;
        case MaterialPreset::NeonMagenta:
            SetAlbedoColor(glm::vec3(1.0f, 0.10f, 0.55f));
            m_metallic_ = 0.1f;
            m_roughness_ = 0.2f;
            m_emissive_color_ = glm::vec3(1.0f, 0.12f, 0.55f);
            m_emissive_strength_ = 4.5f;
            break;
    }
}

} // namespace Metaphysics
