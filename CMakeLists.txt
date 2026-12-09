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
find_package(flecs CONFIG REQUIRED)
find_package(glaze CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(Jolt CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(Tracy CONFIG REQUIRED)

# シェーダーはビルド時に dxc.exe（DIRECTX_DXC_TOOL）で .cso へコンパイルするので、DLL はリンクしない
find_package(directx-dxc CONFIG REQUIRED)

# ヘッダ1つだけのライブラリ。実装は、使う .cpp の1つで XXX_IMPLEMENTATION を定義して取り込む
find_package(Stb REQUIRED)
find_path(CGLTF_INCLUDE_DIR cgltf.h REQUIRED)
find_path(MINIAUDIO_INCLUDE_DIR miniaudio.h REQUIRED)

add_executable(SoloProject WIN32
    src/main.cpp
    src/app/App.cpp
    src/app/App.h
    src/gfx/CheckResult.h
    src/gfx/Dx12Context.cpp
    src/gfx/Dx12Context.h
    src/gfx/MeshData.cpp
    src/gfx/MeshData.h
    src/gfx/MeshRenderer.cpp
    src/gfx/MeshRenderer.h
    src/gfx/SrvHeapAllocator.h
    src/physics/PhysicsWorld.cpp
    src/physics/PhysicsWorld.h
)

# シェーダーをビルド時にdxc.exeでcsoへコンパイルする。
get_property(IS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(IS_MULTI_CONFIG)
    set(SHADER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/shaders")
else()
    set(SHADER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
endif()

set(SHADER_SOURCES
    shaders/Mesh_PS.hlsl
    shaders/Mesh_VS.hlsl
)
set(SHADER_OUTPUTS "")
foreach(SHADER_SOURCE IN LISTS SHADER_SOURCES)
    # ファイル名の末尾からシェーダーモデル6.0のプロファイルを決める
    get_filename_component(SHADER_NAME "${SHADER_SOURCE}" NAME_WE)
    if(SHADER_NAME MATCHES "_VS$")
        set(SHADER_PROFILE vs_6_0)
    elseif(SHADER_NAME MATCHES "_PS$")
        set(SHADER_PROFILE ps_6_0)
    else()
        message(FATAL_ERROR "Shader file name must end with _VS or _PS: ${SHADER_SOURCE}")
    endif()

    set(SHADER_OUTPUT "${SHADER_OUTPUT_DIR}/${SHADER_NAME}.cso")
    add_custom_command(
        OUTPUT "${SHADER_OUTPUT}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${SHADER_OUTPUT_DIR}"
        COMMAND "${DIRECTX_DXC_TOOL}" -T ${SHADER_PROFILE} -E main -Fo "${SHADER_OUTPUT}"
                "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_SOURCE}"
        DEPENDS "${SHADER_SOURCE}"
        COMMENT "Compiling ${SHADER_SOURCE}"
        VERBATIM
    )
    list(APPEND SHADER_OUTPUTS "${SHADER_OUTPUT}")
endforeach()

# exeをビルドする前にシェーダーのコンパイルを済ませる
add_custom_target(Shaders DEPENDS ${SHADER_OUTPUTS})
add_dependencies(SoloProject Shaders)

target_include_directories(SoloProject PRIVATE
    src
    ${Stb_INCLUDE_DIR}
    ${CGLTF_INCLUDE_DIR}
    ${MINIAUDIO_INCLUDE_DIR}
)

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
    flecs::flecs_static
    glaze::glaze
    glm::glm
    imgui::imgui
    Jolt::Jolt
    SDL3::SDL3
    Tracy::TracyClient
    d3d12
    dxgi
    dxguid
)

# Visual Studio のデバッグ実行は、リポジトリのルートを作業フォルダにする（assets/ を相対パスで読むため）
set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT SoloProject)
set_property(TARGET SoloProject PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
