#pragma once

#include "gfx/MeshData.h"

// Jolt.hは他のJoltのヘッダより先に読む必要がある
#include <Jolt/Jolt.h>

#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt//Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <glm/vec3.hpp>

namespace physics{
    // ステージの当たり判定と､その上を歩くプレイヤーのカプセルを持つ
    // Joltの物体はJolt側が持ち､ゲーム側には動いた後の位置だけを返す
    class PhysicsWorld{
        public:
            // ステージの形から動かない物体を作り､プレイヤーの足元をStartPositionに置く
            bool initialize(const gfx::MeshData &StageCollider, const glm::vec3 &StartPosition);

            // 水平方向の速度で1フレーム分プレイヤーを動かし､壁と床に沿わせた後の足元の位置を返す
            glm::vec3 movePlayer(const glm::vec3 &HorizontalVelocity,float DeltaTIme);

        private:
            // Jolt全体の準備
            struct JoltRuntime{
                JoltRuntime();
                ~JoltRuntime();
            };

            // メンバは宣言の順に作られて､逆の順で破棄される
            JoltRuntime Runtime;
            JPH::TempAllocatorMalloc TempAllocator;
            // 物体のレイヤーは1つだけにしてすべての物体同士をぶつける
            JPH::BroadPhaseLayerInterfaceTable BroadPhaseLayers{1,1};
            JPH::ObjectVsBroadPhaseLayerFilter ObjectVsBroadPhaseLayers;
            JPH::ObjectLayerPairFilter ObjectLayerPairs;
            JPH::PhysicsSystem System;
            JPH::Ref<JPH::CharacterVirtual> Player;
    };
}// namespace physics
