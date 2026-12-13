#include "Texture.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <unordered_map>

#define STB_IMAGE_IMPLEMENTATION
#include "../../../metaphysics_deps/assimp/contrib/stb/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../../framework/ui/glfw3/deps/stb_image_write.h"

namespace Metaphysics
{

namespace
{

std::mutex g_texture_cache_mutex;
std::mutex g_stbi_mutex;
std::unordered_map<std::string, std::weak_ptr<TextureData>> g_texture_cache;
std::atomic<uint64_t> g_next_texture_id { 1 };

std::string makeCacheKey(const std::string &baseKey, bool isSrgb, bool isHdr, bool flipVertically)
{
    return baseKey + (isSrgb ? "|srgb" : "|lin") + (isHdr ? "|hdr" : "|ldr") +
           (flipVertically ? "|flip" : "|noflip");
}

} // namespace

uint64_t TextureLoader::allocateTextureId()
{
    return g_next_texture_id.fetch_add(1, std::memory_order_relaxed);
}

std::shared_ptr<TextureData> TextureLoader::LoadFromFile(const std::string &filePath,
                                                         bool isSrgb,
                                                         bool flipVertically)
{
    if (filePath.empty()) {
        return nullptr;
    }

    const std::string key = makeCacheKey(filePath, isSrgb, false, flipVertically);
    {
        std::lock_guard<std::mutex> lock(g_texture_cache_mutex);
        auto it = g_texture_cache.find(key);
        if (it != g_texture_cache.end()) {
            if (auto cached = it->second.lock()) {
                return cached;
            }
        }
    }

    int width = 0;
    int height = 0;
    int originalChannels = 0;
    stbi_uc *pixels = nullptr;
    {
        std::lock_guard<std::mutex> stbiLock(g_stbi_mutex);
        stbi_set_flip_vertically_on_load(flipVertically ? 1 : 0);
        pixels = stbi_load(filePath.c_str(), &width, &height, &originalChannels, 4);
    }

    if (!pixels || width <= 0 || height <= 0) {
        if (pixels) {
            stbi_image_free(pixels);
        }
        return nullptr;
    }

    auto tex = std::make_shared<TextureData>();
    tex->id = allocateTextureId();
    tex->width = width;
    tex->height = height;
    tex->channels = 4;
    tex->isHdr = false;
    tex->isSrgb = isSrgb;
    tex->sourceKey = filePath;
    const size_t byteCount = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    tex->ldrPixels.assign(pixels, pixels + byteCount);
    stbi_image_free(pixels);

    {
        std::lock_guard<std::mutex> lock(g_texture_cache_mutex);
        g_texture_cache[key] = tex;
    }
    return tex;
}

std::shared_ptr<TextureData> TextureLoader::LoadHdrFromFile(const std::string &filePath,
                                                            bool flipVertically)
{
    if (filePath.empty()) {
        return nullptr;
    }

    const std::string key = makeCacheKey(filePath, false, true, flipVertically);
    {
        std::lock_guard<std::mutex> lock(g_texture_cache_mutex);
        auto it = g_texture_cache.find(key);
        if (it != g_texture_cache.end()) {
            if (auto cached = it->second.lock()) {
                return cached;
            }
        }
    }

    int width = 0;
    int height = 0;
    int originalChannels = 0;
    float *pixels = nullptr;
    {
        std::lock_guard<std::mutex> stbiLock(g_stbi_mutex);
        stbi_set_flip_vertically_on_load(flipVertically ? 1 : 0);
        pixels = stbi_loadf(filePath.c_str(), &width, &height, &originalChannels, 4);
    }

    if (!pixels || width <= 0 || height <= 0) {
        if (pixels) {
            stbi_image_free(pixels);
        }
        std::cerr << "TextureLoader: failed to load HDR image: " << filePath << std::endl;
        return nullptr;
    }

    auto tex = std::make_shared<TextureData>();
    tex->id = allocateTextureId();
    tex->width = width;
    tex->height = height;
    tex->channels = 4;
    tex->isHdr = true;
    tex->isSrgb = false;
    tex->sourceKey = filePath;
    const size_t floatCount = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    tex->hdrPixels.assign(pixels, pixels + floatCount);
    stbi_image_free(pixels);

    {
        std::lock_guard<std::mutex> lock(g_texture_cache_mutex);
        g_texture_cache[key] = tex;
    }
    return tex;
}

std::shared_ptr<TextureData> TextureLoader::LoadFromMemory(const uint8_t *compressedData,
                                                           size_t byteSize,
                                                           const std::string &cacheKey,
                                                           bool isSrgb,
                                                           bool flipVertically)
{
    if (!compressedData || byteSize == 0) {
        return nullptr;
    }

    const std::string key = makeCacheKey(cacheKey, isSrgb, false, flipVertically);
    if (!cacheKey.empty()) {
        std::lock_guard<std::mutex> lock(g_texture_cache_mutex);
        auto it = g_texture_cache.find(key);
        if (it != g_texture_cache.end()) {
            if (auto cached = it->second.lock()) {
                return cached;
            }
        }
    }

    int width = 0;
    int height = 0;
    int originalChannels = 0;
    stbi_uc *pixels = nullptr;
    {
        std::lock_guard<std::mutex> stbiLock(g_stbi_mutex);
        stbi_set_flip_vertically_on_load(flipVertically ? 1 : 0);
        pixels = stbi_load_from_memory(compressedData,
                                       static_cast<int>(byteSize),
                                       &width,
                                       &height,
                                       &originalChannels,
                                       4);
    }

    if (!pixels || width <= 0 || height <= 0) {
        if (pixels) {
            stbi_image_free(pixels);
        }
        return nullptr;
    }

    auto tex = std::make_shared<TextureData>();
    tex->id = allocateTextureId();
    tex->width = width;
    tex->height = height;
    tex->channels = 4;
    tex->isHdr = false;
    tex->isSrgb = isSrgb;
    tex->sourceKey = cacheKey;
    const size_t byteCount = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    tex->ldrPixels.assign(pixels, pixels + byteCount);
    stbi_image_free(pixels);

    if (!cacheKey.empty()) {
        std::lock_guard<std::mutex> lock(g_texture_cache_mutex);
        g_texture_cache[key] = tex;
    }
    return tex;
}

std::shared_ptr<TextureData> TextureLoader::CreateFromRawRgba(const uint8_t *rgbaData,
                                                              int width,
                                                              int height,
                                                              const std::string &cacheKey,
                                                              bool isSrgb)
{
    if (!rgbaData || width <= 0 || height <= 0) {
        return nullptr;
    }

    auto tex = std::make_shared<TextureData>();
    tex->id = allocateTextureId();
    tex->width = width;
    tex->height = height;
    tex->channels = 4;
    tex->isHdr = false;
    tex->isSrgb = isSrgb;
    tex->sourceKey = cacheKey;
    const size_t byteCount = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    tex->ldrPixels.assign(rgbaData, rgbaData + byteCount);
    return tex;
}

bool TextureLoader::SaveRgbaPng(const std::string &filePath,
                                int width,
                                int height,
                                const uint8_t *rgbaData,
                                bool flipVertically)
{
    if (filePath.empty() || !rgbaData || width <= 0 || height <= 0) {
        return false;
    }

    namespace fs = std::filesystem;
    const fs::path outPath(filePath);
    if (outPath.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(outPath.parent_path(), ec);
    }

    std::lock_guard<std::mutex> stbiLock(g_stbi_mutex);
    stbi_flip_vertically_on_write(flipVertically ? 1 : 0);
    const int stride = width * 4;
    return stbi_write_png(filePath.c_str(), width, height, 4, rgbaData, stride) != 0;
}

void TextureLoader::ClearCache()
{
    std::lock_guard<std::mutex> lock(g_texture_cache_mutex);
    g_texture_cache.clear();
}

} // namespace Metaphysics
