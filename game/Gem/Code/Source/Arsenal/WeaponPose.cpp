/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Arsenal/WeaponPose.h>

#include <AzCore/Math/MathUtils.h>
#include <AzCore/Math/Matrix3x3.h>
#include <AzCore/std/containers/span.h>

namespace MultiplayerSample
{
    namespace
    {
        constexpr float PalmDistance = 0.085f; // From the wrist to the middle of the fist
        constexpr float PalmDepth = 0.03f; // From the bones of the palm to the middle of the fist

        using V = AZ::Vector3;

        struct PoseKey
        {
            float m_seconds;
            V m_grip;
            V m_tip;  // Direction from the grip to the tip
            V m_edge; // Direction of the edge, gets straightened to the tip direction
            float m_twist; // Angles in degrees
            float m_lean;
            float m_hipTwist;
            V m_hips;
            V m_leftFoot;
            V m_rightFoot;
            V m_freeHand;
            float m_freeHold = 1.0f;
            float m_twoHands = 0.0f;
            float m_stringHold = 0.0f;
            float m_draw = 0.0f;
        };

        AZ::Quaternion MakeRotation(const V& tip, const V& edge)
        {
            const V z = tip.GetNormalized();
            const V x = (edge - z * edge.Dot(z)).GetNormalized();
            return AZ::Quaternion::CreateFromBasis(x, z.Cross(x), z).GetNormalized();
        }

        WeaponPose MakePose(const PoseKey& key)
        {
            WeaponPose pose;
            pose.m_grip = key.m_grip;
            pose.m_rotation = MakeRotation(key.m_tip, key.m_edge);
            pose.m_twist = AZ::DegToRad(key.m_twist);
            pose.m_lean = AZ::DegToRad(key.m_lean);
            pose.m_hipTwist = AZ::DegToRad(key.m_hipTwist);
            pose.m_hips = key.m_hips;
            pose.m_leftFoot = key.m_leftFoot;
            pose.m_rightFoot = key.m_rightFoot;
            pose.m_stance = 1.0f;
            pose.m_freeHand = key.m_freeHand;
            pose.m_freeHold = key.m_freeHold;
            pose.m_twoHands = key.m_twoHands;
            pose.m_stringHold = key.m_stringHold;
            pose.m_draw = key.m_draw;
            return pose;
        }

        // Carry poses: standing, running. The feet of the running pose don't matter, because the animation moves them.
        const AZStd::array<AZStd::array<PoseKey, 2>, WeaponCount>& GetCarryKeys()
        {
            static const AZStd::array<AZStd::array<PoseKey, 2>, WeaponCount> s_keys = { {
                { { // Sword: guard with the tip at the enemy, trails behind when running
                    { 0.0f, V(0.24f, 0.32f, -0.36f), V(-0.22f, 0.80f, 0.55f), V(0.0f, 0.5f, -1.0f), -22.0f, 6.0f, -16.0f,
                      V(0.0f, 0.0f, -0.07f), V(-0.14f, 0.20f, 0.0f), V(0.17f, -0.18f, 0.0f), V(-0.26f, 0.26f, -0.30f) },
                    { 0.0f, V(0.40f, -0.08f, -0.44f), V(0.35f, -0.85f, -0.20f), V(0.0f, 0.3f, -1.0f), -14.0f, 12.0f, 0.0f,
                      V(0.0f, 0.0f, -0.03f), V(-0.14f, 0.20f, 0.0f), V(0.17f, -0.18f, 0.0f), V(-0.30f, 0.10f, -0.38f), 0.0f },
                } },
                { { // Staff: upright at the side, slanted when running
                    { 0.0f, V(0.32f, 0.30f, -0.26f), V(-0.06f, 0.16f, 1.0f), V(0.0f, 1.0f, 0.0f), -16.0f, 2.0f, -12.0f,
                      V(0.01f, 0.0f, -0.03f), V(-0.12f, 0.16f, 0.0f), V(0.15f, -0.12f, 0.0f), V(-0.24f, 0.24f, -0.36f) },
                    { 0.0f, V(0.36f, 0.12f, -0.36f), V(-0.10f, 0.75f, 0.60f), V(0.0f, 1.0f, -1.0f), -8.0f, 11.0f, 0.0f,
                      V(0.0f, 0.0f, -0.02f), V(-0.12f, 0.16f, 0.0f), V(0.15f, -0.12f, 0.0f), V(-0.30f, 0.10f, -0.38f), 0.0f },
                } },
                { { // Hammer: on the right shoulder with both hands
                    { 0.0f, V(0.15f, 0.26f, -0.14f), V(0.28f, -0.72f, 0.62f), V(0.0f, -1.0f, -1.0f), -14.0f, 1.0f, -10.0f,
                      V(0.01f, -0.01f, -0.06f), V(-0.18f, 0.18f, 0.0f), V(0.20f, -0.14f, 0.0f), V(-0.24f, 0.24f, -0.30f), 0.0f, 1.0f },
                    { 0.0f, V(0.14f, 0.26f, -0.16f), V(0.30f, -0.78f, 0.52f), V(0.0f, -1.0f, -1.0f), -12.0f, 14.0f, 0.0f,
                      V(0.0f, 0.0f, -0.04f), V(-0.18f, 0.18f, 0.0f), V(0.20f, -0.14f, 0.0f), V(-0.24f, 0.24f, -0.30f), 0.0f, 1.0f },
                } },
                { { // Bow: low in the left hand
                    { 0.0f, V(-0.30f, 0.26f, -0.38f), V(0.22f, 0.62f, 0.74f), V(-0.2f, 0.7f, -0.7f), -18.0f, 3.0f, -20.0f,
                      V(0.0f, 0.0f, -0.05f), V(-0.12f, 0.22f, 0.0f), V(0.15f, -0.18f, 0.0f), V(0.20f, 0.24f, -0.34f) },
                    { 0.0f, V(-0.36f, 0.08f, -0.44f), V(0.05f, 0.92f, 0.35f), V(-0.2f, 0.3f, -0.9f), 0.0f, 11.0f, 0.0f,
                      V(0.0f, 0.0f, -0.02f), V(-0.12f, 0.22f, 0.0f), V(0.15f, -0.18f, 0.0f), V(0.30f, 0.10f, -0.38f), 0.0f },
                } },
            } };
            return s_keys;
        }

        // Where a weapon comes from: the sword from the left hip, the others from the back
        const PoseKey& GetEquipKey(WeaponId weapon)
        {
            static const AZStd::array<PoseKey, WeaponCount> s_keys = { {
                { 0.0f, V(-0.12f, 0.20f, -0.48f), V(-0.25f, -0.90f, -0.35f), V(0.0f, 0.3f, -1.0f), 28.0f, 10.0f, 8.0f,
                  V(0.0f, 0.0f, -0.09f), V(-0.14f, 0.20f, 0.0f), V(0.17f, -0.18f, 0.0f), V(-0.24f, 0.10f, -0.42f) },
                { 0.0f, V(0.26f, 0.02f, 0.26f), V(-0.35f, -0.45f, 0.80f), V(0.0f, 1.0f, 0.3f), -34.0f, -4.0f, -14.0f,
                  V(0.0f, 0.0f, -0.04f), V(-0.12f, 0.16f, 0.0f), V(0.15f, -0.12f, 0.0f), V(-0.30f, 0.26f, -0.20f) },
                { 0.0f, V(0.20f, 0.06f, 0.24f), V(-0.10f, -0.75f, -0.60f), V(0.0f, -1.0f, 0.5f), -30.0f, -8.0f, -14.0f,
                  V(0.0f, -0.02f, -0.08f), V(-0.18f, 0.18f, 0.0f), V(0.20f, -0.14f, 0.0f), V(-0.26f, 0.30f, -0.15f), 1.0f, 0.0f },
                { 0.0f, V(-0.26f, 0.02f, 0.22f), V(0.35f, -0.40f, 0.80f), V(-0.2f, 1.0f, 0.3f), 34.0f, -4.0f, 10.0f,
                  V(0.0f, 0.0f, -0.05f), V(-0.12f, 0.22f, 0.0f), V(0.15f, -0.18f, 0.0f), V(0.26f, 0.22f, -0.28f) },
            } };
            return s_keys[static_cast<size_t>(weapon)];
        }

        AZStd::span<const PoseKey> GetAttackKeys(WeaponId weapon, uint32_t step)
        {
            // Each attack is: wind up, start of the swing, hit, follow through. The third key is at the attack's hit time.
            // The feet step while the attack pushes the player forward, so the front foot lands with the hit.
            static const PoseKey s_sword[AttackStepCount][4] = {
                { // From the upper right to the lower left, with a step of the right foot
                    { 0.09f, V(0.40f, 0.04f, 0.26f), V(0.35f, -0.65f, 0.70f), V(0.4f, 0.7f, 0.4f), -52.0f, -6.0f, -24.0f,
                      V(0.03f, -0.06f, -0.07f), V(-0.14f, 0.18f, 0.0f), V(0.17f, -0.20f, 0.0f), V(-0.12f, 0.46f, -0.06f) },
                    { 0.14f, V(0.42f, 0.26f, 0.22f), V(0.75f, 0.05f, 0.70f), V(-0.3f, 1.0f, -0.1f), -24.0f, 2.0f, -6.0f,
                      V(0.01f, 0.05f, -0.08f), V(-0.14f, 0.02f, 0.0f), V(0.16f, 0.10f, 0.06f), V(-0.26f, 0.34f, -0.16f) },
                    { 0.19f, V(0.10f, 0.54f, -0.06f), V(0.15f, 0.98f, 0.05f), V(-0.9f, 0.1f, -0.5f), 14.0f, 12.0f, 14.0f,
                      V(0.00f, 0.15f, -0.13f), V(-0.15f, -0.24f, 0.0f), V(0.13f, 0.40f, 0.0f), V(-0.40f, 0.02f, -0.24f) },
                    { 0.29f, V(-0.28f, 0.28f, -0.36f), V(-0.88f, -0.10f, -0.40f), V(-0.1f, -0.9f, -0.2f), 50.0f, 15.0f, 26.0f,
                      V(-0.01f, 0.18f, -0.15f), V(-0.15f, -0.28f, 0.0f), V(0.13f, 0.42f, 0.0f), V(-0.40f, -0.20f, -0.18f) },
                },
                { // Flat from the left to the right, with a step of the left foot
                    { 0.09f, V(-0.32f, 0.24f, -0.08f), V(-0.72f, -0.65f, 0.10f), V(-0.5f, 0.8f, 0.0f), 56.0f, 6.0f, 28.0f,
                      V(-0.01f, 0.06f, -0.11f), V(-0.15f, -0.18f, 0.0f), V(0.13f, 0.28f, 0.0f), V(-0.40f, -0.16f, -0.16f) },
                    { 0.14f, V(-0.18f, 0.44f, -0.06f), V(-0.95f, 0.30f, 0.05f), V(0.3f, 1.0f, 0.0f), 30.0f, 7.0f, 12.0f,
                      V(0.00f, 0.09f, -0.11f), V(-0.15f, 0.08f, 0.06f), V(0.13f, 0.10f, 0.0f), V(-0.40f, 0.04f, -0.20f) },
                    { 0.19f, V(0.16f, 0.56f, -0.06f), V(0.05f, 1.00f, 0.02f), V(1.0f, 0.0f, 0.0f), -10.0f, 9.0f, -10.0f,
                      V(0.01f, 0.15f, -0.14f), V(-0.13f, 0.40f, 0.0f), V(0.16f, -0.22f, 0.0f), V(-0.34f, 0.26f, -0.14f) },
                    { 0.29f, V(0.52f, 0.12f, 0.02f), V(0.85f, -0.50f, 0.15f), V(-0.4f, -1.0f, 0.0f), -54.0f, 4.0f, -28.0f,
                      V(0.02f, 0.16f, -0.13f), V(-0.13f, 0.42f, 0.0f), V(0.17f, -0.27f, 0.0f), V(-0.30f, 0.42f, 0.02f) },
                },
                { // Leap with a strike from above
                    { 0.13f, V(0.16f, 0.12f, 0.40f), V(0.10f, -0.80f, 0.45f), V(0.0f, 0.5f, 0.9f), -22.0f, -10.0f, -14.0f,
                      V(0.00f, -0.04f, -0.20f), V(-0.14f, 0.20f, 0.0f), V(0.16f, -0.16f, 0.0f), V(-0.10f, 0.42f, 0.18f) },
                    { 0.21f, V(0.12f, 0.24f, 0.48f), V(0.05f, -0.10f, 0.95f), V(0.0f, 1.0f, 0.1f), -12.0f, -8.0f, -6.0f,
                      V(0.00f, 0.10f, 0.10f), V(-0.14f, -0.16f, 0.16f), V(0.13f, 0.24f, 0.26f), V(-0.22f, 0.34f, 0.10f) },
                    { 0.28f, V(0.06f, 0.52f, -0.12f), V(0.00f, 0.98f, -0.10f), V(0.0f, -0.1f, -1.0f), 10.0f, 28.0f, 12.0f,
                      V(0.00f, 0.20f, -0.24f), V(-0.15f, -0.36f, 0.0f), V(0.12f, 0.50f, 0.0f), V(-0.42f, 0.00f, -0.10f) },
                    { 0.38f, V(0.02f, 0.38f, -0.44f), V(-0.05f, 0.78f, -0.60f), V(0.0f, -0.6f, -0.8f), 16.0f, 34.0f, 14.0f,
                      V(0.00f, 0.22f, -0.30f), V(-0.15f, -0.40f, 0.0f), V(0.12f, 0.52f, 0.0f), V(-0.44f, -0.16f, 0.00f) },
                },
            };
            static const PoseKey s_staff[AttackStepCount][4] = {
                { // Thrust, the free hand pulls back
                    { 0.10f, V(0.36f, 0.06f, -0.08f), V(0.12f, -0.05f, 1.00f), V(0.0f, 1.0f, 0.0f), -40.0f, -5.0f, -20.0f,
                      V(0.02f, -0.06f, -0.06f), V(-0.12f, 0.18f, 0.0f), V(0.16f, -0.16f, 0.0f), V(-0.06f, 0.48f, 0.00f) },
                    { 0.15f, V(0.34f, 0.32f, -0.02f), V(0.05f, 0.45f, 0.85f), V(0.0f, 1.0f, -0.5f), -12.0f, 3.0f, -4.0f,
                      V(0.01f, 0.04f, -0.07f), V(-0.13f, 0.04f, 0.0f), V(0.14f, 0.12f, 0.05f), V(-0.22f, 0.34f, -0.12f) },
                    { 0.20f, V(0.20f, 0.56f, -0.02f), V(0.00f, 0.82f, 0.58f), V(0.0f, 0.6f, -0.8f), 24.0f, 10.0f, 14.0f,
                      V(0.00f, 0.12f, -0.10f), V(-0.14f, -0.22f, 0.0f), V(0.12f, 0.34f, 0.0f), V(-0.38f, 0.02f, -0.22f) },
                    { 0.28f, V(0.20f, 0.53f, -0.05f), V(0.00f, 0.72f, 0.70f), V(0.0f, 0.7f, -0.7f), 26.0f, 7.0f, 15.0f,
                      V(0.00f, 0.11f, -0.10f), V(-0.14f, -0.22f, 0.0f), V(0.12f, 0.34f, 0.0f), V(-0.40f, -0.04f, -0.20f) },
                },
                { // Sweep across from the left
                    { 0.10f, V(-0.12f, 0.34f, -0.02f), V(-0.75f, -0.15f, 0.65f), V(0.7f, 0.0f, 0.7f), 44.0f, 2.0f, 22.0f,
                      V(-0.02f, 0.03f, -0.08f), V(-0.14f, -0.12f, 0.0f), V(0.12f, 0.22f, 0.0f), V(-0.40f, -0.02f, -0.18f) },
                    { 0.15f, V(0.04f, 0.48f, 0.00f), V(-0.40f, 0.50f, 0.75f), V(1.0f, 0.3f, 0.2f), 20.0f, 4.0f, 10.0f,
                      V(0.00f, 0.06f, -0.09f), V(-0.14f, 0.08f, 0.05f), V(0.13f, 0.08f, 0.0f), V(-0.38f, 0.14f, -0.16f) },
                    { 0.20f, V(0.24f, 0.54f, -0.02f), V(0.05f, 0.82f, 0.57f), V(1.0f, 0.0f, 0.0f), -10.0f, 7.0f, -8.0f,
                      V(0.01f, 0.12f, -0.11f), V(-0.12f, 0.34f, 0.0f), V(0.15f, -0.18f, 0.0f), V(-0.30f, 0.32f, -0.10f) },
                    { 0.29f, V(0.44f, 0.32f, -0.02f), V(0.72f, 0.30f, 0.62f), V(0.6f, -0.9f, 0.0f), -36.0f, 5.0f, -20.0f,
                      V(0.02f, 0.12f, -0.11f), V(-0.12f, 0.35f, 0.0f), V(0.16f, -0.21f, 0.0f), V(-0.22f, 0.42f, -0.02f) },
                },
                { // Raise the staff with both hands and release a big shot
                    { 0.20f, V(0.12f, 0.20f, 0.36f), V(0.10f, -0.35f, 0.95f), V(0.0f, 1.0f, 0.3f), -16.0f, -14.0f, -10.0f,
                      V(0.00f, -0.07f, 0.02f), V(-0.13f, 0.14f, 0.0f), V(0.16f, -0.16f, 0.0f), V(-0.20f, 0.30f, 0.20f), 0.0f, 1.0f },
                    { 0.33f, V(0.10f, 0.26f, 0.38f), V(0.05f, -0.10f, 1.00f), V(0.0f, 1.0f, 0.1f), -14.0f, -12.0f, -8.0f,
                      V(0.00f, -0.04f, 0.03f), V(-0.13f, 0.08f, 0.0f), V(0.15f, 0.06f, 0.09f), V(-0.20f, 0.30f, 0.20f), 0.0f, 1.0f },
                    { 0.40f, V(0.12f, 0.54f, 0.00f), V(0.00f, 0.92f, 0.38f), V(0.0f, 0.4f, -0.9f), 14.0f, 20.0f, 12.0f,
                      V(0.00f, 0.16f, -0.18f), V(-0.15f, -0.28f, 0.0f), V(0.13f, 0.42f, 0.0f), V(-0.20f, 0.30f, -0.10f), 0.0f, 1.0f },
                    { 0.56f, V(0.12f, 0.50f, -0.04f), V(0.00f, 0.88f, 0.48f), V(0.0f, 0.5f, -0.9f), 14.0f, 16.0f, 12.0f,
                      V(0.00f, 0.13f, -0.17f), V(-0.15f, -0.28f, 0.0f), V(0.13f, 0.42f, 0.0f), V(-0.20f, 0.30f, -0.10f), 0.0f, 1.0f },
                },
            };
            static const PoseKey s_hammer[AttackStepCount][4] = {
                { // Wide swing from the right to the left, the weight goes from the back foot to the front
                    { 0.22f, V(0.30f, 0.12f, -0.08f), V(0.60f, -0.78f, 0.18f), V(0.7f, 0.7f, 0.0f), -66.0f, 2.0f, -34.0f,
                      V(0.06f, -0.10f, -0.13f), V(-0.18f, 0.20f, 0.0f), V(0.21f, -0.20f, 0.0f), V(0.0f), 0.0f, 1.0f },
                    { 0.32f, V(0.28f, 0.34f, -0.12f), V(0.95f, 0.15f, 0.06f), V(-0.2f, 1.0f, 0.0f), -34.0f, 9.0f, -10.0f,
                      V(0.03f, 0.04f, -0.13f), V(-0.18f, 0.04f, 0.0f), V(0.19f, 0.12f, 0.06f), V(0.0f), 0.0f, 1.0f },
                    { 0.39f, V(0.06f, 0.46f, -0.16f), V(0.10f, 1.00f, -0.04f), V(-1.0f, 0.1f, 0.0f), 10.0f, 16.0f, 16.0f,
                      V(0.00f, 0.15f, -0.17f), V(-0.19f, -0.24f, 0.0f), V(0.17f, 0.40f, 0.0f), V(0.0f), 0.0f, 1.0f },
                    { 0.53f, V(-0.22f, 0.24f, -0.10f), V(-0.78f, -0.55f, 0.25f), V(0.4f, -1.0f, 0.0f), 62.0f, 9.0f, 34.0f,
                      V(-0.03f, 0.17f, -0.15f), V(-0.19f, -0.28f, 0.0f), V(0.17f, 0.42f, 0.0f), V(0.0f), 0.0f, 1.0f },
                },
                { // And back from the left to the right
                    { 0.19f, V(-0.20f, 0.22f, -0.08f), V(-0.62f, -0.75f, 0.22f), V(-0.7f, 0.7f, 0.0f), 68.0f, 4.0f, 36.0f,
                      V(-0.05f, 0.04f, -0.15f), V(-0.19f, -0.20f, 0.0f), V(0.17f, 0.28f, 0.0f), V(0.0f), 0.0f, 1.0f },
                    { 0.30f, V(-0.12f, 0.38f, -0.14f), V(-0.95f, 0.20f, 0.04f), V(0.2f, 1.0f, 0.0f), 34.0f, 9.0f, 10.0f,
                      V(-0.02f, 0.08f, -0.14f), V(-0.18f, 0.10f, 0.06f), V(0.18f, 0.08f, 0.0f), V(0.0f), 0.0f, 1.0f },
                    { 0.37f, V(0.10f, 0.46f, -0.16f), V(0.00f, 1.00f, -0.02f), V(1.0f, 0.1f, 0.0f), -10.0f, 16.0f, -14.0f,
                      V(0.01f, 0.15f, -0.17f), V(-0.17f, 0.40f, 0.0f), V(0.20f, -0.24f, 0.0f), V(0.0f), 0.0f, 1.0f },
                    { 0.51f, V(0.32f, 0.18f, -0.06f), V(0.72f, -0.55f, 0.35f), V(-0.4f, -1.0f, 0.0f), -60.0f, 6.0f, -34.0f,
                      V(0.04f, 0.15f, -0.15f), V(-0.17f, 0.42f, 0.0f), V(0.21f, -0.28f, 0.0f), V(0.0f), 0.0f, 1.0f },
                },
                { // Jump and slam into the ground
                    { 0.24f, V(0.12f, 0.16f, 0.32f), V(0.05f, -0.90f, 0.25f), V(0.0f, 0.3f, 0.9f), -14.0f, -12.0f, -10.0f,
                      V(0.00f, -0.08f, -0.22f), V(-0.18f, 0.18f, 0.0f), V(0.20f, -0.16f, 0.0f), V(0.0f), 0.0f, 1.0f },
                    { 0.40f, V(0.08f, 0.22f, 0.42f), V(0.02f, -0.45f, 0.88f), V(0.0f, 1.0f, 0.4f), -6.0f, -20.0f, -4.0f,
                      V(0.00f, 0.08f, 0.18f), V(-0.17f, -0.12f, 0.26f), V(0.18f, 0.16f, 0.34f), V(0.0f), 0.0f, 1.0f },
                    { 0.50f, V(0.04f, 0.42f, -0.36f), V(0.00f, 0.88f, -0.48f), V(0.0f, -0.5f, -0.9f), 4.0f, 42.0f, 6.0f,
                      V(0.00f, 0.10f, -0.30f), V(-0.22f, -0.20f, 0.0f), V(0.22f, 0.38f, 0.0f), V(0.0f), 0.0f, 1.0f },
                    { 0.72f, V(0.04f, 0.40f, -0.38f), V(0.00f, 0.86f, -0.50f), V(0.0f, -0.5f, -0.9f), 4.0f, 46.0f, 6.0f,
                      V(0.00f, 0.09f, -0.33f), V(-0.22f, -0.20f, 0.0f), V(0.22f, 0.38f, 0.0f), V(0.0f), 0.0f, 1.0f },
                },
            };
            static const PoseKey s_bow[AttackStepCount][4] = {
                { // Side on: raise and draw, let go, the right hand flies back
                    { 0.09f, V(-0.10f, 0.58f, -0.02f), V(0.05f, 0.10f, 1.00f), V(0.0f, 1.0f, 0.0f), -46.0f, 2.0f, -34.0f,
                      V(0.00f, 0.02f, -0.07f), V(-0.06f, 0.28f, 0.0f), V(0.12f, -0.22f, 0.0f), V(0.20f, 0.20f, -0.10f), 0.0f, 0.0f, 1.0f, 0.0f },
                    { 0.25f, V(-0.05f, 0.79f, 0.07f), V(0.14f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -66.0f, -2.0f, -46.0f,
                      V(0.01f, -0.02f, -0.09f), V(-0.04f, 0.32f, 0.0f), V(0.12f, -0.26f, 0.0f), V(0.20f, 0.10f, 0.00f), 0.0f, 0.0f, 1.0f, 1.0f },
                    { 0.30f, V(-0.05f, 0.79f, 0.07f), V(0.14f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -68.0f, -2.0f, -46.0f,
                      V(0.01f, -0.02f, -0.09f), V(-0.04f, 0.32f, 0.0f), V(0.12f, -0.26f, 0.0f), V(0.20f, 0.10f, 0.00f), 0.0f, 0.0f, 1.0f, 1.03f },
                    { 0.37f, V(-0.08f, 0.80f, 0.03f), V(0.10f, 0.24f, 1.00f), V(0.0f, 1.0f, -0.2f), -74.0f, -5.0f, -48.0f,
                      V(0.01f, -0.05f, -0.08f), V(-0.04f, 0.32f, 0.0f), V(0.12f, -0.26f, 0.0f), V(0.20f, 0.10f, 0.00f), 0.0f, 0.0f, 1.0f, 1.38f },
                },
                { // The same from a lower stance with the bow tilted
                    { 0.09f, V(-0.12f, 0.56f, -0.08f), V(0.45f, 0.08f, 1.00f), V(0.0f, 1.0f, 0.0f), -46.0f, 6.0f, -34.0f,
                      V(0.00f, 0.02f, -0.12f), V(-0.06f, 0.32f, 0.0f), V(0.13f, -0.26f, 0.0f), V(0.20f, 0.20f, -0.10f), 0.0f, 0.0f, 1.0f, 0.0f },
                    { 0.25f, V(-0.05f, 0.78f, 0.02f), V(0.55f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -64.0f, 5.0f, -46.0f,
                      V(0.01f, 0.00f, -0.17f), V(-0.04f, 0.38f, 0.0f), V(0.13f, -0.32f, 0.0f), V(0.20f, 0.10f, 0.00f), 0.0f, 0.0f, 1.0f, 1.0f },
                    { 0.30f, V(-0.05f, 0.78f, 0.02f), V(0.55f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -66.0f, 5.0f, -46.0f,
                      V(0.01f, 0.00f, -0.17f), V(-0.04f, 0.38f, 0.0f), V(0.13f, -0.32f, 0.0f), V(0.20f, 0.10f, 0.00f), 0.0f, 0.0f, 1.0f, 1.03f },
                    { 0.37f, V(-0.08f, 0.79f, -0.01f), V(0.55f, 0.22f, 1.00f), V(0.0f, 1.0f, -0.2f), -72.0f, 2.0f, -48.0f,
                      V(0.01f, -0.03f, -0.16f), V(-0.04f, 0.38f, 0.0f), V(0.13f, -0.32f, 0.0f), V(0.20f, 0.10f, 0.00f), 0.0f, 0.0f, 1.0f, 1.38f },
                },
                { // Slow draw from above for the strong arrow, the recoil pushes the body back
                    { 0.16f, V(-0.10f, 0.42f, 0.36f), V(0.10f, -0.20f, 1.00f), V(0.0f, 1.0f, 0.2f), -42.0f, -12.0f, -30.0f,
                      V(0.00f, 0.00f, 0.00f), V(-0.06f, 0.26f, 0.0f), V(0.13f, -0.22f, 0.0f), V(0.20f, 0.20f, 0.10f), 0.0f, 0.0f, 1.0f, 0.1f },
                    { 0.44f, V(-0.05f, 0.79f, 0.08f), V(0.16f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -70.0f, -3.0f, -52.0f,
                      V(0.01f, -0.02f, -0.17f), V(-0.04f, 0.42f, 0.0f), V(0.14f, -0.36f, 0.0f), V(0.20f, 0.10f, 0.00f), 0.0f, 0.0f, 1.0f, 1.0f },
                    { 0.62f, V(-0.05f, 0.80f, 0.08f), V(0.16f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -74.0f, -5.0f, -54.0f,
                      V(0.01f, -0.04f, -0.19f), V(-0.04f, 0.42f, 0.0f), V(0.14f, -0.36f, 0.0f), V(0.20f, 0.10f, 0.00f), 0.0f, 0.0f, 1.0f, 1.10f },
                    { 0.73f, V(-0.12f, 0.74f, 0.12f), V(0.05f, 0.35f, 1.00f), V(0.0f, 1.0f, -0.3f), -84.0f, -14.0f, -58.0f,
                      V(0.01f, -0.14f, -0.15f), V(-0.04f, 0.42f, 0.0f), V(0.14f, -0.38f, 0.0f), V(0.20f, 0.10f, 0.00f), 0.0f, 0.0f, 1.0f, 1.50f },
                },
            };

            step = AZStd::min(step, AttackStepCount - 1);
            switch (weapon)
            {
            case WeaponId::Sword:
                return s_sword[step];
            case WeaponId::Staff:
                return s_staff[step];
            case WeaponId::Hammer:
                return s_hammer[step];
            case WeaponId::Bow:
                return s_bow[step];
            default:
                return {};
            }
        }

        // Movement of the body for a power, for the left hand. Angles in degrees, added to the pose with the weapon.
        struct CastKey
        {
            float m_seconds;
            V m_hand;
            V m_fingers;
            V m_palm;
            float m_amount; // From the pose with the weapon to this one, 0 to 1
            float m_twist;
            float m_lean;
            V m_hips;
            V m_leftFoot;
            V m_rightFoot;
        };

        AZStd::span<const CastKey> GetCastKeys(PowerId power)
        {
            // The powers start at once, so their gestures have almost no wind up
            static const CastKey s_fireball[] = {
                { 0.07f, V(-0.06f, 0.54f, 0.04f), V(-0.15f, 0.15f, 1.0f), V(0.0f, 1.0f, -0.1f), 1.0f, -34.0f, 10.0f,
                  V(0.00f, 0.12f, -0.12f), V(-0.14f, 0.36f, 0.0f), V(0.16f, -0.28f, 0.0f) },
                { 0.15f, V(-0.10f, 0.45f, 0.10f), V(-0.15f, -0.10f, 1.0f), V(0.0f, 1.0f, 0.2f), 1.0f, -24.0f, 0.0f,
                  V(0.00f, 0.04f, -0.11f), V(-0.14f, 0.36f, 0.0f), V(0.16f, -0.28f, 0.0f) },
                { 0.30f, V(-0.10f, 0.47f, 0.06f), V(-0.15f, 0.05f, 1.0f), V(0.0f, 1.0f, 0.0f), 1.0f, -26.0f, 4.0f,
                  V(0.00f, 0.06f, -0.10f), V(-0.14f, 0.36f, 0.0f), V(0.16f, -0.28f, 0.0f) },
            };
            static const CastKey s_shield[] = {
                { 0.10f, V(0.02f, 0.32f, 0.00f), V(0.7f, 0.1f, 0.7f), V(0.0f, -1.0f, 0.0f), 1.0f, 10.0f, 14.0f,
                  V(0.00f, -0.02f, -0.16f), V(-0.20f, 0.16f, 0.0f), V(0.22f, -0.16f, 0.0f) },
                { 0.24f, V(-0.08f, 0.52f, 0.08f), V(-0.1f, 0.05f, 1.0f), V(0.0f, 1.0f, 0.0f), 1.0f, -22.0f, 4.0f,
                  V(0.00f, 0.06f, -0.13f), V(-0.20f, 0.28f, 0.0f), V(0.22f, -0.22f, 0.0f) },
                { 0.50f, V(-0.08f, 0.50f, 0.07f), V(-0.1f, 0.05f, 1.0f), V(0.0f, 1.0f, 0.0f), 1.0f, -20.0f, 4.0f,
                  V(0.00f, 0.05f, -0.12f), V(-0.20f, 0.28f, 0.0f), V(0.22f, -0.22f, 0.0f) },
            };
            // The hand comes down with the lightning, see m_delay of the power
            static const CastKey s_lightning[] = {
                { 0.16f, V(-0.16f, 0.12f, 0.48f), V(-0.1f, 0.1f, 1.0f), V(0.0f, 1.0f, 0.1f), 1.0f, 12.0f, -12.0f,
                  V(0.00f, -0.05f, 0.02f), V(-0.14f, 0.16f, 0.0f), V(0.16f, -0.18f, 0.0f) },
                { 0.36f, V(-0.18f, 0.04f, 0.51f), V(-0.1f, -0.2f, 1.0f), V(0.0f, 1.0f, 0.2f), 1.0f, 18.0f, -16.0f,
                  V(0.00f, -0.08f, 0.03f), V(-0.14f, 0.22f, 0.04f), V(0.16f, -0.18f, 0.0f) },
                { 0.45f, V(-0.06f, 0.50f, -0.16f), V(0.0f, 1.0f, -0.1f), V(0.0f, -0.1f, -1.0f), 1.0f, -26.0f, 24.0f,
                  V(0.00f, 0.16f, -0.20f), V(-0.14f, 0.46f, 0.0f), V(0.17f, -0.32f, 0.0f) },
                { 0.62f, V(-0.08f, 0.46f, -0.20f), V(0.0f, 1.0f, -0.1f), V(0.0f, -0.1f, -1.0f), 1.0f, -24.0f, 24.0f,
                  V(0.00f, 0.15f, -0.21f), V(-0.14f, 0.46f, 0.0f), V(0.17f, -0.32f, 0.0f) },
            };

            switch (power)
            {
            case PowerId::Fireball:
                return s_fireball;
            case PowerId::Shield:
                return s_shield;
            case PowerId::LightningStrike:
                return s_lightning;
            default:
                return {};
            }
        }

        constexpr float CastReturnSeconds = 0.32f;
        constexpr float DashPoseSeconds = 0.50f; // The dash itself is shorter, the rest is the landing

        float Smooth(float amount)
        {
            const float t = AZ::GetClamp(amount, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        // Curves go through plain numbers, with the rotation in the first four

        constexpr size_t RotationValueCount = 4;
        constexpr size_t PoseValueCount = 35;
        using PoseValues = AZStd::array<float, PoseValueCount>;

        PoseValues ToValues(const WeaponPose& pose)
        {
            PoseValues values;
            size_t count = 0;
            const auto add = [&](const auto&... numbers)
            {
                ((values[count++] = numbers), ...);
            };
            const auto addVector = [&](const V& vector)
            {
                add(vector.GetX(), vector.GetY(), vector.GetZ());
            };
            add(pose.m_rotation.GetX(), pose.m_rotation.GetY(), pose.m_rotation.GetZ(), pose.m_rotation.GetW());
            addVector(pose.m_grip);
            add(pose.m_twist, pose.m_lean, pose.m_tilt, pose.m_hipTwist);
            addVector(pose.m_hips);
            addVector(pose.m_leftFoot);
            addVector(pose.m_rightFoot);
            add(pose.m_stance);
            addVector(pose.m_freeHand);
            add(pose.m_freeHold);
            addVector(pose.m_freeFingers);
            addVector(pose.m_freePalm);
            add(pose.m_freeOpen, pose.m_twoHands, pose.m_stringHold, pose.m_draw);
            AZ_Assert(count == PoseValueCount, "PoseValueCount has to match the values of a pose");
            return values;
        }

        WeaponPose FromValues(const PoseValues& values)
        {
            WeaponPose pose;
            size_t count = 0;
            const auto take = [&](auto&... numbers)
            {
                ((numbers = values[count++]), ...);
            };
            const auto takeVector = [&](V& vector)
            {
                float x, y, z;
                take(x, y, z);
                vector = V(x, y, z);
            };
            float x, y, z, w;
            take(x, y, z, w);
            pose.m_rotation = AZ::Quaternion(x, y, z, w).GetNormalized();
            takeVector(pose.m_grip);
            take(pose.m_twist, pose.m_lean, pose.m_tilt, pose.m_hipTwist);
            takeVector(pose.m_hips);
            takeVector(pose.m_leftFoot);
            takeVector(pose.m_rightFoot);
            take(pose.m_stance);
            takeVector(pose.m_freeHand);
            take(pose.m_freeHold);
            takeVector(pose.m_freeFingers);
            takeVector(pose.m_freePalm);
            take(pose.m_freeOpen, pose.m_twoHands, pose.m_stringHold, pose.m_draw);
            return pose;
        }

        // Both signs of a quaternion are the same rotation. Picks the one that is closer.
        void AlignRotation(PoseValues& values, const PoseValues& to)
        {
            float dot = 0.0f;
            for (size_t i = 0; i < RotationValueCount; ++i)
            {
                dot += values[i] * to[i];
            }
            if (dot < 0.0f)
            {
                for (size_t i = 0; i < RotationValueCount; ++i)
                {
                    values[i] = -values[i];
                }
            }
        }

        //! A curve through poses. It never overshoots a key, and only rests at keys where the movement turns around.
        class PoseCurve
        {
        public:
            void Add(float seconds, const WeaponPose& pose)
            {
                AZ_Assert(m_count < m_values.size(), "Too many keys for a curve");
                m_seconds[m_count] = seconds;
                m_values[m_count] = ToValues(pose);
                if (m_count > 0)
                {
                    AlignRotation(m_values[m_count], m_values[m_count - 1]);
                }
                ++m_count;
            }

            WeaponPose Get(float seconds) const
            {
                if (seconds <= m_seconds[0])
                {
                    return FromValues(m_values[0]);
                }
                size_t next = 1;
                while (next < m_count && m_seconds[next] <= seconds)
                {
                    ++next;
                }
                if (next == m_count)
                {
                    return FromValues(m_values[m_count - 1]);
                }

                const size_t last = next - 1;
                const float length = m_seconds[next] - m_seconds[last];
                const float t = (seconds - m_seconds[last]) / length;
                const float t2 = t * t;
                const float t3 = t2 * t;
                PoseValues values;
                for (size_t i = 0; i < PoseValueCount; ++i)
                {
                    values[i] = m_values[last][i] * (2.0f * t3 - 3.0f * t2 + 1.0f) + m_values[next][i] * (3.0f * t2 - 2.0f * t3) +
                        (GetSlope(last, i) * (t3 - 2.0f * t2 + t) + GetSlope(next, i) * (t3 - t2)) * length;
                }
                return FromValues(values);
            }

        private:
            // Slopes by Fritsch and Butland
            float GetSlope(size_t key, size_t value) const
            {
                if (key == 0 || key + 1 == m_count)
                {
                    return 0.0f;
                }
                const float lengthBefore = m_seconds[key] - m_seconds[key - 1];
                const float lengthAfter = m_seconds[key + 1] - m_seconds[key];
                const float before = (m_values[key][value] - m_values[key - 1][value]) / lengthBefore;
                const float after = (m_values[key + 1][value] - m_values[key][value]) / lengthAfter;
                if (before * after <= 0.0f)
                {
                    return 0.0f;
                }
                const float weightBefore = 2.0f * lengthAfter + lengthBefore;
                const float weightAfter = lengthAfter + 2.0f * lengthBefore;
                return (weightBefore + weightAfter) / (weightBefore / before + weightAfter / after);
            }

            AZStd::array<float, 8> m_seconds;
            AZStd::array<PoseValues, 8> m_values;
            size_t m_count = 0;
        };

        // Rotation around a joint that points it from one direction to another
        AZ::Quaternion Turn(const V& from, const V& to)
        {
            return AZ::Quaternion::CreateShortestArc(from.GetNormalizedSafe(), to.GetNormalizedSafe()).GetNormalized();
        }

        AZ::Quaternion Part(const AZ::Quaternion& rotation, float amount)
        {
            const AZ::Quaternion shortest = rotation.GetW() < 0.0f ? -rotation : rotation;
            return AZ::Quaternion::CreateIdentity().Slerp(shortest, amount).GetNormalized();
        }

        PoseJoint Next(PoseJoint joint, uint8_t count)
        {
            return static_cast<PoseJoint>(static_cast<uint8_t>(joint) + count);
        }

        // Moves the end of an arm or a leg to a position. The middle joint goes to the given side.
        void SolveLimb(IPoseSkeleton& skeleton, PoseJoint root, const V& end, const V& middleSide)
        {
            const PoseJoint middle = Next(root, 1);
            const PoseJoint tip = Next(root, 2);
            const V start = skeleton.GetPosition(root);
            const float upperLength = (skeleton.GetPosition(middle) - start).GetLength();
            const float lowerLength = (skeleton.GetPosition(tip) - skeleton.GetPosition(middle)).GetLength();

            V toEnd = end - start;
            const float distance =
                AZ::GetClamp(toEnd.GetLength(), fabsf(upperLength - lowerLength) + 0.02f, (upperLength + lowerLength) * 0.995f);
            toEnd = toEnd.GetNormalizedSafe();
            const V side = (middleSide - toEnd * middleSide.Dot(toEnd)).GetNormalizedSafe();
            const float cosine =
                AZ::GetClamp((upperLength * upperLength + distance * distance - lowerLength * lowerLength) / (2.0f * upperLength * distance), -1.0f, 1.0f);
            const V wantedMiddle = (toEnd * cosine + side * sqrtf(1.0f - cosine * cosine)) * upperLength;

            skeleton.Rotate(root, Turn(skeleton.GetPosition(middle) - start, wantedMiddle));
            const V newMiddle = skeleton.GetPosition(middle);
            skeleton.Rotate(middle, Turn(skeleton.GetPosition(tip) - newMiddle, start + toEnd * distance - newMiddle));
        }

        PoseJoint GetArm(bool left)
        {
            return left ? PoseJoint::LeftArm : PoseJoint::RightArm;
        }

        PoseJoint GetHand(bool left)
        {
            return left ? PoseJoint::LeftHand : PoseJoint::RightHand;
        }

        // Turns a hand so that its fingers and palm look to the given directions, and bends the fingers. curl is 1 for a fist.
        void TurnHand(IPoseSkeleton& skeleton, bool left, const V& fingers, const V& palm, float curl, float amount)
        {
            const V wrist = skeleton.GetPosition(GetHand(left));
            const V index = skeleton.GetFingerPosition(left, 0, 0);
            const V pinky = skeleton.GetFingerPosition(left, FingerCount - 1, 0);
            const V oldKnuckles = (index - pinky).GetNormalizedSafe();
            V oldFingers = (index + pinky) * 0.5f - wrist;
            oldFingers = (oldFingers - oldKnuckles * oldFingers.Dot(oldKnuckles)).GetNormalizedSafe();
            if (oldKnuckles.IsZero() || oldFingers.IsZero())
            {
                return;
            }

            // From the pinky to the index finger
            const V knuckles = fingers.Cross(palm) * (left ? -1.0f : 1.0f);
            const AZ::Quaternion from = AZ::Quaternion::CreateFromBasis(oldKnuckles, oldFingers, oldKnuckles.Cross(oldFingers));
            const AZ::Quaternion to = AZ::Quaternion::CreateFromBasis(knuckles, fingers, knuckles.Cross(fingers));
            skeleton.Rotate(GetHand(left), Part((to * from.GetInverseFast()).GetNormalized(), amount));

            constexpr float Curl[FingerJointCount - 1] = { 55.0f, 140.0f, 200.0f };
            for (size_t finger = 0; finger < FingerCount; ++finger)
            {
                for (size_t joint = 0; joint + 1 < FingerJointCount; ++joint)
                {
                    const float angle = AZ::DegToRad(Curl[joint]) * curl;
                    const V wanted = fingers * cosf(angle) + palm * sinf(angle);
                    const V current = skeleton.GetFingerPosition(left, finger, joint + 1) - skeleton.GetFingerPosition(left, finger, joint);
                    skeleton.RotateFinger(left, finger, joint, Part(Turn(current, wanted), amount));
                }
            }
        }

        // Closes one hand around a rod that goes through center along direction. Returns the middle of the fist.
        V HoldRod(IPoseSkeleton& skeleton, bool left, const V& center, const V& direction, float amount = 1.0f,
            const V& elbowHint = V(0.55f, -0.35f, -1.0f))
        {
            const float side = left ? -1.0f : 1.0f;

            // The fingers point away from the shoulder, straightened so that they go around the rod
            V fingers = center - skeleton.GetPosition(GetArm(left));
            fingers = fingers - direction * fingers.Dot(direction);
            if (fingers.GetLength() < 0.05f)
            {
                fingers = direction.Cross(V::CreateAxisX(side));
            }
            fingers = fingers.GetNormalizedSafe();
            // Side of the hand that the palm looks to, when the thumb is on the side of the tip
            const V palm = direction.Cross(fingers) * side;
            const V wristOffset = fingers * PalmDistance + palm * PalmDepth;

            const V wrist = skeleton.GetPosition(GetHand(left)).Lerp(center - wristOffset, amount);
            SolveLimb(skeleton, GetArm(left), wrist, V(elbowHint.GetX() * side, elbowHint.GetY(), elbowHint.GetZ()));
            // The knuckles go along the rod, with the index finger next to the tip
            TurnHand(skeleton, left, fingers, palm, 1.0f, amount);
            return skeleton.GetPosition(GetHand(left)) + wristOffset;
        }

        void MoveFreeHand(IPoseSkeleton& skeleton, bool left, const V& center, const WeaponPose& pose)
        {
            if (pose.m_freeHold < 0.01f)
            {
                return;
            }
            const float side = left ? -1.0f : 1.0f;
            const V wrist = skeleton.GetPosition(GetHand(left)).Lerp(center + pose.m_freeHand, pose.m_freeHold);
            SolveLimb(skeleton, GetArm(left), wrist, V(0.75f * side, -0.45f, -0.8f));

            // A loose hand follows its arm, with the palm to the body
            const V arm = (skeleton.GetPosition(GetHand(left)) - skeleton.GetPosition(Next(GetArm(left), 1))).GetNormalizedSafe();
            const V fingers = arm.Lerp(pose.m_freeFingers.GetNormalizedSafe(), pose.m_freeOpen).GetNormalizedSafe();
            V palm = V(-side, 0.0f, -0.6f).GetNormalized().Lerp(pose.m_freePalm.GetNormalizedSafe(), pose.m_freeOpen);
            palm = (palm - fingers * palm.Dot(fingers)).GetNormalizedSafe();
            if (!palm.IsZero())
            {
                TurnHand(skeleton, left, fingers, palm, AZ::Lerp(0.38f, 0.06f, pose.m_freeOpen), pose.m_freeHold);
            }
        }

        struct Leg
        {
            PoseJoint m_root;
            V m_foot; // Where the ankle goes
            AZ::Quaternion m_rotation;
        };

        // Puts one foot to its place in the stance
        Leg PlanFoot(const IPoseSkeleton& skeleton, bool left, float groundHeight, const WeaponPose& pose)
        {
            const PoseJoint root = left ? PoseJoint::LeftUpLeg : PoseJoint::RightUpLeg;
            const V& wanted = left ? pose.m_leftFoot : pose.m_rightFoot;

            // The heel of a foot far behind the body comes up
            const float behind = pose.m_hips.GetY() - wanted.GetY();
            const float heel = AZ::GetClamp((behind - 0.22f) * 1.5f, 0.0f, 0.65f);
            const V foot(wanted.GetX(), wanted.GetY(), groundHeight + wanted.GetZ() + sinf(heel) * 0.13f);
            const AZ::Quaternion turn = AZ::Quaternion::CreateRotationZ(pose.m_hipTwist * 0.5f) * AZ::Quaternion::CreateRotationX(-heel);
            return { root, skeleton.GetPosition(Next(root, 2)).Lerp(foot, pose.m_stance),
                     Part(turn, pose.m_stance) * skeleton.GetRotation(Next(root, 2)) };
        }

        void MoveBody(IPoseSkeleton& skeleton, const WeaponPose& pose)
        {
            const float groundHeight =
                AZStd::min(skeleton.GetPosition(PoseJoint::LeftFoot).GetZ(), skeleton.GetPosition(PoseJoint::RightFoot).GetZ());
            const Leg legs[] = { PlanFoot(skeleton, true, groundHeight, pose), PlanFoot(skeleton, false, groundHeight, pose) };

            const AZ::Quaternion bend = (AZ::Quaternion::CreateRotationX(-pose.m_lean) * AZ::Quaternion::CreateRotationY(pose.m_tilt) *
                AZ::Quaternion::CreateRotationZ(pose.m_twist)).GetNormalized();
            const AZ::Quaternion hips = (AZ::Quaternion::CreateRotationX(-pose.m_lean * 0.3f) *
                AZ::Quaternion::CreateRotationY(pose.m_tilt * 0.3f) * AZ::Quaternion::CreateRotationZ(pose.m_hipTwist)).GetNormalized();
            skeleton.Move(PoseJoint::Hips, pose.m_hips);
            skeleton.Rotate(PoseJoint::Hips, hips);

            // The rest of the bend goes evenly through the spine, while the head keeps looking ahead
            const AZ::Quaternion third = Part((bend * hips.GetInverseFast()).GetNormalized(), 1.0f / 3.0f);
            skeleton.Rotate(PoseJoint::Spine, third);
            skeleton.Rotate(PoseJoint::Spine1, third);
            skeleton.Rotate(PoseJoint::Spine2, third);
            const AZ::Quaternion lookAhead = Part(bend.GetInverseFast(), 0.42f);
            skeleton.Rotate(PoseJoint::Neck, lookAhead);
            skeleton.Rotate(PoseJoint::Head, lookAhead);

            // Sink until both feet reach the ground
            float drop = 0.0f;
            for (const Leg& leg : legs)
            {
                const V start = skeleton.GetPosition(leg.m_root);
                const V knee = skeleton.GetPosition(Next(leg.m_root, 1));
                const float length = ((knee - start).GetLength() + (skeleton.GetPosition(Next(leg.m_root, 2)) - knee).GetLength()) * 0.985f;
                const float x = leg.m_foot.GetX() - start.GetX();
                const float y = leg.m_foot.GetY() - start.GetY();
                const float height = sqrtf(AZStd::max(length * length - x * x - y * y, 0.09f));
                drop = AZStd::max(drop, start.GetZ() - leg.m_foot.GetZ() - height);
            }
            skeleton.Move(PoseJoint::Hips, V::CreateAxisZ(-AZStd::min(drop, 0.35f)));

            const AZ::Quaternion kneeTurn = AZ::Quaternion::CreateRotationZ(pose.m_hipTwist * 0.6f);
            for (const Leg& leg : legs)
            {
                const float side = leg.m_root == PoseJoint::LeftUpLeg ? -1.0f : 1.0f;
                // Knees keep the direction of the animation as far as the feet do
                const V start = skeleton.GetPosition(leg.m_root);
                const V foot = skeleton.GetPosition(Next(leg.m_root, 2));
                const V along = (foot - start).GetNormalizedSafe();
                V oldKnee = skeleton.GetPosition(Next(leg.m_root, 1)) - start;
                oldKnee = (oldKnee - along * oldKnee.Dot(along)).GetNormalizedSafe();
                const V knee = (oldKnee + V::CreateAxisY(0.05f)).Lerp(kneeTurn.TransformVector(V(0.18f * side, 1.0f, 0.0f)), pose.m_stance);
                SolveLimb(skeleton, leg.m_root, leg.m_foot, knee);
                const PoseJoint ankle = Next(leg.m_root, 2);
                skeleton.Rotate(ankle, (leg.m_rotation * skeleton.GetRotation(ankle).GetInverseFast()).GetNormalized());
            }
        }

        void AddDashPose(WeaponPose& pose, float seconds, const V& direction)
        {
            const float amount = Smooth(seconds / 0.06f) * (1.0f - Smooth((seconds - 0.20f) / (DashPoseSeconds - 0.20f)));
            const float x = direction.GetX();
            const float y = direction.GetY();
            pose.m_lean += AZ::DegToRad(34.0f) * y * amount;
            pose.m_tilt += AZ::DegToRad(26.0f) * x * amount;
            pose.m_twist -= AZ::DegToRad(24.0f) * x * amount;
            pose.m_hipTwist -= AZ::DegToRad(38.0f) * x * amount;
            pose.m_hips += V(x * 0.06f, y * 0.06f, -0.20f) * amount;

            // The foot on the side of the dash leads, the other one pushes off
            const bool leftLeads = x < -0.3f;
            const V lead = V(x * 0.34f, y * 0.42f, 0.03f);
            const V push = V(x * -0.36f, y * -0.46f, 0.02f);
            pose.m_leftFoot = pose.m_leftFoot.Lerp((leftLeads ? lead : push) + V(-0.10f, 0.0f, 0.0f), amount);
            pose.m_rightFoot = pose.m_rightFoot.Lerp((leftLeads ? push : lead) + V(0.10f, 0.0f, 0.0f), amount);
            pose.m_stance = AZ::Lerp(pose.m_stance, 1.0f, amount);

            // The arms trail behind
            pose.m_grip += V(x * -0.10f, y * -0.18f, -0.02f) * amount;
            pose.m_freeHand += V(x * -0.18f, y * -0.42f, 0.04f) * amount;
        }
    }

    AZ::Vector3 WeaponPose::GetTipDirection() const
    {
        return m_rotation.TransformVector(AZ::Vector3::CreateAxisZ());
    }

    AZ::Vector3 WeaponPose::GetEdgeDirection() const
    {
        return m_rotation.TransformVector(AZ::Vector3::CreateAxisX());
    }

    AZ::Vector3 WeaponPose::GetNock() const
    {
        return GetEdgeDirection() * -(BowStringDistance + BowDrawLength * m_draw);
    }

    void WeaponPose::Pitch(float radians)
    {
        const AZ::Quaternion rotation = AZ::Quaternion::CreateRotationX(radians);
        m_grip = rotation.TransformVector(m_grip);
        m_rotation = (rotation * m_rotation).GetNormalized();
    }

    WeaponPose WeaponPose::Blend(const WeaponPose& from, const WeaponPose& to, float amount)
    {
        PoseValues values = ToValues(from);
        const PoseValues toValues = ToValues(to);
        AlignRotation(values, toValues);
        for (size_t i = 0; i < PoseValueCount; ++i)
        {
            values[i] = AZ::Lerp(values[i], toValues[i], amount);
        }
        return FromValues(values);
    }

    WeaponPose GetCarryPose(WeaponId weapon, float runAmount, float seconds)
    {
        const auto& keys = GetCarryKeys()[static_cast<size_t>(weapon)];
        WeaponPose pose = WeaponPose::Blend(MakePose(keys[0]), MakePose(keys[1]), Smooth(runAmount));

        // Breathing, with the weight going slowly from foot to foot
        const float calm = 1.0f - Smooth(runAmount * 2.0f);
        const float breath = sinf(seconds * 1.9f) * calm;
        const float sway = sinf(seconds * 0.8f) * calm;
        pose.m_lean += breath * 0.014f;
        pose.m_grip += V(sway * 0.006f, 0.0f, breath * 0.010f);
        pose.m_freeHand += V(0.0f, breath * 0.006f, breath * 0.012f);
        pose.m_hips += V(sway * 0.014f, 0.0f, breath * -0.007f);
        pose.m_twist += sway * 0.025f;
        return pose;
    }

    WeaponPose GetEquipPose(WeaponId weapon, float seconds, const WeaponPose& carry)
    {
        const WeaponPose start = MakePose(GetEquipKey(weapon));
        // Quick out of the sheath, then settles down
        const float t = 1.0f - AZ::GetClamp(seconds / EquipSeconds, 0.0f, 1.0f);
        return WeaponPose::Blend(carry, start, t * t * (3.0f - 2.0f * t));
    }

    float GetAttackPoseSeconds(WeaponId weapon, uint32_t step)
    {
        const AZStd::span<const PoseKey> keys = GetAttackKeys(weapon, step);
        return keys.empty() ? 0.0f : keys.back().m_seconds + AttackReturnSeconds;
    }

    WeaponPose GetAttackPose(WeaponId weapon, uint32_t step, float seconds, const WeaponPose& start, const WeaponPose& carry)
    {
        const AZStd::span<const PoseKey> keys = GetAttackKeys(weapon, step);
        if (keys.empty())
        {
            return carry;
        }

        PoseCurve curve;
        curve.Add(0.0f, start);
        for (const PoseKey& key : keys)
        {
            curve.Add(key.m_seconds, MakePose(key));
        }
        // The swing settles for a moment, so that the next attack can continue from it
        const float end = keys.back().m_seconds;
        curve.Add(end + 0.14f, WeaponPose::Blend(MakePose(keys.back()), carry, 0.06f));
        curve.Add(end + AttackReturnSeconds, carry);
        WeaponPose pose = curve.Get(seconds);

        // Feet that step forward or go back to the carry pose come off the ground. The others are planted while the player moves ahead.
        constexpr float StepSeconds = 0.01f;
        const WeaponPose next = curve.Get(seconds + StepSeconds);
        const auto lift = [&](V& foot, const V& nextFoot)
        {
            const V speed = (nextFoot - foot) / StepSeconds;
            const float forward = seconds < end ? AZStd::max(speed.GetY(), 0.0f) : fabsf(speed.GetY());
            foot.SetZ(foot.GetZ() + AZStd::min((forward + fabsf(speed.GetX())) * 0.035f, 0.07f));
        };
        lift(pose.m_leftFoot, next.m_leftFoot);
        lift(pose.m_rightFoot, next.m_rightFoot);
        return pose;
    }

    float GetCastSeconds(PowerId power)
    {
        const AZStd::span<const CastKey> keys = GetCastKeys(power);
        return keys.empty() ? DashPoseSeconds : keys.back().m_seconds + CastReturnSeconds;
    }

    void AddCastPose(WeaponPose& pose, WeaponId weapon, PowerId power, float seconds, const AZ::Vector3& direction)
    {
        const AZStd::span<const CastKey> keys = GetCastKeys(power);
        if (keys.empty())
        {
            AddDashPose(pose, seconds, direction);
            return;
        }

        const auto makePose = [](const CastKey& key)
        {
            WeaponPose cast;
            cast.m_freeHand = key.m_hand;
            cast.m_freeFingers = key.m_fingers.GetNormalized();
            cast.m_freePalm = key.m_palm.GetNormalized();
            cast.m_freeHold = key.m_amount;
            cast.m_twist = AZ::DegToRad(key.m_twist);
            cast.m_lean = AZ::DegToRad(key.m_lean);
            cast.m_hips = key.m_hips;
            cast.m_leftFoot = key.m_leftFoot;
            cast.m_rightFoot = key.m_rightFoot;
            return cast;
        };
        PoseCurve curve;
        WeaponPose rest = makePose(keys.front());
        rest.m_freeHold = 0.0f;
        curve.Add(0.0f, rest);
        for (const CastKey& key : keys)
        {
            curve.Add(key.m_seconds, makePose(key));
        }
        rest = makePose(keys.back());
        rest.m_freeHold = 0.0f;
        curve.Add(keys.back().m_seconds + CastReturnSeconds, rest);
        WeaponPose cast = curve.Get(seconds);

        const float amount = cast.m_freeHold;
        if (weapon == WeaponId::Bow)
        {
            // The right hand casts
            const auto mirror = [](V& vector)
            {
                vector.SetX(-vector.GetX());
            };
            mirror(cast.m_freeHand);
            mirror(cast.m_freeFingers);
            mirror(cast.m_freePalm);
            mirror(cast.m_hips);
            AZStd::swap(cast.m_leftFoot, cast.m_rightFoot);
            mirror(cast.m_leftFoot);
            mirror(cast.m_rightFoot);
            cast.m_twist = -cast.m_twist;
        }
        pose.m_freeHand = pose.m_freeHand.Lerp(cast.m_freeHand, amount);
        pose.m_freeHold = AZ::Lerp(pose.m_freeHold, 1.0f, amount);
        pose.m_freeFingers = cast.m_freeFingers;
        pose.m_freePalm = cast.m_freePalm;
        pose.m_freeOpen = amount;
        pose.m_twoHands *= 1.0f - amount;
        pose.m_stringHold *= 1.0f - amount;
        pose.m_twist = AZ::Lerp(pose.m_twist, cast.m_twist, amount);
        pose.m_hipTwist = AZ::Lerp(pose.m_hipTwist, cast.m_twist * 0.5f, amount);
        pose.m_lean += cast.m_lean * amount;
        pose.m_hips = pose.m_hips.Lerp(cast.m_hips, amount);
        pose.m_leftFoot = pose.m_leftFoot.Lerp(cast.m_leftFoot, amount);
        pose.m_rightFoot = pose.m_rightFoot.Lerp(cast.m_rightFoot, amount);
    }

    AZ::Vector3 ApplyWeaponPose(IPoseSkeleton& skeleton, WeaponId weapon, const WeaponPose& pose)
    {
        MoveBody(skeleton, pose);

        const V center = (skeleton.GetPosition(PoseJoint::LeftArm) + skeleton.GetPosition(PoseJoint::RightArm)) * 0.5f;
        const V tip = pose.GetTipDirection();
        if (weapon == WeaponId::Bow)
        {
            MoveFreeHand(skeleton, false, center, pose);
            const V bowGrip = HoldRod(skeleton, true, center + pose.m_grip, tip);
            if (pose.m_stringHold > 0.01f)
            {
                HoldRod(skeleton, false, bowGrip + pose.GetNock(), tip, pose.m_stringHold, V(0.9f, -1.0f, 0.15f));
            }
            return bowGrip;
        }

        MoveFreeHand(skeleton, true, center, pose);
        const V grip = HoldRod(skeleton, false, center + pose.m_grip, tip);
        if (pose.m_twoHands > 0.01f)
        {
            const float distance = weapon == WeaponId::Staff ? 0.30f : 0.24f;
            HoldRod(skeleton, true, grip - tip * distance, tip, pose.m_twoHands);
        }
        return grip;
    }

    WeaponPose ReadWeaponPose(const IPoseSkeleton& skeleton, WeaponId weapon, bool isDrawingBow)
    {
        struct Fist
        {
            V m_center;
            V m_along; // From the pinky to the index finger
            V m_fingers;
        };
        const auto readFist = [&skeleton](bool left)
        {
            const V wrist = skeleton.GetPosition(GetHand(left));
            const V along = (skeleton.GetFingerPosition(left, 0, 0) - skeleton.GetFingerPosition(left, FingerCount - 1, 0)).GetNormalizedSafe();
            V fingers = skeleton.GetFingerPosition(left, 1, 0) - wrist;
            fingers = (fingers - along * fingers.Dot(along)).GetNormalizedSafe();
            const V palm = along.Cross(fingers) * (left ? -1.0f : 1.0f);
            return Fist{ wrist + fingers * PalmDistance + palm * PalmDepth, along, fingers };
        };

        const V center = (skeleton.GetPosition(PoseJoint::LeftArm) + skeleton.GetPosition(PoseJoint::RightArm)) * 0.5f;
        const bool isBow = weapon == WeaponId::Bow;
        const Fist fist = readFist(isBow);
        const Fist other = readFist(!isBow);
        WeaponPose pose;
        pose.m_grip = fist.m_center - center;
        V tip = fist.m_along;
        V edge = fist.m_fingers;
        const V between = fist.m_center - other.m_center;
        const float distance = between.GetLength();
        if (isBow)
        {
            if (isDrawingBow)
            {
                pose.m_stringHold = 1.0f;
                pose.m_draw = AZ::GetClamp((distance - BowStringDistance) / BowDrawLength, 0.0f, 1.0f);
                edge = distance > 0.05f ? between / distance : edge;
                tip = tip - edge * tip.Dot(edge);
            }
        }
        else if (weapon != WeaponId::Sword && distance > 0.08f)
        {
            // A long handle goes through both fists, as long as the second one still holds it
            const float closeness = 1.0f - Smooth((distance - 0.50f) / 0.20f);
            const float aligned = Smooth((tip.Dot(between / distance) - 0.40f) / 0.30f);
            pose.m_twoHands = closeness * aligned;
            tip = tip.Lerp(between / distance, pose.m_twoHands);
        }
        // Broken hands must not break the weapon
        if (tip.GetLength() < 0.01f || tip.Cross(edge).GetLength() < 0.01f)
        {
            tip = V::CreateAxisZ();
            edge = V::CreateAxisY();
        }
        pose.m_rotation = MakeRotation(tip, edge);
        return pose;
    }
}
