#pragma once
// Identidade da câmera, usada pela DLL, pelo programa de controle e pelos testes.
#include <guiddef.h>

// {7B0C4E52-9A3D-4F61-8E27-5D1A6C93B8F4}
inline constexpr GUID CLSID_OryonCamera =
    {0x7b0c4e52, 0x9a3d, 0x4f61, {0x8e, 0x27, 0x5d, 0x1a, 0x6c, 0x93, 0xb8, 0xf4}};
inline constexpr wchar_t kClsidTexto[] = L"{7B0C4E52-9A3D-4F61-8E27-5D1A6C93B8F4}";
inline constexpr wchar_t kNomeCamera[] = L"Oryon Camera";

// {2D6E1B0A-47C3-4B9E-9C58-0F3A7E61D2B7}: SID de quem ligou a câmera, o único usuário que pode enviar vídeo
inline constexpr GUID ORYON_USUARIO =
    {0x2d6e1b0a, 0x47c3, 0x4b9e, {0x9c, 0x58, 0x0f, 0x3a, 0x7e, 0x61, 0xd2, 0xb7}};

inline constexpr unsigned kLargura = 1280;
inline constexpr unsigned kAltura = 720;
inline constexpr unsigned kQuadrosPorSegundo = 30;
