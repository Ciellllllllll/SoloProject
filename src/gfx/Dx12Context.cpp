#include "gfx/Dx12Context.h"

#include "gfx/CheckResult.h"

#include <SDL3/SDL_log.h>
#include <directx/d3dx12.h>
#include <glm/gtc/type_ptr.hpp>

#include <string>

namespace gfx {

namespace {
// 深度バッファの初期値
constexpr float FarDepth = 1.0f;

// ワイド文字列（GPU 名など）を、ログ用の UTF-8 文字列に変換する。
std::string toUtf8(const wchar_t *Text) {
    const int Length = WideCharToMultiByte(CP_UTF8, 0, Text, -1, nullptr, 0, nullptr, nullptr);
    if (Length <= 1) {
        return {};
    }
    std::string Result(static_cast<size_t>(Length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, Text, -1, Result.data(), Length, nullptr, nullptr);
    return Result;
}

} // namespace

// GPU の処理が終わるのを待ってから破棄する。D3D12 オブジェクトは ComPtr が解放する。
Dx12Context::~Dx12Context() {
    waitForGpu();
    if (FenceEvent) {
        CloseHandle(FenceEvent);
    }
}

// D3D12 の基本オブジェクトをすべて作る。失敗したら false を返す。
bool Dx12Context::initialize(HWND Window, UINT BackBufferWidth, UINT BackBufferHeight) {
    Width = BackBufferWidth;
    Height = BackBufferHeight;

#if defined(_DEBUG)
    // Debug ビルドでは、API の誤用を出力ウィンドウに知らせるデバッグレイヤーを有効にする
    ComPtr<ID3D12Debug> Debug;
    if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&Debug)))) {
        Debug->EnableDebugLayer();
    } else {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "D3D12 debug layer unavailable (install the Graphics Tools feature)");
    }
#endif

    if (!createDeviceAndQueue()) {
        return false;
    }
    if (!createSwapChain(Window)) {
        return false;
    }
    if (!createFrameResources()) {
        return false;
    }

    SDL_Log("D3D12 initialized (%ux%u, %u back buffers)", Width, Height, FrameCount);
    return true;
}

// 高性能な GPU を選んでデバイスを作り、描画用のコマンドキューを作る。
bool Dx12Context::createDeviceAndQueue() {
    UINT FactoryFlags = 0;
#if defined(_DEBUG)
    FactoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
#endif
    if (!checkResult(CreateDXGIFactory2(FactoryFlags, IID_PPV_ARGS(&Factory)),
                     "CreateDXGIFactory2")) {
        return false;
    }

    // 性能の高い順に GPU を調べ、ソフトウェア描画ではない D3D12 対応の GPU を選ぶ
    for (UINT Index = 0;; ++Index) {
        ComPtr<IDXGIAdapter1> Adapter;
        if (Factory->EnumAdapterByGpuPreference(Index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                IID_PPV_ARGS(&Adapter)) == DXGI_ERROR_NOT_FOUND) {
            break;
        }

        DXGI_ADAPTER_DESC1 Desc{};
        Adapter->GetDesc1(&Desc);
        if (Desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
            continue;
        }
        if (SUCCEEDED(D3D12CreateDevice(Adapter.Get(), D3D_FEATURE_LEVEL_11_0,
                                        IID_PPV_ARGS(&Device)))) {
            SDL_Log("GPU: %s", toUtf8(Desc.Description).c_str());
            break;
        }
    }
    if (!Device) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "No D3D12-capable GPU found");
        return false;
    }

    // 描画用（DIRECT）のコマンドキューを作る
    D3D12_COMMAND_QUEUE_DESC QueueDesc{};
    QueueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    return checkResult(Device->CreateCommandQueue(&QueueDesc, IID_PPV_ARGS(&CommandQueue)),
                       "CreateCommandQueue");
}

// FrameCount 枚のバックバッファを持つスワップチェーンを作る。
bool Dx12Context::createSwapChain(HWND Window) {
    DXGI_SWAP_CHAIN_DESC1 Desc{};
    Desc.Width = Width;
    Desc.Height = Height;
    Desc.Format = RenderTargetFormat;
    Desc.SampleDesc.Count = 1;
    Desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    Desc.BufferCount = FrameCount;
    Desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    ComPtr<IDXGISwapChain1> SwapChain1;
    if (!checkResult(Factory->CreateSwapChainForHwnd(CommandQueue.Get(), Window, &Desc, nullptr,
                                                     nullptr, &SwapChain1),
                     "CreateSwapChainForHwnd")) {
        return false;
    }

    // Alt+Enter の全画面切り替えは、必要になったらゲーム側で実装する
    Factory->MakeWindowAssociation(Window, DXGI_MWA_NO_ALT_ENTER);

    if (!checkResult(SwapChain1.As(&SwapChain), "QueryInterface(IDXGISwapChain3)")) {
        return false;
    }
    FrameIndex = SwapChain->GetCurrentBackBufferIndex();
    return true;
}

// 記述子ヒープ、バックバッファ、コマンドアロケーター、コマンドリスト、フェンスを作る。
bool Dx12Context::createFrameResources() {
    // バックバッファ用の RTV ヒープ
    D3D12_DESCRIPTOR_HEAP_DESC RtvHeapDesc{};
    RtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    RtvHeapDesc.NumDescriptors = FrameCount;
    if (!checkResult(Device->CreateDescriptorHeap(&RtvHeapDesc, IID_PPV_ARGS(&RtvHeap)),
                     "CreateDescriptorHeap(RTV)")) {
        return false;
    }
    RtvDescriptorSize = Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    if (!createBackBuffers()) {
        return false;
    }

    // 深度バッファ用のDSVヒープ。深度バッファは全フレームで1枚を使い回す。
    D3D12_DESCRIPTOR_HEAP_DESC DsvHeapDesc{};
    DsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    DsvHeapDesc.NumDescriptors = 1;
    if (!checkResult(Device->CreateDescriptorHeap(&DsvHeapDesc, IID_PPV_ARGS(&DsvHeap)),
                     "CreateDescriptorHeap(DSV)")) {
        return false;
    }
    if (!createDepthBuffer()) {
        return false;
    }

    // テクスチャ用の SRV ヒープ。シェーダーから参照するので SHADER_VISIBLE にする
    D3D12_DESCRIPTOR_HEAP_DESC SrvHeapDesc{};
    SrvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    SrvHeapDesc.NumDescriptors = SrvHeapCapacity;
    SrvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (!checkResult(Device->CreateDescriptorHeap(&SrvHeapDesc, IID_PPV_ARGS(&SrvHeap)),
                     "CreateDescriptorHeap(SRV)")) {
        return false;
    }
    SrvDescriptorSize =
        Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    // GPU が前のフレームを処理中でも記録できるよう、アロケーターはフレームごとに持つ
    for (auto &Allocator : CommandAllocators) {
        if (!checkResult(Device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                        IID_PPV_ARGS(&Allocator)),
                         "CreateCommandAllocator")) {
            return false;
        }
    }

    // コマンドリストは1つを使い回す。作成直後は記録中なので、いったん閉じる
    if (!checkResult(Device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
                                               CommandAllocators[0].Get(), nullptr,
                                               IID_PPV_ARGS(&CommandList)),
                     "CreateCommandList")) {
        return false;
    }
    CommandList->Close();

    // CPU が GPU の完了を待つためのフェンスとイベント
    if (!checkResult(Device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&Fence)),
                     "CreateFence")) {
        return false;
    }
    FenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!FenceEvent) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "CreateEventW failed: %lu", GetLastError());
        return false;
    }
    return true;
}

// スワップチェーンのバックバッファを取り出し、それぞれに RTV を作る。
bool Dx12Context::createBackBuffers() {
    CD3DX12_CPU_DESCRIPTOR_HANDLE RtvHandle(RtvHeap->GetCPUDescriptorHandleForHeapStart());
    for (UINT I = 0; I < FrameCount; ++I) {
        if (!checkResult(SwapChain->GetBuffer(I, IID_PPV_ARGS(&BackBuffers[I])),
                         "SwapChain::GetBuffer")) {
            return false;
        }
        Device->CreateRenderTargetView(BackBuffers[I].Get(), nullptr, RtvHandle);
        RtvHandle.Offset(1, RtvDescriptorSize);
    }
    return true;
}

// バックバッファと同じ大きさの深度バッファとそのDSVを作る
bool Dx12Context::createDepthBuffer() {
    // GPU専用のヒープ（DEFAULT）に作る。ずっと使うので作る時にDEPTH_WRITEの状態にしておいてフレーム中に状態を切り替えない。
    const CD3DX12_HEAP_PROPERTIES HeapProperties(D3D12_HEAP_TYPE_DEFAULT);
    const auto Desc = CD3DX12_RESOURCE_DESC::Tex2D(DepthFormat, Width, Height, 1, 1, 1, 0,
                                                   D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);

    // 毎フレーム塗りつぶす値を作成時に伝えておくとGPUが早く塗りつぶせる
    const CD3DX12_CLEAR_VALUE ClearValue(DepthFormat, FarDepth, 0);
    if (!checkResult(Device->CreateCommittedResource(&HeapProperties, D3D12_HEAP_FLAG_NONE, &Desc,
                                                     D3D12_RESOURCE_STATE_DEPTH_WRITE, &ClearValue,
                                                     IID_PPV_ARGS(&DepthBuffer)),
                     "CreateCommittedResource(Depth)")) {
        return false;
    }
    Device->CreateDepthStencilView(DepthBuffer.Get(), nullptr,
                                   DsvHeap->GetCPUDescriptorHandleForHeapStart());
    return true;
}

// ウィンドウのサイズに合わせて、バックバッファを作り直す。
bool Dx12Context::resize(UINT NewWidth, UINT NewHeight) {
    // 初期化前と、サイズが変わっていないときは何もしない
    if (!SwapChain) {
        return true;
    }
    if (NewWidth == Width && NewHeight == Height) {
        return true;
    }

    // GPU が使い終わるのを待ってから、古いバックバッファの参照を外してサイズを変える
    waitForGpu();
    for (auto &BackBuffer : BackBuffers) {
        BackBuffer.Reset();
    }
    DepthBuffer.Reset();
    if (!checkResult(SwapChain->ResizeBuffers(0, NewWidth, NewHeight, DXGI_FORMAT_UNKNOWN, 0),
                     "ResizeBuffers")) {
        return false;
    }

    Width = NewWidth;
    Height = NewHeight;
    FrameIndex = SwapChain->GetCurrentBackBufferIndex();
    if (!createBackBuffers()) {
        return false;
    }
    return createDepthBuffer();
}

// フレームの記録を始め、バックバッファを描画先にして ClearColor で塗りつぶす。
// デバイスが使えなくなっていたら false を返す。
bool Dx12Context::beginFrame(const glm::vec4 &ClearColor) {
    if (DeviceLost) {
        return false;
    }

    // このバックバッファを前回使ったフレームが、GPU で終わるまで待つ
    FrameIndex = SwapChain->GetCurrentBackBufferIndex();
    waitForFenceValue(FrameFenceValues[FrameIndex]);

    // 終わったフレームのアロケーターを空にして、記録を始める
    CommandAllocators[FrameIndex]->Reset();
    CommandList->Reset(CommandAllocators[FrameIndex].Get(), nullptr);

    // バックバッファを「表示用」から「描画先」に切り替えて、塗りつぶす
    const auto Barrier = CD3DX12_RESOURCE_BARRIER::Transition(BackBuffers[FrameIndex].Get(),
                                                              D3D12_RESOURCE_STATE_PRESENT,
                                                              D3D12_RESOURCE_STATE_RENDER_TARGET);
    CommandList->ResourceBarrier(1, &Barrier);
    const CD3DX12_CPU_DESCRIPTOR_HANDLE Rtv(RtvHeap->GetCPUDescriptorHandleForHeapStart(),
                                            static_cast<INT>(FrameIndex), RtvDescriptorSize);
    const D3D12_CPU_DESCRIPTOR_HANDLE Dsv = DsvHeap->GetCPUDescriptorHandleForHeapStart();
    CommandList->OMSetRenderTargets(1, &Rtv, FALSE, &Dsv);
    CommandList->ClearRenderTargetView(Rtv, glm::value_ptr(ClearColor), 0, nullptr);
    CommandList->ClearDepthStencilView(Dsv, D3D12_CLEAR_FLAG_DEPTH, FarDepth, 0, 0, nullptr);

    // 描く範囲をバックバッファ全体にする
    const CD3DX12_VIEWPORT Viewport(0.0f, 0.0f, static_cast<float>(Width),
                                    static_cast<float>(Height));
    const CD3DX12_RECT Scissor(0, 0, static_cast<LONG>(Width), static_cast<LONG>(Height));
    CommandList->RSSetViewports(1, &Viewport);
    CommandList->RSSetScissorRects(1, &Scissor);
    return true;
}

// 記録したコマンドを GPU に送り、画面に表示する。
void Dx12Context::endFrame() {
    // バックバッファを「描画先」から「表示用」に戻して、記録を終える
    const auto Barrier = CD3DX12_RESOURCE_BARRIER::Transition(BackBuffers[FrameIndex].Get(),
                                                              D3D12_RESOURCE_STATE_RENDER_TARGET,
                                                              D3D12_RESOURCE_STATE_PRESENT);
    CommandList->ResourceBarrier(1, &Barrier);
    CommandList->Close();

    // 実行して表示する。VSync を待つ（同期間隔 1）
    ID3D12CommandList *Lists[] = {CommandList.Get()};
    CommandQueue->ExecuteCommandLists(1, Lists);
    const HRESULT Result = SwapChain->Present(1, 0);
    if (Result == DXGI_ERROR_DEVICE_REMOVED || Result == DXGI_ERROR_DEVICE_RESET) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Device lost: reason=0x%08X",
                     static_cast<unsigned int>(Device->GetDeviceRemovedReason()));
        DeviceLost = true;
        return;
    }

    // このフレームの完了を、次にこのバックバッファを使うときに待てるよう記録する
    ++LastFenceValue;
    CommandQueue->Signal(Fence.Get(), LastFenceValue);
    FrameFenceValues[FrameIndex] = LastFenceValue;
}

// GPU に送ったすべての処理が終わるまで待つ。
void Dx12Context::waitForGpu() {
    if (!CommandQueue || !Fence) {
        return;
    }
    ++LastFenceValue;
    CommandQueue->Signal(Fence.Get(), LastFenceValue);
    waitForFenceValue(LastFenceValue);
}

// フェンスが Value に届くまで、CPU を止めて待つ。
void Dx12Context::waitForFenceValue(UINT64 Value) {
    if (Fence->GetCompletedValue() >= Value) {
        return;
    }
    Fence->SetEventOnCompletion(Value, FenceEvent);
    WaitForSingleObject(FenceEvent, INFINITE);
}

} // namespace gfx
