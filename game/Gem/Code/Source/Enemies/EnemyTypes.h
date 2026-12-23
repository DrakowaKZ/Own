/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Powers/PowerTypes.h>
#include <AzCore/Math/Vector3.h>
#include <AzCore/std/containers/array.h>

namespace MultiplayerSample
{
    //! Everybody who fights against the players. To add one: add it here, describe it in EnemyTypes.cpp and EnemyRig.cpp,
    //! and make its models in tools/make_zone1.py.
    enum class EnemyKind : uint8_t
    {
        Shard,   //!< Stones around a crystal: slow, hits up close
        Shadow,  //!< A wolf of the steppe: circles around its prey and attacks in packs
        Thrower, //!< Throws rocks from far away
        Armored, //!< Covered from the front until its plates break
        Drone,   //!< A machine that flies and shoots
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
        float m_lungeSpeed = 2.2f; //!< Meters per second towards the target right before the hit
        uint32_t m_shotCount = 1;  //!< Projectiles of one attack
        float m_shotSeconds = 0.2f; //!< Between two of them
        AZ::Vector3 m_shotOrigin = AZ::Vector3::CreateZero(); //!< Where a projectile starts, relative to the enemy
    };

    struct EnemyDef
    {
        EnemyKind m_kind = EnemyKind::Count;
        const char* m_modelPath = "";  //!< Beginning of the product paths of its models
        const char* m_bodyMaterial = "shard_stone";
        const char* m_glowMaterial = "rift_crystal";
        const char* m_plateMaterial = ""; //!< Pieces that are gone without armor
        PowerElement m_element = PowerElement::Arcane; //!< How it looks when it wakes up and dies
        AZ::Color m_lightColor = AZ::Color(0.55f, 0.20f, 1.0f, 1.0f);
        float m_bodyHeight = 1.1f;     //!< The middle of its body above its position
        float m_barHeight = 2.75f;     //!< The health bar above its position
        float m_strideLength = 1.9f;   //!< Meters for two steps

        float m_health = 100.0f;       //!< Not more than MaxHealth of its NetworkHealthComponent
        float m_speed = 2.0f;          //!< Meters per second
        float m_turnSpeed = 120.0f;    //!< Degrees per second
        float m_radius = 0.6f;         //!< Needs this much room to walk
        float m_wakeDistance = 14.0f;
        float m_leashDistance = 32.0f; //!< Never goes farther away from home
        float m_attackDistance = 2.4f;
        float m_closeDistance = 1.9f;  //!< Nearer than this the second attack comes with m_closeChance, else with m_farChance
        float m_closeChance = 0.45f;
        float m_farChance = 0.2f;
        float m_keepDistance = 0.0f;   //!< Steps back when the target is nearer
        float m_circleSpeed = 0.0f;    //!< Meters per second around the target between two attacks
        uint32_t m_packAttackers = 0;  //!< So many of them attack one target at once, 0 for any number
        float m_packDistance = 0.0f;   //!< Wakes the others of its kind that sleep this near
        float m_hoverHeight = 0.0f;    //!< Flies this high while it is awake
        float m_armor = 0.0f;          //!< Damage that its front takes before it breaks
        PowerElement m_weakElement = PowerElement::Count;
        float m_weakScale = 1.0f;      //!< Damage of that element gets multiplied, to the armor as well
        float m_pauseSeconds = 0.5f;   //!< Between two attacks
        float m_wakeSeconds = 1.5f;
        float m_staggerDamage = 26.0f; //!< Damage at once that interrupts an attack
        float m_staggerSeconds = 1.0f;
        float m_staggerPause = 3.0f;   //!< Until it can be interrupted again
        float m_sinkStart = 37.0f;     //!< Seconds after its death until the remains go into the ground
        float m_deadSeconds = 45.0f;   //!< Until it can come back, when nobody is near
        float m_pushScale = 0.5f;      //!< Part of a hit's knockback that moves it
        AZStd::array<EnemyAttackDef, EnemyAttackCount> m_attacks;
    };

    const EnemyDef& GetEnemyDef(EnemyKind kind);
}
