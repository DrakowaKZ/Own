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

        BodyPose GetWolfStand(float seconds)
        {
            const float breath = AZ::Sin(seconds * 2.6f);
            BodyPose pose;
            pose.m_offset = AZ::Vector3(0.0f, 0.0f, -0.05f + 0.01f * breath);
            pose[BodyPart::Pelvis] = AZ::Vector3(-3.0f, 0.0f, 0.0f);
            pose[BodyPart::Chest] = AZ::Vector3(-2.0f + 1.5f * breath, 0.0f, 0.0f);
            // The head hangs low, as before an attack
            pose[BodyPart::Head] = AZ::Vector3(-10.0f - 2.0f * breath, 0.0f, 6.0f * AZ::Sin(seconds * 0.8f));
            pose[BodyPart::LeftArm] = AZ::Vector3(-10.0f, 3.0f, 0.0f);
            pose[BodyPart::RightArm] = AZ::Vector3(-4.0f, -3.0f, 0.0f);
            pose[BodyPart::LeftFist] = AZ::Vector3(20.0f, 0.0f, 0.0f);
            pose[BodyPart::RightFist] = AZ::Vector3(14.0f, 0.0f, 0.0f);
            pose[BodyPart::LeftThigh] = AZ::Vector3(26.0f, 4.0f, 0.0f);
            pose[BodyPart::RightThigh] = AZ::Vector3(18.0f, -4.0f, 0.0f);
            pose[BodyPart::LeftShin] = AZ::Vector3(-42.0f, 0.0f, 0.0f);
            pose[BodyPart::RightShin] = AZ::Vector3(-36.0f, 0.0f, 0.0f);
            return pose;
        }

        void SetWolfAttack(uint32_t attack, BodyPose& windup, BodyPose& hit)
        {
            // Crouches down on its front legs, or on all four before a jump
            const bool isJump = attack == 1;
            windup.m_offset += AZ::Vector3(0.0f, isJump ? -0.24f : -0.16f, isJump ? -0.24f : -0.12f);
            windup[BodyPart::Pelvis] = AZ::Vector3(isJump ? -6.0f : -14.0f, 0.0f, 0.0f);
            windup[BodyPart::Chest] = AZ::Vector3(-4.0f, 0.0f, 0.0f);
            windup[BodyPart::Head] = AZ::Vector3(16.0f, 0.0f, 0.0f);
            for (const BodyPart leg : { BodyPart::LeftArm, BodyPart::RightArm })
            {
                windup[leg] = AZ::Vector3(isJump ? -58.0f : -50.0f, 0.0f, 0.0f);
                hit[leg] = AZ::Vector3(isJump ? 74.0f : 28.0f, 0.0f, 0.0f);
            }
            for (const BodyPart paw : { BodyPart::LeftFist, BodyPart::RightFist })
            {
                windup[paw] = AZ::Vector3(isJump ? 114.0f : 100.0f, 0.0f, 0.0f);
                hit[paw] = AZ::Vector3(isJump ? 14.0f : -8.0f, 0.0f, 0.0f);
            }
            for (const BodyPart leg : { BodyPart::LeftThigh, BodyPart::RightThigh })
            {
                windup[leg] = AZ::Vector3(isJump ? 64.0f : 36.0f, 0.0f, 0.0f);
                hit[leg] = AZ::Vector3(isJump ? -58.0f : -20.0f, 0.0f, 0.0f);
            }
            for (const BodyPart shin : { BodyPart::LeftShin, BodyPart::RightShin })
            {
                windup[shin] = AZ::Vector3(isJump ? -110.0f : -64.0f, 0.0f, 0.0f);
                hit[shin] = AZ::Vector3(isJump ? -14.0f : -10.0f, 0.0f, 0.0f);
            }
            hit.m_offset += AZ::Vector3(0.0f, isJump ? 0.30f : 0.42f, isJump ? 0.34f : -0.02f);
            hit[BodyPart::Pelvis] = AZ::Vector3(isJump ? 10.0f : 2.0f, 0.0f, 0.0f);
            hit[BodyPart::Chest] = AZ::Vector3(isJump ? 4.0f : 6.0f, 0.0f, 0.0f);
            hit[BodyPart::Head] = AZ::Vector3(isJump ? -20.0f : -14.0f, 0.0f, isJump ? 0.0f : 10.0f);
        }

        void SetTossAttack(BodyPose& windup, BodyPose& hit)
        {
            // The long right arm lifts a rock over the head and throws it
            windup.m_offset += AZ::Vector3(0.05f, -0.20f, -0.06f);
            windup[BodyPart::Pelvis] = AZ::Vector3(0.0f, 0.0f, -22.0f);
            windup[BodyPart::Chest] = AZ::Vector3(18.0f, 8.0f, -30.0f);
            windup[BodyPart::Head] = AZ::Vector3(-10.0f, 0.0f, 48.0f);
            windup[BodyPart::RightArm] = AZ::Vector3(168.0f, -24.0f, 0.0f);
            windup[BodyPart::RightFist] = AZ::Vector3(44.0f, 0.0f, 0.0f);
            windup[BodyPart::LeftArm] = AZ::Vector3(78.0f, 10.0f, 0.0f);
            windup[BodyPart::LeftFist] = AZ::Vector3(10.0f, 0.0f, 0.0f);
            windup[BodyPart::RightThigh] = AZ::Vector3(-20.0f, -10.0f, -8.0f);

            hit.m_offset += AZ::Vector3(-0.05f, 0.30f, -0.14f);
            hit[BodyPart::Pelvis] = AZ::Vector3(0.0f, 0.0f, 20.0f);
            hit[BodyPart::Chest] = AZ::Vector3(-36.0f, -6.0f, 30.0f);
            hit[BodyPart::Head] = AZ::Vector3(26.0f, 0.0f, -40.0f);
            hit[BodyPart::RightArm] = AZ::Vector3(98.0f, 4.0f, 0.0f);
            hit[BodyPart::RightFist] = AZ::Vector3(-4.0f, 0.0f, 0.0f);
            hit[BodyPart::LeftArm] = AZ::Vector3(-40.0f, 26.0f, 0.0f);
            hit[BodyPart::RightThigh] = AZ::Vector3(36.0f, -8.0f, 0.0f);
            hit[BodyPart::RightShin] = AZ::Vector3(-30.0f, 0.0f, 0.0f);
            hit[BodyPart::LeftThigh] = AZ::Vector3(-22.0f, 8.0f, 0.0f);
        }

        BodyPose GetDroneAttack(const EnemyAttackDef& def, float seconds, const BodyPose& stand)
        {
            BodyPose pose = stand;
            const float aim = EaseInOut(seconds / (def.m_hitSeconds * 0.7f)) * (1.0f - EaseInOut((seconds - def.m_seconds + 0.4f) / 0.4f));
            pose[BodyPart::Pelvis] += AZ::Vector3(-9.0f, 0.0f, 0.0f) * aim;
            pose[BodyPart::Head] += AZ::Vector3(6.0f, 0.0f, 0.0f) * aim;
            // Every shot pushes it back
            for (uint32_t i = 0; i < def.m_shotCount; ++i)
            {
                const float since = seconds - def.m_hitSeconds - def.m_shotSeconds * static_cast<float>(i);
                if (since >= 0.0f)
                {
                    const float kick = 1.0f - EaseInOut(since / 0.22f);
                    pose.m_offset += AZ::Vector3(0.0f, -0.12f, 0.02f) * kick;
                    pose[BodyPart::Pelvis] += AZ::Vector3(9.0f, 0.0f, 0.0f) * kick;
                }
            }
            return pose;
        }

        // Where the pieces hang on each other. The numbers match the models from tools/make_zone1.py
        struct Skeleton
        {
            float m_height;  // Of the pelvis above the ground
            AZ::Vector3 m_pelvis;
            AZ::Vector3 m_chest;
            AZ::Vector3 m_head;
            AZ::Vector3 m_arm;   // Of the right side, the left one mirrors it
            AZ::Vector3 m_fist;
            AZ::Vector3 m_thigh;
            AZ::Vector3 m_shin;
        };

        const Skeleton& GetSkeleton(EnemyKind kind)
        {
            using V = AZ::Vector3;
            static const AZStd::array<Skeleton, static_cast<size_t>(EnemyKind::Count)> s_skeletons = { {
                { 0.98f, V(0.0f), V(0.0f, 0.0f, 0.16f), V(0.0f, 0.20f, 0.98f), V(0.66f, 0.0f, 0.74f), V(0.0f, 0.0f, -0.62f), V(0.30f, 0.0f, -0.08f), V(0.0f, 0.0f, -0.44f) }, // Shard
                { 0.88f, V(0.0f, -0.42f, 0.0f), V(0.0f, 0.30f, 0.02f), V(0.0f, 0.60f, 0.16f), V(0.17f, 0.38f, -0.08f), V(0.0f, 0.0f, -0.38f), V(0.16f, -0.04f, -0.04f), V(0.0f, 0.0f, -0.40f) }, // Shadow
                { 0.98f, V(0.0f), V(0.0f, 0.0f, 0.16f), V(0.0f, 0.14f, 1.16f), V(0.52f, 0.0f, 0.96f), V(0.0f, 0.0f, -0.70f), V(0.22f, 0.0f, -0.08f), V(0.0f, 0.0f, -0.44f) }, // Thrower
                { 0.98f, V(0.0f), V(0.0f, 0.0f, 0.18f), V(0.0f, 0.36f, 0.92f), V(0.84f, 0.02f, 0.78f), V(0.0f, 0.0f, -0.58f), V(0.36f, 0.0f, -0.08f), V(0.0f, 0.0f, -0.44f) }, // Armored
                { 0.30f, V(0.0f), V(0.0f, 0.0f, 0.10f), V(0.0f, 0.30f, -0.08f), V(0.20f, 0.18f, -0.02f), V(0.42f, 0.34f, 0.10f), V(0.20f, -0.18f, 0.08f), V(0.42f, -0.34f, 0.10f) }, // Drone
            } };
            return s_skeletons[AZStd::min(static_cast<size_t>(kind), s_skeletons.size() - 1)];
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

    BodyPose GetStandPose(EnemyKind kind, float seconds, float guard)
    {
        if (kind == EnemyKind::Shadow)
        {
            return GetWolfStand(seconds);
        }
        if (kind == EnemyKind::Drone)
        {
            BodyPose pose;
            pose.m_offset = AZ::Vector3(0.04f * AZ::Sin(seconds * 1.3f), 0.0f, 0.06f * AZ::Sin(seconds * 2.1f));
            pose[BodyPart::Pelvis] = AZ::Vector3(1.5f * AZ::Sin(seconds * 1.9f), 2.5f * AZ::Sin(seconds * 1.3f + 0.6f), 0.0f);
            pose[BodyPart::Head] = AZ::Vector3(-6.0f, 0.0f, 9.0f * AZ::Sin(seconds * 0.9f));
            return pose;
        }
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
        if (kind == EnemyKind::Thrower)
        {
            // Bows down under its long arm
            pose[BodyPart::Chest] += AZ::Vector3(-8.0f, 5.0f, 8.0f);
            pose[BodyPart::Head] += AZ::Vector3(8.0f, -4.0f, -6.0f);
            pose[BodyPart::RightArm] = AZ::Vector3(20.0f + 3.0f * breath, -10.0f, 0.0f);
            pose[BodyPart::RightFist] = AZ::Vector3(14.0f, 6.0f, 0.0f);
        }
        else if (kind == EnemyKind::Armored)
        {
            // The forearms with the plates close in front of the body
            BodyPose covered = pose;
            covered.m_offset += AZ::Vector3(0.0f, 0.0f, -0.06f);
            covered[BodyPart::Chest] = AZ::Vector3(-8.0f + 1.5f * breath, 0.0f, 0.0f);
            covered[BodyPart::Head] = AZ::Vector3(2.0f, 0.0f, 0.0f);
            covered[BodyPart::LeftArm] = AZ::Vector3(34.0f + 2.0f * breath, 4.0f, -10.0f);
            covered[BodyPart::RightArm] = AZ::Vector3(34.0f + 2.0f * breath, -4.0f, 10.0f);
            covered[BodyPart::LeftFist] = AZ::Vector3(122.0f, 14.0f, 0.0f);
            covered[BodyPart::RightFist] = AZ::Vector3(122.0f, -14.0f, 0.0f);
            pose = BodyPose::Blend(pose, covered, guard);
        }
        return pose;
    }

    BodyPose GetAttackPose(EnemyKind kind, uint32_t attack, const EnemyAttackDef& def, float seconds, const BodyPose& stand)
    {
        if (kind == EnemyKind::Drone)
        {
            return GetDroneAttack(def, seconds, stand);
        }
        BodyPose windup = stand;
        BodyPose hit = stand;
        if (kind == EnemyKind::Shadow)
        {
            SetWolfAttack(attack, windup, hit);
        }
        else if (kind == EnemyKind::Thrower && attack == 0)
        {
            SetTossAttack(windup, hit);
        }
        else if (attack == 0 || kind == EnemyKind::Thrower)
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

    BodyPose GetStaggerPose(EnemyKind kind, float seconds, float length, const BodyPose& stand)
    {
        BodyPose back = stand;
        back.m_offset += AZ::Vector3(0.0f, -0.22f, -0.12f);
        back[BodyPart::Chest] = AZ::Vector3(26.0f, 8.0f, 18.0f);
        back[BodyPart::Head] = AZ::Vector3(24.0f, -10.0f, 10.0f);
        back[BodyPart::LeftArm] = AZ::Vector3(-30.0f, 48.0f, 0.0f);
        back[BodyPart::RightArm] = AZ::Vector3(18.0f, -56.0f, 0.0f);
        back[BodyPart::LeftThigh] = AZ::Vector3(36.0f, 8.0f, 0.0f);
        back[BodyPart::RightThigh] = AZ::Vector3(-16.0f, -10.0f, 0.0f);
        if (kind == EnemyKind::Shadow)
        {
            back = stand;
            back.m_offset += AZ::Vector3(0.0f, -0.25f, -0.10f);
            back[BodyPart::Pelvis] = AZ::Vector3(8.0f, 10.0f, 14.0f);
            back[BodyPart::Chest] = AZ::Vector3(6.0f, 12.0f, 16.0f);
            back[BodyPart::Head] = AZ::Vector3(10.0f, 14.0f, 36.0f);
            back[BodyPart::LeftArm] = AZ::Vector3(34.0f, 14.0f, 0.0f);
            back[BodyPart::LeftThigh] += AZ::Vector3(18.0f, 0.0f, 0.0f);
            back[BodyPart::RightThigh] += AZ::Vector3(26.0f, 0.0f, 0.0f);
        }
        else if (kind == EnemyKind::Drone)
        {
            // Out of control until the end
            const float left = 1.0f - EaseInOut((seconds - length + 0.5f) / 0.5f);
            back = stand;
            back[BodyPart::Pelvis] = AZ::Vector3(26.0f * AZ::Sin(seconds * 9.0f), 24.0f * AZ::Sin(seconds * 7.0f + 1.0f), 20.0f * AZ::Sin(seconds * 5.0f));
            back[BodyPart::Head] = AZ::Vector3(-34.0f, 0.0f, 20.0f);
            return BodyPose::Blend(stand, back, left * EaseInOut(seconds / 0.12f));
        }
        const float amount = EaseInOut(seconds / 0.10f) * (1.0f - EaseInOut((seconds - length * 0.45f) / (length * 0.55f)));
        return BodyPose::Blend(stand, back, amount);
    }

    void AddWalk(EnemyKind kind, BodyPose& pose, float cycle, float amount)
    {
        const float angle = cycle * AZ::Constants::TwoPi;
        const float swing = AZ::Sin(angle);
        const float lift = AZ::Cos(angle);
        if (kind == EnemyKind::Drone)
        {
            pose[BodyPart::Pelvis] += AZ::Vector3(-13.0f, 0.0f, 0.0f) * amount;
            return;
        }
        if (kind == EnemyKind::Shadow)
        {
            // A gallop: the hind legs push almost together, then the front legs reach out
            const auto leg = [&pose, amount, angle](BodyPart upper, BodyPart lower, float phase, float reach, float bend)
            {
                pose[upper] += AZ::Vector3(reach * AZ::Sin(angle + phase), 0.0f, 0.0f) * amount;
                pose[lower] += AZ::Vector3(bend * AZStd::max(0.0f, AZ::Cos(angle + phase)), 0.0f, 0.0f) * amount;
            };
            leg(BodyPart::LeftArm, BodyPart::LeftFist, 0.0f, 44.0f, -46.0f);
            leg(BodyPart::RightArm, BodyPart::RightFist, 0.7f, 44.0f, -46.0f);
            leg(BodyPart::LeftThigh, BodyPart::LeftShin, 2.8f, 42.0f, -34.0f);
            leg(BodyPart::RightThigh, BodyPart::RightShin, 3.4f, 42.0f, -34.0f);
            pose[BodyPart::Pelvis] += AZ::Vector3(7.0f * lift, 0.0f, 0.0f) * amount;
            pose[BodyPart::Chest] += AZ::Vector3(-10.0f * lift, 0.0f, 0.0f) * amount;
            pose[BodyPart::Head] += AZ::Vector3(8.0f + 5.0f * lift, 0.0f, 0.0f) * amount;
            pose.m_offset += AZ::Vector3(0.0f, 0.0f, 0.05f * swing) * amount;
            return;
        }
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

    void AddSpin(BodyPose& pose, float degrees)
    {
        // Rotors next to each other turn against each other
        pose[BodyPart::LeftFist].SetZ(degrees);
        pose[BodyPart::RightFist].SetZ(-degrees);
        pose[BodyPart::LeftShin].SetZ(-degrees);
        pose[BodyPart::RightShin].SetZ(degrees);
    }

    bool IsLoose(EnemyKind kind)
    {
        return kind != EnemyKind::Shadow && kind != EnemyKind::Drone;
    }

    BodyPose GetRestPose(EnemyKind kind)
    {
        BodyPose pose;
        if (kind == EnemyKind::Shadow)
        {
            pose.m_offset = AZ::Vector3(0.0f, 0.0f, -0.66f);
            pose[BodyPart::Chest] = AZ::Vector3(3.0f, 0.0f, 0.0f);
            pose[BodyPart::Head] = AZ::Vector3(-14.0f, 0.0f, 24.0f);
            pose[BodyPart::LeftArm] = AZ::Vector3(60.0f, 8.0f, 0.0f);
            pose[BodyPart::RightArm] = AZ::Vector3(54.0f, -8.0f, 0.0f);
            pose[BodyPart::LeftFist] = AZ::Vector3(28.0f, 0.0f, 0.0f);
            pose[BodyPart::RightFist] = AZ::Vector3(34.0f, 0.0f, 0.0f);
            pose[BodyPart::LeftThigh] = AZ::Vector3(70.0f, 14.0f, 0.0f);
            pose[BodyPart::RightThigh] = AZ::Vector3(76.0f, -14.0f, 0.0f);
            pose[BodyPart::LeftShin] = AZ::Vector3(-150.0f, 0.0f, 0.0f);
            pose[BodyPart::RightShin] = AZ::Vector3(-156.0f, 0.0f, 0.0f);
        }
        else if (kind == EnemyKind::Drone)
        {
            pose.m_offset = AZ::Vector3(0.0f, 0.0f, -0.06f);
            pose[BodyPart::Pelvis] = AZ::Vector3(-5.0f, 7.0f, 0.0f);
            pose[BodyPart::Head] = AZ::Vector3(-14.0f, 0.0f, 12.0f);
        }
        return pose;
    }

    BodyTransforms GetBody(EnemyKind kind, const BodyPose& pose)
    {
        const Skeleton& bones = GetSkeleton(kind);
        const auto angles = [&pose](BodyPart part)
        {
            return pose.m_angles[static_cast<size_t>(part)];
        };
        BodyTransforms body;
        const auto place = [&body, &angles](BodyPart part, BodyPart parent, const AZ::Vector3& joint)
        {
            body[static_cast<size_t>(part)] = body[static_cast<size_t>(parent)] * MakeJoint(joint, angles(part));
        };
        const AZ::Vector3 mirror(-1.0f, 1.0f, 1.0f);
        body[static_cast<size_t>(BodyPart::Pelvis)] =
            MakeJoint(bones.m_pelvis + AZ::Vector3::CreateAxisZ(bones.m_height) + pose.m_offset, angles(BodyPart::Pelvis));
        place(BodyPart::Chest, BodyPart::Pelvis, bones.m_chest);
        place(BodyPart::Head, BodyPart::Chest, bones.m_head);
        place(BodyPart::LeftArm, BodyPart::Chest, bones.m_arm * mirror);
        place(BodyPart::RightArm, BodyPart::Chest, bones.m_arm);
        place(BodyPart::LeftFist, BodyPart::LeftArm, bones.m_fist * mirror);
        place(BodyPart::RightFist, BodyPart::RightArm, bones.m_fist);
        place(BodyPart::LeftThigh, BodyPart::Pelvis, bones.m_thigh * mirror);
        place(BodyPart::RightThigh, BodyPart::Pelvis, bones.m_thigh);
        place(BodyPart::LeftShin, BodyPart::LeftThigh, bones.m_shin * mirror);
        place(BodyPart::RightShin, BodyPart::RightThigh, bones.m_shin);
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
