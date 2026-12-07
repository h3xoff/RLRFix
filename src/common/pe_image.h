#pragma once
// Minimal helpers over a mapped PE image (the live game module, or a copy loaded from disk by the tests).
#include <cstdint>
#include <optional>
#include <string>

namespace rlr {

struct Range {
    uint8_t* begin = nullptr;
    size_t size = 0;
    bool contains(const void* p) const {
        auto* b = static_cast<const uint8_t*>(p);
        return b >= begin && b < begin + size;
    }
};

struct ImageInfo {
    uint8_t* base = nullptr;
    uint64_t preferredBase = 0;
    uint32_t sizeOfImage = 0;
    Range code;  // the game's main code section (its name changes between builds; see DescribeImage)
};

// Parses PE headers at `base`. Returns nullopt if headers are invalid.
std::optional<ImageInfo> DescribeImage(uint8_t* base);

// Loads a PE file from disk into a freshly allocated buffer laid out by section VAs (no relocations,
// no imports). The buffer is owned by the caller (release with FreeLoadedImage).
std::optional<ImageInfo> LoadImageFromDisk(const std::wstring& path, std::string* error);
void FreeLoadedImage(ImageInfo& img);

}  // namespace rlr
