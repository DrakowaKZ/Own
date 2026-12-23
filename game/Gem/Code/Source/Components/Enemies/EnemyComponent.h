/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/AutoGen/EnemyComponent.AutoComponent.h>
#include <Source/Enemies/EnemyTypes.h>
#include <AzCore/Component/TickBus.h>
#include <AzCore/EBus/ScheduledEvent.h>
#include <AzCore/Math/Random.h>

#if AZ_TRAIT_CLIENT
#   include <Source/Enemies/EnemyVisuals.h>
#endif

namespace MultiplayerSample
{
    class PlayerPowersComponent;

    //! Somebody who fights against the players. The server thinks and hits, the clients only draw.
    class EnemyComponent
        : public EnemyComponentBase
#if AZ_TRAIT_CLIENT
        , private AZ::TickBus::Handler
#endif
    {
    public:
        AZ_MULTIPLAYER_COMPONENT(MultiplayerSample::EnemyComponent, s_enemyComponentConcreteUuid, MultiplayerSample::EnemyComponentBase);

        static void Reflect(AZ::ReflectContext* context);

        void OnActivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;
        void OnDeactivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;

        const EnemyDef& GetDef() const;
        EnemyState GetEnemyState() const;

        //! Whether an enemy who is awake is around there.
        static bool IsAnyAwakeNear(const AZ::Vector3& position, float distance);

#if AZ_TRAIT_CLIENT
    private:
        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;

        EnemyVisuals m_visuals;
        bool m_isSolid = true;
#endif
    };

    class EnemyComponentController
        : public EnemyComponentControllerBase
    {
    public:
        explicit EnemyComponentController(EnemyComponent& parent);

        void OnActivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;
        void OnDeactivate(Multiplayer::EntityIsMigrating entityIsMigrating) override;

#if AZ_TRAIT_SERVER
        //! Somebody hit this enemy. The damage itself goes to its NetworkHealthComponent.
        void OnHit(AZ::EntityId attackerId, float damage, const AZ::Vector3& pushVelocity);

    private:
        void Update();
        void SetEnemyState(EnemyState state);
        void StartAttack(float distance);
        void Hit();

        PlayerPowersComponent* FindTarget(float distance) const;
        PlayerPowersComponent* GetTarget() const;

        //! Turns towards a place and returns the angle that is left, in radians.
        float TurnTo(const AZ::Vector3& place, float deltaTime, float speedScale);
        void WalkTo(const AZ::Vector3& place, float deltaTime);
        //! Moves on the ground around walls and other enemies. Returns false when there is no way.
        bool Move(const AZ::Vector3& step);
        void SetSolid(bool solid);

        AZ::Vector3 m_home = AZ::Vector3::CreateZero();
        AZ::Vector3 m_position = AZ::Vector3::CreateZero();
        AZ::Vector3 m_push = AZ::Vector3::CreateZero();
        float m_heading = 0.0f;
        float m_homeHeading = 0.0f;
        float m_stateSeconds = 0.0f;
        float m_pauseSeconds = 0.0f;
        float m_staggerPause = 0.0f;
        float m_searchSeconds = 0.0f;
        float m_strandedSeconds = 0.0f;
        bool m_hasHit = false;
        AZ::EntityId m_targetId;
        AZ::SimpleLcgRandom m_random;
        AZ::TimeMs m_lastUpdateMs = AZ::Time::ZeroTimeMs;
        AZ::ScheduledEvent m_updateEvent{ [this]()
        {
            Update();
        }, AZ::Name("EnemyUpdate") };
#endif
    };
}
