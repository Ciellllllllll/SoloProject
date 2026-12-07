#pragma once

#include <directx/d3d12.h>

#include <cassert>
#include <vector>

namespace gfx {

// シェーダーから見える SRV ヒープの中から、記述子を1つずつ貸し出す。
// ImGui はテクスチャ1枚につき1つ、allocate() と free() で記述子を借りて返す。
// 返された記述子の位置は、free() するまで変わらない。
class SrvHeapAllocator {
public:
    SrvHeapAllocator() = default;

    SrvHeapAllocator(ID3D12DescriptorHeap *Heap, UINT Capacity, UINT DescriptorSize)
        : Heap(Heap), Capacity(Capacity), DescriptorSize(DescriptorSize) {}

    // 空いている記述子を1つ借りる。返却済みの記述子があれば、それを先に使う。
    void allocate(D3D12_CPU_DESCRIPTOR_HANDLE *CpuHandle, D3D12_GPU_DESCRIPTOR_HANDLE *GpuHandle) {
        // 使う番号を決める
        UINT Index = 0;
        if (!FreeIndices.empty()) {
            Index = FreeIndices.back();
            FreeIndices.pop_back();
        } else {
            assert(NextIndex < Capacity && "SRV heap exhausted");
            Index = NextIndex;
            ++NextIndex;
        }

        // 番号を、ヒープ先頭からのアドレスに変換する
        CpuHandle->ptr = Heap->GetCPUDescriptorHandleForHeapStart().ptr +
                         static_cast<SIZE_T>(Index) * DescriptorSize;
        GpuHandle->ptr = Heap->GetGPUDescriptorHandleForHeapStart().ptr +
                         static_cast<UINT64>(Index) * DescriptorSize;
    }

    // 借りた記述子を返す。次の allocate() で再利用される。
    void free(D3D12_CPU_DESCRIPTOR_HANDLE CpuHandle) {
        const SIZE_T Base = Heap->GetCPUDescriptorHandleForHeapStart().ptr;
        FreeIndices.push_back(static_cast<UINT>((CpuHandle.ptr - Base) / DescriptorSize));
    }

private:
    ID3D12DescriptorHeap *Heap = nullptr;
    UINT Capacity = 0;
    UINT DescriptorSize = 0;
    UINT NextIndex = 0;
    std::vector<UINT> FreeIndices;
};

} // namespace gfx
