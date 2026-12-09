#include "app/App.h"

#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <imgui_impl_dx12.h>
#include <imgui_impl_sdl3.h>
#include <tracy/Tracy.hpp>

#include <algorithm>
#include <cmath>

namespace app {

namespace {

constexpr int WindowWidth = 1600;
constexpr int WindowHeight = 900;
constexpr Uint32 MinimizedDelayMs = 16;
constexpr const char *TestMeshPath = "assets/Test/SM_BodyFemaleBase.glb";
constexpr const char *StageMeshPath = "assets/Stage01/SM_Stage01.msh";
constexpr const char *StageColliderPath = "assets/Stage01/SM_Stage01_Collider.msh";

// キャラが最初に立つ足元の位置
constexpr glm::vec3 PlayerStart{0.0f,0.5f,0.0f};

// 三人称視点の追従カメラ
constexpr float CameraDistance = 3.0f;
constexpr float CameraHeight = 1.8f;
constexpr float CameraLookHeight = 1.2f;
constexpr float CameraLookAhead = 1.0f;
constexpr glm::vec3 CameraUp{0.0f, 1.0f, 0.0f};
constexpr float CameraFovYDegrees = 45.0f;
constexpr float CameraNear = 0.1f;
constexpr float CameraFar = 100.0f;

// キャラの移動の速さ
constexpr float MoveSpeed = 2.0f;
constexpr float TurnSpeed = 2.0f;

// ウィンドウのドラッグで止まった後にキャラが大きく飛ばないようにする上限
constexpr float MaxDeltaTime = 0.1f;

// ワールドでの位置
struct Position {
    glm::vec3 Value{0.0f};
};

// Y軸周りの向き。 モデルの正面と同じ+zを向く
struct Facing {
    float Yaw = 0.0f;
};

// キーボードで動かすキャラに付けるタグ
struct Player {};

// 向きの角度から水平な前方向の単位ベクトルを作る
glm::vec3 getForward(const float Yaw) {
    return {std::sin(Yaw), 0.0f, std::cos(Yaw)};
}

} // namespace

// ウィンドウ・D3D12・ImGui を初期化し、ウィンドウが閉じるまでフレームを回す。
int App::run() {
    // ウィンドウを作る。HIGH_PIXEL_DENSITY で、高 DPI のモニターでも実ピクセル数で描く
    Window.reset(SDL_CreateWindow("SoloProject", WindowWidth, WindowHeight,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY));
    if (!Window) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_CreateWindow failed: %s", SDL_GetError());
        return 1;
    }

    // D3D12 には、SDL のウィンドウの中にある Win32 の HWND を渡す
    const auto Hwnd = static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(Window.get()), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    int PixelWidth = 0;
    int PixelHeight = 0;
    SDL_GetWindowSizeInPixels(Window.get(), &PixelWidth, &PixelHeight);
    if (!Graphics.initialize(Hwnd, static_cast<UINT>(PixelWidth), static_cast<UINT>(PixelHeight))) {
        return 1;
    }
    if (!initImGui()) {
        return 1;
    }

    // 表示する3Dモデルを読み込む
    if (!gfx::loadGltfMesh(TestMeshPath, TestMesh)) {
        return 1;
    }

    // 読み込んだモデルをGPUへ送り描く準備をする
    if (!TestMeshRenderer.initialize(Graphics.getDevice(), TestMesh)) {
        return 1;
    }

    // ステージのモデルを読み込んでGPUに送る｡
    gfx::MeshData StageMesh;
    if(!gfx::loadMshMesh(StageMeshPath,StageMesh)){
        return 1;
    }
    if(!StageMeshRenderer.initialize(Graphics.getDevice(),StageMesh)){
        return 1;
    }

    // 当たり判定用の簡単なステージを読み、Jolt に渡す
    gfx::MeshData StageCollider;
    if (!gfx::loadMshMesh(StageColliderPath, StageCollider)) {
        return 1;
    }
    if (!Physics.initialize(StageCollider, PlayerStart)) {
        return 1;
    }

    // キーボードで動かすキャラを置く
    PlayerEntity =
        World.entity("Player").add<Player>().set<Position>({PlayerStart}).set<Facing>({});

    // W/Sで前後、A/Dで向きを変える
    World.system<Position, Facing>("MovePlayerByKeyboard")
        .with<Player>()
        .each([this](flecs::iter &It, size_t, Position &PlayerPosition, Facing &PlayerFacing) {
            const float DeltaTime = std::min(It.delta_time(), MaxDeltaTime);
            const bool *Keys = SDL_GetKeyboardState(nullptr);

            // 向きを変える
            if (Keys[SDL_SCANCODE_A]) {
                PlayerFacing.Yaw += TurnSpeed * DeltaTime;
            }
            if (Keys[SDL_SCANCODE_D]) {
                PlayerFacing.Yaw -= TurnSpeed * DeltaTime;
            }

            // 今の向きの前方向へ進む
            float Move = 0.0f;
            if (Keys[SDL_SCANCODE_W]) {
                Move += 1.0f;
            }
            if (Keys[SDL_SCANCODE_S]) {
                Move -= 1.0f;
            }
            // 進みたい速度をJoltに渡して壁と床に沿って動いた後の位置を受け取る
            const glm::vec3 Velocity = getForward(PlayerFacing.Yaw) * (Move * MoveSpeed);
            PlayerPosition.Value = Physics.movePlayer(Velocity, DeltaTime);
        });

#if defined(_DEBUG)
    // Debug ビルドでは、ブラウザの Flecs Explorer（https://www.flecs.dev/explorer）から
    // 実行中のエンティティを覗けるようにする
    World.set<flecs::Rest>({});
    World.import<flecs::stats>();
#endif

    // メインループ
    bool Running = true;
    while (Running) {
        // 溜まったイベントをすべて処理する。ImGui にも同じイベントを渡す
        SDL_Event Event;
        while (SDL_PollEvent(&Event)) {
            ImGui_ImplSDL3_ProcessEvent(&Event);
            switch (Event.type) {
            case SDL_EVENT_QUIT:
                Running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                // 開発中の手間を減らすため、Esc で終了する
                if (Event.key.key == SDLK_ESCAPE) {
                    Running = false;
                }
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                if (!Graphics.resize(static_cast<UINT>(Event.window.data1),
                                     static_cast<UINT>(Event.window.data2))) {
                    Running = false;
                }
                break;
            default:
                break;
            }
        }

        // 登録されたシステムを1フレーム分実行する。経過時間は flecs が自動で測る
        World.progress();

        // 最小化中は描画せず、CPU を休ませる
        if (SDL_GetWindowFlags(Window.get()) & SDL_WINDOW_MINIMIZED) {
            SDL_Delay(MinimizedDelayMs);
            continue;
        }
        if (!renderFrame()) {
            Running = false;
        }
    }

    shutdownImGui();
    return 0;
}

// Dear ImGui を、SDL3 の入力と D3D12 の描画につないで初期化する。
bool App::initImGui() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();

    if (!ImGui_ImplSDL3_InitForD3D(Window.get())) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "ImGui_ImplSDL3_InitForD3D failed");
        return false;
    }

    // ImGui はフォントなどのテクスチャ用の記述子を、SrvAllocator から借りる
    SrvAllocator = gfx::SrvHeapAllocator(Graphics.getSrvHeap(), gfx::Dx12Context::SrvHeapCapacity,
                                         Graphics.getSrvDescriptorSize());
    ImGui_ImplDX12_InitInfo Info{};
    Info.Device = Graphics.getDevice();
    Info.CommandQueue = Graphics.getCommandQueue();
    Info.NumFramesInFlight = static_cast<int>(gfx::Dx12Context::FrameCount);
    Info.RTVFormat = gfx::Dx12Context::RenderTargetFormat;
    Info.SrvDescriptorHeap = Graphics.getSrvHeap();
    Info.UserData = &SrvAllocator;
    Info.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo *InitInfo,
                                   D3D12_CPU_DESCRIPTOR_HANDLE *CpuHandle,
                                   D3D12_GPU_DESCRIPTOR_HANDLE *GpuHandle) {
        static_cast<gfx::SrvHeapAllocator *>(InitInfo->UserData)->allocate(CpuHandle, GpuHandle);
    };
    Info.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo *InitInfo,
                                  D3D12_CPU_DESCRIPTOR_HANDLE CpuHandle,
                                  D3D12_GPU_DESCRIPTOR_HANDLE) {
        static_cast<gfx::SrvHeapAllocator *>(InitInfo->UserData)->free(CpuHandle);
    };
    if (!ImGui_ImplDX12_Init(&Info)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "ImGui_ImplDX12_Init failed");
        return false;
    }
    return true;
}

// GPU が ImGui の資源を使い終わるのを待ってから、ImGui を終了する。
void App::shutdownImGui() {
    Graphics.waitForGpu();
    ImGui_ImplDX12_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

// 1フレーム分の UI を組み立て、描画して表示する。デバイスが使えなくなったら false を返す。
bool App::renderFrame() {
    // Tracy で、この関数にかかった CPU 時間を計測する
    ZoneScoped;

    // UI を組み立てる
    ImGui_ImplDX12_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    drawDebugUi();
    ImGui::Render();

    // 画面を塗りつぶし、その上に UI を描いて表示する
    if (!Graphics.beginFrame(ClearColor)) {
        return false;
    }
    ID3D12GraphicsCommandList *CommandList = Graphics.getCommandList();

    // キャラの位置と向きからモデルを置く行列と追従カメラの行列を作り、モデルを描く
    const Position &PlayerPosition = PlayerEntity.get<Position>();
    const Facing &PlayerFacing = PlayerEntity.get<Facing>();
    const glm::vec3 Forward = getForward(PlayerFacing.Yaw);
    glm::mat4 Model = glm::translate(glm::mat4(1.0f), PlayerPosition.Value);
    Model = glm::rotate(Model, PlayerFacing.Yaw, CameraUp);

    // カメラはキャラの背後に置く
    const glm::vec3 CameraPosition =
        PlayerPosition.Value - Forward * CameraDistance + CameraUp * CameraHeight;
    const glm::vec3 CameraTarget =
        PlayerPosition.Value + Forward * CameraLookAhead + CameraUp * CameraLookHeight;
    const float Aspect =
        static_cast<float>(Graphics.getWidth()) / static_cast<float>(Graphics.getHeight());
    const glm::mat4 View = glm::lookAt(CameraPosition, CameraTarget, CameraUp);
    const glm::mat4 Projection =
        glm::perspective(glm::radians(CameraFovYDegrees), Aspect, CameraNear, CameraFar);

    // キャラを描く
    CommandList->BeginEvent(1, "Mesh", sizeof("Mesh"));
    TestMeshRenderer.draw(CommandList, Projection * View, Model);
    CommandList->EndEvent();

    // ステージを描く
    CommandList->BeginEvent(1,"Stage",sizeof("Stage"));
    StageMeshRenderer.draw(CommandList,Projection * View, glm::mat4(1.0f));
    CommandList->EndEvent();

    ID3D12DescriptorHeap *Heaps[] = {Graphics.getSrvHeap()};
    CommandList->SetDescriptorHeaps(1, Heaps);
    // PIX の GPU キャプチャで、この範囲が "ImGui" という名前で表示される
    // （第1引数の 1 は「文字列が ANSI」という意味。第3引数は終端の '\0' を含むバイト数）
    CommandList->BeginEvent(1, "ImGui", sizeof("ImGui"));
    ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), CommandList);
    CommandList->EndEvent();
    Graphics.endFrame();

    // Tracy に、1フレームの区切りを知らせる
    FrameMark;
    return true;
}

// 開発用の情報ウィンドウを描く。
void App::drawDebugUi() {
    const ImGuiIO &Io = ImGui::GetIO();
    ImGui::Begin("SoloProject");
    ImGui::Text("%.2f ms (%.0f FPS)", 1000.0f / Io.Framerate, Io.Framerate);
    ImGui::Text("Back buffer: %u x %u", Graphics.getWidth(), Graphics.getHeight());
    ImGui::Text("Mesh: %zu vertices, %zu triangles", TestMesh.Vertices.size(),
                TestMesh.Indices.size() / 3);
    ImGui::ColorEdit3("Clear color", glm::value_ptr(ClearColor));
    ImGui::Checkbox("Dear ImGui demo", &ShowDemo);
    ImGui::TextDisabled("Esc: quit");
    ImGui::End();

    if (ShowDemo) {
        ImGui::ShowDemoWindow(&ShowDemo);
    }
}

} // namespace app
