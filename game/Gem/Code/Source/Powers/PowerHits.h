/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Powers/PowerTypes.h>
#include <AzCore/Component/EntityId.h>
#include <AzCore/Math/Transform.h>
#include <AzCore/Math/Vector3.h>
#include <AzCore/std/containers/vector.h>

namespace MultiplayerSample
{
    //! Finds the point that a player aims at. Powers of the kind AreaStrike get the ground below that point.
    AZ::Vector3 FindAimPoint(AZ::EntityId casterId, const AZ::Transform& camera, const PowerDef& power, const AZ::Vector3& origin);

#if AZ_TRAIT_SERVER
    //! A flying shot on the server, which decides what it hits.
    struct PowerProjectile
    {
        const PowerDef* m_power;
        uint16_t m_castId;
        AZ::Vector3 m_position;
        AZ::Vector3 m_direction;
        float m_distanceLeft;
    };

    //! Returns false when the projectile hit something or reached the end of its range.
    bool AdvanceProjectile(AZ::EntityId casterId, PowerProjectile& projectile, float deltaTime);

    //! Damages and pushes everything around a point, except for the attacker. A slash only hits what is on the side of its front.
    //! Returns where players and other movable things were hit.
    AZStd::vector<AZ::Vector3> HitArea(AZ::EntityId attackerId, const PowerDef& power, const AZ::Vector3& center,
        const AZ::Vector3& front = AZ::Vector3::CreateAxisY());
#endif
}
