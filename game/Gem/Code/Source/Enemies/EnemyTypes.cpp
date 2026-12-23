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
            return enemies;
        }();
        return s_enemies[AZStd::min(static_cast<size_t>(kind), s_enemies.size() - 1)];
    }
}
