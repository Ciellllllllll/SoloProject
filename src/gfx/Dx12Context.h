#pragma once

#include <windows.h>

// Windows SDK の古い d3d12.h ではなく、DirectX-Headers（vcpkg）の新しい版を使う
#include <directx/d3d12.h>
#include <dxgi1_6.h>
#include <glm/vec4.hpp>
#include <wrl/client.h>

namespace gfx {

// D3D12 の基本オブジェクト（デバイス、コマンドキュー、スワップチェーン、
// フレームごとのコマンドアロケーター、フェンス、RTV / SRV ヒープ）を持ち、
// 1フレームの流れを管理する。
//
// 1フレームの使い方: beginFrame() → getCommandList() に描画を記録 → endFrame()
class Dx12Context {
public:
    static constexpr UINT FrameCount = 3;
    static constexpr UINT SrvHeapCapacity = 256;
    static constexpr DXGI_FORMAT RenderTargetFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
    static constexpr DXGI_FORMAT DepthFormat = DXGI_FORMAT_D32_FLOAT;

    Dx12Context() = default;
    ~Dx12Context();

    Dx12Context(const Dx12Context &) = delete;
    Dx12Context &operator=(const Dx12Context &) = delete;

    bool initialize(HWND Window, UINT BackBufferWidth, UINT BackBufferHeight);
    bool resize(UINT NewWidth, UINT NewHeight);
    bool beginFrame(const glm::vec4 &ClearColor);
    void endFrame();
    void waitForGpu();

    ID3D12Device *getDevice() const { return Device.Get(); }
    ID3D12CommandQueue *getCommandQueue() const { return CommandQueue.Get(); }
    ID3D12GraphicsCommandList *getCommandList() const { return CommandList.Get(); }
    ID3D12DescriptorHeap *getSrvHeap() const { return SrvHeap.Get(); }
    UINT getSrvDescriptorSize() const { return SrvDescriptorSize; }
    UINT getWidth() const { return Width; }
    UINT getHeight() const { return Height; }

private:
    bool createDeviceAndQueue();
    bool createSwapChain(HWND Window);
    bool createFrameResources();
    bool createBackBuffers();
    bool createDepthBuffer();
    void waitForFenceValue(UINT64 Value);

    template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

    ComPtr<IDXGIFactory6> Factory;
    ComPtr<ID3D12Device> Device;
    ComPtr<ID3D12CommandQueue> CommandQueue;
    ComPtr<IDXGISwapChain3> SwapChain;
    ComPtr<ID3D12DescriptorHeap> RtvHeap;
    ComPtr<ID3D12DescriptorHeap> SrvHeap;
    ComPtr<ID3D12Resource> BackBuffers[FrameCount];
    ComPtr<ID3D12DescriptorHeap> DsvHeap;
    ComPtr<ID3D12Resource> DepthBuffer;
    ComPtr<ID3D12CommandAllocator> CommandAllocators[FrameCount];
    ComPtr<ID3D12GraphicsCommandList> CommandList;
    ComPtr<ID3D12Fence> Fence;
    HANDLE FenceEvent = nullptr;

    UINT RtvDescriptorSize = 0;
    UINT SrvDescriptorSize = 0;
    UINT Width = 0;
    UINT Height = 0;
    UINT FrameIndex = 0;
    UINT64 LastFenceValue = 0;
    UINT64 FrameFenceValues[FrameCount] = {};
    bool DeviceLost = false;
};

} // namespace gfx
