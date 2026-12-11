#pragma once
// Credenciales del punto de acceso Wi-Fi. Se pueden reemplazar creando
// src/config/Secrets.h, que no se versiona.
#if __has_include("config/Secrets.h")
#include "config/Secrets.h"
#else
namespace secrets {
constexpr const char* kApSsid = "Reactor-CSTR";
constexpr const char* kApPassword = "reactor-cstr";
}  // namespace secrets
#endif
