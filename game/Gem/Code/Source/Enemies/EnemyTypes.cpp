/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Enemies/EnemyTypes.h>

namespace MultiplayerSample
{
    const EnemyDef& GetEnemyDef(EnemyKind kind)
    {
        static const AZStd::array<EnemyDef, static_cast<size_t>(EnemyKind::Count)> s_enemies = []
        {
            AZStd::array<EnemyDef, static_cast<size_t>(EnemyKind::Count)> enemies{};

            EnemyDef shard;
            shard.m_kind = EnemyKind::Shard;
            shard.m_modelPath = "zones/zone1/shard_";
            shard.m_health = 110.0f;
            shard.m_speed = 2.6f;

            // A wide swing with one fist. It can be stepped back from.
            EnemyAttackDef& swing = shard.m_attacks[0];
            swing.m_hit.m_kind = PowerKind::Slash;
            swing.m_hit.m_element = PowerElement::Arcane;
            swing.m_hit.m_radius = 2.9f;
            swing.m_hit.m_halfAngle = 65.0f;
            swing.m_hit.m_damage = 12.0f;
            swing.m_hit.m_knockback = 4.0f;
            swing.m_seconds = 1.7f;
            swing.m_hitSeconds = 0.80f;

            // Both fists into the ground. Slower, but it reaches all around the place.
            EnemyAttackDef& slam = shard.m_attacks[1];
            slam.m_hit.m_kind = PowerKind::Slam;
            slam.m_hit.m_element = PowerElement::Arcane;
            slam.m_hit.m_range = 1.7f;
            slam.m_hit.m_radius = 2.8f;
            slam.m_hit.m_damage = 24.0f;
            slam.m_hit.m_knockback = 8.0f;
            slam.m_seconds = 2.5f;
            slam.m_hitSeconds = 1.15f;

            enemies[static_cast<size_t>(shard.m_kind)] = shard;

            // A wolf made of shadow. Weak alone, but it never comes alone: step aside when one of them jumps.
            EnemyDef shadow;
            shadow.m_kind = EnemyKind::Shadow;
            shadow.m_modelPath = "zones/zone1/shadow_";
            shadow.m_bodyMaterial = "shadow_hide";
            shadow.m_bodyHeight = 0.7f;
            shadow.m_barHeight = 1.65f;
            shadow.m_strideLength = 2.6f;
            shadow.m_health = 42.0f;
            shadow.m_speed = 6.2f;
            shadow.m_turnSpeed = 260.0f;
            shadow.m_radius = 0.45f;
            shadow.m_wakeDistance = 17.0f;
            shadow.m_leashDistance = 38.0f;
            shadow.m_attackDistance = 5.4f;
            shadow.m_closeDistance = 2.4f;
            shadow.m_closeChance = 0.0f;
            shadow.m_farChance = 1.0f;
            shadow.m_keepDistance = 4.2f;
            shadow.m_circleSpeed = 2.8f;
            shadow.m_packAttackers = 1;
            shadow.m_packDistance = 16.0f;
            shadow.m_pauseSeconds = 1.3f;
            shadow.m_wakeSeconds = 0.8f;
            shadow.m_staggerDamage = 13.0f;
            shadow.m_staggerSeconds = 0.6f;
            shadow.m_staggerPause = 1.2f;
            shadow.m_sinkStart = 1.0f;
            shadow.m_pushScale = 0.9f;

            EnemyAttackDef& bite = shadow.m_attacks[0];
            bite.m_hit.m_kind = PowerKind::Slash;
            bite.m_hit.m_element = PowerElement::Arcane;
            bite.m_hit.m_radius = 2.0f;
            bite.m_hit.m_halfAngle = 50.0f;
            bite.m_hit.m_damage = 7.0f;
            bite.m_hit.m_knockback = 2.0f;
            bite.m_seconds = 1.0f;
            bite.m_hitSeconds = 0.45f;

            EnemyAttackDef& pounce = shadow.m_attacks[1];
            pounce.m_hit = bite.m_hit;
            pounce.m_hit.m_damage = 11.0f;
            pounce.m_hit.m_knockback = 5.0f;
            pounce.m_seconds = 1.5f;
            pounce.m_hitSeconds = 0.85f;
            pounce.m_lungeSpeed = 9.5f;
            enemies[static_cast<size_t>(shadow.m_kind)] = shadow;

            // Stays far away. Run through its rocks, or answer with magic.
            EnemyDef thrower;
            thrower.m_kind = EnemyKind::Thrower;
            thrower.m_modelPath = "zones/zone1/thrower_";
            thrower.m_bodyMaterial = "thrower_stone";
            thrower.m_barHeight = 2.95f;
            thrower.m_health = 75.0f;
            thrower.m_speed = 2.6f;
            thrower.m_wakeDistance = 21.0f;
            thrower.m_leashDistance = 38.0f;
            thrower.m_attackDistance = 20.0f;
            thrower.m_closeDistance = 2.7f;
            thrower.m_closeChance = 1.0f;
            thrower.m_farChance = 0.0f;
            thrower.m_keepDistance = 8.0f;
            thrower.m_circleSpeed = 1.5f;
            thrower.m_pauseSeconds = 1.1f;
            thrower.m_staggerDamage = 20.0f;

            EnemyAttackDef& toss = thrower.m_attacks[0];
            toss.m_hit.m_kind = PowerKind::Projectile;
            toss.m_hit.m_element = PowerElement::Arcane;
            toss.m_hit.m_speed = 19.0f;
            toss.m_hit.m_range = 32.0f;
            toss.m_hit.m_size = 0.28f;
            toss.m_hit.m_radius = 1.5f;
            toss.m_hit.m_damage = 20.0f;
            toss.m_hit.m_knockback = 6.0f;
            toss.m_seconds = 2.2f;
            toss.m_hitSeconds = 1.10f;
            toss.m_shotOrigin = AZ::Vector3(0.45f, 0.95f, 2.0f);

            EnemyAttackDef& shove = thrower.m_attacks[1];
            shove.m_hit = swing.m_hit;
            shove.m_hit.m_damage = 9.0f;
            shove.m_hit.m_knockback = 8.0f;
            shove.m_seconds = 1.5f;
            shove.m_hitSeconds = 0.70f;
            enemies[static_cast<size_t>(thrower.m_kind)] = thrower;

            // Its plates take nearly everything from the front. The hammer, a blocked attack, or a way around it help.
            EnemyDef armored;
            armored.m_kind = EnemyKind::Armored;
            armored.m_modelPath = "zones/zone1/armored_";
            armored.m_plateMaterial = "armor_plate";
            armored.m_barHeight = 2.95f;
            armored.m_health = 130.0f;
            armored.m_speed = 2.1f;
            armored.m_turnSpeed = 75.0f;
            armored.m_radius = 0.75f;
            armored.m_attackDistance = 2.7f;
            armored.m_closeDistance = 2.1f;
            armored.m_pauseSeconds = 0.9f;
            armored.m_armor = 90.0f;
            armored.m_weakElement = PowerElement::Earth;
            armored.m_weakScale = 1.6f;
            armored.m_staggerDamage = 34.0f;
            armored.m_staggerSeconds = 2.2f;
            armored.m_staggerPause = 5.0f;
            armored.m_pushScale = 0.2f;
            armored.m_attacks = shard.m_attacks;
            armored.m_attacks[0].m_hit.m_radius = 3.1f;
            armored.m_attacks[0].m_hit.m_damage = 16.0f;
            armored.m_attacks[0].m_hit.m_knockback = 6.0f;
            armored.m_attacks[0].m_seconds = 2.0f;
            armored.m_attacks[0].m_hitSeconds = 0.95f;
            armored.m_attacks[1].m_hit.m_damage = 28.0f;
            armored.m_attacks[1].m_hit.m_radius = 3.1f;
            armored.m_attacks[1].m_seconds = 2.9f;
            armored.m_attacks[1].m_hitSeconds = 1.30f;
            enemies[static_cast<size_t>(armored.m_kind)] = armored;

            // Not from the rift, but from people. Lightning brings it down.
            EnemyDef drone;
            drone.m_kind = EnemyKind::Drone;
            drone.m_modelPath = "zones/zone1/drone_";
            drone.m_bodyMaterial = "drone_metal";
            drone.m_glowMaterial = "drone_light";
            drone.m_element = PowerElement::Fire;
            drone.m_lightColor = AZ::Color(1.0f, 0.22f, 0.05f, 1.0f);
            drone.m_bodyHeight = 0.3f;
            drone.m_barHeight = 1.05f;
            drone.m_health = 55.0f;
            drone.m_speed = 4.6f;
            drone.m_turnSpeed = 170.0f;
            drone.m_radius = 0.7f;
            drone.m_wakeDistance = 22.0f;
            drone.m_leashDistance = 42.0f;
            drone.m_attackDistance = 17.0f;
            drone.m_closeDistance = 9.0f;
            drone.m_closeChance = 0.25f;
            drone.m_farChance = 0.55f;
            drone.m_keepDistance = 7.0f;
            drone.m_circleSpeed = 2.6f;
            drone.m_packDistance = 14.0f;
            drone.m_hoverHeight = 2.1f;
            drone.m_weakElement = PowerElement::Lightning;
            drone.m_weakScale = 1.8f;
            drone.m_pauseSeconds = 1.0f;
            drone.m_wakeSeconds = 1.3f;
            drone.m_staggerDamage = 27.0f;
            drone.m_staggerSeconds = 2.0f;
            drone.m_staggerPause = 3.0f;
            drone.m_pushScale = 0.8f;

            EnemyAttackDef& bolt = drone.m_attacks[0];
            bolt.m_hit.m_kind = PowerKind::Projectile;
            bolt.m_hit.m_element = PowerElement::Fire;
            bolt.m_hit.m_speed = 22.0f;
            bolt.m_hit.m_range = 30.0f;
            bolt.m_hit.m_size = 0.14f;
            bolt.m_hit.m_radius = 0.9f;
            bolt.m_hit.m_damage = 11.0f;
            bolt.m_hit.m_knockback = 2.0f;
            bolt.m_seconds = 1.2f;
            bolt.m_hitSeconds = 0.60f;
            bolt.m_shotOrigin = AZ::Vector3(0.0f, 0.75f, 0.1f);

            EnemyAttackDef& volley = drone.m_attacks[1];
            volley = bolt;
            volley.m_hit.m_damage = 7.0f;
            volley.m_hit.m_size = 0.10f;
            volley.m_seconds = 2.1f;
            volley.m_hitSeconds = 0.90f;
            volley.m_shotCount = 3;
            volley.m_shotSeconds = 0.24f;
            enemies[static_cast<size_t>(drone.m_kind)] = drone;
            return enemies;
        }();
        return s_enemies[AZStd::min(static_cast<size_t>(kind), s_enemies.size() - 1)];
    }
}
