/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Enemies/EnemyRig.h>

#include <AzCore/Math/MathUtils.h>
#include <AzCore/Math/Quaternion.h>

namespace MultiplayerSample
{
    namespace
    {
        AZ::Transform MakeJoint(const AZ::Vector3& place, const AZ::Vector3& degrees)
        {
            const AZ::Quaternion rotation = AZ::Quaternion::CreateRotationZ(AZ::DegToRad(degrees.GetZ())) *
                AZ::Quaternion::CreateRotationY(AZ::DegToRad(degrees.GetY())) * AZ::Quaternion::CreateRotationX(AZ::DegToRad(degrees.GetX()));
            return AZ::Transform::CreateFromQuaternionAndTranslation(rotation, place);
        }

        // Strength of a movement that starts slowly, stops hard at the hit and then eases back
        struct StrikeAmounts
        {
            float m_windup;
            float m_hit;
        };

        StrikeAmounts GetStrike(const EnemyAttackDef& def, float seconds)
        {
            constexpr float SwingSeconds = 0.16f;
            constexpr float HoldSeconds = 0.30f;
            const float swingStart = def.m_hitSeconds - SwingSeconds;
            StrikeAmounts strike;
            strike.m_windup = EaseInOut(seconds / (swingStart * 0.8f));
            const float swing = AZ::GetClamp((seconds - swingStart) / SwingSeconds, 0.0f, 1.0f);
            strike.m_hit = swing * swing;
            const float recovery = EaseInOut((seconds - def.m_hitSeconds - HoldSeconds) / AZStd::max(def.m_seconds - def.m_hitSeconds - HoldSeconds, 0.1f));
            strike.m_windup *= 1.0f - recovery;
            return strike;
        }
    }

    BodyPose::BodyPose()
    {
        m_angles.fill(AZ::Vector3::CreateZero());
    }

    AZ::Vector3& BodyPose::operator[](BodyPart part)
    {
        return m_angles[static_cast<size_t>(part)];
    }

    BodyPose BodyPose::Blend(const BodyPose& from, const BodyPose& to, float amount)
    {
        BodyPose pose;
        for (size_t i = 0; i < BodyPartCount; ++i)
        {
            pose.m_angles[i] = from.m_angles[i].Lerp(to.m_angles[i], amount);
        }
        pose.m_offset = from.m_offset.Lerp(to.m_offset, amount);
        return pose;
    }

    BodyPose GetStandPose(float seconds)
    {
        const float breath = AZ::Sin(seconds * 1.7f);
        const float sway = AZ::Sin(seconds * 0.9f + 1.0f);
        BodyPose pose;
        pose.m_offset = AZ::Vector3(0.0f, 0.0f, -0.05f + 0.02f * breath);
        pose[BodyPart::Chest] = AZ::Vector3(-14.0f + 2.0f * breath, 1.5f * sway, 2.0f * sway);
        pose[BodyPart::Head] = AZ::Vector3(9.0f - 2.0f * breath, 0.0f, -4.0f * sway);
        pose[BodyPart::LeftArm] = AZ::Vector3(10.0f + 3.0f * breath, 17.0f + 2.0f * breath, 0.0f);
        pose[BodyPart::RightArm] = AZ::Vector3(10.0f + 3.0f * breath, -17.0f - 2.0f * breath, 0.0f);
        pose[BodyPart::LeftFist] = AZ::Vector3(30.0f, -8.0f, 0.0f);
        pose[BodyPart::RightFist] = AZ::Vector3(30.0f, 8.0f, 0.0f);
        pose[BodyPart::LeftThigh] = AZ::Vector3(14.0f, 7.0f, 6.0f);
        pose[BodyPart::RightThigh] = AZ::Vector3(4.0f, -7.0f, -6.0f);
        pose[BodyPart::LeftShin] = AZ::Vector3(-20.0f, -5.0f, 0.0f);
        pose[BodyPart::RightShin] = AZ::Vector3(-14.0f, 5.0f, 0.0f);
        return pose;
    }

    BodyPose GetAttackPose(uint32_t attack, const EnemyAttackDef& def, float seconds, const BodyPose& stand)
    {
        BodyPose windup = stand;
        BodyPose hit = stand;
        if (attack == 0)
        {
            // The right fist goes far back and then around
            windup.m_offset += AZ::Vector3(0.05f, -0.16f, -0.08f);
            windup[BodyPart::Pelvis] = AZ::Vector3(0.0f, 0.0f, -18.0f);
            windup[BodyPart::Chest] = AZ::Vector3(-4.0f, 6.0f, -48.0f);
            windup[BodyPart::Head] = AZ::Vector3(4.0f, 0.0f, 52.0f);
            windup[BodyPart::RightArm] = AZ::Vector3(-28.0f, -82.0f, 0.0f);
            windup[BodyPart::RightFist] = AZ::Vector3(62.0f, 10.0f, 0.0f);
            windup[BodyPart::LeftArm] = AZ::Vector3(42.0f, 14.0f, 0.0f);
            windup[BodyPart::RightThigh] = AZ::Vector3(-18.0f, -10.0f, -8.0f);

            hit.m_offset += AZ::Vector3(-0.05f, 0.34f, -0.18f);
            hit[BodyPart::Pelvis] = AZ::Vector3(0.0f, 0.0f, 16.0f);
            hit[BodyPart::Chest] = AZ::Vector3(-24.0f, -6.0f, 58.0f);
            hit[BodyPart::Head] = AZ::Vector3(14.0f, 0.0f, -48.0f);
            hit[BodyPart::RightArm] = AZ::Vector3(74.0f, -26.0f, 14.0f);
            hit[BodyPart::RightFist] = AZ::Vector3(14.0f, 0.0f, 0.0f);
            hit[BodyPart::LeftArm] = AZ::Vector3(-34.0f, 30.0f, 0.0f);
            hit[BodyPart::RightThigh] = AZ::Vector3(38.0f, -8.0f, 0.0f);
            hit[BodyPart::RightShin] = AZ::Vector3(-30.0f, 0.0f, 0.0f);
            hit[BodyPart::LeftThigh] = AZ::Vector3(-24.0f, 8.0f, 0.0f);
        }
        else
        {
            // Both fists go over the head and into the ground
            windup.m_offset += AZ::Vector3(0.0f, -0.12f, 0.05f);
            windup[BodyPart::Chest] = AZ::Vector3(16.0f, 0.0f, 0.0f);
            windup[BodyPart::Head] = AZ::Vector3(-12.0f, 0.0f, 0.0f);
            windup[BodyPart::LeftArm] = AZ::Vector3(158.0f, 16.0f, 0.0f);
            windup[BodyPart::RightArm] = AZ::Vector3(158.0f, -16.0f, 0.0f);
            windup[BodyPart::LeftFist] = AZ::Vector3(38.0f, -14.0f, 0.0f);
            windup[BodyPart::RightFist] = AZ::Vector3(38.0f, 14.0f, 0.0f);

            hit.m_offset += AZ::Vector3(0.0f, 0.30f, -0.30f);
            hit[BodyPart::Chest] = AZ::Vector3(-56.0f, 0.0f, 0.0f);
            hit[BodyPart::Head] = AZ::Vector3(34.0f, 0.0f, 0.0f);
            hit[BodyPart::LeftArm] = AZ::Vector3(76.0f, -6.0f, 0.0f);
            hit[BodyPart::RightArm] = AZ::Vector3(76.0f, 6.0f, 0.0f);
            hit[BodyPart::LeftFist] = AZ::Vector3(6.0f, 0.0f, 0.0f);
            hit[BodyPart::RightFist] = AZ::Vector3(6.0f, 0.0f, 0.0f);
            hit[BodyPart::LeftThigh] = AZ::Vector3(52.0f, 10.0f, 0.0f);
            hit[BodyPart::LeftShin] = AZ::Vector3(-62.0f, 0.0f, 0.0f);
            hit[BodyPart::RightThigh] = AZ::Vector3(4.0f, -10.0f, 0.0f);
            hit[BodyPart::RightShin] = AZ::Vector3(-58.0f, 0.0f, 0.0f);
        }
        const StrikeAmounts strike = GetStrike(def, seconds);
        return BodyPose::Blend(stand, BodyPose::Blend(windup, hit, strike.m_hit), strike.m_windup);
    }

    BodyPose GetStaggerPose(float seconds, float length, const BodyPose& stand)
    {
        BodyPose back = stand;
        back.m_offset += AZ::Vector3(0.0f, -0.22f, -0.12f);
        back[BodyPart::Chest] = AZ::Vector3(26.0f, 8.0f, 18.0f);
        back[BodyPart::Head] = AZ::Vector3(24.0f, -10.0f, 10.0f);
        back[BodyPart::LeftArm] = AZ::Vector3(-30.0f, 48.0f, 0.0f);
        back[BodyPart::RightArm] = AZ::Vector3(18.0f, -56.0f, 0.0f);
        back[BodyPart::LeftThigh] = AZ::Vector3(36.0f, 8.0f, 0.0f);
        back[BodyPart::RightThigh] = AZ::Vector3(-16.0f, -10.0f, 0.0f);
        const float amount = EaseInOut(seconds / 0.10f) * (1.0f - EaseInOut((seconds - length * 0.45f) / (length * 0.55f)));
        return BodyPose::Blend(stand, back, amount);
    }

    void AddWalk(BodyPose& pose, float cycle, float amount)
    {
        const float angle = cycle * AZ::Constants::TwoPi;
        const float swing = AZ::Sin(angle);
        const float lift = AZ::Cos(angle);
        pose[BodyPart::LeftThigh] += AZ::Vector3(30.0f * swing, 0.0f, 0.0f) * amount;
        pose[BodyPart::RightThigh] += AZ::Vector3(-30.0f * swing, 0.0f, 0.0f) * amount;
        // A knee bends while its leg comes forward
        pose[BodyPart::LeftShin] += AZ::Vector3(-42.0f * AZStd::max(0.0f, lift), 0.0f, 0.0f) * amount;
        pose[BodyPart::RightShin] += AZ::Vector3(-42.0f * AZStd::max(0.0f, -lift), 0.0f, 0.0f) * amount;
        pose[BodyPart::LeftArm] += AZ::Vector3(-22.0f * swing, 0.0f, 0.0f) * amount;
        pose[BodyPart::RightArm] += AZ::Vector3(22.0f * swing, 0.0f, 0.0f) * amount;
        pose[BodyPart::Chest] += AZ::Vector3(-6.0f, 5.0f * lift, 9.0f * swing) * amount;
        pose[BodyPart::Head] += AZ::Vector3(4.0f, -3.0f * lift, -8.0f * swing) * amount;
        pose[BodyPart::Pelvis] += AZ::Vector3(0.0f, -4.0f * lift, -7.0f * swing) * amount;
        pose.m_offset += AZ::Vector3(-0.05f * lift, 0.0f, -0.05f * AZ::Abs(swing)) * amount;
    }

    BodyTransforms GetBody(const BodyPose& pose)
    {
        const auto angles = [&pose](BodyPart part)
        {
            return pose.m_angles[static_cast<size_t>(part)];
        };
        BodyTransforms body;
        const auto place = [&body, &angles](BodyPart part, BodyPart parent, const AZ::Vector3& joint)
        {
            body[static_cast<size_t>(part)] = body[static_cast<size_t>(parent)] * MakeJoint(joint, angles(part));
        };
        // The joints match the models from tools/make_zone1.py
        body[static_cast<size_t>(BodyPart::Pelvis)] = MakeJoint(AZ::Vector3(0.0f, 0.0f, 0.98f) + pose.m_offset, angles(BodyPart::Pelvis));
        place(BodyPart::Chest, BodyPart::Pelvis, AZ::Vector3(0.0f, 0.0f, 0.16f));
        place(BodyPart::Head, BodyPart::Chest, AZ::Vector3(0.0f, 0.20f, 0.98f));
        place(BodyPart::LeftArm, BodyPart::Chest, AZ::Vector3(-0.66f, 0.0f, 0.74f));
        place(BodyPart::RightArm, BodyPart::Chest, AZ::Vector3(0.66f, 0.0f, 0.74f));
        place(BodyPart::LeftFist, BodyPart::LeftArm, AZ::Vector3(0.0f, 0.0f, -0.62f));
        place(BodyPart::RightFist, BodyPart::RightArm, AZ::Vector3(0.0f, 0.0f, -0.62f));
        place(BodyPart::LeftThigh, BodyPart::Pelvis, AZ::Vector3(-0.30f, 0.0f, -0.08f));
        place(BodyPart::RightThigh, BodyPart::Pelvis, AZ::Vector3(0.30f, 0.0f, -0.08f));
        place(BodyPart::LeftShin, BodyPart::LeftThigh, AZ::Vector3(0.0f, 0.0f, -0.44f));
        place(BodyPart::RightShin, BodyPart::RightThigh, AZ::Vector3(0.0f, 0.0f, -0.44f));
        return body;
    }

    const BodyTransforms& GetHeap()
    {
        static const BodyTransforms s_heap = { {
            MakeJoint(AZ::Vector3(0.10f, -0.10f, 0.12f), AZ::Vector3(30.0f, 15.0f, 40.0f)),    // Pelvis
            MakeJoint(AZ::Vector3(0.0f, 0.35f, 0.18f), AZ::Vector3(78.0f, 0.0f, 12.0f)),       // Chest lies on its back
            MakeJoint(AZ::Vector3(-0.55f, -0.75f, 0.10f), AZ::Vector3(20.0f, 70.0f, 130.0f)),  // Head
            MakeJoint(AZ::Vector3(-0.95f, 0.25f, 0.16f), AZ::Vector3(82.0f, 0.0f, 65.0f)),     // Left arm
            MakeJoint(AZ::Vector3(-1.05f, -0.25f, 0.22f), AZ::Vector3(96.0f, 20.0f, 150.0f)),  // Left fist
            MakeJoint(AZ::Vector3(0.85f, 0.55f, 0.16f), AZ::Vector3(80.0f, 10.0f, -70.0f)),    // Right arm
            MakeJoint(AZ::Vector3(0.95f, -0.45f, 0.24f), AZ::Vector3(100.0f, 0.0f, -160.0f)),  // Right fist
            MakeJoint(AZ::Vector3(-0.35f, 0.95f, 0.14f), AZ::Vector3(85.0f, 0.0f, 20.0f)),     // Left thigh
            MakeJoint(AZ::Vector3(-0.75f, 0.90f, 0.12f), AZ::Vector3(88.0f, 40.0f, 100.0f)),   // Left shin
            MakeJoint(AZ::Vector3(0.50f, 1.00f, 0.14f), AZ::Vector3(80.0f, 0.0f, -35.0f)),     // Right thigh
            MakeJoint(AZ::Vector3(0.40f, -0.85f, 0.12f), AZ::Vector3(92.0f, -30.0f, -120.0f)), // Right shin
        } };
        return s_heap;
    }
}
