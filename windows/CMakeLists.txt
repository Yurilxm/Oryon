cmake_minimum_required(VERSION 3.22)
project(Oryon LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Runtime embutido: a DLL roda em serviços do Windows e não deve depender do redistribuível
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00 NTDDI_VERSION=0x0A00000C)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/WX;/utf-8;/permissive-;/EHsc>")
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/wd4324>") # alinhamento dentro do wrl/module.h, do SDK
include_directories(comum)

add_library(imagem STATIC comum/Imagem.cpp)

add_library(OryonCameraVirtual SHARED
    Oryon.CameraVirtual/Dll.cpp Oryon.CameraVirtual/Fonte.cpp Oryon.CameraVirtual/Fluxo.cpp Oryon.CameraVirtual/Oryon.rc Oryon.CameraVirtual/Oryon.def)
target_link_libraries(OryonCameraVirtual PRIVATE imagem mf mfplat mfuuid mfsensorgroup ole32 advapi32 runtimeobject)

add_executable(oryon-camera Oryon.Camera/main.cpp)
target_link_libraries(oryon-camera PRIVATE mf mfplat mfreadwrite mfuuid mfsensorgroup ole32 oleaut32 advapi32 strmiids)

# Decodificador H.264 e controle da câmera virtual, chamados pelo app em C#
add_library(OryonNativo SHARED Oryon.Nativo/Nativo.cpp)
target_link_libraries(OryonNativo PRIVATE imagem mfplat mfuuid mfsensorgroup ole32 advapi32 wmcodecdspuuid)

enable_testing()
add_executable(imagem-teste testes/imagem_teste.cpp)
target_link_libraries(imagem-teste PRIVATE imagem)
add_test(NAME imagem COMMAND imagem-teste)

add_executable(dll-teste testes/dll_teste.cpp)
target_link_libraries(dll-teste PRIVATE imagem mf mfplat mfreadwrite mfuuid mfsensorgroup ole32 advapi32)
add_test(NAME dll COMMAND dll-teste $<TARGET_FILE:OryonCameraVirtual>)
set_tests_properties(imagem dll PROPERTIES TIMEOUT 60)
