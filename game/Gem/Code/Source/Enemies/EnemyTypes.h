/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Powers/PowerTypes.h>
#include <AzCore/std/containers/array.h>

namespace MultiplayerSample
{
    //! Everybody who fights against the players. To add one: add it here, describe it in EnemyTypes.cpp and EnemyRig.cpp,
    //! and make its models in tools/make_zone1.py.
    enum class EnemyKind : uint8_t
    {
        Shard, //!< Stones around a crystal: slow, hits up close
        Count
    };

    enum class EnemyState : uint8_t
    {
        Sleep,   //!< A heap of stones that waits for somebody
        Wake,
        Chase,
        Attack,
        Stagger, //!< Hit too hard to go on
        Return,  //!< Lost the target and goes home
        Dead
    };

    constexpr uint32_t EnemyAttackCount = 2;

    struct EnemyAttackDef
    {
        PowerDef m_hit;            //!< What the attack does. Energy and cooldown are not used.
        float m_seconds = 1.0f;    //!< Until the next move
        float m_hitSeconds = 0.5f; //!< Until the attack hits, long enough to see it coming
    };

    struct EnemyDef
    {
        EnemyKind m_kind = EnemyKind::Count;
        const char* m_modelPath = "";  //!< Beginning of the product paths of its models
        float m_health = 100.0f;       //!< Not more than MaxHealth of its NetworkHealthComponent
        float m_speed = 2.0f;          //!< Meters per second
        float m_turnSpeed = 120.0f;    //!< Degrees per second
        float m_radius = 0.6f;         //!< Needs this much room to walk
        float m_wakeDistance = 14.0f;
        float m_leashDistance = 32.0f; //!< Never goes farther away from home
        float m_attackDistance = 2.4f;
        float m_pauseSeconds = 0.5f;   //!< Between two attacks
        float m_wakeSeconds = 1.5f;
        float m_staggerDamage = 26.0f; //!< Damage at once that interrupts an attack
        float m_staggerSeconds = 1.0f;
        float m_staggerPause = 3.0f;   //!< Until it can be interrupted again
        float m_deadSeconds = 45.0f;   //!< Until it can come back, when nobody is near
        float m_pushScale = 0.5f;      //!< Part of a hit's knockback that moves it
        AZStd::array<EnemyAttackDef, EnemyAttackCount> m_attacks;
    };

    const EnemyDef& GetEnemyDef(EnemyKind kind);
}
