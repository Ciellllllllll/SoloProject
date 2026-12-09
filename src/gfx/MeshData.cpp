#include "gfx/MeshData.h"

#include<SDL3/SDL_log.h>

#define CGLTF_IMPLEMENTATION

#pragma warning(push)
#pragma warning(disable : 4996)
#include<cgltf.h>
#pragma warning(pop)
#include<glm/gtc/type_ptr.hpp>
#include<glm/mat3x3.hpp>
#include<glm/mat4x4.hpp>

#include<fstream>
#include<memory>
#include<string>

namespace gfx{
namespace {
    // unique_ptrがcgltfのデータを破棄する時に呼ぶ
    struct CgltfDataDeleter{
        void operator()(cgltf_data *Data)const{cgltf_free(Data);}
    };

    bool appendPrimitive(const cgltf_primitive &Primitive, const glm::mat4 &World, MeshData &OutMesh){
        if(Primitive.type != cgltf_primitive_type_triangles){
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,"Skipped a non-triangle glTF primitive");
            return true;
        }

        // 位置・法線・インデックスが揃っているか確かめる
        const cgltf_accessor *Positions =
            cgltf_find_accessor(&Primitive, cgltf_attribute_type_position, 0);
        const cgltf_accessor *Normals =
            cgltf_find_accessor(&Primitive, cgltf_attribute_type_normal, 0);
        if(!Positions || !Normals){
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "glTF primitive needs POSITION and NORMAL");
            return false;
        }
        if(!Primitive.indices){
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "glTF primitive needs indices");
            return false;
        }

        // 法線は逆行列の転置で変換する
        const glm::mat3 NormalMatrix = glm::transpose(glm::inverse(glm::mat3(World)));

        // 頂点を一つずつ読みワールド行列で変換して足す
        const std::size_t BaseVertex = OutMesh.Vertices.size();
        for(cgltf_size I = 0; I < Positions->count; ++I){
            glm::vec3 Position{};
            glm::vec3 Normal{};
            cgltf_accessor_read_float(Positions,I,glm::value_ptr(Position),3);
            cgltf_accessor_read_float(Normals,I,glm::value_ptr(Normal),3);

            MeshVertex Vertex{};
            Vertex.Position = glm::vec3(World * glm::vec4(Position,1.0f));
            Vertex.Normal = glm::normalize(NormalMatrix * Normal);
            OutMesh.Vertices.push_back(Vertex);
        }

        // インデックスはこのプリミティブの頂点が始まる番号だけずらして足す
        for(cgltf_size I = 0; I < Primitive.indices->count; ++I){
            const cgltf_size Index = cgltf_accessor_read_index(Primitive.indices,I);
            OutMesh.Indices.push_back(static_cast<std::uint32_t>(BaseVertex + Index));
        }
        return true;
    }
}// namespace

// glTFを読んでメッシュを持ってるノードを全部1つのMeshDataにまとめる
bool loadGltfMesh(const char *Path, MeshData &OutMesh){
    // ファイルを開き、glTFのJSON部分を解析する
    cgltf_options Options{};
    cgltf_data *RawData = nullptr;
    if(cgltf_parse_file(&Options,Path,&RawData) != cgltf_result_success){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"cgltf_parse_file failed: %s",Path);
        return false;
    }

    // ここから先はreturnしてもcgltf_free()を呼ぶ
    const std::unique_ptr<cgltf_data,CgltfDataDeleter> Data(RawData);

    // 頂点などのバイナリを読んで中身を確かめる
    if(cgltf_load_buffers(&Options,Data.get(),Path) != cgltf_result_success){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"cgltf_load_buffers failed: %s", Path);
        return false;
    }
    if(cgltf_validate(Data.get()) != cgltf_result_success){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"cgltf_validate failed: %s", Path);
        return false;
    }

    // メッシュが持つノード毎に位置、回転、拡大を反映して頂点を集める
    OutMesh = {};
    for(cgltf_size I = 0; I < Data->nodes_count; ++I){
        const cgltf_node &Node = Data->nodes[I];
        if(!Node.mesh){
            continue;
        }

        // cgltfの行列は列優先なのでそのままglm::mat4に書き込む
        glm::mat4 World{};
        cgltf_node_transform_world(&Node, glm::value_ptr(World));
        for(cgltf_size J = 0; J < Node.mesh->primitives_count; ++J){
            if(!appendPrimitive(Node.mesh->primitives[J],World,OutMesh)){
                return false;
            }
        }
    }

    SDL_Log("Loaded %s (%zu vertices, %zu triangles)",Path,OutMesh.Vertices.size(),OutMesh.Indices.size() / 3);
    return true;
}

// テキスト形式のメッシュを読み､位置･法線･インデックスをMeshDataに入れる
bool loadMshMesh(const char *Path, MeshData &OutMesh){
    // ファイルを開く
    std::ifstream File(Path);
    if(!File){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to open %s", Path);
        return false;
    }

    // 空白で区切られた語を読み､"#"の次の語で今どの見出しかを知る
    OutMesh = {};
    std::size_t NumIndices = 0;
    std::string Word;
    while(File >> Word){
        if(Word != "#"){
            continue;
        }
        std::string Section;
        File >> Section;
        if(Section == "NumIndices"){
            File >> NumIndices;
        }else if(Section == "NumVertices"){
            std::size_t NumVertices = 0;
            File >> NumVertices;
            OutMesh.Vertices.resize(NumVertices);
        }else if(Section == "Indices"){
            OutMesh.Indices.resize(NumIndices);
            for(std::uint32_t &Index : OutMesh.Indices){
                File >> Index;
            }
        }else if(Section == "VertexPoint"){
            for(MeshVertex &Vertex : OutMesh.Vertices){
                File >> Vertex.Position.x >> Vertex.Position.y >> Vertex.Position.z;
            }
        }else if(Section == "VertexNormal"){
            for(MeshVertex &Vertex : OutMesh.Vertices){
                File >> Vertex.Normal.x >> Vertex.Normal.y >> Vertex.Normal.z;
            }
        }
    }

    // 最後まで読めずに止まったか､中身が空なら失敗にする
    if(!File.eof() || OutMesh.Vertices.empty() || OutMesh.Indices.empty()){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"Failed to parse %s", Path);
        return false;
    }

    SDL_Log("Loaded %s (%zu vertices, %zu triangles)", Path, OutMesh.Vertices.size(),OutMesh.Indices.size() / 3);
    return true;
}
} // namespace gfx
