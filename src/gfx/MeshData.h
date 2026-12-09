#pragma once

#include<glm/vec3.hpp>

#include<cstdint>
#include<vector>

namespace gfx{
    // 頂点一つ分のデータ｡
    struct MeshVertex{
        glm::vec3 Position;
        glm::vec3 Normal;
    };

    // 3Dモデル一つ分のCPU側の頂点と三角形のデータ
    struct MeshData{
        std::vector<MeshVertex>Vertices;
        std::vector<std::uint32_t>Indices;
    };

    // glTfを読みすべてのメッシュをひとつのMeshDataにまとめる
    bool loadGltfMesh(const char *Path, MeshData &OutMesh);

    // テキスト形式のメッシュを読み位置･法線･インデックスをMeshDataに入れる
    bool loadMshMesh(const char *Path, MeshData &OutMesh);
} // namespace gfx
