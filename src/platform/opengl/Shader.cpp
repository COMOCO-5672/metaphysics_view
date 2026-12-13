#include "Shader.h"

#include <fstream>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <sstream>

namespace Metaphysics
{

Shader::~Shader()
{
    if (m_program_id_ != 0) {
        glDeleteProgram(m_program_id_);
        m_program_id_ = 0;
    }
}

bool Shader::LoadFromSource(const std::string &vertexSrc, const std::string &fragmentSrc)
{
    if (m_program_id_ != 0) {
        glDeleteProgram(m_program_id_);
        m_program_id_ = 0;
        m_uniform_location_cache_.clear();
    }

    const uint32_t vertex = compileShader(GL_VERTEX_SHADER, vertexSrc);
    const uint32_t fragment = compileShader(GL_FRAGMENT_SHADER, fragmentSrc);

    if (vertex == 0 || fragment == 0) {
        if (vertex != 0) {
            glDeleteShader(vertex);
        }
        if (fragment != 0) {
            glDeleteShader(fragment);
        }
        return false;
    }

    m_program_id_ = glCreateProgram();
    glAttachShader(m_program_id_, vertex);
    glAttachShader(m_program_id_, fragment);
    glLinkProgram(m_program_id_);

    int success = 0;
    glGetProgramiv(m_program_id_, GL_LINK_STATUS, &success);
    if (!success) {
        char infoLog[1024];
        glGetProgramInfoLog(m_program_id_, sizeof(infoLog), nullptr, infoLog);
        std::cerr << "ERROR::SHADER::PROGRAM::LINKING_FAILED\n" << infoLog << std::endl;
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        glDeleteProgram(m_program_id_);
        m_program_id_ = 0;
        return false;
    }

    glDeleteShader(vertex);
    glDeleteShader(fragment);
    return true;
}

bool Shader::LoadFromFile(const std::string &vertexPath, const std::string &fragmentPath)
{
    std::string vertexCode;
    std::string fragmentCode;
    std::ifstream vShaderFile;
    std::ifstream fShaderFile;

    vShaderFile.exceptions(std::ifstream::failbit | std::ifstream::badbit);
    fShaderFile.exceptions(std::ifstream::failbit | std::ifstream::badbit);

    try {
        vShaderFile.open(vertexPath);
        fShaderFile.open(fragmentPath);
        std::stringstream vShaderStream;
        std::stringstream fShaderStream;

        vShaderStream << vShaderFile.rdbuf();
        fShaderStream << fShaderFile.rdbuf();

        vertexCode = vShaderStream.str();
        fragmentCode = fShaderStream.str();
    }
    catch (const std::ifstream::failure &e) {
        std::cerr << "ERROR::SHADER::FILE_NOT_SUCCESSFULLY_READ: " << e.what() << std::endl;
        return false;
    }

    return LoadFromSource(vertexCode, fragmentCode);
}

void Shader::Use() const
{
    glUseProgram(m_program_id_);
}

void Shader::Unbind() const
{
    glUseProgram(0);
}

uint32_t Shader::compileShader(uint32_t type, const std::string &source)
{
    const uint32_t shader = glCreateShader(type);
    const char *src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    int success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char infoLog[1024];
        glGetShaderInfoLog(shader, sizeof(infoLog), nullptr, infoLog);
        std::cerr << "ERROR::SHADER::COMPILATION_FAILED ("
                  << (type == GL_VERTEX_SHADER ? "VERTEX" : "FRAGMENT") << ")\n"
                  << infoLog << std::endl;
        glDeleteShader(shader);
        return 0;
    }

    return shader;
}

int Shader::getUniformLocation(const std::string &name)
{
    const auto it = m_uniform_location_cache_.find(name);
    if (it != m_uniform_location_cache_.end()) {
        return it->second;
    }

    const int location = glGetUniformLocation(m_program_id_, name.c_str());
    m_uniform_location_cache_[name] = location;
    return location;
}

void Shader::SetBool(const std::string &name, bool value)
{
    glUniform1i(getUniformLocation(name), value ? 1 : 0);
}

void Shader::SetInt(const std::string &name, int value)
{
    glUniform1i(getUniformLocation(name), value);
}

void Shader::SetFloat(const std::string &name, float value)
{
    glUniform1f(getUniformLocation(name), value);
}

void Shader::SetVec2(const std::string &name, const glm::vec2 &value)
{
    glUniform2fv(getUniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::SetVec3(const std::string &name, const glm::vec3 &value)
{
    glUniform3fv(getUniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::SetVec4(const std::string &name, const glm::vec4 &value)
{
    glUniform4fv(getUniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::SetMat3(const std::string &name, const glm::mat3 &value)
{
    glUniformMatrix3fv(getUniformLocation(name), 1, GL_FALSE, glm::value_ptr(value));
}

void Shader::SetMat4(const std::string &name, const glm::mat4 &value)
{
    glUniformMatrix4fv(getUniformLocation(name), 1, GL_FALSE, glm::value_ptr(value));
}

} // namespace Metaphysics
