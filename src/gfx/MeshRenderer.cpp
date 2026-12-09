#include "gfx/MeshRenderer.h"

#include "gfx/CheckResult.h"
#include "gfx/Dx12Context.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>
#include <directx/d3dx12.h>
#include <glm/gtc/type_ptr.hpp>

#include <climits>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace gfx {
namespace {
// ルート定数で送る
constexpr UINT MatrixFloatCount = sizeof(glm::mat4) / sizeof(float);

// exeと同じフォルダのshaders/からcso（コンパイルしたシェーダー）を読む。
std::vector<char> loadShader(const char *Filename) {

    // SDL_GetBasePath()はEXEのあるフォルダを末尾の区切り文字付きで返す
    const std::string Path = std::string(SDL_GetBasePath()) + "shaders/" + Filename;
    std::size_t Size = 0;
    void *Data = SDL_LoadFile(Path.c_str(), &Size);
    if (!Data) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_LoadFile failed: %s(%s)", Path.c_str(),
                     SDL_GetError());
        return {};
    }

    // SDLが確保したメモリはSDL_freeで返すのでvectorに写してから返す
    const char *Bytes = static_cast<const char *>(Data);
    std::vector<char> Shader(Bytes, Bytes + Size);
    SDL_free(Data);
    return Shader;
}

// CPUから書き込めるヒープにバッファを作ってDataを写す
bool createUploadBuffer(ID3D12Device *Device, const void *Data, UINT64 Size,
                        Microsoft::WRL::ComPtr<ID3D12Resource> &OutBuffer) {
    // バッファを作る
    const CD3DX12_HEAP_PROPERTIES HeapProperties(D3D12_HEAP_TYPE_UPLOAD);
    const auto Desc = CD3DX12_RESOURCE_DESC::Buffer(Size);
    if (!checkResult(Device->CreateCommittedResource(&HeapProperties, D3D12_HEAP_FLAG_NONE, &Desc,
                                                     D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                     IID_PPV_ARGS(&OutBuffer)),
                     "CreateCommittedResource(Upload)")) {
        return false;
    }

    // CPUのアドレスに割り当て、データを写して割り当てを外す（MapとUnmap）
    void *Mapped = nullptr;
    const CD3DX12_RANGE NoRead(0, 0);
    if (!checkResult(OutBuffer->Map(0, &NoRead, &Mapped), "ID3D12Resource::Map")) {
        return false;
    }
    std::memcpy(Mapped, Data, static_cast<std::size_t>(Size));
    OutBuffer->Unmap(0, nullptr);
    return true;
}
} // namespace

// メッシュを描くためのパイプラインとバッファを作る
bool MeshRenderer::initialize(ID3D12Device *Device, const MeshData &Mesh) {
    if (!createPipeline(Device)) {
        return false;
    }
    return createBuffers(Device, Mesh);
}

// ルートシグネチャとパイプラインステートを作る
bool MeshRenderer::createPipeline(ID3D12Device *Device) {
    // ViewProjectionとModelの行列2つ分を、ルート定数で送る
    CD3DX12_ROOT_PARAMETER CameraParameter;
    CameraParameter.InitAsConstants(MatrixFloatCount * 2, 0, 0, D3D12_SHADER_VISIBILITY_VERTEX);
    const CD3DX12_ROOT_SIGNATURE_DESC RootDesc(
        1, &CameraParameter, 0, nullptr,
        D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

    // ルートシグネチャは一旦バイトにシリアライズ
    Microsoft::WRL::ComPtr<ID3DBlob> Serialized;
    Microsoft::WRL::ComPtr<ID3DBlob> Error;
    if (FAILED(D3D12SerializeRootSignature(&RootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &Serialized,
                                           &Error))) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "D3D12SerializeRootSignature failed: %s",
                     Error ? static_cast<const char *>(Error->GetBufferPointer()) : "");
        return false;
    }
    if (!checkResult(Device->CreateRootSignature(0, Serialized->GetBufferPointer(),
                                                 Serialized->GetBufferSize(),
                                                 IID_PPV_ARGS(&RootSignature)),
                     "CreateRootSignature")) {
        return false;
    }

    // ビルド時にコンパイルしたシェーダーを読む
    const std::vector<char> VertexShader = loadShader("Mesh_VS.cso");
    const std::vector<char> PixelShader = loadShader("Mesh_PS.cso");
    if (VertexShader.empty() || PixelShader.empty()) {
        return false;
    }

    // 頂点バッファの1頂点の並び。MeshVertexのメンバの位置とHLSLのVsInputの名前を対応させる
    const D3D12_INPUT_ELEMENT_DESC InputLayout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(MeshVertex, Position),
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(MeshVertex, Normal),
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };

    // パイプラインステートを作る。ブレンド、深度テストは既定。
    D3D12_GRAPHICS_PIPELINE_STATE_DESC PipelineDesc{};
    PipelineDesc.pRootSignature = RootSignature.Get();
    PipelineDesc.VS = {VertexShader.data(), VertexShader.size()};
    PipelineDesc.PS = {PixelShader.data(), PixelShader.size()};
    PipelineDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
    PipelineDesc.SampleMask = UINT_MAX;
    PipelineDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
    PipelineDesc.RasterizerState.FrontCounterClockwise = TRUE;
    PipelineDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
    PipelineDesc.InputLayout = {InputLayout, static_cast<UINT>(std::size(InputLayout))};
    PipelineDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    PipelineDesc.NumRenderTargets = 1;
    PipelineDesc.RTVFormats[0] = Dx12Context::RenderTargetFormat;
    PipelineDesc.DSVFormat = Dx12Context::DepthFormat;
    PipelineDesc.SampleDesc.Count = 1;
    return checkResult(
        Device->CreateGraphicsPipelineState(&PipelineDesc, IID_PPV_ARGS(&PipelineState)),
        "CreateGraphicsPipelineState");
}

// 頂点とインデックスをGPUが読めるバッファへ送り、描画で使うビューを作る
bool MeshRenderer::createBuffers(ID3D12Device *Device, const MeshData &Mesh) {
    // 頂点バッファ
    const UINT VertexBytes = static_cast<UINT>(Mesh.Vertices.size() * sizeof(MeshVertex));
    if (!createUploadBuffer(Device, Mesh.Vertices.data(), VertexBytes, VertexBuffer)) {
        return false;
    }
    VertexBufferView.BufferLocation = VertexBuffer->GetGPUVirtualAddress();
    VertexBufferView.SizeInBytes = VertexBytes;
    VertexBufferView.StrideInBytes = sizeof(MeshVertex);

    // インデックスバッファ
    const UINT IndexBytes = static_cast<UINT>(Mesh.Indices.size() * sizeof(std::uint32_t));
    if (!createUploadBuffer(Device, Mesh.Indices.data(), IndexBytes, IndexBuffer)) {
        return false;
    }
    IndexBufferView.BufferLocation = IndexBuffer->GetGPUVirtualAddress();
    IndexBufferView.SizeInBytes = IndexBytes;
    IndexBufferView.Format = DXGI_FORMAT_R32_UINT;
    IndexCount = static_cast<UINT>(Mesh.Indices.size());
    return true;
}

// メッシュを描くコマンドを記録する
void MeshRenderer::draw(ID3D12GraphicsCommandList *CommandList, const glm::mat4 &ViewProjection,
                        const glm::mat4 &Model) const {
    // パイプラインとシェーダーへ渡す行列を設定する。HLSLのcbufferと同じ順に並べる
    CommandList->SetGraphicsRootSignature(RootSignature.Get());
    CommandList->SetPipelineState(PipelineState.Get());
    CommandList->SetGraphicsRoot32BitConstants(0, MatrixFloatCount, glm::value_ptr(ViewProjection),
                                               0);
    CommandList->SetGraphicsRoot32BitConstants(0, MatrixFloatCount, glm::value_ptr(Model),
                                               MatrixFloatCount);

    // 頂点とインデックスを設定して三角形を描く
    CommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    CommandList->IASetVertexBuffers(0, 1, &VertexBufferView);
    CommandList->IASetIndexBuffer(&IndexBufferView);
    CommandList->DrawIndexedInstanced(IndexCount, 1, 0, 0, 0);
}
} // namespace gfx
