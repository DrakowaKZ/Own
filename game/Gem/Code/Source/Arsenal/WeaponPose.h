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
#include <AzCore/std/containers/array.h>

namespace MultiplayerSample
{
    //! The joints that a weapon pose moves. Each arm and leg goes from its root to its end.
    enum class PoseJoint : uint8_t
    {
        Hips,
        Spine,
        Spine1,
        Spine2,
        Neck,
        Head,
        LeftArm,
        LeftForeArm,
        LeftHand,
        RightArm,
        RightForeArm,
        RightHand,
        LeftUpLeg,
        LeftLeg,
        LeftFoot,
        RightUpLeg,
        RightLeg,
        RightFoot,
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
        virtual AZ::Quaternion GetRotation(PoseJoint joint) const = 0;
        //! Index finger first, pinky last. The joints of a finger go from the knuckle to the tip.
        virtual AZ::Vector3 GetFingerPosition(bool left, size_t finger, size_t joint) const = 0;
        //! Moves a joint and takes its children along.
        virtual void Move(PoseJoint joint, const AZ::Vector3& offset) = 0;
        //! Turns a joint around itself and takes its children along.
        virtual void Rotate(PoseJoint joint, const AZ::Quaternion& rotation) = 0;
        virtual void RotateFinger(bool left, size_t finger, size_t joint, const AZ::Quaternion& rotation) = 0;
    };

    //! How the whole body holds a weapon. Hands are relative to the middle between the shoulders, with the axes of the character.
    struct WeaponPose
    {
        AZ::Vector3 m_grip = AZ::Vector3::CreateZero(); //!< Middle of the fist that holds the weapon, the left one for a bow
        AZ::Quaternion m_rotation = AZ::Quaternion::CreateIdentity(); //!< Turns Z to the tip and X to the edge of the weapon

        // Angles in radians
        float m_twist = 0.0f; //!< Turn of the shoulders to the left
        float m_lean = 0.0f; //!< Lean of the upper body to the front
        float m_tilt = 0.0f; //!< Lean of the upper body to the right
        float m_hipTwist = 0.0f; //!< Turn of the hips to the left

        AZ::Vector3 m_hips = AZ::Vector3::CreateZero(); //!< Offset of the hips from the animation
        AZ::Vector3 m_leftFoot = AZ::Vector3::CreateZero(); //!< On the ground, Z lifts the foot
        AZ::Vector3 m_rightFoot = AZ::Vector3::CreateZero();
        float m_stance = 0.0f; //!< How much the feet follow the pose instead of the animation, 0 to 1

        // The hand without a weapon: the left one, or the right one for a bow
        AZ::Vector3 m_freeHand = AZ::Vector3::CreateZero(); //!< The wrist
        float m_freeHold = 0.0f; //!< How much it follows the pose instead of the animation, 0 to 1
        AZ::Vector3 m_freeFingers = AZ::Vector3::CreateZero(); //!< Direction of the fingers of an open hand
        AZ::Vector3 m_freePalm = AZ::Vector3::CreateZero(); //!< Direction that the palm of an open hand looks to
        float m_freeOpen = 0.0f; //!< From a loose hand to an open one that casts a power, 0 to 1

        float m_twoHands = 0.0f; //!< How much the free hand helps to hold the weapon, 0 to 1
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

    constexpr float EquipSeconds = 0.42f;
    constexpr float AttackReturnSeconds = 0.55f; //!< From the last key of an attack until the weapon is back

    //! Pose while standing or running with a weapon. runAmount goes from 0 to 1, seconds only make the character breathe.
    WeaponPose GetCarryPose(WeaponId weapon, float runAmount, float seconds);

    //! Pose while taking out a weapon, ends in the given carry pose after EquipSeconds.
    WeaponPose GetEquipPose(WeaponId weapon, float seconds, const WeaponPose& carry);

    //! Pose during an attack. It leads from the start pose to the carry pose.
    WeaponPose GetAttackPose(WeaponId weapon, uint32_t step, float seconds, const WeaponPose& start, const WeaponPose& carry);
    //! When an attack is back in the carry pose.
    float GetAttackPoseSeconds(WeaponId weapon, uint32_t step);

    //! How long the body is busy with a power.
    float GetCastSeconds(PowerId power);
    //! Adds the movement for a power to a weapon pose. The direction in the space of the character only matters for a dash.
    void AddCastPose(WeaponPose& pose, WeaponId weapon, PowerId power, float seconds, const AZ::Vector3& direction);

    //! Moves the whole skeleton so that it holds the weapon in the given pose.
    //! Returns where the grip ended up in the space of the character, which can be closer than asked when it is out of reach.
    AZ::Vector3 ApplyWeaponPose(IPoseSkeleton& skeleton, WeaponId weapon, const WeaponPose& pose);

    //! The other way around: finds the weapon in the hands of a skeleton that a recording moved. Only fills in the values of the weapon.
    WeaponPose ReadWeaponPose(const IPoseSkeleton& skeleton, WeaponId weapon, bool isDrawingBow);
}
