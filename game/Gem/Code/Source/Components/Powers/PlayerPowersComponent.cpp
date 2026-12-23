/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Components/Powers/PlayerPowersComponent.h>

#include <Source/Components/Arsenal/PlayerArsenalComponent.h>
#include <Source/MatchRules.h>
#include <Source/Components/NetworkPlayerMovementComponent.h>
#include <Source/Components/NetworkSimplePlayerCameraComponent.h>
#include <Multiplayer/Components/NetBindComponent.h>
#include <Multiplayer/Components/NetworkTransformComponent.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Time/ITime.h>

namespace MultiplayerSample
{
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
        m_effects.PlayCast(GetPowerDef(power), castId, origin, target);
        if (auto* arsenal = GetEntity()->FindComponent<PlayerArsenalComponent>())
        {
            arsenal->PlayPower(power, target - origin);
        }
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
            m_effects.PlayImpact(GetPowerDef(static_cast<PowerId>(power)), castId, position);
        }
    }

    void PlayerPowersComponent::OnTick(float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
        if (const auto* movement = NetworkPlayerMovementComponentController::FindAutonomous(*GetEntity()))
        {
            m_effects.SetCasterOffset(movement->GetSmoothView().m_offset);
        }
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

    void PlayerPowersComponentController::OnActivate(Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        if (entityIsMigrating == Multiplayer::EntityIsMigrating::False)
        {
            // The generated code leaves arrays uninitialized, and a random cooldown could lock a power for good
            for (uint32_t i = 0; i < PowerCount; ++i)
            {
                SetCooldowns(i, 0.0f);
            }
        }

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

        const bool canAct = GetAllowedPlayerActions() == AllowedPlayerActions::All;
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
            target = FindAimPoint(GetEntityId(),
                GetNetworkSimplePlayerCameraComponentController()->GetCameraTransform(/*collisionEnabled=*/false), power, origin);
            break;
        case PowerKind::Slash:
        case PowerKind::Slam:
            break; // Only weapons do these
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
                m_projectiles.push_back({ &power, castId, origin, (target - origin).GetNormalized(), power.m_range });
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

#if AZ_TRAIT_SERVER
    void PlayerPowersComponentController::UpdateServerPowers()
    {
        const AZ::TimeMs now = AZ::GetElapsedTimeMs();
        const float deltaTime = AZ::TimeMsToSeconds(now - m_lastUpdateMs);
        m_lastUpdateMs = now;

        for (size_t i = 0; i < m_projectiles.size();)
        {
            if (AdvanceProjectile(GetEntityId(), m_projectiles[i], deltaTime))
            {
                ++i;
                continue;
            }
            const PowerProjectile projectile = m_projectiles[i];
            m_projectiles.erase(m_projectiles.begin() + i);
            RPC_PowerImpact(static_cast<uint8_t>(projectile.m_power->m_id), projectile.m_castId, projectile.m_position);
            HitArea(GetEntityId(), *projectile.m_power, projectile.m_position);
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
            HitArea(GetEntityId(), GetPowerDef(strike.m_power), strike.m_position);
        }

        if (m_projectiles.empty() && m_strikes.empty())
        {
            m_updateEvent.RemoveFromQueue();
        }
    }
#endif
}
