/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Arsenal/ArsenalTypes.h>
#include <AzCore/Asset/AssetCommon.h>
#include <AzCore/Math/Transform.h>
#include <AzCore/std/containers/vector.h>
#include <Integration/Assets/MotionAsset.h>

namespace EMotionFX
{
    class ActorInstance;
    class MotionData;
}

namespace MultiplayerSample
{
    //! Movements that were recorded from real people. The files come from Mixamo and are not part of the repository, see README.md.
    //! To add one: add it here and describe it in RecordedMotions.cpp.
    enum class RecordedMotion : uint8_t
    {
        SwordIdle,
        SwordRunForward,
        SwordRunBackward,
        SwordRunLeft,
        SwordRunRight,
        SwordAttack1,
        SwordAttack2,
        SwordAttack3,
        StaffIdle,
        StaffRunForward,
        StaffRunBackward,
        StaffRunLeft,
        StaffRunRight,
        StaffAttack1,
        StaffAttack2,
        StaffAttack3,
        HammerIdle,
        HammerRunForward,
        HammerRunBackward,
        HammerRunLeft,
        HammerRunRight,
        HammerAttack1,
        HammerAttack2,
        HammerAttack3,
        BowIdle,
        BowRunForward,
        BowRunBackward,
        BowRunLeft,
        BowRunRight,
        BowAttack1,
        BowAttack2,
        BowAttack3,
        CastFireball,
        CastShield,
        CastLightning,
        DashForward,
        DashBackward,
        DashLeft,
        DashRight,
        Sprint,
        JumpStanding,
        JumpRunning,
        Fall,
        Count,
        None = Count
    };
    constexpr size_t RecordedMotionCount = static_cast<size_t>(RecordedMotion::Count);

    RecordedMotion GetIdleMotion(WeaponId weapon);
    //! The direction is in the space of the character. It has no sprint.
    RecordedMotion GetRunMotion(WeaponId weapon, const AZ::Vector3& direction);
    //! Angle in radians that the legs have to turn to the left, so that the movement goes exactly into the direction.
    float GetRunTurn(const AZ::Vector3& direction);
    RecordedMotion GetAttackMotion(WeaponId weapon, uint32_t step);
    //! The direction in the space of the character only matters for a dash.
    RecordedMotion GetCastMotion(PowerId power, const AZ::Vector3& direction);

    //! Plays recorded movements over the pose that the animation graph left behind. Client only.
    class RecordedMotions
    {
    public:
        void Load();
        void Unload();

        bool Has(RecordedMotion motion) const;
        //! Whether a weapon has everything it needs. Without that it keeps the poses from WeaponPose.cpp.
        bool HasWeapon(WeaponId weapon) const;

        //! How long a movement takes when its hit happens after hitSeconds.
        float GetSeconds(RecordedMotion motion, float hitSeconds) const;

        //! How fast people moved in the recording of a run, meters per second.
        float GetRunSpeed(RecordedMotion motion) const;

        //! Starts a movement. The body gets there from whatever it does now, and keeps its momentum.
        void Play(RecordedMotion motion, float hitSeconds, float blendSeconds);
        //! Gives the legs a movement of their own, such as a run during an attack. None lets them follow the rest of the body.
        void PlayLegs(RecordedMotion motion, float hitSeconds, float blendSeconds);
        RecordedMotion GetPlaying() const;
        RecordedMotion GetPlayingLegs() const;
        //! A loop never finishes.
        bool IsFinished() const;
        bool IsLoop() const;

        struct Step
        {
            float m_deltaTime = 0.0f;
            float m_bodyRate = 1.0f; //!< Speed of the recording
            float m_legRate = 1.0f; //!< Speed of the recording for the legs, if they have their own
            float m_legAmount = 1.0f; //!< How much the legs follow the recording instead of the animation graph
            float m_legTurn = 0.0f; //!< Angle in radians that the legs turn to the left, while the chest keeps its direction
        };
        //! Moves the skeleton.
        void Update(EMotionFX::ActorInstance& actorInstance, const Step& step);

    private:
        using MotionAsset = AZ::Data::Asset<EMotionFX::Integration::MotionAsset>;

        struct JointPose
        {
            AZ::Vector3 m_position = AZ::Vector3::CreateZero();
            AZ::Quaternion m_rotation = AZ::Quaternion::CreateIdentity();
        };

        //! How far the body is from the recording after a change. This fades out like a damped spring.
        struct JointOffset
        {
            AZ::Vector3 m_position = AZ::Vector3::CreateZero();
            AZ::Vector3 m_velocity = AZ::Vector3::CreateZero();
            AZ::Vector3 m_rotation = AZ::Vector3::CreateZero(); //!< Axis times angle
            AZ::Vector3 m_spin = AZ::Vector3::CreateZero();
        };

        struct Track
        {
            RecordedMotion m_motion = RecordedMotion::None;
            float m_seconds = 0.0f; //!< Goes through the recording
            float m_hitSeconds = 0.0f;
        };

        float GetDuration(RecordedMotion motion) const;
        void Start(Track& track, RecordedMotion motion, float hitSeconds, float blendSeconds);
        //! What a track plays now, and where in that file.
        const EMotionFX::MotionData* GetRecording(const Track& track, float& seconds) const;
        void SmoothChanges(AZStd::vector<JointPose>& targets, float deltaTime);

        AZStd::array<MotionAsset, RecordedMotionCount> m_assets;
        AZStd::array<MotionAsset, RecordedMotionCount> m_afterAssets; //!< What follows the hit, if that is another file
        Track m_body;
        Track m_legs; //!< Without a motion, the legs belong to the body
        bool m_hasChanged = false;
        float m_blendSeconds = 0.2f;
        float m_offsetSeconds = 0.0f; //!< Since the last change
        float m_lastDeltaTime = 0.0f;
        AZStd::vector<JointPose> m_lastPose; //!< What the body did in the last frame
        AZStd::vector<JointPose> m_poseBefore; //!< And in the one before that
        AZStd::vector<JointOffset> m_offsets;
    };
}
