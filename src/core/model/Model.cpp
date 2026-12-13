#include "Model.h"

#include <algorithm>
#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <unordered_map>

namespace Metaphysics
{

namespace
{

constexpr float kPi = 3.14159265358979323846f;

glm::mat4 toGlmMat4(const aiMatrix4x4 &m)
{
    glm::mat4 result;
    result[0][0] = m.a1;
    result[1][0] = m.a2;
    result[2][0] = m.a3;
    result[3][0] = m.a4;
    result[0][1] = m.b1;
    result[1][1] = m.b2;
    result[2][1] = m.b3;
    result[3][1] = m.b4;
    result[0][2] = m.c1;
    result[1][2] = m.c2;
    result[2][2] = m.c3;
    result[3][2] = m.c4;
    result[0][3] = m.d1;
    result[1][3] = m.d2;
    result[2][3] = m.d3;
    result[3][3] = m.d4;
    return result;
}

void collectNodeWorldTransforms(const aiNode *node,
                                const glm::mat4 &parentTransform,
                                std::unordered_map<std::string, glm::mat4> &outMap)
{
    if (!node) {
        return;
    }
    const glm::mat4 worldTransform = parentTransform * toGlmMat4(node->mTransformation);
    if (node->mName.length > 0) {
        outMap[node->mName.C_Str()] = worldTransform;
    }
    for (unsigned int i = 0; i < node->mNumChildren; ++i) {
        collectNodeWorldTransforms(node->mChildren[i], worldTransform, outMap);
    }
}

void computeTangentsFallback(std::vector<Vertex> &vertices, const std::vector<uint32_t> &indices)
{
    for (auto &v : vertices) {
        v.tangent = glm::vec3(0.0f);
        v.bitangent = glm::vec3(0.0f);
    }

    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        Vertex &v0 = vertices[indices[i]];
        Vertex &v1 = vertices[indices[i + 1]];
        Vertex &v2 = vertices[indices[i + 2]];

        const glm::vec3 edge1 = v1.position - v0.position;
        const glm::vec3 edge2 = v2.position - v0.position;
        const glm::vec2 dUV1 = v1.texCoords - v0.texCoords;
        const glm::vec2 dUV2 = v2.texCoords - v0.texCoords;

        const float det = dUV1.x * dUV2.y - dUV2.x * dUV1.y;
        if (std::abs(det) < 1e-7f) {
            continue;
        }
        const float f = 1.0f / det;
        const glm::vec3 tangent = f * (dUV2.y * edge1 - dUV1.y * edge2);
        const glm::vec3 bitangent = f * (-dUV2.x * edge1 + dUV1.x * edge2);

        v0.tangent += tangent;
        v1.tangent += tangent;
        v2.tangent += tangent;
        v0.bitangent += bitangent;
        v1.bitangent += bitangent;
        v2.bitangent += bitangent;
    }

    for (auto &v : vertices) {
        if (glm::length(v.tangent) > 1e-5f) {
            v.tangent = glm::normalize(v.tangent - v.normal * glm::dot(v.normal, v.tangent));
            v.bitangent = glm::normalize(glm::cross(v.normal, v.tangent));
        }
        else {
            const glm::vec3 up =
                std::abs(v.normal.y) < 0.99f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            v.tangent = glm::normalize(glm::cross(up, v.normal));
            v.bitangent = glm::normalize(glm::cross(v.normal, v.tangent));
        }
    }
}

// Blender 5.x glTF exporter may emit `"texCoord": -1` for non-UV mapped textures,
// which violates the glTF 2.0 unsigned integer requirement and makes Assimp reject the file.
// Replacing `-1` with ` 0` preserves exact JSON byte length and GLB chunk alignment.
bool sanitizeGltfJsonInPlace(char *jsonBegin, size_t jsonSize)
{
    if (!jsonBegin || jsonSize < 14) {
        return false;
    }
    bool patched = false;
    const char *key = "\"texCoord\"";
    const size_t keyLen = 10;
    size_t pos = 0;
    while (pos + keyLen < jsonSize) {
        char *found = std::search(jsonBegin + pos, jsonBegin + jsonSize, key, key + keyLen);
        if (found == jsonBegin + jsonSize) {
            break;
        }
        size_t idx = static_cast<size_t>(found - jsonBegin) + keyLen;
        while (idx < jsonSize &&
               (jsonBegin[idx] == ' ' || jsonBegin[idx] == '\t' || jsonBegin[idx] == ':' ||
                jsonBegin[idx] == '\r' || jsonBegin[idx] == '\n')) {
            ++idx;
        }
        if (idx + 1 < jsonSize && jsonBegin[idx] == '-' && jsonBegin[idx + 1] == '1') {
            jsonBegin[idx] = ' ';
            jsonBegin[idx + 1] = '0';
            patched = true;
        }
        pos = idx + 1;
    }
    return patched;
}

bool readAndSanitizeGlbIfNeeded(const std::string &path, std::vector<uint8_t> &outBytes)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return false;
    }
    const std::streamsize fileSize = file.tellg();
    if (fileSize < 20) {
        return false;
    }
    file.seekg(0, std::ios::beg);
    outBytes.resize(static_cast<size_t>(fileSize));
    if (!file.read(reinterpret_cast<char *>(outBytes.data()), fileSize)) {
        return false;
    }

    // Check GLB magic "glTF"
    if (std::memcmp(outBytes.data(), "glTF", 4) == 0) {
        uint32_t jsonChunkLen = 0;
        std::memcpy(&jsonChunkLen, outBytes.data() + 12, sizeof(uint32_t));
        if (20u + jsonChunkLen <= outBytes.size()) {
            return sanitizeGltfJsonInPlace(reinterpret_cast<char *>(outBytes.data() + 20),
                                           jsonChunkLen);
        }
        return false;
    }

    // Plain .gltf JSON
    return sanitizeGltfJsonInPlace(reinterpret_cast<char *>(outBytes.data()), outBytes.size());
}

} // namespace

bool Model::LoadFromFile(const std::string &path, const ModelProgressCallback &progressCallback)
{
    namespace fs = std::filesystem;

    if (progressCallback) {
        progressCallback(0.05f, "Parsing 3D scene with Assimp...");
    }

    Assimp::Importer importer;
    const unsigned int flags = aiProcess_Triangulate | aiProcess_GenSmoothNormals |
                               aiProcess_FlipUVs | aiProcess_CalcTangentSpace |
                               aiProcess_JoinIdenticalVertices | aiProcess_ImproveCacheLocality;
    const aiScene *scene = importer.ReadFile(path, flags);

    std::vector<uint8_t> sanitizedBuffer;
    if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !scene->mRootNode) {
        std::string ext = fs::path(path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if ((ext == ".glb" || ext == ".gltf") && readAndSanitizeGlbIfNeeded(path, sanitizedBuffer)) {
            std::cout << "Model: sanitized non-standard glTF texCoord indices, retrying load..."
                      << std::endl;
            const char *hint = (ext == ".glb") ? "glb" : "gltf";
            scene = importer.ReadFileFromMemory(sanitizedBuffer.data(), sanitizedBuffer.size(),
                                                flags, hint);
        }
    }

    if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !scene->mRootNode) {
        std::cerr << "ERROR::ASSIMP::" << importer.GetErrorString() << std::endl;
        return false;
    }

    m_meshes_.clear();
    m_embedded_lights_.clear();
    m_embedded_cameras_.clear();

    m_path_ = path;
    const fs::path filePath(path);
    m_directory_ = filePath.has_parent_path() ? filePath.parent_path().string() : std::string();
    m_name_ = filePath.stem().empty() ? "Unnamed Model" : filePath.stem().string();

    if (progressCallback) {
        progressCallback(0.20f, "Loading meshes and PBR textures...");
    }

    size_t processedMeshes = 0;
    const size_t totalMeshes = std::max<size_t>(scene->mNumMeshes, 1u);
    processNode(scene->mRootNode, scene, glm::mat4(1.0f), totalMeshes, processedMeshes, progressCallback);

    extractEmbeddedLights(scene);
    extractEmbeddedCameras(scene);

    if (progressCallback) {
        progressCallback(1.0f, "Model ready");
    }

    return !m_meshes_.empty();
}

void Model::processNode(const void *nodePtr,
                        const void *scenePtr,
                        const glm::mat4 &parentTransform,
                        size_t totalMeshes,
                        size_t &processedMeshes,
                        const ModelProgressCallback &progressCallback)
{
    const aiNode *node = static_cast<const aiNode *>(nodePtr);
    const aiScene *scene = static_cast<const aiScene *>(scenePtr);
    if (!node || !scene) {
        return;
    }

    const glm::mat4 currentTransform = parentTransform * toGlmMat4(node->mTransformation);
    const std::string nodeName = node->mName.length > 0 ? node->mName.C_Str() : "Node";

    for (unsigned int i = 0; i < node->mNumMeshes; ++i) {
        const aiMesh *mesh = scene->mMeshes[node->mMeshes[i]];
        auto builtMesh = processMesh(mesh, scene, currentTransform, nodeName);
        if (builtMesh) {
            m_meshes_.push_back(std::move(builtMesh));
        }
        ++processedMeshes;
        if (progressCallback) {
            const float ratio =
                0.20f + 0.78f * (static_cast<float>(processedMeshes) / static_cast<float>(totalMeshes));
            progressCallback(std::min(ratio, 0.98f), "Processing: " + nodeName);
        }
    }

    for (unsigned int i = 0; i < node->mNumChildren; ++i) {
        processNode(node->mChildren[i],
                    scenePtr,
                    currentTransform,
                    totalMeshes,
                    processedMeshes,
                    progressCallback);
    }
}

std::shared_ptr<Mesh> Model::processMesh(const void *meshPtr,
                                         const void *scenePtr,
                                         const glm::mat4 &nodeTransform,
                                         const std::string &nodeName)
{
    const aiMesh *mesh = static_cast<const aiMesh *>(meshPtr);
    const aiScene *scene = static_cast<const aiScene *>(scenePtr);
    if (!mesh || !scene) {
        return nullptr;
    }

    auto resultMesh = std::make_shared<Mesh>();
    resultMesh->name = mesh->mName.length > 0 ? mesh->mName.C_Str() : nodeName;
    resultMesh->localTransform = nodeTransform;
    resultMesh->vertices.reserve(mesh->mNumVertices);

    const bool hasTangents = mesh->HasTangentsAndBitangents();

    for (unsigned int i = 0; i < mesh->mNumVertices; ++i) {
        Vertex vertex;
        vertex.position = glm::vec3(mesh->mVertices[i].x, mesh->mVertices[i].y, mesh->mVertices[i].z);

        if (mesh->HasNormals()) {
            vertex.normal = glm::normalize(
                glm::vec3(mesh->mNormals[i].x, mesh->mNormals[i].y, mesh->mNormals[i].z));
        }
        else {
            vertex.normal = glm::vec3(0.0f, 1.0f, 0.0f);
        }

        if (mesh->mTextureCoords[0]) {
            vertex.texCoords = glm::vec2(mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y);
        }
        else {
            vertex.texCoords = glm::vec2(0.0f);
        }

        if (hasTangents) {
            vertex.tangent = glm::vec3(mesh->mTangents[i].x, mesh->mTangents[i].y, mesh->mTangents[i].z);
            vertex.bitangent =
                glm::vec3(mesh->mBitangents[i].x, mesh->mBitangents[i].y, mesh->mBitangents[i].z);
        }

        resultMesh->vertices.push_back(vertex);
    }

    resultMesh->indices.reserve(mesh->mNumFaces * 3u);
    for (unsigned int i = 0; i < mesh->mNumFaces; ++i) {
        const aiFace &face = mesh->mFaces[i];
        for (unsigned int j = 0; j < face.mNumIndices; ++j) {
            resultMesh->indices.push_back(face.mIndices[j]);
        }
    }

    if (!hasTangents) {
        computeTangentsFallback(resultMesh->vertices, resultMesh->indices);
    }

    if (mesh->mMaterialIndex < scene->mNumMaterials) {
        resultMesh->material = buildMaterial(scene->mMaterials[mesh->mMaterialIndex], scene);
    }
    else {
        resultMesh->material = std::make_shared<Material>();
    }

    computeMeshAABB(resultMesh);
    return resultMesh;
}

std::shared_ptr<Material> Model::buildMaterial(const void *materialPtr, const void *scenePtr)
{
    const aiMaterial *aiMat = static_cast<const aiMaterial *>(materialPtr);
    auto mat = std::make_shared<Material>();
    if (!aiMat) {
        return mat;
    }

    aiString matName;
    if (aiMat->Get(AI_MATKEY_NAME, matName) == AI_SUCCESS && matName.length > 0) {
        mat->SetName(matName.C_Str());
    }

    // Albedo / Base Color (glTF2 PBR first, fallback to diffuse)
    aiColor4D baseColor(1.0f, 1.0f, 1.0f, 1.0f);
    bool hasBaseColor = false;
#ifdef AI_MATKEY_BASE_COLOR
    if (aiMat->Get(AI_MATKEY_BASE_COLOR, baseColor) == AI_SUCCESS) {
        hasBaseColor = true;
    }
#endif
    if (!hasBaseColor) {
        aiColor3D diffuse(0.8f, 0.8f, 0.8f);
        if (aiMat->Get(AI_MATKEY_COLOR_DIFFUSE, diffuse) == AI_SUCCESS) {
            baseColor = aiColor4D(diffuse.r, diffuse.g, diffuse.b, 1.0f);
            hasBaseColor = true;
        }
    }

    // Load textures
    auto albedoTex = loadMaterialTexture(aiMat, scenePtr, static_cast<int>(aiTextureType_BASE_COLOR), true);
    if (!albedoTex) {
        albedoTex = loadMaterialTexture(aiMat, scenePtr, static_cast<int>(aiTextureType_DIFFUSE), true);
    }
    mat->SetAlbedoMap(albedoTex);

    auto normalTex = loadMaterialTexture(aiMat, scenePtr, static_cast<int>(aiTextureType_NORMALS), false);
    if (!normalTex) {
        normalTex = loadMaterialTexture(aiMat, scenePtr, static_cast<int>(aiTextureType_HEIGHT), false);
    }
    mat->SetNormalMap(normalTex);

    // glTF2 packed metallic-roughness texture is often exposed via aiTextureType_UNKNOWN or METALNESS/ROUGHNESS
    std::shared_ptr<TextureData> mrTex;
#ifdef AI_MATKEY_GLTF_PBRMETALLICROUGHNESS_METALLICROUGHNESS_TEXTURE
    mrTex = loadMaterialTexture(aiMat, scenePtr, static_cast<int>(aiTextureType_UNKNOWN), false);
#endif
    auto metalTex = loadMaterialTexture(aiMat, scenePtr, static_cast<int>(aiTextureType_METALNESS), false);
    auto roughTex =
        loadMaterialTexture(aiMat, scenePtr, static_cast<int>(aiTextureType_DIFFUSE_ROUGHNESS), false);

    if (mrTex) {
        mat->SetMetallicRoughnessMap(mrTex);
    }
    else if (metalTex && roughTex && metalTex->sourceKey == roughTex->sourceKey) {
        mat->SetMetallicRoughnessMap(metalTex);
    }
    else {
        if (metalTex) {
            mat->SetMetallicMap(metalTex);
        }
        if (roughTex) {
            mat->SetRoughnessMap(roughTex);
        }
    }

    auto aoTex = loadMaterialTexture(aiMat, scenePtr, static_cast<int>(aiTextureType_AMBIENT_OCCLUSION), false);
    if (!aoTex) {
        aoTex = loadMaterialTexture(aiMat, scenePtr, static_cast<int>(aiTextureType_LIGHTMAP), false);
    }
    mat->SetAoMap(aoTex);

    auto emissiveTex = loadMaterialTexture(aiMat, scenePtr, static_cast<int>(aiTextureType_EMISSIVE), true);
    mat->SetEmissiveMap(emissiveTex);

    // Albedo color fallback if untextured near-black
    glm::vec3 albedo(baseColor.r, baseColor.g, baseColor.b);
    if (!albedoTex && !hasBaseColor) {
        albedo = glm::vec3(0.75f);
    }
    mat->SetAlbedoColor(albedo);
    mat->SetOpacity(baseColor.a);

    float opacity = 1.0f;
    if (aiMat->Get(AI_MATKEY_OPACITY, opacity) == AI_SUCCESS) {
        mat->SetOpacity(opacity * baseColor.a);
    }

    // Metallic & Roughness factors
    float metallic = 0.0f;
#ifdef AI_MATKEY_METALLIC_FACTOR
    if (aiMat->Get(AI_MATKEY_METALLIC_FACTOR, metallic) == AI_SUCCESS) {
        mat->SetMetallic(metallic);
    }
    else if (mrTex || metalTex) {
        mat->SetMetallic(1.0f);
    }
#else
    if (mrTex || metalTex) {
        mat->SetMetallic(1.0f);
    }
#endif

    float roughness = 0.5f;
#ifdef AI_MATKEY_ROUGHNESS_FACTOR
    if (aiMat->Get(AI_MATKEY_ROUGHNESS_FACTOR, roughness) == AI_SUCCESS) {
        mat->SetRoughness(roughness);
    }
    else if (mrTex || roughTex) {
        mat->SetRoughness(1.0f);
    }
#else
    if (mrTex || roughTex) {
        mat->SetRoughness(1.0f);
    }
#endif

    // Emissive
    aiColor3D emissive(0.0f, 0.0f, 0.0f);
    if (aiMat->Get(AI_MATKEY_COLOR_EMISSIVE, emissive) == AI_SUCCESS) {
        mat->SetEmissiveColor(glm::vec3(emissive.r, emissive.g, emissive.b));
    }
    else if (emissiveTex) {
        mat->SetEmissiveColor(glm::vec3(1.0f));
    }

#ifdef AI_MATKEY_EMISSIVE_INTENSITY
    float emissiveStrength = 1.0f;
    if (aiMat->Get(AI_MATKEY_EMISSIVE_INTENSITY, emissiveStrength) == AI_SUCCESS) {
        mat->SetEmissiveStrength(emissiveStrength);
    }
#endif

    // Two-sided
    int twoSided = 0;
    if (aiMat->Get(AI_MATKEY_TWOSIDED, twoSided) == AI_SUCCESS) {
        mat->SetDoubleSided(twoSided != 0);
    }

    // glTF alpha mode
    aiString alphaMode;
    if (aiMat->Get("$mat.gltf.alphaMode", 0, 0, alphaMode) == AI_SUCCESS) {
        const std::string modeStr(alphaMode.C_Str());
        if (modeStr == "MASK") {
            mat->SetAlphaMode(MaterialAlphaMode::Mask);
            float cutoff = 0.5f;
            if (aiMat->Get("$mat.gltf.alphaCutoff", 0, 0, cutoff) == AI_SUCCESS) {
                mat->SetAlphaCutoff(cutoff);
            }
        }
        else if (modeStr == "BLEND") {
            mat->SetAlphaMode(MaterialAlphaMode::Blend);
        }
    }
    else if (mat->GetOpacity() < 0.99f) {
        mat->SetAlphaMode(MaterialAlphaMode::Blend);
    }

    // Legacy Phong compatibility
    aiColor3D specular(0.5f, 0.5f, 0.5f);
    if (aiMat->Get(AI_MATKEY_COLOR_SPECULAR, specular) == AI_SUCCESS) {
        mat->SetSpecular(glm::vec3(specular.r, specular.g, specular.b));
    }
    float shininess = 32.0f;
    if (aiMat->Get(AI_MATKEY_SHININESS, shininess) == AI_SUCCESS && shininess >= 1.0f) {
        mat->SetShininess(shininess);
    }

    return mat;
}

std::shared_ptr<TextureData> Model::loadMaterialTexture(const void *materialPtr,
                                                        const void *scenePtr,
                                                        int textureType,
                                                        bool isSrgb)
{
    const aiMaterial *aiMat = static_cast<const aiMaterial *>(materialPtr);
    const aiScene *scene = static_cast<const aiScene *>(scenePtr);
    const aiTextureType type = static_cast<aiTextureType>(textureType);

    if (!aiMat || !scene || aiMat->GetTextureCount(type) == 0) {
        return nullptr;
    }

    aiString texPath;
    if (aiMat->GetTexture(type, 0, &texPath) != AI_SUCCESS || texPath.length == 0) {
        return nullptr;
    }

    const std::string rawPath(texPath.C_Str());

    // Embedded texture (GLB / FBX)
    const aiTexture *embedded = scene->GetEmbeddedTexture(rawPath.c_str());
    if (embedded) {
        const std::string cacheKey = m_path_ + "#" + rawPath;
        if (embedded->mHeight == 0) {
            return TextureLoader::LoadFromMemory(
                reinterpret_cast<const uint8_t *>(embedded->pcData),
                static_cast<size_t>(embedded->mWidth),
                cacheKey,
                isSrgb,
                false);
        }
        else {
            const size_t pixelCount =
                static_cast<size_t>(embedded->mWidth) * static_cast<size_t>(embedded->mHeight);
            std::vector<uint8_t> rgba(pixelCount * 4u);
            for (size_t i = 0; i < pixelCount; ++i) {
                rgba[i * 4 + 0] = embedded->pcData[i].r;
                rgba[i * 4 + 1] = embedded->pcData[i].g;
                rgba[i * 4 + 2] = embedded->pcData[i].b;
                rgba[i * 4 + 3] = embedded->pcData[i].a;
            }
            return TextureLoader::CreateFromRawRgba(rgba.data(),
                                                    static_cast<int>(embedded->mWidth),
                                                    static_cast<int>(embedded->mHeight),
                                                    cacheKey,
                                                    isSrgb);
        }
    }

    // External texture file relative to model directory
    namespace fs = std::filesystem;
    fs::path resolved(rawPath);
    if (!resolved.is_absolute() && !m_directory_.empty()) {
        resolved = fs::path(m_directory_) / resolved;
    }
    if (!fs::exists(resolved) && !m_directory_.empty()) {
        const fs::path fallback = fs::path(m_directory_) / fs::path(rawPath).filename();
        if (fs::exists(fallback)) {
            resolved = fallback;
        }
    }

    if (fs::exists(resolved)) {
        return TextureLoader::LoadFromFile(resolved.string(), isSrgb, false);
    }

    return nullptr;
}

void Model::extractEmbeddedLights(const void *scenePtr)
{
    const aiScene *scene = static_cast<const aiScene *>(scenePtr);
    if (!scene || scene->mNumLights == 0) {
        return;
    }

    std::unordered_map<std::string, glm::mat4> nodeTransforms;
    collectNodeWorldTransforms(scene->mRootNode, glm::mat4(1.0f), nodeTransforms);

    for (unsigned int i = 0; i < scene->mNumLights; ++i) {
        const aiLight *aiL = scene->mLights[i];
        if (!aiL) {
            continue;
        }

        glm::mat4 worldMat(1.0f);
        auto it = nodeTransforms.find(aiL->mName.C_Str());
        if (it != nodeTransforms.end()) {
            worldMat = it->second;
        }

        SceneLight light;
        light.name = aiL->mName.length > 0 ? aiL->mName.C_Str() : ("Embedded Light " + std::to_string(i));
        const glm::vec3 localPos(aiL->mPosition.x, aiL->mPosition.y, aiL->mPosition.z);
        const glm::vec3 localDir(aiL->mDirection.x, aiL->mDirection.y, aiL->mDirection.z);
        light.position = glm::vec3(worldMat * glm::vec4(localPos, 1.0f));
        glm::vec3 worldDir = glm::vec3(worldMat * glm::vec4(localDir, 0.0f));
        light.direction = glm::length(worldDir) > 1e-4f ? glm::normalize(worldDir) : glm::vec3(0.0f, -1.0f, 0.0f);

        const glm::vec3 rawColor(aiL->mColorDiffuse.r, aiL->mColorDiffuse.g, aiL->mColorDiffuse.b);
        const float maxComp = std::max({ rawColor.r, rawColor.g, rawColor.b, 0.0001f });
        light.color = rawColor / maxComp;
        light.intensity = glm::clamp(maxComp * 0.15f, 0.2f, 25.0f);

        if (aiL->mType == aiLightSource_DIRECTIONAL) {
            light.type = LightType::Directional;
        }
        else if (aiL->mType == aiLightSource_SPOT) {
            light.type = LightType::Spot;
            light.innerConeDeg = glm::degrees(aiL->mAngleInnerCone);
            light.outerConeDeg = glm::degrees(aiL->mAngleOuterCone);
        }
        else {
            light.type = LightType::Point;
        }

        m_embedded_lights_.push_back(std::move(light));
    }
}

void Model::extractEmbeddedCameras(const void *scenePtr)
{
    const aiScene *scene = static_cast<const aiScene *>(scenePtr);
    if (!scene || scene->mNumCameras == 0) {
        return;
    }

    std::unordered_map<std::string, glm::mat4> nodeTransforms;
    collectNodeWorldTransforms(scene->mRootNode, glm::mat4(1.0f), nodeTransforms);

    for (unsigned int i = 0; i < scene->mNumCameras; ++i) {
        const aiCamera *aiCam = scene->mCameras[i];
        if (!aiCam) {
            continue;
        }

        glm::mat4 worldMat(1.0f);
        auto it = nodeTransforms.find(aiCam->mName.C_Str());
        if (it != nodeTransforms.end()) {
            worldMat = it->second;
        }

        EmbeddedCamera cam;
        cam.name = aiCam->mName.length > 0 ? aiCam->mName.C_Str() : ("Camera " + std::to_string(i));
        const glm::vec3 localPos(aiCam->mPosition.x, aiCam->mPosition.y, aiCam->mPosition.z);
        const glm::vec3 localLook(aiCam->mLookAt.x, aiCam->mLookAt.y, aiCam->mLookAt.z);
        cam.position = glm::vec3(worldMat * glm::vec4(localPos, 1.0f));
        glm::vec3 worldForward = glm::vec3(worldMat * glm::vec4(localLook, 0.0f));
        if (glm::length(worldForward) < 1e-4f) {
            worldForward = glm::vec3(worldMat * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f));
        }
        cam.target = cam.position + glm::normalize(worldForward) * 2.5f;
        cam.fovDeg = glm::clamp(glm::degrees(aiCam->mHorizontalFOV) * 0.65f, 25.0f, 75.0f);
        m_embedded_cameras_.push_back(std::move(cam));
    }
}

void Model::computeMeshAABB(const std::shared_ptr<Mesh> &mesh)
{
    if (!mesh || mesh->vertices.empty()) {
        if (mesh) {
            mesh->aabbMin = glm::vec3(0.0f);
            mesh->aabbMax = glm::vec3(0.0f);
        }
        return;
    }

    glm::vec3 minAABB(std::numeric_limits<float>::max());
    glm::vec3 maxAABB(std::numeric_limits<float>::lowest());

    for (const auto &vertex : mesh->vertices) {
        minAABB = glm::min(minAABB, vertex.position);
        maxAABB = glm::max(maxAABB, vertex.position);
    }

    mesh->aabbMin = minAABB;
    mesh->aabbMax = maxAABB;
}

void Model::ComputeAABB(glm::vec3 &outMin, glm::vec3 &outMax) const
{
    if (m_meshes_.empty()) {
        outMin = glm::vec3(0.0f);
        outMax = glm::vec3(0.0f);
        return;
    }

    glm::vec3 minAABB(std::numeric_limits<float>::max());
    glm::vec3 maxAABB(std::numeric_limits<float>::lowest());

    for (const auto &mesh : m_meshes_) {
        const glm::vec3 corners[8] = {
            glm::vec3(mesh->aabbMin.x, mesh->aabbMin.y, mesh->aabbMin.z),
            glm::vec3(mesh->aabbMax.x, mesh->aabbMin.y, mesh->aabbMin.z),
            glm::vec3(mesh->aabbMin.x, mesh->aabbMax.y, mesh->aabbMin.z),
            glm::vec3(mesh->aabbMax.x, mesh->aabbMax.y, mesh->aabbMin.z),
            glm::vec3(mesh->aabbMin.x, mesh->aabbMin.y, mesh->aabbMax.z),
            glm::vec3(mesh->aabbMax.x, mesh->aabbMin.y, mesh->aabbMax.z),
            glm::vec3(mesh->aabbMin.x, mesh->aabbMax.y, mesh->aabbMax.z),
            glm::vec3(mesh->aabbMax.x, mesh->aabbMax.y, mesh->aabbMax.z),
        };
        for (const auto &c : corners) {
            const glm::vec3 transformed = glm::vec3(mesh->localTransform * glm::vec4(c, 1.0f));
            minAABB = glm::min(minAABB, transformed);
            maxAABB = glm::max(maxAABB, transformed);
        }
    }

    outMin = minAABB;
    outMax = maxAABB;
}

size_t Model::GetTotalVertexCount() const
{
    size_t total = 0;
    for (const auto &mesh : m_meshes_) {
        if (mesh) {
            total += mesh->vertices.size();
        }
    }
    return total;
}

size_t Model::GetTotalTriangleCount() const
{
    size_t total = 0;
    for (const auto &mesh : m_meshes_) {
        if (mesh) {
            total += mesh->indices.size() / 3u;
        }
    }
    return total;
}

std::shared_ptr<Model> Model::CreateCube(float size)
{
    auto model = std::make_shared<Model>();
    model->m_name_ = "Cube";
    model->m_path_ = "<procedural>/cube";

    auto mesh = std::make_shared<Mesh>();
    mesh->name = "CubeMesh";
    mesh->material = std::make_shared<Material>();
    mesh->material->SetName("Cube PBR Material");
    mesh->material->ApplyPreset(MaterialPreset::BrushedSteel);

    const float h = size * 0.5f;
    struct FaceDef {
        glm::vec3 n;
        glm::vec3 t;
        glm::vec3 b;
        glm::vec3 p[4];
    };

    const FaceDef faces[6] = {
        { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 }, { { -h, -h, h }, { h, -h, h }, { h, h, h }, { -h, h, h } } },
        { { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 }, { { h, -h, -h }, { -h, -h, -h }, { -h, h, -h }, { h, h, -h } } },
        { { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 }, { { -h, -h, -h }, { -h, -h, h }, { -h, h, h }, { -h, h, -h } } },
        { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 }, { { h, -h, h }, { h, -h, -h }, { h, h, -h }, { h, h, h } } },
        { { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 }, { { -h, h, h }, { h, h, h }, { h, h, -h }, { -h, h, -h } } },
        { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { { -h, -h, -h }, { h, -h, -h }, { h, -h, h }, { -h, -h, h } } }
    };

    const glm::vec2 uvs[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

    for (const auto &face : faces) {
        const uint32_t base = static_cast<uint32_t>(mesh->vertices.size());
        for (int i = 0; i < 4; ++i) {
            Vertex v;
            v.position = face.p[i];
            v.normal = face.n;
            v.texCoords = uvs[i];
            v.tangent = face.t;
            v.bitangent = face.b;
            mesh->vertices.push_back(v);
        }
        mesh->indices.insert(mesh->indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }

    model->computeMeshAABB(mesh);
    model->m_meshes_.push_back(std::move(mesh));
    return model;
}

std::shared_ptr<Model> Model::CreateSphere(float radius, uint32_t stacks, uint32_t slices)
{
    auto model = std::make_shared<Model>();
    model->m_name_ = "PBR Sphere";
    model->m_path_ = "<procedural>/sphere";

    auto mesh = std::make_shared<Mesh>();
    mesh->name = "SphereMesh";
    mesh->material = std::make_shared<Material>();
    mesh->material->SetName("Sphere PBR Material");
    mesh->material->ApplyPreset(MaterialPreset::PolishedGold);

    for (uint32_t y = 0; y <= stacks; ++y) {
        const float vCoord = static_cast<float>(y) / static_cast<float>(stacks);
        const float phi = vCoord * kPi;
        for (uint32_t x = 0; x <= slices; ++x) {
            const float uCoord = static_cast<float>(x) / static_cast<float>(slices);
            const float theta = uCoord * kPi * 2.0f;

            const float sinPhi = std::sin(phi);
            const float cosPhi = std::cos(phi);
            const float sinTheta = std::sin(theta);
            const float cosTheta = std::cos(theta);

            Vertex vert;
            vert.normal = glm::vec3(sinPhi * cosTheta, cosPhi, sinPhi * sinTheta);
            vert.position = vert.normal * radius;
            vert.texCoords = glm::vec2(uCoord, vCoord);
            vert.tangent = glm::normalize(glm::vec3(-sinTheta, 0.0f, cosTheta));
            vert.bitangent = glm::normalize(glm::cross(vert.normal, vert.tangent));
            mesh->vertices.push_back(vert);
        }
    }

    const uint32_t ringCount = slices + 1u;
    for (uint32_t y = 0; y < stacks; ++y) {
        for (uint32_t x = 0; x < slices; ++x) {
            const uint32_t a = y * ringCount + x;
            const uint32_t b = (y + 1u) * ringCount + x;
            const uint32_t c = (y + 1u) * ringCount + (x + 1u);
            const uint32_t d = y * ringCount + (x + 1u);
            mesh->indices.insert(mesh->indices.end(), { a, b, d, b, c, d });
        }
    }

    model->computeMeshAABB(mesh);
    model->m_meshes_.push_back(std::move(mesh));
    return model;
}

std::shared_ptr<Model> Model::CreatePlane(float width, float depth)
{
    auto model = std::make_shared<Model>();
    model->m_name_ = "Floor Plane";
    model->m_path_ = "<procedural>/plane";

    auto mesh = std::make_shared<Mesh>();
    mesh->name = "PlaneMesh";
    mesh->material = std::make_shared<Material>();
    mesh->material->SetName("Floor Material");
    mesh->material->ApplyPreset(MaterialPreset::RoughConcrete);
    mesh->material->SetDoubleSided(true);

    const float hw = width * 0.5f;
    const float hd = depth * 0.5f;
    const glm::vec3 positions[4] = {
        { -hw, 0.0f, hd }, { hw, 0.0f, hd }, { hw, 0.0f, -hd }, { -hw, 0.0f, -hd }
    };
    const glm::vec2 uvs[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

    for (int i = 0; i < 4; ++i) {
        Vertex v;
        v.position = positions[i];
        v.normal = glm::vec3(0.0f, 1.0f, 0.0f);
        v.texCoords = uvs[i];
        v.tangent = glm::vec3(1.0f, 0.0f, 0.0f);
        v.bitangent = glm::vec3(0.0f, 0.0f, -1.0f);
        mesh->vertices.push_back(v);
    }
    mesh->indices = { 0, 1, 2, 0, 2, 3 };

    model->computeMeshAABB(mesh);
    model->m_meshes_.push_back(std::move(mesh));
    return model;
}

} // namespace Metaphysics
