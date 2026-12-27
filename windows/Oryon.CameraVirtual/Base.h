#pragma once
#include <windows.h>
#include <initguid.h>
#include <cguid.h> // antes de ks.h, que redefine GUID_NULL como macro

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mfvirtualcamera.h>
#include <ks.h>
#include <ksproxy.h>
#include <ksmedia.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <wrl/module.h>

#include "Oryon.h"

using Microsoft::WRL::ChainInterfaces;
using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

#define TENTE(expr) do { const HRESULT hr_ = (expr); if (FAILED(hr_)) return hr_; } while (0)

inline constexpr LONGLONG kDuracaoQuadro = 10'000'000 / kQuadrosPorSegundo; // 100 ns
inline constexpr HRESULT kConjuntoInexistente = __HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
