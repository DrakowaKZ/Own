/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Components/Arsenal/PlayerArsenalComponent.h>

#include <Source/Components/AttachPlayerWeaponComponent.h>
#include <Source/Components/NetworkAnimationComponent.h>
#include <Source/Components/Powers/PlayerPowersComponent.h>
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
    namespace
    {
        const StartingPointInput::InputEventNotificationId AttackEventId("firePrimaryWeapon");

#if AZ_TRAIT_CLIENT
        bool IsValidAttack(uint8_t weapon, uint8_t step)
        {
            return weapon < WeaponCount && step < AttackStepCount;
        }
#endif
    }

    void PlayerArsenalComponent::Reflect(AZ::ReflectContext* context)
    {
        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<PlayerArsenalComponent, PlayerArsenalComponentBase>()
                ->Version(1);
        }
        PlayerArsenalComponentBase::Reflect(context);
    }

    void PlayerArsenalComponent::OnActivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
#if AZ_TRAIT_CLIENT
        m_visuals.Activate(GetEntityId());
        AZ::TickBus::Handler::BusConnect();
        if (IsNetEntityRoleAutonomous())
        {
            m_hud.Create();
        }
#endif
    }

    void PlayerArsenalComponent::OnDeactivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
#if AZ_TRAIT_CLIENT
        AZ::TickBus::Handler::BusDisconnect();
        m_hud.Destroy();
        m_visuals.Deactivate();
#endif
    }

    WeaponId PlayerArsenalComponent::GetWeapon() const
    {
        return static_cast<WeaponId>(AZStd::min<uint32_t>(GetEquippedWeapon(), WeaponCount));
    }

    bool PlayerArsenalComponent::HasWeapon() const
    {
        return GetWeapon() != WeaponId::None;
    }

#if AZ_TRAIT_CLIENT
    void PlayerArsenalComponent::OnAnimated(float deltaTime)
    {
        m_isAnimated = true;
        m_animatedSeconds = deltaTime;
    }

    void PlayerArsenalComponent::OnTick(float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
        if (auto* controller = NetworkPlayerMovementComponentController::FindAutonomous(*GetEntity()))
        {
            controller->UpdateSmoothView(deltaTime);
        }
        if (m_isAnimated)
        {
            m_isAnimated = false;
            UpdateVisuals(m_animatedSeconds);
        }
    }

    int PlayerArsenalComponent::GetTickOrder()
    {
        // The event scheduler moves the player at TICK_ATTACHMENT, which is after the animations. A weapon placed before that
        // would stay behind the hand for one frame out of every few.
        return AZ::TICK_ATTACHMENT + 1;
    }

    void PlayerArsenalComponent::UpdateVisuals(float deltaTime)
    {
        ArsenalVisuals::Movement movement;
        if (const auto* playerMovement = GetEntity()->FindComponent<NetworkPlayerMovementComponent>())
        {
            const AZ::Vector3 velocity = playerMovement->GetSelfGeneratedVelocity();
            movement.m_runAmount = AZ::Vector2(velocity.GetX(), velocity.GetY()).GetLength() / AZStd::max(playerMovement->GetSprintSpeed(), 0.1f);
            const AZ::Vector3 local = GetEntity()->GetTransform()->GetWorldTM().GetRotation().GetInverseFast().TransformVector(velocity);
            movement.m_velocity = AZ::Vector3(local.GetX(), local.GetY(), 0.0f);
            movement.m_verticalSpeed = velocity.GetZ();
        }
        if (const auto* animation = GetEntity()->FindComponent<NetworkAnimationComponent>())
        {
            const auto hasState = [animation](CharacterAnimState state)
            {
                return animation->GetActiveAnimStates().GetBit(aznumeric_cast<uint32_t>(state));
            };
            movement.m_isDying = hasState(CharacterAnimState::Dying);
            movement.m_isInAir = hasState(CharacterAnimState::Jumping) || hasState(CharacterAnimState::Falling);
            movement.m_isCrouching = hasState(CharacterAnimState::Crouching);
            movement.m_isOnGround = !movement.m_isInAir && !movement.m_isCrouching;
        }
        if (const auto* camera = GetEntity()->FindComponent<NetworkSimplePlayerCameraComponent>())
        {
            movement.m_aimPitch = camera->GetAimAngles().GetX();
        }

        if (const auto* controller = NetworkPlayerMovementComponentController::FindAutonomous(*GetEntity()))
        {
            movement.m_offset = controller->GetSmoothView().m_offset;
            movement.m_yawOffset = controller->GetSmoothView().m_yaw;
        }

        m_visuals.Update(GetWeapon(), movement, deltaTime);
        if (auto* pistol = GetEntity()->FindComponent<AttachPlayerWeaponComponent>())
        {
            pistol->SetVisible(!HasWeapon());
        }
        m_hud.Update(GetWeapon());
    }

    float PlayerArsenalComponent::GetVisualMoveScale() const
    {
        return m_visuals.GetMoveScale();
    }

    void PlayerArsenalComponent::PlayPower(PowerId power, const AZ::Vector3& direction)
    {
        m_visuals.StartCast(power, direction);
    }

    void PlayerArsenalComponent::PlayAttack(WeaponId weapon, uint32_t step)
    {
        m_visuals.StartAttack(weapon, step);
    }

    void PlayerArsenalComponent::PlayRelease(
        WeaponId weapon, uint32_t step, uint16_t attackId, const AZ::Vector3& origin, const AZ::Vector3& target)
    {
        m_visuals.GetEffects().PlayCast(GetWeaponDef(weapon).m_attacks[step].m_hit, attackId, origin, target);
    }

    void PlayerArsenalComponent::HandleRPC_AttackStarted(
        [[maybe_unused]] AzNetworking::IConnection* invokingConnection, const uint8_t& weapon, const uint8_t& step)
    {
        // The attacker already showed this when predicting it
        if (!HasController() && IsValidAttack(weapon, step))
        {
            PlayAttack(static_cast<WeaponId>(weapon), step);
        }
    }

    void PlayerArsenalComponent::HandleRPC_AttackReleased([[maybe_unused]] AzNetworking::IConnection* invokingConnection,
        const uint8_t& weapon, const uint8_t& step, const uint16_t& attackId, const AZ::Vector3& origin, const AZ::Vector3& target)
    {
        if (!HasController() && IsValidAttack(weapon, step))
        {
            PlayRelease(static_cast<WeaponId>(weapon), step, attackId, origin, target);
        }
    }

    void PlayerArsenalComponent::HandleRPC_ShotImpact([[maybe_unused]] AzNetworking::IConnection* invokingConnection,
        const uint8_t& weapon, const uint8_t& step, const uint16_t& attackId, const AZ::Vector3& position)
    {
        if (IsValidAttack(weapon, step))
        {
            m_visuals.GetEffects().PlayImpact(GetWeaponDef(static_cast<WeaponId>(weapon)).m_attacks[step].m_hit, attackId, position);
        }
    }

    void PlayerArsenalComponent::HandleRPC_WeaponHit(
        [[maybe_unused]] AzNetworking::IConnection* invokingConnection, const uint8_t& weapon, const AZ::Vector3& position)
    {
        if (weapon < WeaponCount)
        {
            m_visuals.OnWeaponHit();
            m_visuals.GetEffects().PlayHit(GetWeaponDef(static_cast<WeaponId>(weapon)).m_element, position);
        }
    }
#endif

    PlayerArsenalComponentController::PlayerArsenalComponentController(PlayerArsenalComponent& parent)
        : PlayerArsenalComponentControllerBase(parent)
    {
    }

    void PlayerArsenalComponentController::OnActivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        if (IsNetEntityRoleAutonomous())
        {
            m_wantedWeapon = WeaponId::Sword;
            StartingPointInput::InputEventNotificationBus::MultiHandler::BusConnect(AttackEventId);
            for (const WeaponDef& weapon : GetWeaponDefs())
            {
                StartingPointInput::InputEventNotificationBus::MultiHandler::BusConnect(
                    StartingPointInput::InputEventNotificationId(weapon.m_inputEvent));
            }
        }
    }

    void PlayerArsenalComponentController::OnDeactivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        StartingPointInput::InputEventNotificationBus::MultiHandler::BusDisconnect();
#if AZ_TRAIT_SERVER
        m_updateEvent.RemoveFromQueue();
        m_shots.clear();
#endif
    }

    void PlayerArsenalComponentController::OnPressed([[maybe_unused]] float value)
    {
        const StartingPointInput::InputEventNotificationId* inputId = StartingPointInput::InputEventNotificationBus::GetCurrentBusId();
        if (inputId == nullptr)
        {
            return;
        }

        if (*inputId == AttackEventId)
        {
            m_attackPressed = true;
            m_attackHeld = true;
            return;
        }
        for (const WeaponDef& weapon : GetWeaponDefs())
        {
            if (*inputId == StartingPointInput::InputEventNotificationId(weapon.m_inputEvent))
            {
                m_wantedWeapon = weapon.m_id;
            }
        }
    }

    void PlayerArsenalComponentController::OnReleased([[maybe_unused]] float value)
    {
        const StartingPointInput::InputEventNotificationId* inputId = StartingPointInput::InputEventNotificationBus::GetCurrentBusId();
        if (inputId != nullptr && *inputId == AttackEventId)
        {
            m_attackHeld = false;
        }
    }

    void PlayerArsenalComponentController::CreateInput(Multiplayer::NetworkInput& input, [[maybe_unused]] float deltaTime)
    {
        // Inputs for your own component always exist
        auto* arsenalInput = input.FindComponentInput<PlayerArsenalComponentNetworkInput>();

        const bool canAct = GetAllowedPlayerActions() == AllowedPlayerActions::All;
        arsenalInput->m_wantedWeapon = static_cast<uint8_t>(m_wantedWeapon);
        arsenalInput->m_attackPressed = canAct && m_attackPressed;
        arsenalInput->m_attackHeld = canAct && m_attackHeld;
        m_attackPressed = false;
    }

    void PlayerArsenalComponentController::ProcessInput(Multiplayer::NetworkInput& input, float deltaTime)
    {
        const auto* arsenalInput = input.FindComponentInput<PlayerArsenalComponentNetworkInput>();

        const auto* powers = GetEntity()->FindComponent<PlayerPowersComponent>();
        if (powers != nullptr && powers->IsDown())
        {
            SetIsAttacking(false);
            SetIsAttackQueued(false);
            SetComboSecondsLeft(0.0f);
            return;
        }

        if (GetIsAttacking())
        {
            const AttackDef& attack = GetWeaponDef(GetParent().GetWeapon()).m_attacks[GetAttackStep()];
            SetAttackSeconds(GetAttackSeconds() + deltaTime);
            if (arsenalInput->m_attackPressed)
            {
                SetIsAttackQueued(true);
            }
            if (!GetHasHit() && GetAttackSeconds() >= attack.m_hitSeconds)
            {
                SetHasHit(true);
                Release(GetAttackStep(), attack);
            }
            if (GetAttackSeconds() < attack.m_seconds)
            {
                return;
            }
            SetIsAttacking(false);
            SetComboSecondsLeft(ComboSeconds);
        }
        else
        {
            SetComboSecondsLeft(AZStd::max(0.0f, GetComboSecondsLeft() - deltaTime));
        }

        const uint8_t wantedWeapon = arsenalInput->m_wantedWeapon;
        if (wantedWeapon != GetEquippedWeapon() && wantedWeapon < WeaponCount)
        {
            SetEquippedWeapon(wantedWeapon);
            SetComboSecondsLeft(0.0f);
            SetIsAttackQueued(false);
        }

        const bool wantsAttack = arsenalInput->m_attackPressed || arsenalInput->m_attackHeld || GetIsAttackQueued();
        if (wantsAttack && GetParent().HasWeapon())
        {
            StartAttack(GetComboSecondsLeft() > 0.0f ? (GetAttackStep() + 1u) % AttackStepCount : 0u);
        }
    }

    AZ::Vector3 PlayerArsenalComponentController::GetAttackVelocity(const AZ::Vector3& velocity) const
    {
        if (!GetIsAttacking())
        {
            return velocity;
        }

        const WeaponDef& weapon = GetWeaponDef(GetParent().GetWeapon());
        const float lungeSpeed = GetHasHit() ? 0.0f : weapon.m_attacks[GetAttackStep()].m_lungeSpeed;
        const AZ::Vector3 slowed(velocity.GetX() * weapon.m_moveScale, velocity.GetY() * weapon.m_moveScale, velocity.GetZ());
        return slowed + GetFront() * lungeSpeed;
    }

    AZ::Vector3 PlayerArsenalComponentController::GetFront() const
    {
        const AZ::Vector3 front = GetEntity()->GetTransform()->GetWorldTM().GetBasisY();
        return AZ::Vector3(front.GetX(), front.GetY(), 0.0f).GetNormalizedSafe();
    }

    void PlayerArsenalComponentController::StartAttack(uint32_t step)
    {
        SetIsAttacking(true);
        SetIsAttackQueued(false);
        SetHasHit(false);
        SetAttackStep(static_cast<uint8_t>(step));
        SetAttackSeconds(0.0f);
        SetAttackCount(static_cast<uint16_t>(GetAttackCount() + 1));

#if AZ_TRAIT_CLIENT
        // Corrections replay old inputs. Those attacks were already shown.
        if (!GetNetBindComponent()->IsReprocessingInput())
        {
            GetParent().PlayAttack(GetParent().GetWeapon(), step);
        }
#endif
#if AZ_TRAIT_SERVER
        if (IsNetEntityRoleAuthority())
        {
            RPC_AttackStarted(GetEquippedWeapon(), static_cast<uint8_t>(step));
        }
#endif
    }

    void PlayerArsenalComponentController::Release(uint32_t step, const AttackDef& attack)
    {
        const AZ::Vector3 feet = GetEntity()->GetTransform()->GetWorldTranslation();
        AZ::Vector3 origin = feet + AZ::Vector3::CreateAxisZ(1.1f);
        AZ::Vector3 target = origin;
        switch (attack.m_hit.m_kind)
        {
        case PowerKind::Projectile:
            // Roughly where the head of the staff or the arrow on the bow is
            origin = feet + GetFront() * attack.m_shotDistance + AZ::Vector3::CreateAxisZ(attack.m_shotHeight);
            target = FindAimPoint(GetEntityId(),
                GetNetworkSimplePlayerCameraComponentController()->GetCameraTransform(/*collisionEnabled=*/false), attack.m_hit, origin);
            break;
        case PowerKind::Slam:
            target = feet + GetFront() * attack.m_hit.m_range;
            break;
        default:
            break;
        }

#if AZ_TRAIT_CLIENT
        if (!GetNetBindComponent()->IsReprocessingInput())
        {
            GetParent().PlayRelease(GetParent().GetWeapon(), step, GetAttackCount(), origin, target);
        }
#endif
#if AZ_TRAIT_SERVER
        if (IsNetEntityRoleAuthority())
        {
            const uint8_t weapon = GetEquippedWeapon();
            const uint8_t attackStep = static_cast<uint8_t>(step);
            if (attack.m_hit.m_kind == PowerKind::Slash)
            {
                HitWithWeapon(weapon, attack.m_hit, origin);
                return;
            }

            RPC_AttackReleased(weapon, attackStep, GetAttackCount(), origin, target);
            if (attack.m_hit.m_kind == PowerKind::Slam)
            {
                HitWithWeapon(weapon, attack.m_hit, target);
                return;
            }

            m_shots.push_back({ weapon, attackStep,
                { &attack.m_hit, GetAttackCount(), origin, (target - origin).GetNormalized(), attack.m_hit.m_range } });
            if (!m_updateEvent.IsScheduled())
            {
                m_lastUpdateMs = AZ::GetElapsedTimeMs();
                m_updateEvent.Enqueue(AZ::TimeMs{ 10 }, true);
            }
        }
#endif
    }

#if AZ_TRAIT_SERVER
    void PlayerArsenalComponentController::UpdateShots()
    {
        const AZ::TimeMs now = AZ::GetElapsedTimeMs();
        const float deltaTime = AZ::TimeMsToSeconds(now - m_lastUpdateMs);
        m_lastUpdateMs = now;

        for (size_t i = 0; i < m_shots.size();)
        {
            if (AdvanceProjectile(GetEntityId(), m_shots[i].m_projectile, deltaTime))
            {
                ++i;
                continue;
            }
            const Shot shot = m_shots[i];
            m_shots.erase(m_shots.begin() + i);
            RPC_ShotImpact(shot.m_weapon, shot.m_step, shot.m_projectile.m_castId, shot.m_projectile.m_position);
            HitWithWeapon(shot.m_weapon, *shot.m_projectile.m_power, shot.m_projectile.m_position);
        }

        if (m_shots.empty())
        {
            m_updateEvent.RemoveFromQueue();
        }
    }

    void PlayerArsenalComponentController::HitWithWeapon(uint8_t weapon, const PowerDef& hit, const AZ::Vector3& center)
    {
        for (const AZ::Vector3& position : HitArea(GetEntityId(), hit, center, GetFront()))
        {
            RPC_WeaponHit(weapon, position);
        }
    }
#endif
}
