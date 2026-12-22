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
                { "humans/motions/hammer_run_forward.motion", 0.0f, 0.0f, 0.0f, true, 2.9f },
                { "humans/motions/hammer_run_backward.motion", 0.0f, 0.0f, 0.0f, true, 2.2f },
                { "humans/motions/hammer_run_left.motion", 0.0f, 0.0f, 0.0f, true, 4.0f },
                { "humans/motions/hammer_run_right.motion", 0.0f, 0.0f, 0.0f, true, 3.9f },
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
                { "humans/motions/cast_lightning.motion", 1.50f, 1.75f, 2.15f },
                { "humans/motions/dash_forward.motion", 0.12f, 0.26f, 0.85f },
                { "humans/motions/dash_backward.motion", 0.12f, 0.26f, 0.85f },
                { "humans/motions/dash_left.motion", 0.12f, 0.26f, 0.85f },
                { "humans/motions/dash_right.motion", 0.12f, 0.26f, 0.85f },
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

        float SmoothStep(float value)
        {
            const float clamped = AZ::GetClamp(value, 0.0f, 1.0f);
            return clamped * clamped * (3.0f - 2.0f * clamped);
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
        m_playing = RecordedMotion::None;
        m_lastPose.clear();
        m_startPose.clear();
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
        const float end = def.m_end > 0.0f ? def.m_end : m_assets[static_cast<size_t>(motion)]->m_emfxMotion->GetMotionData()->GetDuration();
        return hitSeconds + AZStd::max(end - (def.m_afterPath != nullptr ? def.m_afterStart : def.m_hit), 0.0f);
    }

    float RecordedMotions::GetRunSpeed(RecordedMotion motion) const
    {
        return motion == RecordedMotion::None ? 0.0f : GetRecordingDef(motion).m_speed;
    }

    void RecordedMotions::Play(RecordedMotion motion, float hitSeconds, float blendSeconds)
    {
        if (!Has(motion))
        {
            return;
        }
        // One run goes on in step with the last one
        const bool isRunning = m_seconds > 0.0f && GetRunSpeed(m_playing) > 0.0f && GetRunSpeed(motion) > 0.0f;
        const float step = isRunning ? m_seconds / m_assets[static_cast<size_t>(m_playing)]->m_emfxMotion->GetMotionData()->GetDuration() : 0.0f;
        m_playing = motion;
        m_playSeconds = 0.0f;
        m_seconds = (step - AZStd::floor(step)) * m_assets[static_cast<size_t>(motion)]->m_emfxMotion->GetMotionData()->GetDuration();
        m_hitSeconds = hitSeconds;
        m_blendSeconds = blendSeconds;
        m_startPose = m_lastPose;
    }

    RecordedMotion RecordedMotions::GetPlaying() const
    {
        return m_playing;
    }

    bool RecordedMotions::IsFinished() const
    {
        return m_playing == RecordedMotion::None ||
            (!GetRecordingDef(m_playing).m_isLoop && m_seconds >= GetSeconds(m_playing, m_hitSeconds));
    }

    const EMotionFX::MotionData* RecordedMotions::GetRecording(float& seconds) const
    {
        const RecordingDef& def = GetRecordingDef(m_playing);
        const EMotionFX::MotionData* data = m_assets[static_cast<size_t>(m_playing)]->m_emfxMotion->GetMotionData();
        if (def.m_isLoop)
        {
            seconds = AZStd::fmod(m_seconds, AZStd::max(data->GetDuration(), 0.01f));
            return data;
        }
        // The way to the hit takes as long as the game says, the rest plays as it was recorded
        if (m_seconds < m_hitSeconds)
        {
            seconds = AZ::Lerp(def.m_start, def.m_hit, m_seconds / m_hitSeconds);
            return data;
        }
        float start = def.m_hit;
        if (def.m_afterPath != nullptr)
        {
            data = m_afterAssets[static_cast<size_t>(m_playing)]->m_emfxMotion->GetMotionData();
            start = def.m_afterStart;
        }
        const float end = def.m_end > 0.0f ? AZStd::min(def.m_end, data->GetDuration()) : data->GetDuration();
        seconds = AZStd::min(start + m_seconds - m_hitSeconds, end);
        return data;
    }

    void RecordedMotions::Update(EMotionFX::ActorInstance& actorInstance, float legAmount, float deltaTime)
    {
        if (!Has(m_playing))
        {
            return;
        }
        m_seconds += deltaTime;
        m_playSeconds += deltaTime;

        // This module has its own copy of the animation library, so only use virtual functions and plain data of the motion
        const EMotionFX::Skeleton* skeleton = actorInstance.GetActor()->GetSkeleton();
        size_t hips = 0;
        size_t spine = 0;
        if (skeleton->FindNodeAndIndexByName("mixamorig:Hips", hips) == nullptr ||
            skeleton->FindNodeAndIndexByName("mixamorig:Spine", spine) == nullptr)
        {
            return;
        }

        const size_t root = skeleton->GetNode(hips)->GetParentIndex(); // None for a skeleton that starts with the hips

        EMotionFX::MotionDataSampleSettings settings;
        settings.m_actorInstance = &actorInstance;
        settings.m_retarget = true;
        const EMotionFX::MotionData* data = GetRecording(settings.m_sampleTime);
        EMotionFX::MotionDataSampleSettings startSettings = settings;
        startSettings.m_sampleTime = 0.0f;
        EMotionFX::MotionDataSampleSettings endSettings = settings;
        endSettings.m_sampleTime = data->GetDuration();

        EMotionFX::Pose& pose = *actorInstance.GetTransformData()->GetCurrentPose();
        const EMotionFX::Pose& bindPose = *actorInstance.GetTransformData()->GetBindPose();
        const size_t jointCount = skeleton->GetNumNodes();
        const float blend = m_blendSeconds > 0.0f ? SmoothStep(m_playSeconds / m_blendSeconds) : 1.0f;
        const bool hasStart = m_startPose.size() == jointCount;
        m_lastPose.resize(jointCount);

        enum class Part : uint8_t { None, Legs, Upper };
        AZStd::vector<Part> parts(jointCount, Part::None);
        for (size_t i = 0; i < actorInstance.GetNumEnabledNodes(); ++i)
        {
            // Parents always come before their children
            const size_t joint = actorInstance.GetEnabledNode(i);
            const size_t parent = skeleton->GetNode(joint)->GetParentIndex();
            const Part parentPart = parent < jointCount ? parts[parent] : Part::None;
            parts[joint] = joint == hips ? Part::Legs : joint == spine ? Part::Upper : parentPart;

            EMotionFX::Transform transform = pose.GetLocalSpaceTransform(joint);
            JointPose& recorded = m_lastPose[joint];
            if (parts[joint] == Part::None)
            {
                if (joint == root)
                {
                    // The walks of the mannequin move the root, which would drag the body away from the player
                    transform = bindPose.GetLocalSpaceTransform(joint);
                    pose.SetLocalSpaceTransform(joint, transform);
                }
                recorded = { transform.m_position, transform.m_rotation };
                continue;
            }

            const EMotionFX::Transform sample = data->SampleJointTransform(settings, joint);
            recorded = { sample.m_position, sample.m_rotation };
            if (joint == hips)
            {
                // The game moves the player, so only keep how the weight shifts around the place where the movement started
                constexpr float LongestShift = 0.35f;
                const AZ::Vector3 start = data->SampleJointTransform(startSettings, joint).m_position;
                const AZ::Vector3 travel = data->SampleJointTransform(endSettings, joint).m_position - start;
                const AZ::Vector3 rest = bindPose.GetLocalSpaceTransform(joint).m_position;
                AZ::Vector3 shift = sample.m_position - start;
                shift.SetZ(0.0f);
                const float length = shift.GetLength();
                if (AZ::Vector2(travel.GetX(), travel.GetY()).GetLength() > LongestShift)
                {
                    shift = AZ::Vector3::CreateZero(); // Runs and lunges
                }
                else if (length > LongestShift)
                {
                    shift *= LongestShift / length;
                }
                recorded.m_position = AZ::Vector3(rest.GetX() + shift.GetX(), rest.GetY() + shift.GetY(), sample.m_position.GetZ());
            }
            if (hasStart && blend < 1.0f)
            {
                recorded.m_position = m_startPose[joint].m_position.Lerp(recorded.m_position, blend);
                recorded.m_rotation = m_startPose[joint].m_rotation.Slerp(recorded.m_rotation, blend).GetNormalized();
            }

            const float amount = parts[joint] == Part::Upper ? 1.0f : legAmount;
            transform.m_position = transform.m_position.Lerp(recorded.m_position, amount);
            transform.m_rotation = transform.m_rotation.Slerp(recorded.m_rotation, amount).GetNormalized();
            pose.SetLocalSpaceTransform(joint, transform);
        }
    }
}
