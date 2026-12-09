#pragma once

#include "gfx/MeshData.h"

#include <directx/d3d12.h>
#include <glm/mat4x4.hpp>
#include <wrl/client.h>

namespace gfx {
// 一つのメッシュを1色の素材と1方向の光で描く
class MeshRenderer {
public:
    bool initialize(ID3D12Device *Device, const MeshData &Mesh);
    void draw(ID3D12GraphicsCommandList *CommandList, const glm::mat4 &ViewProjection,
              const glm::mat4 &Model) const;

private:
    bool createPipeline(ID3D12Device *Device);
    bool createBuffers(ID3D12Device *Device, const MeshData &Mesh);

    template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

    ComPtr<ID3D12RootSignature> RootSignature;
    ComPtr<ID3D12PipelineState> PipelineState;
    ComPtr<ID3D12Resource> VertexBuffer;
    ComPtr<ID3D12Resource> IndexBuffer;
    D3D12_VERTEX_BUFFER_VIEW VertexBufferView{};
    D3D12_INDEX_BUFFER_VIEW IndexBufferView{};
    UINT IndexCount = 0;
};
} // namespace gfx
