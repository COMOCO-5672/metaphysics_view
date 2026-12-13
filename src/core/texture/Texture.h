#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Metaphysics
{

struct TextureData {
    uint64_t id = 0;
    int width = 0;
    int height = 0;
    int channels = 4;
    bool isHdr = false;
    bool isSrgb = true;
    std::string sourceKey;
    std::vector<uint8_t> ldrPixels;
    std::vector<float> hdrPixels;

    [[nodiscard]] bool IsValid() const
    {
        if (width <= 0 || height <= 0) {
            return false;
        }
        return isHdr ? !hdrPixels.empty() : !ldrPixels.empty();
    }
};

class TextureLoader
{
public:
    static std::shared_ptr<TextureData> LoadFromFile(const std::string &filePath,
                                                     bool isSrgb = true,
                                                     bool flipVertically = false);

    static std::shared_ptr<TextureData> LoadHdrFromFile(const std::string &filePath,
                                                        bool flipVertically = true);

    static std::shared_ptr<TextureData> LoadFromMemory(const uint8_t *compressedData,
                                                       size_t byteSize,
                                                       const std::string &cacheKey,
                                                       bool isSrgb = true,
                                                       bool flipVertically = false);

    static std::shared_ptr<TextureData> CreateFromRawRgba(const uint8_t *rgbaData,
                                                          int width,
                                                          int height,
                                                          const std::string &cacheKey,
                                                          bool isSrgb = true);

    static bool SaveRgbaPng(const std::string &filePath,
                            int width,
                            int height,
                            const uint8_t *rgbaData,
                            bool flipVertically = false);

    static void ClearCache();

private:
    static uint64_t allocateTextureId();
};

} // namespace Metaphysics
