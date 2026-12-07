#include "app/App.h"

#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <imgui_impl_dx12.h>
#include <imgui_impl_sdl3.h>
#include <tracy/Tracy.hpp>

namespace app {

namespace {

constexpr int WindowWidth = 1600;
constexpr int WindowHeight = 900;
constexpr Uint32 MinimizedDelayMs = 16;
constexpr const char *TestMeshPath = "assets/Test/SM_BodyFemaleBase.glb";

// モデルを見るカメラ。glTFはYが上でモデルの正面は+Z
constexpr glm::vec3 CameraPosition{0.0f, 0.9f, 3.0f};
constexpr glm::vec3 CameraTarget{0.0f, 0.85f, 0.0f};
constexpr glm::vec3 CameraUp{0.0f, 1.0f, 0.0f};
constexpr float CameraFovYDegrees = 45.0f;
constexpr float CameraNear = 0.1f;
constexpr float CameraFar = 100.0f;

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

    // カメラの行列を作り、モデルを描く
    const float Aspect =
        static_cast<float>(Graphics.getWidth()) / static_cast<float>(Graphics.getHeight());
    const glm::mat4 View = glm::lookAt(CameraPosition, CameraTarget, CameraUp);
    const glm::mat4 Projection =
        glm::perspective(glm::radians(CameraFovYDegrees), Aspect, CameraNear, CameraFar);
    CommandList->BeginEvent(1, "Mesh", sizeof("Mesh"));
    TestMeshRenderer.draw(CommandList, Projection * View);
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
