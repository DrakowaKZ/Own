/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/AutoGen/PlayerPowersComponent.AutoComponent.h>
#include <AzCore/Component/TickBus.h>
#include <AzCore/EBus/ScheduledEvent.h>
#include <StartingPointInput/InputEventNotificationBus.h>

#if AZ_TRAIT_CLIENT
#   include <Source/Powers/PowerEffects.h>
#   include <Source/Powers/PowersHud.h>
#endif

namespace MultiplayerSample
{
    //! Lets a player cast the powers listed in PowerTypes.cpp.
    //! The owning client predicts its own casts. Only the server decides what gets hit.
    class PlayerPowersComponent
        : public PlayerPowersComponentBase
#if AZ_TRAIT_CLIENT
        , private AZ::TickBus::Handler
#endif
    {
    public:
        AZ_MULTIPLAYER_COMPONENT(MultiplayerSample::PlayerPowersComponent, s_playerPowersComponentConcreteUuid, MultiplayerSample::PlayerPowersComponentBase);

        static void Reflect(AZ::ReflectContext* context);

        void OnActivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;
        void OnDeactivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;

        bool IsShielded() const;

#if AZ_TRAIT_CLIENT
        void PlayCast(PowerId power, uint16_t castId, const AZ::Vector3& origin, const AZ::Vector3& target);

        void HandleRPC_PowerCast(AzNetworking::IConnection* invokingConnection, const uint8_t& power, const uint16_t& castId,
            const AZ::Vector3& origin, const AZ::Vector3& target) override;
        void HandleRPC_PowerImpact(AzNetworking::IConnection* invokingConnection, const uint8_t& power, const uint16_t& castId,
            const AZ::Vector3& position) override;

    private:
        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;

        PowerEffects m_effects;
        PowersHud m_hud;
#endif
    };

    class PlayerPowersComponentController
        : public PlayerPowersComponentControllerBase
        , private StartingPointInput::InputEventNotificationBus::MultiHandler
    {
    public:
        explicit PlayerPowersComponentController(PlayerPowersComponent& parent);

        void OnActivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;
        void OnDeactivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;

        void CreateInput(Multiplayer::NetworkInput& input, float deltaTime) override;
        void ProcessInput(Multiplayer::NetworkInput& input, float deltaTime) override;

        bool IsDashing() const;

    private:
        //! AZ::InputEventNotificationBus interface
        void OnPressed(float value) override;

        void TryCast(const PowerDef& power, const AZ::Vector3& moveDirection);
        AZ::Vector3 GetCastOrigin();
        AZ::Vector3 FindAimPoint(const PowerDef& power, const AZ::Vector3& origin);

        uint16_t m_requestedPowers = 0;

#if AZ_TRAIT_SERVER
        struct Projectile
        {
            PowerId m_power;
            uint16_t m_castId;
            AZ::Vector3 m_position;
            AZ::Vector3 m_direction;
            float m_distanceLeft;
        };

        struct Strike
        {
            PowerId m_power;
            AZ::Vector3 m_position;
            float m_secondsLeft;
        };

        void UpdateServerPowers();
        bool AdvanceProjectile(Projectile& projectile, float deltaTime);
        void HitArea(const PowerDef& power, const AZ::Vector3& center);

        AZStd::vector<Projectile> m_projectiles;
        AZStd::vector<Strike> m_strikes;
        AZ::TimeMs m_lastUpdateMs = AZ::Time::ZeroTimeMs;
        AZ::ScheduledEvent m_updateEvent{ [this]()
        {
            UpdateServerPowers();
        }, AZ::Name("PlayerPowersServerUpdate") };
#endif
    };
}
