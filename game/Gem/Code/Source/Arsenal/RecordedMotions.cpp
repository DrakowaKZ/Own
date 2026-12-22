/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Arsenal/RecordedMotions.h>

#include <AzCore/Asset/AssetManager.h>
#include <AzCore/Asset/AssetManagerBus.h>
#include <EMotionFX/Source/Actor.h>
#include <EMotionFX/Source/ActorInstance.h>
#include <EMotionFX/Source/Motion.h>
#include <EMotionFX/Source/MotionData/MotionData.h>
#include <EMotionFX/Source/Node.h>
#include <EMotionFX/Source/Pose.h>
#include <EMotionFX/Source/Skeleton.h>
#include <EMotionFX/Source/TransformData.h>

namespace MultiplayerSample
{
    namespace
    {
        //! The part of a recording that the game uses, in seconds of the recording.
        struct RecordingDef
        {
            const char* m_path;
            float m_start = 0.0f;
            float m_hit = 0.0f; //!< When the weapon hits or the power leaves the hand. A loop has none.
            float m_end = 0.0f; //!< 0 for the end of the file
            bool m_isLoop = false;
            float m_speed = 0.0f; //!< How fast people ran, meters per second
            const char* m_afterPath = nullptr; //!< File that follows the hit. The end is a time in this one then.
            float m_afterStart = 0.0f;
            bool m_isInAir = false; //!< The game lifts the player, so the hips have to stay where they are
        };

        const RecordingDef& GetRecordingDef(RecordedMotion motion)
        {
            // In the order of RecordedMotion
            static const RecordingDef s_recordings[] = {
                { "humans/motions/sword_idle.motion", 0.0f, 0.0f, 0.0f, true },
                { "humans/motions/sword_run_forward.motion", 0.0f, 0.0f, 0.0f, true, 4.8f },
                { "humans/motions/sword_run_backward.motion", 0.0f, 0.0f, 0.0f, true, 5.1f },
                { "humans/motions/sword_run_left.motion", 0.0f, 0.0f, 0.0f, true, 4.0f },
                { "humans/motions/sword_run_right.motion", 0.0f, 0.0f, 0.0f, true, 3.9f },
                { "humans/motions/sword_attack_1.motion", 0.38f, 0.62f, 1.15f },
                { "humans/motions/sword_attack_2.motion", 0.62f, 0.83f, 1.35f },
                { "humans/motions/sword_attack_3.motion", 0.42f, 0.73f, 1.40f },
                { "humans/motions/staff_idle.motion", 0.0f, 0.0f, 0.0f, true },
                { "humans/motions/staff_run_forward.motion", 0.0f, 0.0f, 0.0f, true, 4.5f },
                { "humans/motions/staff_run_backward.motion", 0.0f, 0.0f, 0.0f, true, 3.8f },
                { "humans/motions/staff_run_left.motion", 0.0f, 0.0f, 0.0f, true, 4.0f },
                { "humans/motions/staff_run_right.motion", 0.0f, 0.0f, 0.0f, true, 4.6f },
                { "humans/motions/staff_attack_1.motion", 0.58f, 0.80f, 1.45f },
                { "humans/motions/staff_attack_2.motion", 0.30f, 0.52f, 1.25f },
                { "humans/motions/staff_attack_3.motion", 0.70f, 1.12f, 1.90f },
                { "humans/motions/hammer_idle.motion", 0.0f, 0.0f, 0.0f, true },
                { "humans/motions/hammer_run_forward.motion", 0.0f, 0.0f, 0.0f, true, 4.5f },
                { "humans/motions/hammer_run_backward.motion", 0.0f, 0.0f, 0.0f, true, 3.8f },
                { "humans/motions/hammer_run_left.motion", 0.0f, 0.0f, 0.0f, true, 4.0f },
                { "humans/motions/hammer_run_right.motion", 0.0f, 0.0f, 0.0f, true, 4.6f },
                { "humans/motions/hammer_attack_1.motion", 0.50f, 0.90f, 1.60f },
                { "humans/motions/hammer_attack_2.motion", 0.65f, 1.02f, 1.75f },
                { "humans/motions/hammer_attack_3.motion", 0.40f, 0.93f, 1.60f },
                { "humans/motions/bow_idle.motion", 0.0f, 0.0f, 0.0f, true },
                { "humans/motions/bow_run_forward.motion", 0.0f, 0.0f, 0.0f, true, 4.2f },
                { "humans/motions/bow_run_backward.motion", 0.0f, 0.0f, 0.0f, true, 3.3f },
                { "humans/motions/bow_run_left.motion", 0.0f, 0.0f, 0.0f, true, 3.7f },
                { "humans/motions/bow_run_right.motion", 0.0f, 0.0f, 0.0f, true, 3.7f },
                { "humans/motions/bow_draw.motion", 0.55f, 1.00f, 0.70f, false, 0.0f, "humans/motions/bow_release.motion", 0.13f },
                { "humans/motions/bow_draw.motion", 0.55f, 1.00f, 0.70f, false, 0.0f, "humans/motions/bow_release.motion", 0.13f },
                { "humans/motions/bow_draw.motion", 0.38f, 1.00f, 0.70f, false, 0.0f, "humans/motions/bow_release.motion", 0.13f },
                { "humans/motions/cast_fireball.motion", 0.10f, 0.25f, 1.00f },
                { "humans/motions/cast_shield.motion", 0.30f, 0.47f, 1.05f },
                { "humans/motions/cast_lightning.motion", 1.60f, 1.75f, 2.15f },
                { "humans/motions/dash_forward.motion", 0.12f, 0.26f, 0.85f },
                { "humans/motions/dash_backward.motion", 0.12f, 0.26f, 0.85f },
                { "humans/motions/dash_left.motion", 0.12f, 0.26f, 0.85f },
                { "humans/motions/dash_right.motion", 0.12f, 0.26f, 0.85f },
                { "humans/motions/sprint.motion", 0.0f, 0.0f, 0.0f, true, 6.5f },
                { "humans/motions/jump_standing.motion", 0.14f, 0.48f, 0.80f, false, 0.0f, nullptr, 0.0f, true },
                { "humans/motions/jump_running.motion", 0.04f, 0.42f, 0.78f, false, 0.0f, nullptr, 0.0f, true },
                { "humans/motions/fall.motion", 0.0f, 0.0f, 0.0f, true, 0.0f, nullptr, 0.0f, true },
            };
            static_assert(AZStd::size(s_recordings) == RecordedMotionCount, "Every movement needs a recording");
            return s_recordings[static_cast<size_t>(motion)];
        }

        constexpr size_t RunDirectionCount = 4;

        //! In the order of the runs in RecordedMotion: forward, backward, left, right.
        size_t GetRunDirection(const AZ::Vector3& direction)
        {
            // Diagonals run forward or backward
            if (AZStd::abs(direction.GetX()) > AZStd::abs(direction.GetY()) * 1.3f)
            {
                return direction.GetX() < 0.0f ? 2 : 3;
            }
            return direction.GetY() < 0.0f ? 1 : 0;
        }

        AZ::Data::Asset<EMotionFX::Integration::MotionAsset> StartLoading(const char* path)
        {
            AZ::Data::AssetId assetId;
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(assetId, &AZ::Data::AssetCatalogRequestBus::Events::GetAssetIdByPath,
                path, azrtti_typeid<EMotionFX::Integration::MotionAsset>(), false);
            if (!assetId.IsValid())
            {
                return {};
            }
            return AZ::Data::AssetManager::Instance().GetAsset<EMotionFX::Integration::MotionAsset>(
                assetId, AZ::Data::AssetLoadBehavior::PreLoad);
        }

        bool IsLoaded(const AZ::Data::Asset<EMotionFX::Integration::MotionAsset>& asset)
        {
            return asset.IsReady() && asset->m_emfxMotion && asset->m_emfxMotion->GetMotionData() != nullptr;
        }

        RecordedMotion Offset(RecordedMotion first, size_t offset)
        {
            return static_cast<RecordedMotion>(static_cast<size_t>(first) + offset);
        }

        AZ::Vector3 ToRotationVector(const AZ::Quaternion& rotation)
        {
            return rotation.GetShortestEquivalent().ConvertToScaledAxisAngle();
        }

        AZ::Quaternion ToRotation(const AZ::Vector3& rotationVector)
        {
            return rotationVector.GetLengthSq() > 1.0e-10f ? AZ::Quaternion::CreateFromScaledAxisAngle(rotationVector)
                                                           : AZ::Quaternion::CreateIdentity();
        }

        AZ::Vector3 LimitLength(const AZ::Vector3& vector, float longest)
        {
            const float length = vector.GetLength();
            return length > longest ? vector * (longest / length) : vector;
        }

        //! The game moves the player, so only keep how the weight shifts around the place where the movement started.
        AZ::Vector3 GetHipsPosition(const EMotionFX::MotionData& data, EMotionFX::MotionDataSampleSettings settings, size_t hips,
            const AZ::Vector3& rest, bool isInAir)
        {
            if (isInAir)
            {
                return rest;
            }
            constexpr float LongestShift = 0.35f;
            const AZ::Vector3 now = data.SampleJointTransform(settings, hips).m_position;
            settings.m_sampleTime = 0.0f;
            const AZ::Vector3 start = data.SampleJointTransform(settings, hips).m_position;
            settings.m_sampleTime = data.GetDuration();
            const AZ::Vector3 travel = data.SampleJointTransform(settings, hips).m_position - start;
            AZ::Vector3 shift = AZ::Vector3::CreateZero();
            if (AZ::Vector2(travel.GetX(), travel.GetY()).GetLength() <= LongestShift) // Otherwise it runs or lunges
            {
                shift = LimitLength(AZ::Vector3(now.GetX() - start.GetX(), now.GetY() - start.GetY(), 0.0f), LongestShift);
            }
            return AZ::Vector3(rest.GetX() + shift.GetX(), rest.GetY() + shift.GetY(), now.GetZ());
        }
    }

    RecordedMotion GetIdleMotion(WeaponId weapon)
    {
        constexpr size_t MotionsPerWeapon = 1 + RunDirectionCount + AttackStepCount;
        return weapon == WeaponId::None ? RecordedMotion::None
                                        : Offset(RecordedMotion::SwordIdle, static_cast<size_t>(weapon) * MotionsPerWeapon);
    }

    RecordedMotion GetRunMotion(WeaponId weapon, const AZ::Vector3& direction)
    {
        return weapon == WeaponId::None ? RecordedMotion::None : Offset(GetIdleMotion(weapon), 1 + GetRunDirection(direction));
    }

    float GetRunTurn(const AZ::Vector3& direction)
    {
        const AZ::Vector3 recorded[RunDirectionCount] = {
            AZ::Vector3::CreateAxisY(), AZ::Vector3::CreateAxisY(-1.0f), AZ::Vector3::CreateAxisX(-1.0f), AZ::Vector3::CreateAxisX()
        };
        const AZ::Vector3& from = recorded[GetRunDirection(direction)];
        return AZStd::atan2(from.GetX() * direction.GetY() - from.GetY() * direction.GetX(), from.Dot(direction));
    }

    RecordedMotion GetAttackMotion(WeaponId weapon, uint32_t step)
    {
        return weapon == WeaponId::None ? RecordedMotion::None : Offset(GetIdleMotion(weapon), 1 + RunDirectionCount + step);
    }

    RecordedMotion GetCastMotion(PowerId power, const AZ::Vector3& direction)
    {
        switch (power)
        {
        case PowerId::Fireball:
            return RecordedMotion::CastFireball;
        case PowerId::Shield:
            return RecordedMotion::CastShield;
        case PowerId::LightningStrike:
            return RecordedMotion::CastLightning;
        case PowerId::Dash:
            if (AZStd::abs(direction.GetX()) > AZStd::abs(direction.GetY()))
            {
                return direction.GetX() > 0.0f ? RecordedMotion::DashRight : RecordedMotion::DashLeft;
            }
            return direction.GetY() < 0.0f ? RecordedMotion::DashBackward : RecordedMotion::DashForward;
        default:
            return RecordedMotion::None;
        }
    }

    void RecordedMotions::Load()
    {
        for (size_t i = 0; i < RecordedMotionCount; ++i)
        {
            const RecordingDef& def = GetRecordingDef(static_cast<RecordedMotion>(i));
            m_assets[i] = StartLoading(def.m_path);
            if (def.m_afterPath != nullptr)
            {
                m_afterAssets[i] = StartLoading(def.m_afterPath);
            }
        }
        // They load side by side, so wait only after all of them have started
        for (auto* assets : { &m_assets, &m_afterAssets })
        {
            for (MotionAsset& asset : *assets)
            {
                if (asset.GetId().IsValid())
                {
                    asset.BlockUntilLoadComplete();
                }
            }
        }
    }

    void RecordedMotions::Unload()
    {
        for (size_t i = 0; i < RecordedMotionCount; ++i)
        {
            m_assets[i].Release();
            m_afterAssets[i].Release();
        }
        m_body = {};
        m_legs = {};
        m_lastPose.clear();
        m_poseBefore.clear();
        m_offsets.clear();
    }

    bool RecordedMotions::Has(RecordedMotion motion) const
    {
        if (motion == RecordedMotion::None)
        {
            return false;
        }
        const size_t index = static_cast<size_t>(motion);
        return IsLoaded(m_assets[index]) && (GetRecordingDef(motion).m_afterPath == nullptr || IsLoaded(m_afterAssets[index]));
    }

    bool RecordedMotions::HasWeapon(WeaponId weapon) const
    {
        if (weapon == WeaponId::None)
        {
            return false;
        }
        bool hasAll = Has(GetIdleMotion(weapon));
        for (size_t direction = 0; direction < RunDirectionCount; ++direction)
        {
            hasAll = hasAll && Has(Offset(GetIdleMotion(weapon), 1 + direction));
        }
        for (uint32_t step = 0; step < AttackStepCount; ++step)
        {
            hasAll = hasAll && Has(GetAttackMotion(weapon, step));
        }
        return hasAll;
    }

    float RecordedMotions::GetSeconds(RecordedMotion motion, float hitSeconds) const
    {
        if (!Has(motion))
        {
            return 0.0f;
        }
        const RecordingDef& def = GetRecordingDef(motion);
        const float end = def.m_end > 0.0f ? def.m_end : GetDuration(motion);
        return hitSeconds + AZStd::max(end - (def.m_afterPath != nullptr ? def.m_afterStart : def.m_hit), 0.0f);
    }

    float RecordedMotions::GetRunSpeed(RecordedMotion motion) const
    {
        return motion == RecordedMotion::None ? 0.0f : GetRecordingDef(motion).m_speed;
    }

    float RecordedMotions::GetDuration(RecordedMotion motion) const
    {
        return AZStd::max(m_assets[static_cast<size_t>(motion)]->m_emfxMotion->GetMotionData()->GetDuration(), 0.01f);
    }

    void RecordedMotions::Start(Track& track, RecordedMotion motion, float hitSeconds, float blendSeconds)
    {
        float seconds = 0.0f;
        const RecordingDef& def = GetRecordingDef(motion);
        for (const Track* other : { &m_body, &m_legs })
        {
            if (other->m_motion == RecordedMotion::None)
            {
                continue;
            }
            if (def.m_speed > 0.0f && GetRunSpeed(other->m_motion) > 0.0f)
            {
                // One run goes on in step with the last one
                const float step = other->m_seconds / GetDuration(other->m_motion);
                seconds = (step - AZStd::floor(step)) * GetDuration(motion);
            }
            else if (other != &track && other->m_motion == motion)
            {
                seconds = other->m_seconds; // The movement only gets more or less of the body
            }
        }
        track = { motion, seconds, hitSeconds };
        m_blendSeconds = AZStd::max(blendSeconds, 0.05f);
        m_hasChanged = true;
    }

    void RecordedMotions::Play(RecordedMotion motion, float hitSeconds, float blendSeconds)
    {
        if (Has(motion))
        {
            Start(m_body, motion, hitSeconds, blendSeconds);
        }
    }

    void RecordedMotions::PlayLegs(RecordedMotion motion, float hitSeconds, float blendSeconds)
    {
        if (motion == m_legs.m_motion)
        {
            return;
        }
        if (motion == RecordedMotion::None)
        {
            m_legs = {};
            m_blendSeconds = AZStd::max(blendSeconds, 0.05f);
            m_hasChanged = true;
        }
        else if (Has(motion))
        {
            Start(m_legs, motion, hitSeconds, blendSeconds);
        }
    }

    RecordedMotion RecordedMotions::GetPlaying() const
    {
        return m_body.m_motion;
    }

    RecordedMotion RecordedMotions::GetPlayingLegs() const
    {
        return m_legs.m_motion;
    }

    bool RecordedMotions::IsLoop() const
    {
        return m_body.m_motion != RecordedMotion::None && GetRecordingDef(m_body.m_motion).m_isLoop;
    }

    bool RecordedMotions::IsFinished() const
    {
        return m_body.m_motion == RecordedMotion::None ||
            (!IsLoop() && m_body.m_seconds >= GetSeconds(m_body.m_motion, m_body.m_hitSeconds));
    }

    const EMotionFX::MotionData* RecordedMotions::GetRecording(const Track& track, float& seconds) const
    {
        const size_t index = static_cast<size_t>(track.m_motion);
        const RecordingDef& def = GetRecordingDef(track.m_motion);
        const EMotionFX::MotionData* data = m_assets[index]->m_emfxMotion->GetMotionData();
        if (def.m_isLoop)
        {
            seconds = AZStd::fmod(track.m_seconds, GetDuration(track.m_motion));
            return data;
        }
        // The way to the hit takes as long as the game says, the rest plays as it was recorded
        if (track.m_seconds < track.m_hitSeconds)
        {
            seconds = AZ::Lerp(def.m_start, def.m_hit, track.m_seconds / track.m_hitSeconds);
            return data;
        }
        float start = def.m_hit;
        if (def.m_afterPath != nullptr)
        {
            data = m_afterAssets[index]->m_emfxMotion->GetMotionData();
            start = def.m_afterStart;
        }
        const float end = def.m_end > 0.0f ? AZStd::min(def.m_end, data->GetDuration()) : data->GetDuration();
        seconds = AZStd::min(start + track.m_seconds - track.m_hitSeconds, end);
        return data;
    }

    void RecordedMotions::SmoothChanges(AZStd::vector<JointPose>& targets, float deltaTime)
    {
        const size_t jointCount = targets.size();
        if (m_lastPose.size() != jointCount || m_poseBefore.size() != jointCount)
        {
            // A new body has no momentum yet
            m_lastPose = targets;
            m_poseBefore = targets;
            m_offsets.assign(jointCount, JointOffset{});
            m_hasChanged = false;
            m_lastDeltaTime = deltaTime;
            return;
        }

        if (m_hasChanged)
        {
            m_hasChanged = false;
            m_offsetSeconds = 0.0f;
            // The new movement has its own speed, so only a part of the old one is left over
            constexpr float Momentum = 0.5f;
            constexpr float FastestSpin = 10.0f;
            constexpr float FastestMove = 1.5f;
            const float perSecond = m_lastDeltaTime > 0.001f ? Momentum / m_lastDeltaTime : 0.0f;
            for (size_t joint = 0; joint < jointCount; ++joint)
            {
                const JointPose& last = m_lastPose[joint];
                const JointPose& before = m_poseBefore[joint];
                JointOffset& offset = m_offsets[joint];
                offset.m_position = last.m_position - targets[joint].m_position;
                offset.m_velocity = LimitLength((last.m_position - before.m_position) * perSecond, FastestMove);
                offset.m_rotation = ToRotationVector(last.m_rotation * targets[joint].m_rotation.GetConjugate());
                offset.m_spin = LimitLength(ToRotationVector(last.m_rotation * before.m_rotation.GetConjugate()) * perSecond, FastestSpin);
            }
        }

        m_offsetSeconds += deltaTime;
        const float damping = 5.0f / m_blendSeconds;
        const float fade = AZStd::exp(-damping * m_offsetSeconds);
        m_poseBefore.swap(m_lastPose);
        m_lastDeltaTime = deltaTime;
        for (size_t joint = 0; joint < jointCount; ++joint)
        {
            JointPose& target = targets[joint];
            if (fade > 0.0005f)
            {
                const JointOffset& offset = m_offsets[joint];
                const auto getOffset = [&](const AZ::Vector3& start, const AZ::Vector3& speed)
                {
                    return (start + (speed + start * damping) * m_offsetSeconds) * fade;
                };
                target.m_position += getOffset(offset.m_position, offset.m_velocity);
                target.m_rotation = (ToRotation(getOffset(offset.m_rotation, offset.m_spin)) * target.m_rotation).GetNormalized();
            }
            m_lastPose[joint] = target;
        }
    }

    void RecordedMotions::Update(EMotionFX::ActorInstance& actorInstance, const Step& step)
    {
        if (!Has(m_body.m_motion))
        {
            return;
        }
        m_body.m_seconds += step.m_deltaTime * step.m_bodyRate;
        m_legs.m_seconds += step.m_deltaTime * step.m_legRate;
        const bool hasOwnLegs = m_legs.m_motion != RecordedMotion::None;
        const Track& legs = hasOwnLegs ? m_legs : m_body;

        // This module has its own copy of the animation library, so only use virtual functions and plain data of the motion
        const EMotionFX::Skeleton* skeleton = actorInstance.GetActor()->GetSkeleton();
        size_t hips = 0;
        constexpr size_t SpineCount = 3;
        size_t spine[SpineCount] = {};
        if (skeleton->FindNodeAndIndexByName("mixamorig:Hips", hips) == nullptr ||
            skeleton->FindNodeAndIndexByName("mixamorig:Spine", spine[0]) == nullptr ||
            skeleton->FindNodeAndIndexByName("mixamorig:Spine1", spine[1]) == nullptr ||
            skeleton->FindNodeAndIndexByName("mixamorig:Spine2", spine[2]) == nullptr)
        {
            return;
        }
        const size_t root = skeleton->GetNode(hips)->GetParentIndex(); // None for a skeleton that starts with the hips

        EMotionFX::MotionDataSampleSettings bodySettings;
        bodySettings.m_actorInstance = &actorInstance;
        bodySettings.m_retarget = true;
        EMotionFX::MotionDataSampleSettings legSettings = bodySettings;
        const EMotionFX::MotionData* bodyData = GetRecording(m_body, bodySettings.m_sampleTime);
        const EMotionFX::MotionData* legData = GetRecording(legs, legSettings.m_sampleTime);

        EMotionFX::Pose& pose = *actorInstance.GetTransformData()->GetCurrentPose();
        const EMotionFX::Pose& bindPose = *actorInstance.GetTransformData()->GetBindPose();
        const size_t jointCount = skeleton->GetNumNodes();
        AZ::Quaternion rootRotation = AZ::Quaternion::CreateIdentity();
        if (root < jointCount)
        {
            // The walks of the mannequin move the root, which would drag the body away from the player
            pose.SetLocalSpaceTransform(root, bindPose.GetLocalSpaceTransform(root));
            rootRotation = pose.GetModelSpaceTransform(root).m_rotation;
        }

        enum class Part : uint8_t { None, Legs, Upper };
        AZStd::vector<Part> parts(jointCount, Part::None);
        AZStd::vector<JointPose> targets(jointCount);
        for (size_t i = 0; i < jointCount; ++i)
        {
            const EMotionFX::Transform transform = pose.GetLocalSpaceTransform(i);
            targets[i] = { transform.m_position, transform.m_rotation };
        }

        for (size_t i = 0; i < actorInstance.GetNumEnabledNodes(); ++i)
        {
            // Parents always come before their children
            const size_t joint = actorInstance.GetEnabledNode(i);
            const size_t parent = skeleton->GetNode(joint)->GetParentIndex();
            const Part parentPart = parent < jointCount ? parts[parent] : Part::None;
            parts[joint] = joint == hips ? Part::Legs : joint == spine[0] ? Part::Upper : parentPart;
            JointPose& target = targets[joint];
            if (parts[joint] == Part::Upper)
            {
                const EMotionFX::Transform sample = bodyData->SampleJointTransform(bodySettings, joint);
                target = { sample.m_position, sample.m_rotation };
            }
            else if (parts[joint] == Part::Legs)
            {
                const EMotionFX::Transform sample = legData->SampleJointTransform(legSettings, joint);
                JointPose recorded = { sample.m_position, sample.m_rotation };
                if (joint == hips)
                {
                    recorded.m_position = GetHipsPosition(*legData, legSettings, joint, bindPose.GetLocalSpaceTransform(joint).m_position,
                        GetRecordingDef(legs.m_motion).m_isInAir);
                }
                target.m_position = target.m_position.Lerp(recorded.m_position, step.m_legAmount);
                target.m_rotation = target.m_rotation.Slerp(recorded.m_rotation, step.m_legAmount).GetNormalized();
            }
        }

        // The legs can look somewhere else than in the recording of the upper body. An archer for example stands sideways to the target,
        // but runs straight ahead. So the hips turn a bit, and the back does the rest. Then the weapon points to where it did in the recording.
        const AZ::Quaternion legHips =
            AZ::Quaternion::CreateRotationZ(step.m_legTurn) * rootRotation * targets[hips].m_rotation;
        const AZ::Quaternion recordedHips = rootRotation * bodyData->SampleJointTransform(bodySettings, hips).m_rotation;
        constexpr float LargestTwist = 1.9f;
        const AZ::Vector3 twist = LimitLength(ToRotationVector(recordedHips * legHips.GetConjugate()), LargestTwist);
        const float hipShare = 0.3f * (hasOwnLegs ? 1.0f : 1.0f - step.m_legAmount);
        const AZ::Quaternion newHips = AZ::Quaternion::CreateRotationZ(twist.GetZ() * hipShare) * legHips;
        AZ::Quaternion recorded = ToRotation(twist) * legHips;
        const AZ::Vector3 backTwist = ToRotationVector(recorded * newHips.GetConjugate());
        targets[hips].m_rotation = (rootRotation.GetConjugate() * newHips).GetNormalized();
        AZ::Quaternion parentRotation = newHips;
        for (size_t i = 0; i < SpineCount; ++i)
        {
            recorded = recorded * targets[spine[i]].m_rotation;
            const float missing = 1.0f - static_cast<float>(i + 1) / static_cast<float>(SpineCount);
            const AZ::Quaternion rotation = ToRotation(backTwist * -missing) * recorded;
            targets[spine[i]].m_rotation = (parentRotation.GetConjugate() * rotation).GetNormalized();
            parentRotation = rotation;
        }

        SmoothChanges(targets, step.m_deltaTime);
        for (size_t joint = 0; joint < jointCount; ++joint)
        {
            if (parts[joint] != Part::None)
            {
                EMotionFX::Transform transform = pose.GetLocalSpaceTransform(joint);
                transform.m_position = targets[joint].m_position;
                transform.m_rotation = targets[joint].m_rotation;
                pose.SetLocalSpaceTransform(joint, transform);
            }
        }
    }
}
