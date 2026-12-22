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

        struct PoseKey
        {
            float m_seconds;
            AZ::Vector3 m_grip;
            AZ::Vector3 m_tip;  // Direction from the grip to the tip
            AZ::Vector3 m_edge; // Direction of the edge, gets straightened to the tip direction
            float m_twist;      // Degrees
            float m_lean;       // Degrees
            float m_stringHold = 0.0f;
            float m_draw = 0.0f;
        };

        AZ::Quaternion MakeRotation(const AZ::Vector3& tip, const AZ::Vector3& edge)
        {
            const AZ::Vector3 z = tip.GetNormalized();
            const AZ::Vector3 x = (edge - z * edge.Dot(z)).GetNormalized();
            return AZ::Quaternion::CreateFromBasis(x, z.Cross(x), z).GetNormalized();
        }

        WeaponPose MakePose(const PoseKey& key)
        {
            WeaponPose pose;
            pose.m_grip = key.m_grip;
            pose.m_rotation = MakeRotation(key.m_tip, key.m_edge);
            pose.m_twist = AZ::DegToRad(key.m_twist);
            pose.m_lean = AZ::DegToRad(key.m_lean);
            pose.m_stringHold = key.m_stringHold;
            pose.m_draw = key.m_draw;
            return pose;
        }

        // Carry poses: standing, running
        const AZStd::array<AZStd::array<PoseKey, 2>, WeaponCount>& GetCarryKeys()
        {
            using V = AZ::Vector3;
            static const AZStd::array<AZStd::array<PoseKey, 2>, WeaponCount> s_keys = { {
                { { // Sword: low guard, trails behind when running
                    { 0.0f, V(0.30f, 0.24f, -0.42f), V(-0.25f, 0.85f, 0.35f), V(0.0f, 0.4f, -1.0f), -12.0f, 3.0f },
                    { 0.0f, V(0.40f, -0.06f, -0.44f), V(0.35f, -0.85f, -0.25f), V(0.0f, 0.3f, -1.0f), -15.0f, 10.0f },
                } },
                { { // Staff: upright at the side, slanted when running
                    { 0.0f, V(0.34f, 0.28f, -0.28f), V(0.05f, 0.12f, 1.0f), V(0.0f, 1.0f, 0.0f), -6.0f, 0.0f },
                    { 0.0f, V(0.36f, 0.12f, -0.36f), V(-0.10f, 0.75f, 0.60f), V(0.0f, 1.0f, -1.0f), -8.0f, 10.0f },
                } },
                { { // Hammer: on the right shoulder with both hands
                    { 0.0f, V(0.17f, 0.24f, -0.12f), V(0.28f, -0.72f, 0.62f), V(0.0f, -1.0f, -1.0f), -10.0f, 0.0f },
                    { 0.0f, V(0.16f, 0.24f, -0.14f), V(0.30f, -0.78f, 0.52f), V(0.0f, -1.0f, -1.0f), -12.0f, 12.0f },
                } },
                { { // Bow: low in the left hand
                    { 0.0f, V(-0.32f, 0.22f, -0.42f), V(0.10f, 0.70f, 0.70f), V(-0.2f, 0.7f, -0.7f), 0.0f, 0.0f },
                    { 0.0f, V(-0.36f, 0.08f, -0.44f), V(0.05f, 0.92f, 0.35f), V(-0.2f, 0.3f, -0.9f), 0.0f, 9.0f },
                } },
            } };
            return s_keys;
        }

        AZStd::span<const PoseKey> GetAttackKeys(WeaponId weapon, uint32_t step)
        {
            using V = AZ::Vector3;
            // Each attack is: wind up, start of the swing, hit, follow through. The third key is at the attack's hit time.
            static const PoseKey s_sword[AttackStepCount][4] = {
                { // From the upper right to the lower left
                    { 0.10f, V(0.42f, 0.06f, 0.26f), V(0.40f, -0.60f, 0.70f), V(0.4f, 0.7f, 0.4f), -38.0f, -4.0f },
                    { 0.14f, V(0.44f, 0.24f, 0.24f), V(0.75f, 0.05f, 0.70f), V(-0.3f, 1.0f, -0.1f), -25.0f, 0.0f },
                    { 0.19f, V(0.12f, 0.54f, -0.06f), V(0.15f, 0.98f, 0.05f), V(-0.9f, 0.1f, -0.5f), 8.0f, 8.0f },
                    { 0.27f, V(-0.26f, 0.30f, -0.34f), V(-0.88f, 0.10f, -0.40f), V(-0.2f, -0.9f, -0.2f), 38.0f, 10.0f },
                },
                { // Flat from the left to the right
                    { 0.10f, V(-0.30f, 0.26f, -0.06f), V(-0.75f, -0.60f, 0.10f), V(-0.5f, 0.8f, 0.0f), 42.0f, 4.0f },
                    { 0.14f, V(-0.18f, 0.44f, -0.06f), V(-0.95f, 0.30f, 0.05f), V(0.3f, 1.0f, 0.0f), 28.0f, 5.0f },
                    { 0.19f, V(0.16f, 0.56f, -0.06f), V(0.05f, 1.00f, 0.02f), V(1.0f, 0.0f, 0.0f), -6.0f, 6.0f },
                    { 0.27f, V(0.52f, 0.20f, 0.00f), V(0.95f, -0.25f, 0.10f), V(-0.2f, -1.0f, 0.0f), -40.0f, 2.0f },
                },
                { // Leap with a strike from above
                    { 0.17f, V(0.14f, 0.12f, 0.46f), V(0.10f, -0.75f, 0.60f), V(0.0f, 0.6f, 0.8f), -14.0f, -14.0f },
                    { 0.22f, V(0.12f, 0.34f, 0.42f), V(0.05f, 0.35f, 0.95f), V(0.0f, 1.0f, -0.3f), -8.0f, 0.0f },
                    { 0.28f, V(0.08f, 0.52f, -0.10f), V(0.00f, 0.98f, -0.10f), V(0.0f, -0.1f, -1.0f), 4.0f, 22.0f },
                    { 0.36f, V(0.04f, 0.36f, -0.44f), V(-0.05f, 0.70f, -0.70f), V(0.0f, -0.7f, -0.7f), 8.0f, 30.0f },
                },
            };
            static const PoseKey s_staff[AttackStepCount][4] = {
                { // Short thrust to the front
                    { 0.10f, V(0.38f, 0.10f, -0.06f), V(0.10f, 0.10f, 1.00f), V(0.0f, 1.0f, 0.0f), -28.0f, -4.0f },
                    { 0.15f, V(0.34f, 0.32f, -0.02f), V(0.05f, 0.50f, 0.85f), V(0.0f, 1.0f, -0.5f), -10.0f, 2.0f },
                    { 0.20f, V(0.22f, 0.54f, -0.02f), V(0.00f, 0.80f, 0.60f), V(0.0f, 0.6f, -0.8f), 10.0f, 6.0f },
                    { 0.27f, V(0.22f, 0.54f, -0.06f), V(0.00f, 0.86f, 0.50f), V(0.0f, 0.5f, -0.9f), 12.0f, 6.0f },
                },
                { // Sweep across
                    { 0.10f, V(-0.12f, 0.34f, -0.04f), V(-0.70f, 0.10f, 0.70f), V(0.7f, 0.0f, 0.7f), 26.0f, 0.0f },
                    { 0.15f, V(0.04f, 0.48f, -0.02f), V(-0.35f, 0.55f, 0.75f), V(1.0f, 0.3f, 0.2f), 14.0f, 2.0f },
                    { 0.20f, V(0.24f, 0.54f, -0.02f), V(0.05f, 0.80f, 0.60f), V(1.0f, 0.0f, 0.0f), -2.0f, 5.0f },
                    { 0.27f, V(0.34f, 0.46f, -0.04f), V(0.40f, 0.70f, 0.60f), V(1.0f, -0.4f, 0.0f), -14.0f, 4.0f },
                },
                { // Raise the staff and release a big shot
                    { 0.24f, V(0.24f, 0.16f, 0.40f), V(0.10f, -0.25f, 0.95f), V(0.0f, 1.0f, 0.2f), -18.0f, -14.0f },
                    { 0.33f, V(0.22f, 0.34f, 0.34f), V(0.05f, 0.35f, 0.95f), V(0.0f, 1.0f, -0.3f), -8.0f, 0.0f },
                    { 0.40f, V(0.18f, 0.56f, 0.00f), V(0.00f, 0.92f, 0.35f), V(0.0f, 0.4f, -0.9f), 8.0f, 14.0f },
                    { 0.52f, V(0.18f, 0.54f, -0.06f), V(0.00f, 0.95f, 0.25f), V(0.0f, 0.3f, -1.0f), 8.0f, 14.0f },
                },
            };
            static const PoseKey s_hammer[AttackStepCount][4] = {
                { // Wide swing from the right to the left
                    { 0.24f, V(0.34f, 0.14f, -0.06f), V(0.70f, -0.70f, 0.20f), V(0.7f, 0.7f, 0.0f), -52.0f, 0.0f },
                    { 0.32f, V(0.30f, 0.34f, -0.10f), V(0.95f, 0.25f, 0.08f), V(-0.2f, 1.0f, 0.0f), -34.0f, 6.0f },
                    { 0.39f, V(0.06f, 0.46f, -0.14f), V(0.10f, 1.00f, -0.02f), V(-1.0f, 0.1f, 0.0f), 4.0f, 12.0f },
                    { 0.50f, V(-0.22f, 0.28f, -0.10f), V(-0.90f, -0.15f, 0.20f), V(-0.2f, -1.0f, 0.0f), 48.0f, 6.0f },
                },
                { // And back from the left to the right
                    { 0.22f, V(-0.18f, 0.26f, -0.06f), V(-0.70f, -0.65f, 0.25f), V(-0.7f, 0.7f, 0.0f), 54.0f, 2.0f },
                    { 0.30f, V(-0.12f, 0.38f, -0.12f), V(-0.95f, 0.25f, 0.05f), V(0.2f, 1.0f, 0.0f), 36.0f, 6.0f },
                    { 0.37f, V(0.10f, 0.46f, -0.14f), V(0.00f, 1.00f, 0.00f), V(1.0f, 0.1f, 0.0f), -2.0f, 12.0f },
                    { 0.48f, V(0.34f, 0.24f, -0.08f), V(0.90f, -0.10f, 0.30f), V(0.2f, -1.0f, 0.0f), -46.0f, 4.0f },
                },
                { // Slam into the ground
                    { 0.32f, V(0.10f, 0.16f, 0.40f), V(0.05f, -0.80f, 0.55f), V(0.0f, 0.6f, 0.8f), -6.0f, -20.0f },
                    { 0.42f, V(0.08f, 0.32f, 0.36f), V(0.02f, 0.30f, 0.95f), V(0.0f, 1.0f, -0.3f), -4.0f, 0.0f },
                    { 0.50f, V(0.04f, 0.40f, -0.38f), V(0.00f, 0.85f, -0.52f), V(0.0f, -0.5f, -0.9f), 0.0f, 38.0f },
                    { 0.70f, V(0.04f, 0.38f, -0.42f), V(0.00f, 0.83f, -0.55f), V(0.0f, -0.5f, -0.9f), 0.0f, 40.0f },
                },
            };

            static const PoseKey s_bow[AttackStepCount][4] = {
                { // Raise and draw, let go, the right hand flies back
                    { 0.09f, V(-0.08f, 0.62f, 0.00f), V(0.05f, 0.05f, 1.00f), V(0.0f, 1.0f, 0.0f), -40.0f, 0.0f, 1.0f, 0.0f },
                    { 0.24f, V(-0.03f, 0.72f, 0.07f), V(0.14f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -58.0f, 0.0f, 1.0f, 1.0f },
                    { 0.30f, V(-0.03f, 0.72f, 0.07f), V(0.14f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -60.0f, 0.0f, 1.0f, 1.0f },
                    { 0.38f, V(-0.05f, 0.72f, 0.05f), V(0.12f, 0.12f, 1.00f), V(0.0f, 1.0f, -0.1f), -62.0f, 0.0f, 1.0f, 1.25f },
                },
                { // The same with the bow tilted to the other side
                    { 0.09f, V(-0.08f, 0.62f, -0.02f), V(-0.30f, 0.05f, 1.00f), V(0.0f, 1.0f, 0.0f), -40.0f, 2.0f, 1.0f, 0.0f },
                    { 0.24f, V(-0.03f, 0.72f, 0.05f), V(-0.35f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -56.0f, 3.0f, 1.0f, 1.0f },
                    { 0.30f, V(-0.03f, 0.72f, 0.05f), V(-0.35f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -58.0f, 3.0f, 1.0f, 1.0f },
                    { 0.38f, V(-0.05f, 0.72f, 0.03f), V(-0.35f, 0.12f, 1.00f), V(0.0f, 1.0f, -0.1f), -60.0f, 3.0f, 1.0f, 1.25f },
                },
                { // Slow draw from above for the strong arrow
                    { 0.16f, V(-0.08f, 0.44f, 0.34f), V(0.10f, -0.20f, 1.00f), V(0.0f, 1.0f, 0.2f), -36.0f, -8.0f, 1.0f, 0.1f },
                    { 0.46f, V(-0.03f, 0.72f, 0.08f), V(0.16f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -62.0f, -3.0f, 1.0f, 1.0f },
                    { 0.62f, V(-0.03f, 0.73f, 0.08f), V(0.16f, 0.00f, 1.00f), V(0.0f, 1.0f, 0.0f), -66.0f, -4.0f, 1.0f, 1.08f },
                    { 0.72f, V(-0.07f, 0.70f, 0.10f), V(0.10f, 0.25f, 1.00f), V(0.0f, 1.0f, -0.2f), -68.0f, -8.0f, 1.0f, 1.40f },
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

        float Smooth(float amount)
        {
            const float t = AZ::GetClamp(amount, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        // Rotation around a joint that points it from one direction to another
        AZ::Quaternion Turn(const AZ::Vector3& from, const AZ::Vector3& to)
        {
            return AZ::Quaternion::CreateShortestArc(from.GetNormalizedSafe(), to.GetNormalizedSafe()).GetNormalized();
        }

        struct ArmJoints
        {
            PoseJoint m_arm;
            PoseJoint m_foreArm;
            PoseJoint m_hand;
        };

        // Closes one hand around a rod that goes through center along direction. Returns the middle of the fist.
        AZ::Vector3 HoldRod(IPoseSkeleton& skeleton, bool left, const AZ::Vector3& center, const AZ::Vector3& direction,
            const AZ::Vector3& elbowHint = AZ::Vector3(0.55f, -0.35f, -1.0f))
        {
            const ArmJoints joints = left ? ArmJoints{ PoseJoint::LeftArm, PoseJoint::LeftForeArm, PoseJoint::LeftHand }
                                          : ArmJoints{ PoseJoint::RightArm, PoseJoint::RightForeArm, PoseJoint::RightHand };
            const float side = left ? -1.0f : 1.0f;

            const AZ::Vector3 shoulder = skeleton.GetPosition(joints.m_arm);
            const float upperLength = (skeleton.GetPosition(joints.m_foreArm) - shoulder).GetLength();
            const float lowerLength = (skeleton.GetPosition(joints.m_hand) - skeleton.GetPosition(joints.m_foreArm)).GetLength();

            // The fingers point away from the shoulder, straightened so that they go around the rod
            AZ::Vector3 fingers = center - shoulder;
            fingers = fingers - direction * fingers.Dot(direction);
            if (fingers.GetLength() < 0.05f)
            {
                fingers = direction.Cross(AZ::Vector3::CreateAxisX(side));
            }
            fingers = fingers.GetNormalizedSafe();
            // Side of the hand that the palm looks to, when the thumb is on the side of the tip
            const AZ::Vector3 palm = direction.Cross(fingers) * side;
            const AZ::Vector3 wristOffset = fingers * PalmDistance + palm * PalmDepth;

            // Two bone arm: the elbow goes to the hinted side, by default down and to the outside
            AZ::Vector3 toWrist = center - wristOffset - shoulder;
            const float distance =
                AZ::GetClamp(toWrist.GetLength(), fabsf(upperLength - lowerLength) + 0.02f, (upperLength + lowerLength) * 0.995f);
            toWrist = toWrist.GetNormalizedSafe();
            AZ::Vector3 elbowSide = AZ::Vector3(elbowHint.GetX() * side, elbowHint.GetY(), elbowHint.GetZ());
            elbowSide = (elbowSide - toWrist * elbowSide.Dot(toWrist)).GetNormalizedSafe();
            const float cosine =
                AZ::GetClamp((upperLength * upperLength + distance * distance - lowerLength * lowerLength) / (2.0f * upperLength * distance), -1.0f, 1.0f);
            const float sine = sqrtf(1.0f - cosine * cosine);
            const AZ::Vector3 elbow = shoulder + (toWrist * cosine + elbowSide * sine) * upperLength;
            const AZ::Vector3 wrist = shoulder + toWrist * distance;

            skeleton.Rotate(joints.m_arm, Turn(skeleton.GetPosition(joints.m_foreArm) - shoulder, elbow - shoulder));
            const AZ::Vector3 newElbow = skeleton.GetPosition(joints.m_foreArm);
            skeleton.Rotate(joints.m_foreArm, Turn(skeleton.GetPosition(joints.m_hand) - newElbow, wrist - newElbow));

            // The knuckles go along the rod, with the index finger next to the tip
            const AZ::Vector3 newWrist = skeleton.GetPosition(joints.m_hand);
            const AZ::Vector3 index = skeleton.GetFingerPosition(left, 0, 0);
            const AZ::Vector3 pinky = skeleton.GetFingerPosition(left, FingerCount - 1, 0);
            const AZ::Vector3 oldKnuckles = (index - pinky).GetNormalizedSafe();
            AZ::Vector3 oldFingers = (index + pinky) * 0.5f - newWrist;
            oldFingers = (oldFingers - oldKnuckles * oldFingers.Dot(oldKnuckles)).GetNormalizedSafe();
            if (!oldKnuckles.IsZero() && !oldFingers.IsZero())
            {
                const AZ::Quaternion from = AZ::Quaternion::CreateFromBasis(oldKnuckles, oldFingers, oldKnuckles.Cross(oldFingers));
                const AZ::Quaternion to = AZ::Quaternion::CreateFromBasis(direction, fingers, direction.Cross(fingers));
                skeleton.Rotate(joints.m_hand, (to * from.GetInverseFast()).GetNormalized());

                constexpr float Curl[FingerJointCount - 1] = { 55.0f, 140.0f, 200.0f };
                for (size_t finger = 0; finger < FingerCount; ++finger)
                {
                    for (size_t joint = 0; joint + 1 < FingerJointCount; ++joint)
                    {
                        const float angle = AZ::DegToRad(Curl[joint]);
                        const AZ::Vector3 wanted = fingers * cosf(angle) + palm * sinf(angle);
                        const AZ::Vector3 current =
                            skeleton.GetFingerPosition(left, finger, joint + 1) - skeleton.GetFingerPosition(left, finger, joint);
                        skeleton.RotateFinger(left, finger, joint, Turn(current, wanted));
                    }
                }
            }
            return newWrist + wristOffset;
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
        WeaponPose pose;
        pose.m_grip = from.m_grip.Lerp(to.m_grip, amount);
        pose.m_rotation = from.m_rotation.Slerp(to.m_rotation.Dot(from.m_rotation) < 0.0f ? -to.m_rotation : to.m_rotation, amount).GetNormalized();
        pose.m_twist = AZ::Lerp(from.m_twist, to.m_twist, amount);
        pose.m_lean = AZ::Lerp(from.m_lean, to.m_lean, amount);
        pose.m_stringHold = AZ::Lerp(from.m_stringHold, to.m_stringHold, amount);
        pose.m_draw = AZ::Lerp(from.m_draw, to.m_draw, amount);
        return pose;
    }

    WeaponPose GetCarryPose(WeaponId weapon, float runAmount)
    {
        const auto& keys = GetCarryKeys()[static_cast<size_t>(weapon)];
        return WeaponPose::Blend(MakePose(keys[0]), MakePose(keys[1]), Smooth(runAmount));
    }

    WeaponPose GetAttackPose(WeaponId weapon, uint32_t step, float seconds, const WeaponPose& carry)
    {
        const AZStd::span<const PoseKey> keys = GetAttackKeys(weapon, step);
        if (keys.empty())
        {
            return carry;
        }

        if (seconds < keys.front().m_seconds)
        {
            return WeaponPose::Blend(carry, MakePose(keys.front()), Smooth(seconds / keys.front().m_seconds));
        }
        for (size_t i = 1; i < keys.size(); ++i)
        {
            if (seconds < keys[i].m_seconds)
            {
                // Even speed through the swing, so that it does not slow down when it hits
                const float amount = (seconds - keys[i - 1].m_seconds) / (keys[i].m_seconds - keys[i - 1].m_seconds);
                return WeaponPose::Blend(MakePose(keys[i - 1]), MakePose(keys[i]), amount);
            }
        }

        // Hold the end of the swing for a moment, so that the next attack can continue from it
        constexpr float HoldSeconds = 0.12f;
        constexpr float ReturnSeconds = 0.3f;
        const float returning = (seconds - keys.back().m_seconds - HoldSeconds) / ReturnSeconds;
        return WeaponPose::Blend(MakePose(keys.back()), carry, Smooth(returning));
    }

    AZ::Vector3 ApplyWeaponPose(IPoseSkeleton& skeleton, WeaponId weapon, const WeaponPose& pose)
    {
        // The upper body turns with the swing while the head keeps looking ahead
        const AZ::Quaternion bend = AZ::Quaternion::CreateRotationX(-pose.m_lean) * AZ::Quaternion::CreateRotationZ(pose.m_twist);
        skeleton.Rotate(PoseJoint::Spine, bend.GetNormalized());
        skeleton.Rotate(PoseJoint::Neck, AZ::Quaternion::CreateIdentity().Slerp(bend.GetInverseFast(), 0.8f).GetNormalized());

        const AZ::Vector3 center = (skeleton.GetPosition(PoseJoint::LeftArm) + skeleton.GetPosition(PoseJoint::RightArm)) * 0.5f;
        const AZ::Vector3 tip = pose.GetTipDirection();
        if (weapon == WeaponId::Bow)
        {
            const AZ::Vector3 bowGrip = HoldRod(skeleton, true, center + pose.m_grip, tip);
            if (pose.m_stringHold > 0.05f)
            {
                const AZ::Vector3 string = bowGrip + pose.GetNock();
                const AZ::Vector3 target = skeleton.GetPosition(PoseJoint::RightHand).Lerp(string, pose.m_stringHold);
                HoldRod(skeleton, false, target, tip, AZ::Vector3(0.9f, -1.0f, 0.15f));
            }
            return bowGrip;
        }

        const AZ::Vector3 grip = HoldRod(skeleton, false, center + pose.m_grip, tip);
        if (weapon == WeaponId::Hammer)
        {
            HoldRod(skeleton, true, grip - tip * 0.24f, tip);
        }
        return grip;
    }
}
