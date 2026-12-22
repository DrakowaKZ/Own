/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Arsenal/ArsenalTypes.h>
#include <AzCore/Math/Quaternion.h>
#include <AzCore/Math/Vector3.h>

namespace MultiplayerSample
{
    //! The joints that a weapon pose moves.
    enum class PoseJoint : uint8_t
    {
        Spine,
        Neck,
        LeftArm,
        LeftForeArm,
        LeftHand,
        RightArm,
        RightForeArm,
        RightHand,
        Count
    };
    constexpr size_t PoseJointCount = static_cast<size_t>(PoseJoint::Count);

    constexpr size_t FingerCount = 4; //!< Without the thumb
    constexpr size_t FingerJointCount = 4; //!< The last one is the finger tip

    //! Access to a skeleton in the space of its character: X is right, Y is forward, Z is up.
    class IPoseSkeleton
    {
    public:
        virtual ~IPoseSkeleton() = default;
        virtual AZ::Vector3 GetPosition(PoseJoint joint) const = 0;
        //! Index finger first, pinky last. The joints of a finger go from the knuckle to the tip.
        virtual AZ::Vector3 GetFingerPosition(bool left, size_t finger, size_t joint) const = 0;
        //! Turns a joint around itself and takes its children along.
        virtual void Rotate(PoseJoint joint, const AZ::Quaternion& rotation) = 0;
        virtual void RotateFinger(bool left, size_t finger, size_t joint, const AZ::Quaternion& rotation) = 0;
    };

    //! Where a weapon is held. Relative to the middle between the shoulders, with the axes of the character.
    struct WeaponPose
    {
        AZ::Vector3 m_grip = AZ::Vector3::CreateZero(); //!< Middle of the fist that holds the weapon, the left one for a bow
        AZ::Quaternion m_rotation = AZ::Quaternion::CreateIdentity(); //!< Turns Z to the tip and X to the edge of the weapon
        float m_twist = 0.0f; //!< Turn of the upper body to the left in radians
        float m_lean = 0.0f; //!< Lean of the upper body to the front in radians

        float m_stringHold = 0.0f; //!< Bow: how far the right hand moved from its animation to the string, 0 to 1
        float m_draw = 0.0f; //!< Bow: how far the string is drawn, 1 is all the way

        AZ::Vector3 GetTipDirection() const;
        AZ::Vector3 GetEdgeDirection() const;
        //! Bow: where the arrow sits on the string, relative to the grip.
        AZ::Vector3 GetNock() const;
        //! Points the weapon up or down around the middle between the shoulders.
        void Pitch(float radians);
        static WeaponPose Blend(const WeaponPose& from, const WeaponPose& to, float amount);
    };

    constexpr float BowStringDistance = 0.17f; //!< From the grip back to the resting string
    constexpr float BowDrawLength = 0.46f;

    //! Pose while standing or running with a weapon. runAmount goes from 0 to 1.
    WeaponPose GetCarryPose(WeaponId weapon, float runAmount);

    //! Pose during an attack. It starts and ends in the given carry pose.
    WeaponPose GetAttackPose(WeaponId weapon, uint32_t step, float seconds, const WeaponPose& carry);

    //! Bends the upper body, the arms and the fingers of a skeleton so that it holds the weapon in the given pose.
    //! Returns where the grip ended up in the space of the character, which can be closer than asked when it is out of reach.
    AZ::Vector3 ApplyWeaponPose(IPoseSkeleton& skeleton, WeaponId weapon, const WeaponPose& pose);
}
