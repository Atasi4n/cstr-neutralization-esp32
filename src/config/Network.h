#pragma once
// Red del Access Point. Para cambiar la clave sin versionarla, crear src/config/Secrets.h
// (está en .gitignore) con:
//   namespace secrets { constexpr const char* kApSsid = "...";
//                       constexpr const char* kApPassword = "..."; }  // WPA2: >= 8 caracteres
#if __has_include("config/Secrets.h")
#include "config/Secrets.h"
#else
namespace secrets {
constexpr const char* kApSsid = "Reactor-CSTR";
constexpr const char* kApPassword = "reactor-cstr";
}  // namespace secrets
#endif
