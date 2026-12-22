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
        Count,
        None = Count
    };
    constexpr size_t RecordedMotionCount = static_cast<size_t>(RecordedMotion::Count);

    RecordedMotion GetIdleMotion(WeaponId weapon);
    //! The direction is in the space of the character.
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

        //! Starts a movement from the pose that the character has now.
        void Play(RecordedMotion motion, float hitSeconds, float blendSeconds);
        RecordedMotion GetPlaying() const;
        bool IsFinished() const;

        //! Moves the skeleton. The amount of the legs goes from the animation graph to the recording, 0 to 1.
        void Update(EMotionFX::ActorInstance& actorInstance, float legAmount, float deltaTime);

    private:
        using MotionAsset = AZ::Data::Asset<EMotionFX::Integration::MotionAsset>;

        struct JointPose
        {
            AZ::Vector3 m_position = AZ::Vector3::CreateZero();
            AZ::Quaternion m_rotation = AZ::Quaternion::CreateIdentity();
        };

        //! What to play now, and where in that file.
        const EMotionFX::MotionData* GetRecording(float& seconds) const;

        AZStd::array<MotionAsset, RecordedMotionCount> m_assets;
        AZStd::array<MotionAsset, RecordedMotionCount> m_afterAssets; //!< What follows the hit, if that is another file
        RecordedMotion m_playing = RecordedMotion::None;
        float m_seconds = 0.0f; //!< Goes through the recording
        float m_playSeconds = 0.0f; //!< Since the start of this movement
        float m_hitSeconds = 0.0f;
        float m_blendSeconds = 0.0f;
        AZStd::vector<JointPose> m_lastPose; //!< What the recordings alone did in the last frame
        AZStd::vector<JointPose> m_startPose; //!< Where the movement started from
    };
}
