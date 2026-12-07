cmake_minimum_required(VERSION 3.28)

project(SoloProject
    VERSION 0.1.0
    DESCRIPTION "DirectX 12 game prototype"
    LANGUAGES CXX
)

# DirectX 12 は Windows + MSVC 専用
if(NOT MSVC OR NOT WIN32)
    message(FATAL_ERROR "DirectX 12 requires Windows and MSVC. Use the 'vs2022' preset.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# vcpkg の x64-windows-static トリプレットに合わせて、CRT も静的リンクにする
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# 依存ライブラリのバージョンは vcpkg.json で管理する
find_package(directx-headers CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)

add_executable(SoloProject WIN32
    src/main.cpp
    src/app/App.cpp
    src/app/App.h
    src/gfx/Dx12Context.cpp
    src/gfx/Dx12Context.h
    src/gfx/SrvHeapAllocator.h
)

target_include_directories(SoloProject PRIVATE src)

target_compile_definitions(SoloProject PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
    # D3D のクリップ空間の深度は 0〜1（GLM の既定は OpenGL の -1〜1）
    GLM_FORCE_DEPTH_ZERO_TO_ONE
)

target_compile_options(SoloProject PRIVATE
    /W4
    /permissive-
    /utf-8
    /Zc:preprocessor
    /EHsc
)

target_link_libraries(SoloProject PRIVATE
    Microsoft::DirectX-Headers
    glm::glm
    imgui::imgui
    SDL3::SDL3
    d3d12
    dxgi
    dxguid
)

# Visual Studio のデバッグ実行は、リポジトリのルートを作業フォルダにする（assets/ を相対パスで読むため）
set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT SoloProject)
set_property(TARGET SoloProject PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
