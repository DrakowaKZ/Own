/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/AutoGen/PlayerArsenalComponent.AutoComponent.h>
#include <Source/Powers/PowerHits.h>
#include <AzCore/Component/TickBus.h>
#include <AzCore/EBus/ScheduledEvent.h>
#include <StartingPointInput/InputEventNotificationBus.h>

#if AZ_TRAIT_CLIENT
#   include <Source/Arsenal/ArsenalHud.h>
#   include <Source/Arsenal/ArsenalVisuals.h>
#endif

namespace MultiplayerSample
{
    //! Lets a player carry and switch the weapons listed in ArsenalTypes.cpp and attack with them in combos.
    //! The owning client predicts its own attacks. Only the server decides what gets hit.
    class PlayerArsenalComponent
        : public PlayerArsenalComponentBase
#if AZ_TRAIT_CLIENT
        , private AZ::TickBus::Handler
#endif
    {
    public:
        AZ_MULTIPLAYER_COMPONENT(MultiplayerSample::PlayerArsenalComponent, s_playerArsenalComponentConcreteUuid, MultiplayerSample::PlayerArsenalComponentBase);

        static void Reflect(AZ::ReflectContext* context);

        void OnActivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;
        void OnDeactivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;

        WeaponId GetWeapon() const;

        //! Without a weapon from the arsenal, NetworkWeaponsComponent and its pistol are in charge.
        bool HasWeapon() const;

#if AZ_TRAIT_CLIENT
        //! Called every frame after the animations moved the skeleton.
        void OnAnimated(float deltaTime);

        //! How fast the legs should move, because attacks slow the player down.
        float GetVisualMoveScale() const;
        //! Moves the body for one of the powers in PlayerPowersComponent.
        void PlayPower(PowerId power, const AZ::Vector3& direction);
        void PlayAttack(WeaponId weapon, uint32_t step);
        void PlayRelease(WeaponId weapon, uint32_t step, uint16_t attackId, const AZ::Vector3& origin, const AZ::Vector3& target);

        void HandleRPC_AttackStarted(AzNetworking::IConnection* invokingConnection, const uint8_t& weapon, const uint8_t& step) override;
        void HandleRPC_AttackReleased(AzNetworking::IConnection* invokingConnection, const uint8_t& weapon, const uint8_t& step,
            const uint16_t& attackId, const AZ::Vector3& origin, const AZ::Vector3& target) override;
        void HandleRPC_ShotImpact(AzNetworking::IConnection* invokingConnection, const uint8_t& weapon, const uint8_t& step,
            const uint16_t& attackId, const AZ::Vector3& position) override;
        void HandleRPC_WeaponHit(AzNetworking::IConnection* invokingConnection, const uint8_t& weapon, const AZ::Vector3& position) override;

    private:
        //! AZ::TickBus interface
        //! @{
        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;
        int GetTickOrder() override;
        //! @}

        void UpdateVisuals(float deltaTime);

        bool m_isAnimated = false; //!< The skeleton has a new pose that the weapons still have to change
        float m_animatedSeconds = 0.0f;
        ArsenalVisuals m_visuals;
        ArsenalHud m_hud;
#endif
    };

    class PlayerArsenalComponentController
        : public PlayerArsenalComponentControllerBase
        , private StartingPointInput::InputEventNotificationBus::MultiHandler
    {
    public:
        explicit PlayerArsenalComponentController(PlayerArsenalComponent& parent);

        void OnActivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;
        void OnDeactivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;

        void CreateInput(Multiplayer::NetworkInput& input, float deltaTime) override;
        void ProcessInput(Multiplayer::NetworkInput& input, float deltaTime) override;

        //! Attacks slow the player down and carry them a bit to the front.
        AZ::Vector3 GetAttackVelocity(const AZ::Vector3& velocity) const;

    private:
        //! AZ::InputEventNotificationBus interface
        void OnPressed(float value) override;
        void OnReleased(float value) override;

        AZ::Vector3 GetFront() const;
        void StartAttack(uint32_t step);
        void Release(uint32_t step, const AttackDef& attack);

        WeaponId m_wantedWeapon = WeaponId::None;
        bool m_attackPressed = false;
        bool m_attackHeld = false;

#if AZ_TRAIT_SERVER
        struct Shot
        {
            uint8_t m_weapon;
            uint8_t m_step;
            PowerProjectile m_projectile;
        };

        void UpdateShots();
        void HitWithWeapon(uint8_t weapon, const PowerDef& hit, const AZ::Vector3& center);

        AZStd::vector<Shot> m_shots;
        AZ::TimeMs m_lastUpdateMs = AZ::Time::ZeroTimeMs;
        AZ::ScheduledEvent m_updateEvent{ [this]()
        {
            UpdateShots();
        }, AZ::Name("PlayerArsenalServerUpdate") };
#endif
    };
}
