#include "config.h"

#include <windows.h>

#include <cmath>
#include <cwchar>
#include <cwctype>

namespace rlrfix {

namespace {
std::wstring GetStr(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, const wchar_t* def) {
    wchar_t buf[512];
    GetPrivateProfileStringW(sec, key, def, buf, static_cast<DWORD>(std::size(buf)), ini.c_str());
    return buf;
}
bool GetBool(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, bool def) {
    return GetPrivateProfileIntW(sec, key, def ? 1 : 0, ini.c_str()) != 0;
}
float GetFloat(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, float def) {
    const std::wstring s = GetStr(ini, sec, key, L"");
    if (s.empty()) return def;
    wchar_t* end = nullptr;
    const float v = std::wcstof(s.c_str(), &end);
    return (end != s.c_str() && std::isfinite(v)) ? v : def;
}
}  // namespace

std::vector<float> ParseFloatList(const std::wstring& text) {
    std::vector<float> out;
    size_t i = 0;
    while (i < text.size()) {
        const size_t comma = text.find(L',', i);
        std::wstring tok = text.substr(i, comma == std::wstring::npos ? std::wstring::npos : comma - i);
        while (!tok.empty() && std::iswspace(tok.front())) tok.erase(tok.begin());
        while (!tok.empty() && std::iswspace(tok.back())) tok.pop_back();
        if (!tok.empty()) {
            wchar_t* end = nullptr;
            const float v = std::wcstof(tok.c_str(), &end);
            if (end && *end == L'\0' && std::isfinite(v) && v >= 0.f) out.push_back(v);
        }
        if (comma == std::wstring::npos) break;
        i = comma + 1;
    }
    return out;
}

float SanitizeFps(float fps) {
    if (!std::isfinite(fps) || fps <= 0.f || fps >= 1000.f) return 0.f;
    return fps < 20.f ? 20.f : fps;
}

std::optional<TargetFps> ParseTargetFps(const std::wstring& text) {
    std::wstring t = text;
    while (!t.empty() && std::iswspace(t.front())) t.erase(t.begin());
    while (!t.empty() && std::iswspace(t.back())) t.pop_back();
    if (_wcsicmp(t.c_str(), L"auto") == 0) return TargetFps{true, 0.f};
    if (t.empty()) return std::nullopt;
    wchar_t* end = nullptr;
    const float v = std::wcstof(t.c_str(), &end);
    if (!end || *end != L'\0' || !std::isfinite(v)) return std::nullopt;
    return TargetFps{false, SanitizeFps(v)};
}

Config LoadConfig(const std::wstring& ini) {
    Config c;
    c.fpsEnabled = GetBool(ini, L"Framerate", L"Enabled", c.fpsEnabled);
    if (const auto t = ParseTargetFps(GetStr(ini, L"Framerate", L"TargetFPS", L""))) {
        c.targetAuto = t->automatic;
        c.targetFps = t->fps;
    }
    if (auto list = ParseFloatList(GetStr(ini, L"Framerate", L"Presets", L"")); !list.empty()) c.fpsPresets = list;
    c.fpsCycleKey = static_cast<int>(GetPrivateProfileIntW(L"Framerate", L"CycleKey", c.fpsCycleKey, ini.c_str()));

    c.uwEnabled = GetBool(ini, L"Ultrawide", L"Enabled", c.uwEnabled);
    c.removePillarbox = GetBool(ini, L"Ultrawide", L"RemovePillarbox", c.removePillarbox);
    c.horPlusFov = GetBool(ini, L"Ultrawide", L"HorPlusFOV", c.horPlusFov);
    c.fovMultiplier = GetFloat(ini, L"Ultrawide", L"FOVMultiplier", c.fovMultiplier);

    c.interpAvailable = GetBool(ini, L"Interpolation", L"Available", c.interpAvailable);
    c.interpEnabled = GetBool(ini, L"Interpolation", L"StartEnabled", c.interpEnabled);
    c.interpToggleKey = static_cast<int>(GetPrivateProfileIntW(L"Interpolation", L"ToggleKey", c.interpToggleKey, ini.c_str()));
    c.interpDiagnostics = GetBool(ini, L"Interpolation", L"Diagnostics", c.interpDiagnostics);

    c.movieEnabled = GetBool(ini, L"Cutscenes", L"Enabled", c.movieEnabled);
    c.movieFit = static_cast<int>(GetPrivateProfileIntW(L"Cutscenes", L"Fit", c.movieFit, ini.c_str()));
    c.movieMaxCrop = GetFloat(ini, L"Cutscenes", L"MaxCrop", c.movieMaxCrop);
    c.movieMaskRemove = GetBool(ini, L"Cutscenes", L"RemoveMask", c.movieMaskRemove);
    c.movieMaskAggressive = GetBool(ini, L"Cutscenes", L"RemoveMaskAggressive", c.movieMaskAggressive);
    c.movieToggleKey = static_cast<int>(GetPrivateProfileIntW(L"Cutscenes", L"ToggleKey", c.movieToggleKey, ini.c_str()));
    c.movieDiagnostics = GetBool(ini, L"Cutscenes", L"Diagnostics", c.movieDiagnostics);

    c.resultsCap60 = GetBool(ini, L"ResultsScreen", L"LimitTo60", c.resultsCap60);
    c.resultsDiagnostics = GetBool(ini, L"ResultsScreen", L"Diagnostics", c.resultsDiagnostics);

    c.postFxEnabled = GetBool(ini, L"PostFX", L"Enabled", c.postFxEnabled);
    c.chromaticAberration = GetBool(ini, L"PostFX", L"ChromaticAberration", c.chromaticAberration);
    c.vignette = GetBool(ini, L"PostFX", L"Vignette", c.vignette);

    c.skipIntro = GetBool(ini, L"Intro", L"Skip", c.skipIntro);

    c.startDelayMs = static_cast<int>(GetPrivateProfileIntW(L"General", L"StartDelayMs", c.startDelayMs, ini.c_str()));

    // sanitize (range checks written so that NaN fails them)
    c.targetFps = SanitizeFps(c.targetFps);
    for (float& f : c.fpsPresets) f = SanitizeFps(f);
    if (!(c.fovMultiplier >= 0.5f && c.fovMultiplier <= 2.0f)) c.fovMultiplier = 1.0f;
    if (c.movieFit < 0 || c.movieFit > 2) c.movieFit = 1;
    if (!(c.movieMaxCrop >= 0.f && c.movieMaxCrop <= 0.25f)) c.movieMaxCrop = 0.0625f;
    if (c.startDelayMs < 0) c.startDelayMs = 0;
    if (c.startDelayMs > 60000) c.startDelayMs = 60000;
    return c;
}

}  // namespace rlrfix
