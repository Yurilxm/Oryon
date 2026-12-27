#pragma once
// Identidade da câmera, usada pela DLL, pelo programa de controle e pelos testes.
#include <guiddef.h>

// {7B0C4E52-9A3D-4F61-8E27-5D1A6C93B8F4}
inline constexpr GUID CLSID_OryonCamera =
    {0x7b0c4e52, 0x9a3d, 0x4f61, {0x8e, 0x27, 0x5d, 0x1a, 0x6c, 0x93, 0xb8, 0xf4}};
inline constexpr wchar_t kClsidTexto[] = L"{7B0C4E52-9A3D-4F61-8E27-5D1A6C93B8F4}";
inline constexpr wchar_t kNomeCamera[] = L"Oryon Camera";

inline constexpr unsigned kLargura = 1280;
inline constexpr unsigned kAltura = 720;
inline constexpr unsigned kQuadrosPorSegundo = 30;
