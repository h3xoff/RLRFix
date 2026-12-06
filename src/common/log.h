#pragma once
// Tiny thread-safe file logger (flushes every line so a crash still leaves a useful log).
#include <string>

namespace rlr::log {

bool Open(const std::wstring& path);
void Write(const char* fmt, ...);
void Close();

}  // namespace rlr::log

#define RLOG(...) ::rlr::log::Write(__VA_ARGS__)
