#include "physics/PhysicsWorld.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/RegisterTypes.h>
#include <SDL3/SDL_log.h>

#include <utility>

namespace physics {

namespace {

// PhysicsSystemが持てる物体と接触の上限。ステージとプレイヤーだけなので小さくてよい
constexpr JPH::uint MaxBodies = 64;
constexpr JPH::uint NumBodyMutexes = 0;
constexpr JPH::uint MaxBodyPairs = 64;
constexpr JPH::uint MaxContactConstraints = 64;

// すべての物体が使う、ただ1つのレイヤー
constexpr JPH::ObjectLayer DefaultLayer = 0;

// プレイヤーのカプセル（円柱部分の高さの半分と半径。全体の高さは 0.6 * 2 + 0.3 * 2 = 1.8m）
constexpr float PlayerHalfHeight = 0.6f;
constexpr float PlayerRadius = 0.3f;

JPH::Vec3 toJolt(const glm::vec3 &Value) {
    return JPH::Vec3(Value.x, Value.y, Value.z);
}

} // namespace

// Joltの決まった初期化の手順。FactoryはJoltのAPIがnew/deleteで扱う前提になっている
PhysicsWorld::JoltRuntime::JoltRuntime() {
    JPH::RegisterDefaultAllocator();
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();
}

PhysicsWorld::JoltRuntime::~JoltRuntime() {
    JPH::UnregisterTypes();
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
}

// ステージの形から動かない物体を作り、プレイヤーの足元をStartPositionに置く。
bool PhysicsWorld::initialize(const gfx::MeshData &StageCollider, const glm::vec3 &StartPosition) {
    System.Init(MaxBodies, NumBodyMutexes, MaxBodyPairs, MaxContactConstraints, BroadPhaseLayers,
                ObjectVsBroadPhaseLayers, ObjectLayerPairs);

    // ステージの頂点と三角形をJoltの形式へ写す
    JPH::VertexList Vertices;
    Vertices.reserve(StageCollider.Vertices.size());
    for (const gfx::MeshVertex &Vertex : StageCollider.Vertices) {
        Vertices.push_back(JPH::Float3(Vertex.Position.x, Vertex.Position.y, Vertex.Position.z));
    }
    JPH::IndexedTriangleList Triangles;
    Triangles.reserve(StageCollider.Indices.size() / 3);
    for (std::size_t I = 0; I + 2 < StageCollider.Indices.size(); I += 3) {
        Triangles.push_back(JPH::IndexedTriangle(StageCollider.Indices[I],
                                                 StageCollider.Indices[I + 1],
                                                 StageCollider.Indices[I + 2], 0));
    }

    // メッシュの形を作る。Create()は潰れた三角形を取り除き、当たりを速く探すための木を組む
    const JPH::MeshShapeSettings StageShapeSettings(std::move(Vertices), std::move(Triangles));
    const JPH::ShapeSettings::ShapeResult StageShape = StageShapeSettings.Create();
    if (StageShape.HasError()) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to create the stage shape: %s",
                     StageShape.GetError().c_str());
        return false;
    }

    // ステージを動かない物体（Static）として原点に置く
    const JPH::BodyCreationSettings StageBody(StageShape.Get(), JPH::RVec3::sZero(),
                                              JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                              DefaultLayer);
    System.GetBodyInterface().CreateAndAddBody(StageBody, JPH::EActivation::DontActivate);
    // 物体を足し終えたら、当たりの検索に使う木を組み直しておく
    System.OptimizeBroadPhase();

    // プレイヤーはカプセル。位置を足元にするため、形を「高さの半分+半径」だけ上へずらす。
    // JoltのRefは参照カウントで寿命を管理するので、newで作ってRefに渡す
    JPH::Ref<JPH::CharacterVirtualSettings> Settings = new JPH::CharacterVirtualSettings();
    Settings->mShape = new JPH::CapsuleShape(PlayerHalfHeight, PlayerRadius);
    Settings->mShapeOffset = JPH::Vec3(0.0f, PlayerHalfHeight + PlayerRadius, 0.0f);
    // 足元から半径の高さまでに触れた面だけを床とみなす
    Settings->mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -PlayerRadius);
    Player =
        new JPH::CharacterVirtual(Settings, toJolt(StartPosition), JPH::Quat::sIdentity(), &System);
    return true;
}

// 水平方向の速度で1フレーム分プレイヤーを動かし、壁と床に沿わせた後の足元の位置を返す。
glm::vec3 PhysicsWorld::movePlayer(const glm::vec3 &HorizontalVelocity, const float DeltaTime) {
    // 床に立っている間は落ちる速さを捨て、空中では前のフレームの落ちる速さを引き継ぐ
    JPH::Vec3 Velocity = toJolt(HorizontalVelocity);
    if (Player->GetGroundState() != JPH::CharacterBase::EGroundState::OnGround) {
        Velocity.SetY(Player->GetLinearVelocity().GetY());
    }

    // 重力で下向きに加速する
    Velocity += System.GetGravity() * DeltaTime;
    Player->SetLinearVelocity(Velocity);

    // 壁に当たったら沿って滑り、低い段差は上り、下り坂では床から浮かないように動かす
    const JPH::CharacterVirtual::ExtendedUpdateSettings UpdateSettings;
    Player->ExtendedUpdate(DeltaTime, System.GetGravity(), UpdateSettings,
                           System.GetDefaultBroadPhaseLayerFilter(DefaultLayer),
                           System.GetDefaultLayerFilter(DefaultLayer), JPH::BodyFilter(),
                           JPH::ShapeFilter(), TempAllocator);

    const JPH::RVec3 Position = Player->GetPosition();
    return {Position.GetX(), Position.GetY(), Position.GetZ()};
}

} // namespace physics
