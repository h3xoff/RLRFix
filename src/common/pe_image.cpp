#include "pe_image.h"

#include <windows.h>

#include <cstring>
#include <fstream>
#include <vector>

namespace rlr {

namespace {
const IMAGE_NT_HEADERS64* NtHeaders(const uint8_t* base) {
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        return nullptr;
    return nt;
}
}  // namespace

std::optional<ImageInfo> DescribeImage(uint8_t* base) {
    const auto* nt = NtHeaders(base);
    if (!nt) return std::nullopt;
    ImageInfo info;
    info.base = base;
    info.preferredBase = nt->OptionalHeader.ImageBase;
    info.sizeOfImage = nt->OptionalHeader.SizeOfImage;

    // The section names change between game builds. Prefer an executable ".tls" (the main code section in
    // build 10927033); otherwise take the first executable section (".data1" in build 26941194).
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    const IMAGE_SECTION_HEADER* pick = nullptr;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const auto& s = sec[i];
        if (!(s.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        if (std::memcmp(s.Name, ".tls", 5) == 0) { pick = &s; break; }
        if (!pick) pick = &s;
    }
    if (!pick) return std::nullopt;
    info.code.begin = base + pick->VirtualAddress;
    info.code.size = pick->Misc.VirtualSize ? pick->Misc.VirtualSize : pick->SizeOfRawData;
    return info;
}

std::optional<ImageInfo> LoadImageFromDisk(const std::wstring& path, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { if (error) *error = "cannot open file"; return std::nullopt; }
    std::vector<uint8_t> hdr(0x1000);
    f.read(reinterpret_cast<char*>(hdr.data()), static_cast<std::streamsize>(hdr.size()));
    const auto* nt = NtHeaders(hdr.data());
    if (!nt) { if (error) *error = "not a PE32+ file"; return std::nullopt; }

    const uint32_t sizeOfImage = nt->OptionalHeader.SizeOfImage;
    auto* buf = static_cast<uint8_t*>(VirtualAlloc(nullptr, sizeOfImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!buf) { if (error) *error = "VirtualAlloc failed"; return std::nullopt; }
    std::memcpy(buf, hdr.data(), (std::min)(hdr.size(), static_cast<size_t>(nt->OptionalHeader.SizeOfHeaders)));

    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const auto& s = sec[i];
        const size_t n = (std::min)(static_cast<size_t>(s.SizeOfRawData),
                                    static_cast<size_t>(sizeOfImage - s.VirtualAddress));
        if (n == 0) continue;
        f.seekg(s.PointerToRawData);
        f.read(reinterpret_cast<char*>(buf + s.VirtualAddress), static_cast<std::streamsize>(n));
        if (!f) { VirtualFree(buf, 0, MEM_RELEASE); if (error) *error = "short read"; return std::nullopt; }
    }
    auto info = DescribeImage(buf);
    if (!info) { VirtualFree(buf, 0, MEM_RELEASE); if (error) *error = "bad headers"; }
    return info;
}

void FreeLoadedImage(ImageInfo& img) {
    if (img.base) VirtualFree(img.base, 0, MEM_RELEASE);
    img = {};
}

}  // namespace rlr
