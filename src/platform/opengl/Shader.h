#pragma once

#include <GL/glew.h>

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>

namespace Metaphysics
{

class Shader
{
public:
    Shader() = default;
    ~Shader();

    Shader(const Shader &) = delete;
    Shader &operator=(const Shader &) = delete;

    bool LoadFromSource(const std::string &vertexSrc, const std::string &fragmentSrc);
    bool LoadFromFile(const std::string &vertexPath, const std::string &fragmentPath);

    void Use() const;
    void Unbind() const;

    uint32_t GetProgramID() const { return m_program_id_; }

    void SetBool(const std::string &name, bool value);
    void SetInt(const std::string &name, int value);
    void SetFloat(const std::string &name, float value);
    void SetVec2(const std::string &name, const glm::vec2 &value);
    void SetVec3(const std::string &name, const glm::vec3 &value);
    void SetVec4(const std::string &name, const glm::vec4 &value);
    void SetMat3(const std::string &name, const glm::mat3 &value);
    void SetMat4(const std::string &name, const glm::mat4 &value);

private:
    uint32_t compileShader(uint32_t type, const std::string &source);
    int getUniformLocation(const std::string &name);

private:
    uint32_t m_program_id_ = 0;
    std::unordered_map<std::string, int> m_uniform_location_cache_;
};

} // namespace Metaphysics
