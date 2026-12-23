/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Powers/PowerHits.h>

#include <Source/Components/Enemies/EnemyComponent.h>
#include <Source/Components/NetworkHealthComponent.h>
#include <Source/Components/NetworkPlayerMovementComponent.h>
#include <Source/Components/Powers/PlayerPowersComponent.h>
#include <Multiplayer/Components/NetworkRigidBodyComponent.h>
#include <AzCore/Component/ComponentApplicationBus.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Console/IConsole.h>
#include <AzCore/Interface/Interface.h>
#include <AzCore/std/containers/unordered_set.h>
#include <AzFramework/Physics/PhysicsScene.h>
#include <AzFramework/Physics/Common/PhysicsSceneQueries.h>
#include <AzFramework/Physics/Common/PhysicsSimulatedBody.h>

namespace MultiplayerSample
{
    AZ_CVAR(float, sv_PowersRigidBodyImpulse, 60.0f, nullptr, AZ::ConsoleFunctorFlags::Null, "Impulse given to physics objects per meter per second of a power's knockback");

    namespace
    {
        AzPhysics::SceneQueryHits QueryPhysics(const AzPhysics::SceneQueryRequest& request)
        {
            if (auto* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get())
            {
                const AzPhysics::SceneHandle sceneHandle = sceneInterface->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName);
                if (sceneHandle != AzPhysics::InvalidSceneHandle)
                {
                    return sceneInterface->QueryScene(sceneHandle, &request);
                }
            }
            return {};
        }

        AzPhysics::SceneQuery::FilterCallback IgnoreEntity(AZ::EntityId ignoredId)
        {
            return [ignoredId](const AzPhysics::SimulatedBody* body, [[maybe_unused]] const Physics::Shape* shape)
            {
                return body->GetEntityId() == ignoredId ? AzPhysics::SceneQuery::QueryHitType::None
                                                        : AzPhysics::SceneQuery::QueryHitType::Block;
            };
        }
    }

    AZ::Vector3 FindAimPoint(AZ::EntityId casterId, const AZ::Transform& camera, const PowerDef& power, const AZ::Vector3& origin)
    {
        const AZ::Vector3 aimDirection = camera.GetBasisY().GetNormalized();

        // Start next to the caster, so that nothing between the camera and the caster gets targeted
        const float distanceToCaster = AZStd::max(0.0f, (origin - camera.GetTranslation()).Dot(aimDirection));

        AzPhysics::RayCastRequest request;
        request.m_start = camera.GetTranslation() + aimDirection * distanceToCaster;
        request.m_direction = aimDirection;
        request.m_distance = power.m_range;
        request.m_queryType = AzPhysics::SceneQuery::QueryType::StaticAndDynamic;
        request.m_filterCallback = IgnoreEntity(casterId);

        AZ::Vector3 target = request.m_start + aimDirection * power.m_range;
        if (const AzPhysics::SceneQueryHits result = QueryPhysics(request); result && result.m_hits[0].IsValid())
        {
            target = result.m_hits[0].m_position;
        }

        if (power.m_kind == PowerKind::AreaStrike)
        {
            // Area powers hit the ground below the aimed point
            AzPhysics::RayCastRequest groundRequest;
            groundRequest.m_start = target - aimDirection * 0.3f + AZ::Vector3::CreateAxisZ(0.5f);
            groundRequest.m_direction = AZ::Vector3::CreateAxisZ(-1.0f);
            groundRequest.m_distance = 60.0f;
            groundRequest.m_queryType = AzPhysics::SceneQuery::QueryType::Static;
            if (const AzPhysics::SceneQueryHits ground = QueryPhysics(groundRequest); ground && ground.m_hits[0].IsValid())
            {
                target = ground.m_hits[0].m_position;
            }
        }
        else if ((target - origin).Dot(aimDirection) < 0.5f)
        {
            // The aimed point is beside or behind the hand, so just shoot straight ahead
            target = origin + aimDirection * power.m_range;
        }
        return target;
    }

#if AZ_TRAIT_SERVER
    bool AdvanceProjectile(AZ::EntityId casterId, PowerProjectile& projectile, float deltaTime)
    {
        const PowerDef& power = *projectile.m_power;
        const float distance = AZStd::min(power.m_speed * deltaTime, projectile.m_distanceLeft);
        if (distance <= 0.0f)
        {
            return projectile.m_distanceLeft > 0.0f;
        }

        const AzPhysics::ShapeCastRequest request = AzPhysics::ShapeCastRequestHelpers::CreateSphereCastRequest(
            power.m_size, AZ::Transform::CreateTranslation(projectile.m_position), projectile.m_direction, distance,
            AzPhysics::SceneQuery::QueryType::StaticAndDynamic, AzPhysics::CollisionGroup::All, IgnoreEntity(casterId));
        const AzPhysics::SceneQueryHits result = QueryPhysics(request);
        const bool hit = result && result.m_hits[0].IsValid();

        const float travelled = hit ? AZStd::clamp(result.m_hits[0].m_distance, 0.0f, distance) : distance;
        projectile.m_position += projectile.m_direction * travelled;
        projectile.m_distanceLeft -= travelled;

        return !hit && projectile.m_distanceLeft > 0.0f;
    }

    AZStd::vector<AZ::Vector3> HitArea(AZ::EntityId attackerId, const PowerDef& power, const AZ::Vector3& center, const AZ::Vector3& front)
    {
        const AzPhysics::OverlapRequest request =
            AzPhysics::OverlapRequestHelpers::CreateSphereOverlapRequest(power.m_radius, AZ::Transform::CreateTranslation(center));
        const AzPhysics::SceneQueryHits result = QueryPhysics(request);

        AZStd::vector<AZ::Vector3> hitPositions;
        const bool isSlash = power.m_kind == PowerKind::Slash;
        const float minCosine = AZ::Cos(AZ::DegToRad(power.m_halfAngle));

        AZ::Entity* attacker = nullptr;
        AZ::ComponentApplicationBus::BroadcastResult(attacker, &AZ::ComponentApplicationBus::Events::FindEntity, attackerId);
        auto* enemyAttacker = attacker != nullptr ? attacker->FindComponent<EnemyComponent>() : nullptr;
        const bool isEnemyAttack = enemyAttacker != nullptr;

        // One entity can have several colliders, but gets hit once. Attackers never hit themselves.
        AZStd::unordered_set<AZ::EntityId> hitEntities{ attackerId };
        for (const AzPhysics::SceneQueryHit& hit : result.m_hits)
        {
            if (!hit.m_entityId.IsValid() || !hitEntities.insert(hit.m_entityId).second)
            {
                continue;
            }

            AZ::Entity* entity = nullptr;
            AZ::ComponentApplicationBus::BroadcastResult(entity, &AZ::ComponentApplicationBus::Events::FindEntity, hit.m_entityId);
            if (entity == nullptr || entity->GetTransform() == nullptr)
            {
                continue;
            }

            // Enemies don't hurt each other
            auto* enemy = entity->FindComponent<EnemyComponent>();
            if (enemy != nullptr && isEnemyAttack)
            {
                continue;
            }

            const AZ::Vector3 offset = entity->GetTransform()->GetWorldTranslation() - center;
            const AZ::Vector3 flatOffset(offset.GetX(), offset.GetY(), 0.0f);
            // Whatever stands right next to the attacker gets hit from every side
            if (isSlash && flatOffset.GetLength() > 0.7f && flatOffset.GetNormalized().Dot(front) < minCosine)
            {
                continue;
            }

            const float strength = isSlash ? 1.0f : 1.0f - 0.5f * AZStd::min(offset.GetLength() / power.m_radius, 1.0f);
            AZ::Vector3 pushDirection = flatOffset.GetNormalizedSafe();
            pushDirection = (pushDirection + AZ::Vector3::CreateAxisZ(0.6f)).GetNormalized();
            const AZ::Vector3 pushVelocity = pushDirection * power.m_knockback * strength;

            float damage = power.m_damage * strength;
            auto* enemyController = enemy != nullptr ? static_cast<EnemyComponentController*>(enemy->GetController()) : nullptr;
            if (enemyController != nullptr)
            {
                damage = enemyController->GetDamage(power.m_element, damage, attacker != nullptr ? attacker->GetTransform()->GetWorldTranslation() : center);
            }

            bool isHit = false;
            if (auto* health = entity->FindComponent<NetworkHealthComponent>())
            {
                isHit = true;
                health->SendHealthDelta(-damage);
            }

            if (auto* rigidBody = entity->FindComponent<Multiplayer::NetworkRigidBodyComponent>())
            {
                isHit = true;
                rigidBody->SendApplyImpulse(pushVelocity * sv_PowersRigidBodyImpulse, entity->GetTransform()->GetWorldTranslation());
            }

            const auto* targetPowers = entity->FindComponent<PlayerPowersComponent>();
            const bool shielded = targetPowers && targetPowers->IsShielded();
            if (auto* movement = entity->FindComponent<NetworkPlayerMovementComponent>(); movement && !shielded)
            {
                if (auto* controller = static_cast<NetworkPlayerMovementComponentController*>(movement->GetController()))
                {
                    controller->HandleApplyImpulse(nullptr, pushVelocity, /*external=*/true);
                }
            }
            if (enemyController != nullptr)
            {
                enemyController->OnHit(attackerId, damage, pushVelocity);
            }
            // A magic shield stops the blow and throws the attacker off balance
            if (shielded && isEnemyAttack && (isSlash || power.m_kind == PowerKind::Slam))
            {
                if (auto* controller = static_cast<EnemyComponentController*>(enemyAttacker->GetController()))
                {
                    controller->OnBlocked();
                }
            }
            if (isHit)
            {
                // Players and enemies stand on their position, so aim for the body
                const float bodyHeight = enemy != nullptr ? enemy->GetDef().m_bodyHeight
                    : entity->FindComponent<NetworkPlayerMovementComponent>() != nullptr ? 1.1f : 0.0f;
                hitPositions.push_back(center + offset + AZ::Vector3::CreateAxisZ(bodyHeight));
            }
        }
        return hitPositions;
    }
#endif
}
