#pragma once

#include "gfx/Dx12Context.h"
#include "gfx/MeshData.h"
#include "gfx/MeshRenderer.h"
#include "gfx/SrvHeapAllocator.h"
#include "physics/PhysicsWorld.h"

#include <SDL3/SDL_video.h>
#include <flecs.h>
#include <glm/vec4.hpp>

#include <memory>

namespace app {

// ウィンドウ（SDL3）・D3D12・デバッグ UI（Dear ImGui）・ECS（flecs）を持ち、メインループを回す。
// ゲームの処理は World にシステムとして登録し、デバッグ表示は drawDebugUi() に書く。
class App {
public:
    // 初期化してメインループを実行し、終了コードを返す。
    int run();

private:
    // unique_ptr が SDL のウィンドウを破棄するときに呼ぶ
    struct SdlWindowDeleter {
        void operator()(SDL_Window *Window) const { SDL_DestroyWindow(Window); }
    };

    bool initImGui();
    void shutdownImGui();
    bool renderFrame();
    void drawDebugUi();

    // Graphics より先に宣言し、スワップチェーンの後でウィンドウが破棄されるようにする
    std::unique_ptr<SDL_Window, SdlWindowDeleter> Window;
    // GraphicsのデストラクタがGPUの完了を待った後で頂点バッファが破棄されるようにする
    gfx::MeshRenderer TestMeshRenderer;
    gfx::MeshRenderer StageMeshRenderer;
    gfx::Dx12Context Graphics;
    gfx::SrvHeapAllocator SrvAllocator;
    // ゲームの当たり判定とプレイヤーの移動
    physics::PhysicsWorld Physics;
    // ゲームのエンティティ・コンポーネント・システムをすべて持つ
    flecs::world World;
    // キーボードで動かすキャラ
    flecs::entity PlayerEntity;

    bool ShowDemo = false;
    glm::vec4 ClearColor{0.06f, 0.07f, 0.09f, 1.0f};
    gfx::MeshData TestMesh;
};

} // namespace app
