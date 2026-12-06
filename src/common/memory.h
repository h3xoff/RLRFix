#pragma once
// Guarded in-memory code/data writes. Never used on the exe file — only on the running image.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rlr {

// Writes `bytes` at `dst` only if the current bytes equal `expect` (when non-empty).
// Handles page protection and instruction-cache flush. Returns false (and writes nothing) otherwise.
bool PatchBytes(uint8_t* dst, const std::vector<uint8_t>& bytes, const std::vector<uint8_t>& expect = {});

// SEH-guarded read; returns false if the memory is not readable.
bool SafeCopy(void* dst, const void* src, size_t n);

template <typename T>
bool SafeWrite(T* dst, const T& value) {
    // Data globals in .didata/.data are already writable; still guard against a bad pointer.
    return SafeCopy(dst, &value, sizeof(T));
}

}  // namespace rlr
