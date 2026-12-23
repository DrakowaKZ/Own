/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Enemies/EnemyTypes.h>
#include <AzCore/Math/MathUtils.h>
#include <AzCore/Math/Transform.h>
#include <AzCore/Math/Vector3.h>

namespace MultiplayerSample
{
    //! The pieces of an enemy's body, named after a man. The arms of a wolf are its front legs, and a drone has a rotor
    //! at the end of each limb. Every piece is a model with its joint at the origin, the front to Y and Z up.
    enum class BodyPart : uint8_t
    {
        Pelvis,
        Chest,
        Head,
        LeftArm,
        LeftFist,
        RightArm,
        RightFist,
        LeftThigh,
        LeftShin,
        RightThigh,
        RightShin,
        Count
    };
    constexpr size_t BodyPartCount = static_cast<size_t>(BodyPart::Count);
    using BodyTransforms = AZStd::array<AZ::Transform, BodyPartCount>;

    //! Angles in degrees around X (up and back), Y (to the left side) and Z (to the left), relative to the piece it hangs on.
    struct BodyPose
    {
        AZStd::array<AZ::Vector3, BodyPartCount> m_angles;
        AZ::Vector3 m_offset = AZ::Vector3::CreateZero(); //!< Of the whole body in meters

        BodyPose();
        AZ::Vector3& operator[](BodyPart part);
        static BodyPose Blend(const BodyPose& from, const BodyPose& to, float amount);
    };

    //! 0 to 1 with a soft start and a soft end.
    inline float EaseInOut(float amount)
    {
        const float t = AZ::GetClamp(amount, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    //! What the body does at a moment, without walking. guard: 0 to 1, how much it covers itself with its plates
    BodyPose GetStandPose(EnemyKind kind, float seconds, float guard);
    BodyPose GetAttackPose(EnemyKind kind, uint32_t attack, const EnemyAttackDef& def, float seconds, const BodyPose& stand);
    BodyPose GetStaggerPose(EnemyKind kind, float seconds, float length, const BodyPose& stand);
    //! Adds steps. cycle: 0 to 1 for two steps, amount: 0 stands, 1 walks
    void AddWalk(EnemyKind kind, BodyPose& pose, float cycle, float amount);
    //! Turns the rotors of a machine.
    void AddSpin(BodyPose& pose, float degrees);

    //! Whether magic holds loose stones together. They fall apart into a heap, all others lie down in their rest pose.
    bool IsLoose(EnemyKind kind);
    BodyPose GetRestPose(EnemyKind kind);

    //! Places of the pieces relative to the ground under the enemy.
    BodyTransforms GetBody(EnemyKind kind, const BodyPose& pose);
    //! The pieces of a loose body on the ground.
    const BodyTransforms& GetHeap();
}
