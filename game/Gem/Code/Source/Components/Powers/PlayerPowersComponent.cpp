/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Components/Powers/PlayerPowersComponent.h>

#include <Source/Components/NetworkHealthComponent.h>
#include <Source/Components/NetworkMatchComponent.h>
#include <Source/Components/NetworkPlayerMovementComponent.h>
#include <Source/Components/NetworkSimplePlayerCameraComponent.h>
#include <Multiplayer/Components/NetBindComponent.h>
#include <Multiplayer/Components/NetworkRigidBodyComponent.h>
#include <Multiplayer/Components/NetworkTransformComponent.h>
#include <AzCore/Component/ComponentApplicationBus.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Time/ITime.h>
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

    void PlayerPowersComponent::Reflect(AZ::ReflectContext* context)
    {
        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<PlayerPowersComponent, PlayerPowersComponentBase>()
                ->Version(1);
        }
        PlayerPowersComponentBase::Reflect(context);
    }

    void PlayerPowersComponent::OnActivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
#if AZ_TRAIT_CLIENT
        m_effects.Activate(GetEntityId());
        if (IsNetEntityRoleAutonomous())
        {
            m_hud.Create();
        }
        AZ::TickBus::Handler::BusConnect();
#endif
    }

    void PlayerPowersComponent::OnDeactivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
#if AZ_TRAIT_CLIENT
        AZ::TickBus::Handler::BusDisconnect();
        m_hud.Destroy();
        m_effects.Deactivate();
#endif
    }

    bool PlayerPowersComponent::IsShielded() const
    {
        return GetShieldSecondsLeft() > 0.0f;
    }

#if AZ_TRAIT_CLIENT
    void PlayerPowersComponent::PlayCast(PowerId power, uint16_t castId, const AZ::Vector3& origin, const AZ::Vector3& target)
    {
        m_effects.PlayCast(power, castId, origin, target);
    }

    void PlayerPowersComponent::HandleRPC_PowerCast([[maybe_unused]] AzNetworking::IConnection* invokingConnection,
        const uint8_t& power, const uint16_t& castId, const AZ::Vector3& origin, const AZ::Vector3& target)
    {
        // The caster already showed this cast when predicting it
        if (!HasController() && power < PowerCount)
        {
            PlayCast(static_cast<PowerId>(power), castId, origin, target);
        }
    }

    void PlayerPowersComponent::HandleRPC_PowerImpact([[maybe_unused]] AzNetworking::IConnection* invokingConnection,
        const uint8_t& power, const uint16_t& castId, const AZ::Vector3& position)
    {
        if (power < PowerCount)
        {
            m_effects.PlayImpact(static_cast<PowerId>(power), castId, position);
        }
    }

    void PlayerPowersComponent::OnTick(float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
        m_effects.SetShielded(IsShielded());
        m_effects.Tick(deltaTime);
        if (IsNetEntityRoleAutonomous())
        {
            // Energy and cooldowns are only known to the owner
            const auto* controller = static_cast<const PlayerPowersComponentController*>(GetController());
            m_hud.Update(controller->GetEnergy(), controller->GetCooldownsArray());
        }
    }
#endif

    PlayerPowersComponentController::PlayerPowersComponentController(PlayerPowersComponent& parent)
        : PlayerPowersComponentControllerBase(parent)
    {
    }

    void PlayerPowersComponentController::OnActivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        if (IsNetEntityRoleAutonomous())
        {
            for (const PowerDef& power : GetPowerDefs())
            {
                StartingPointInput::InputEventNotificationBus::MultiHandler::BusConnect(
                    StartingPointInput::InputEventNotificationId(power.m_inputEvent));
            }
        }
    }

    void PlayerPowersComponentController::OnDeactivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        StartingPointInput::InputEventNotificationBus::MultiHandler::BusDisconnect();
#if AZ_TRAIT_SERVER
        m_updateEvent.RemoveFromQueue();
        m_projectiles.clear();
        m_strikes.clear();
#endif
    }

    void PlayerPowersComponentController::OnPressed([[maybe_unused]] float value)
    {
        const StartingPointInput::InputEventNotificationId* inputId = StartingPointInput::InputEventNotificationBus::GetCurrentBusId();
        if (inputId == nullptr)
        {
            return;
        }

        for (const PowerDef& power : GetPowerDefs())
        {
            if (*inputId == StartingPointInput::InputEventNotificationId(power.m_inputEvent))
            {
                m_requestedPowers |= static_cast<uint16_t>(1u << static_cast<uint32_t>(power.m_id));
            }
        }
    }

    void PlayerPowersComponentController::CreateInput(Multiplayer::NetworkInput& input, [[maybe_unused]] float deltaTime)
    {
        // Inputs for your own component always exist
        auto* powersInput = input.FindComponentInput<PlayerPowersComponentNetworkInput>();

        const INetworkMatch* networkMatch = AZ::Interface<INetworkMatch>::Get();
        const bool canAct = networkMatch && (networkMatch->PlayerActionsAllowed() == AllowedPlayerActions::All);
        powersInput->m_requestedPowers = canAct ? m_requestedPowers : uint16_t(0);
        m_requestedPowers = 0;
    }

    void PlayerPowersComponentController::ProcessInput(Multiplayer::NetworkInput& input, float deltaTime)
    {
        SetEnergy(AZStd::min(MaxEnergy, GetEnergy() + EnergyPerSecond * deltaTime));
        SetDashSecondsLeft(AZStd::max(0.0f, GetDashSecondsLeft() - deltaTime));
        SetShieldSecondsLeft(AZStd::max(0.0f, GetShieldSecondsLeft() - deltaTime));
        for (uint32_t i = 0; i < PowerCount; ++i)
        {
            SetCooldowns(i, AZStd::max(0.0f, GetCooldowns(i) - deltaTime));
        }

        const auto* powersInput = input.FindComponentInput<PlayerPowersComponentNetworkInput>();
        if (powersInput->m_requestedPowers == 0)
        {
            return;
        }

        // A dash follows the movement keys, or goes forward when none is held
        AZ::Vector3 localDirection = AZ::Vector3::CreateAxisY();
        if (const auto* moveInput = input.FindComponentInput<NetworkPlayerMovementComponentNetworkInput>())
        {
            const float forward = moveInput->m_forwardAxis;
            const float left = moveInput->m_strafeAxis;
            if (forward != 0.0f || left != 0.0f)
            {
                localDirection = AZ::Vector3(-left, forward, 0.0f).GetNormalized();
            }
        }
        const AZ::Quaternion heading = AZ::Quaternion::CreateRotationZ(GetNetworkSimplePlayerCameraComponentController()->GetCameraYaw());
        const AZ::Vector3 moveDirection = heading.TransformVector(localDirection);

        for (const PowerDef& power : GetPowerDefs())
        {
            if (powersInput->m_requestedPowers & (1u << static_cast<uint32_t>(power.m_id)))
            {
                TryCast(power, moveDirection);
            }
        }
    }

    bool PlayerPowersComponentController::IsDashing() const
    {
        return GetDashSecondsLeft() > 0.0f;
    }

    void PlayerPowersComponentController::TryCast(const PowerDef& power, const AZ::Vector3& moveDirection)
    {
        const int32_t slot = static_cast<int32_t>(power.m_id);
        if (GetCooldowns(slot) > 0.0f || GetEnergy() < power.m_energyCost)
        {
            return;
        }

        SetCooldowns(slot, power.m_cooldown);
        SetEnergy(GetEnergy() - power.m_energyCost);
        const uint16_t castId = static_cast<uint16_t>(GetCastCount() + 1);
        SetCastCount(castId);

        const AZ::Vector3 origin = GetCastOrigin();
        AZ::Vector3 target = origin;
        switch (power.m_kind)
        {
        case PowerKind::Dash:
            SetDashSecondsLeft(power.m_duration);
            SetDashVelocity(moveDirection * power.m_speed);
            target = origin + moveDirection * power.m_speed * power.m_duration;
            break;
        case PowerKind::Shield:
            SetShieldSecondsLeft(power.m_duration);
            break;
        case PowerKind::Projectile:
        case PowerKind::AreaStrike:
            target = FindAimPoint(power, origin);
            break;
        }

#if AZ_TRAIT_CLIENT
        // Corrections replay old inputs. Those casts were already shown.
        if (!GetNetBindComponent()->IsReprocessingInput())
        {
            GetParent().PlayCast(power.m_id, castId, origin, target);
        }
#endif

#if AZ_TRAIT_SERVER
        if (IsNetEntityRoleAuthority())
        {
            RPC_PowerCast(static_cast<uint8_t>(power.m_id), castId, origin, target);

            if (power.m_kind == PowerKind::Projectile)
            {
                m_projectiles.push_back({ power.m_id, castId, origin, (target - origin).GetNormalized(), power.m_range });
            }
            else if (power.m_kind == PowerKind::AreaStrike)
            {
                m_strikes.push_back({ power.m_id, target, power.m_delay });
            }

            if (!m_updateEvent.IsScheduled() && !(m_projectiles.empty() && m_strikes.empty()))
            {
                m_lastUpdateMs = AZ::GetElapsedTimeMs();
                m_updateEvent.Enqueue(AZ::TimeMs{ 10 }, true);
            }
        }
#endif
    }

    AZ::Vector3 PlayerPowersComponentController::GetCastOrigin()
    {
        const AZ::Quaternion heading = AZ::Quaternion::CreateRotationZ(GetNetworkSimplePlayerCameraComponentController()->GetCameraYaw());
        return GetEntity()->GetTransform()->GetWorldTranslation() + heading.TransformVector(AZ::Vector3(0.0f, 0.4f, 1.3f));
    }

    AZ::Vector3 PlayerPowersComponentController::FindAimPoint(const PowerDef& power, const AZ::Vector3& origin)
    {
        const AZ::Transform camera = GetNetworkSimplePlayerCameraComponentController()->GetCameraTransform(/*collisionEnabled=*/false);
        const AZ::Vector3 aimDirection = camera.GetBasisY().GetNormalized();

        // Start next to the caster, so that nothing between the camera and the caster gets targeted
        const float distanceToCaster = AZStd::max(0.0f, (origin - camera.GetTranslation()).Dot(aimDirection));

        AzPhysics::RayCastRequest request;
        request.m_start = camera.GetTranslation() + aimDirection * distanceToCaster;
        request.m_direction = aimDirection;
        request.m_distance = power.m_range;
        request.m_queryType = AzPhysics::SceneQuery::QueryType::StaticAndDynamic;
        request.m_filterCallback = IgnoreEntity(GetEntityId());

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
    void PlayerPowersComponentController::UpdateServerPowers()
    {
        const AZ::TimeMs now = AZ::GetElapsedTimeMs();
        const float deltaTime = AZ::TimeMsToSeconds(now - m_lastUpdateMs);
        m_lastUpdateMs = now;

        for (size_t i = 0; i < m_projectiles.size();)
        {
            if (AdvanceProjectile(m_projectiles[i], deltaTime))
            {
                ++i;
            }
            else
            {
                m_projectiles.erase(m_projectiles.begin() + i);
            }
        }

        for (size_t i = 0; i < m_strikes.size();)
        {
            m_strikes[i].m_secondsLeft -= deltaTime;
            if (m_strikes[i].m_secondsLeft > 0.0f)
            {
                ++i;
                continue;
            }
            const Strike strike = m_strikes[i];
            m_strikes.erase(m_strikes.begin() + i);
            HitArea(GetPowerDef(strike.m_power), strike.m_position);
        }

        if (m_projectiles.empty() && m_strikes.empty())
        {
            m_updateEvent.RemoveFromQueue();
        }
    }

    bool PlayerPowersComponentController::AdvanceProjectile(Projectile& projectile, float deltaTime)
    {
        const PowerDef& power = GetPowerDef(projectile.m_power);
        const float distance = AZStd::min(power.m_speed * deltaTime, projectile.m_distanceLeft);
        if (distance <= 0.0f)
        {
            return projectile.m_distanceLeft > 0.0f;
        }

        const AzPhysics::ShapeCastRequest request = AzPhysics::ShapeCastRequestHelpers::CreateSphereCastRequest(
            power.m_size, AZ::Transform::CreateTranslation(projectile.m_position), projectile.m_direction, distance,
            AzPhysics::SceneQuery::QueryType::StaticAndDynamic, AzPhysics::CollisionGroup::All, IgnoreEntity(GetEntityId()));
        const AzPhysics::SceneQueryHits result = QueryPhysics(request);
        const bool hit = result && result.m_hits[0].IsValid();

        const float travelled = hit ? AZStd::clamp(result.m_hits[0].m_distance, 0.0f, distance) : distance;
        projectile.m_position += projectile.m_direction * travelled;
        projectile.m_distanceLeft -= travelled;

        if (!hit && projectile.m_distanceLeft > 0.0f)
        {
            return true;
        }

        RPC_PowerImpact(static_cast<uint8_t>(projectile.m_power), projectile.m_castId, projectile.m_position);
        HitArea(power, projectile.m_position);
        return false;
    }

    void PlayerPowersComponentController::HitArea(const PowerDef& power, const AZ::Vector3& center)
    {
        const AzPhysics::OverlapRequest request =
            AzPhysics::OverlapRequestHelpers::CreateSphereOverlapRequest(power.m_radius, AZ::Transform::CreateTranslation(center));
        const AzPhysics::SceneQueryHits result = QueryPhysics(request);

        // One entity can have several colliders, but gets hit once. The caster never hits themselves.
        AZStd::unordered_set<AZ::EntityId> hitEntities{ GetEntityId() };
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

            const AZ::Vector3 offset = entity->GetTransform()->GetWorldTranslation() - center;
            const float strength = 1.0f - 0.5f * AZStd::min(offset.GetLength() / power.m_radius, 1.0f);
            AZ::Vector3 pushDirection = AZ::Vector3(offset.GetX(), offset.GetY(), 0.0f).GetNormalizedSafe();
            pushDirection = (pushDirection + AZ::Vector3::CreateAxisZ(0.6f)).GetNormalized();
            const AZ::Vector3 pushVelocity = pushDirection * power.m_knockback * strength;

            if (auto* health = entity->FindComponent<NetworkHealthComponent>())
            {
                health->SendHealthDelta(-power.m_damage * strength);
            }

            if (auto* rigidBody = entity->FindComponent<Multiplayer::NetworkRigidBodyComponent>())
            {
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
        }
    }
#endif
}
