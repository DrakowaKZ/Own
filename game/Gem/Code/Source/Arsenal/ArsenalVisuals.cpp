/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Arsenal/ArsenalVisuals.h>

#include <Atom/RPI.Public/Scene.h>
#include <Atom/RPI.Reflect/Asset/AssetUtils.h>
#include <Atom/RPI.Reflect/Material/MaterialAsset.h>
#include <AzCore/std/string/string.h>
#include <EMotionFX/Source/Actor.h>
#include <EMotionFX/Source/ActorInstance.h>
#include <EMotionFX/Source/Node.h>
#include <EMotionFX/Source/Pose.h>
#include <EMotionFX/Source/Skeleton.h>
#include <EMotionFX/Source/TransformData.h>
#include <Integration/ActorComponentBus.h>

namespace MultiplayerSample
{
    AZ_CVAR(float, cl_WeaponsGlow, 4.0f, nullptr, AZ::ConsoleFunctorFlags::DontReplicate, "Brightness of the glowing parts of weapons in EV100. Applies to players that spawn after the change");

    namespace
    {
        constexpr const char* WeaponSolidMaterialPath = "materials/weapons/weapon.azmaterial";
        constexpr const char* WeaponGlowMaterialPath = "materials/powers/power_glow.azmaterial";

        //! Looks of the named materials in the models, see tools/make_weapons.py
        struct MaterialLook
        {
            const char* m_name;
            AZ::Color m_color;
            float m_metallic;
            float m_roughness;
        };

        const MaterialLook* FindLook(AZStd::string_view slotName)
        {
            // DarkSteel has to come before Steel, because names are only searched for
            static const MaterialLook s_looks[] = {
                { "DarkSteel", AZ::Color(0.10f, 0.11f, 0.15f, 1.0f), 1.0f, 0.42f },
                { "Steel", AZ::Color(0.72f, 0.76f, 0.82f, 1.0f), 1.0f, 0.25f },
                { "Gold", AZ::Color(0.95f, 0.66f, 0.22f, 1.0f), 1.0f, 0.30f },
                { "Wrap", AZ::Color(0.05f, 0.06f, 0.10f, 1.0f), 0.0f, 0.85f },
                { "Cloth", AZ::Color(0.55f, 0.03f, 0.05f, 1.0f), 0.0f, 0.90f },
                { "Wood", AZ::Color(0.16f, 0.05f, 0.04f, 1.0f), 0.0f, 0.45f },
            };
            for (const MaterialLook& look : s_looks)
            {
                if (slotName.contains(look.m_name))
                {
                    return &look;
                }
            }
            return nullptr;
        }

        AZ::Color GetGlowColor(PowerElement element)
        {
            switch (element)
            {
            case PowerElement::Arcane:
                return AZ::Color(1.0f, 0.35f, 0.90f, 1.0f);
            case PowerElement::Earth:
                return AZ::Color(1.0f, 0.45f, 0.08f, 1.0f);
            case PowerElement::Wind:
                return AZ::Color(0.25f, 1.0f, 0.80f, 1.0f);
            default:
                return AZ::Color(0.35f, 0.70f, 1.0f, 1.0f);
            }
        }

        AZ::Data::Asset<AZ::RPI::MaterialAsset> LoadMaterial(const char* path)
        {
            return AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::MaterialAsset>(path, AZ::RPI::AssetUtils::TraceLevel::Error);
        }

        //! The Mixamo skeleton of a player
        class ActorSkeleton final
            : public IPoseSkeleton
        {
        public:
            explicit ActorSkeleton(EMotionFX::ActorInstance& actorInstance)
                : m_pose(*actorInstance.GetTransformData()->GetCurrentPose())
            {
                static constexpr const char* JointNames[PoseJointCount] = {
                    "mixamorig:Hips", "mixamorig:Spine", "mixamorig:Spine1", "mixamorig:Spine2", "mixamorig:Neck", "mixamorig:Head",
                    "mixamorig:LeftArm", "mixamorig:LeftForeArm", "mixamorig:LeftHand",
                    "mixamorig:RightArm", "mixamorig:RightForeArm", "mixamorig:RightHand",
                    "mixamorig:LeftUpLeg", "mixamorig:LeftLeg", "mixamorig:LeftFoot",
                    "mixamorig:RightUpLeg", "mixamorig:RightLeg", "mixamorig:RightFoot",
                };
                static constexpr const char* FingerNames[FingerCount] = { "Index", "Middle", "Ring", "Pinky" };

                const EMotionFX::Skeleton* skeleton = actorInstance.GetActor()->GetSkeleton();
                m_isComplete = true;
                for (size_t i = 0; i < PoseJointCount; ++i)
                {
                    m_isComplete &= skeleton->FindNodeAndIndexByName(JointNames[i], m_joints[i]) != nullptr;
                }
                m_hasFingers = true;
                for (size_t hand = 0; hand < 2; ++hand)
                {
                    for (size_t finger = 0; finger < FingerCount; ++finger)
                    {
                        for (size_t joint = 0; joint < FingerJointCount; ++joint)
                        {
                            const AZStd::string name = AZStd::string::format(
                                "mixamorig:%sHand%s%zu", hand == 0 ? "Left" : "Right", FingerNames[finger], joint + 1);
                            m_hasFingers &= skeleton->FindNodeAndIndexByName(name, m_fingers[hand][finger][joint]) != nullptr;
                        }
                    }
                }
            }

            bool IsComplete() const
            {
                return m_isComplete;
            }

            AZ::Vector3 GetPosition(PoseJoint joint) const override
            {
                return m_pose.GetModelSpaceTransform(m_joints[static_cast<size_t>(joint)]).m_position;
            }

            AZ::Quaternion GetRotation(PoseJoint joint) const override
            {
                return m_pose.GetModelSpaceTransform(m_joints[static_cast<size_t>(joint)]).m_rotation;
            }

            AZ::Vector3 GetFingerPosition(bool left, size_t finger, size_t joint) const override
            {
                if (!m_hasFingers)
                {
                    return GetPosition(left ? PoseJoint::LeftHand : PoseJoint::RightHand);
                }
                return m_pose.GetModelSpaceTransform(m_fingers[left ? 0 : 1][finger][joint]).m_position;
            }

            void Move(PoseJoint joint, const AZ::Vector3& offset) override
            {
                const size_t node = m_joints[static_cast<size_t>(joint)];
                EMotionFX::Transform transform = m_pose.GetModelSpaceTransform(node);
                transform.m_position += offset;
                m_pose.SetModelSpaceTransform(node, transform);
            }

            void Rotate(PoseJoint joint, const AZ::Quaternion& rotation) override
            {
                RotateNode(m_joints[static_cast<size_t>(joint)], rotation);
            }

            void RotateFinger(bool left, size_t finger, size_t joint, const AZ::Quaternion& rotation) override
            {
                if (m_hasFingers)
                {
                    RotateNode(m_fingers[left ? 0 : 1][finger][joint], rotation);
                }
            }

        private:
            void RotateNode(size_t node, const AZ::Quaternion& rotation)
            {
                EMotionFX::Transform transform = m_pose.GetModelSpaceTransform(node);
                transform.m_rotation = (rotation * transform.m_rotation).GetNormalized();
                m_pose.SetModelSpaceTransform(node, transform);
            }

            EMotionFX::Pose& m_pose;
            size_t m_joints[PoseJointCount];
            size_t m_fingers[2][FingerCount][FingerJointCount];
            bool m_isComplete = false;
            bool m_hasFingers = false;
        };

        //! Where the player is drawn in the world
        AZ::Transform GetDrawnPlayer(const EMotionFX::ActorInstance& actorInstance, const ArsenalVisuals::Movement& movement)
        {
            AZ::Transform player = actorInstance.GetWorldSpaceTransform().ToAZTransform();
            player.SetTranslation(player.GetTranslation() + movement.m_offset);
            player.SetRotation((AZ::Quaternion::CreateRotationZ(movement.m_yawOffset) * player.GetRotation()).GetNormalized());
            return player;
        }

        //! Moves the finished pose to where the player is drawn, which is what it returns.
        AZ::Transform MoveBody(const EMotionFX::ActorInstance& actorInstance, ActorSkeleton& skeleton, const ArsenalVisuals::Movement& movement)
        {
            const AZ::Transform player = GetDrawnPlayer(actorInstance, movement);
            const AZ::Transform toDrawn = actorInstance.GetWorldSpaceTransform().ToAZTransform().GetInverse() * player;
            const AZ::Vector3 hips = skeleton.GetPosition(PoseJoint::Hips);
            skeleton.Move(PoseJoint::Hips, toDrawn.TransformPoint(hips) - hips);
            skeleton.Rotate(PoseJoint::Hips, toDrawn.GetRotation());
            return player;
        }
    }

    void ArsenalVisuals::Activate(AZ::EntityId playerId)
    {
        m_playerId = playerId;
        m_weapon = WeaponId::None;
        m_equipAmount = 0.0f;
        m_isAttacking = false;
        m_isCasting = false;
        m_effects.Activate(playerId);

        m_meshes = AZ::RPI::Scene::GetFeatureProcessorForEntity<AZ::Render::MeshFeatureProcessorInterface>(playerId);
        if (m_meshes != nullptr) // Nothing gets rendered on a headless server
        {
            LoadModels();
            m_recordings.Load();
        }
    }

    void ArsenalVisuals::Deactivate()
    {
        if (m_meshes != nullptr)
        {
            for (Model& model : m_models)
            {
                if (model.m_mesh.IsValid())
                {
                    m_meshes->ReleaseMesh(model.m_mesh);
                }
            }
            if (m_arrow.m_mesh.IsValid())
            {
                m_meshes->ReleaseMesh(m_arrow.m_mesh);
            }
        }
        m_meshes = nullptr;
        m_recordings.Unload();
        m_effects.Deactivate();
    }

    void ArsenalVisuals::LoadModels()
    {
        const auto solidAsset = LoadMaterial(WeaponSolidMaterialPath);
        const auto glowAsset = LoadMaterial(WeaponGlowMaterialPath);
        for (const WeaponDef& weapon : GetWeaponDefs())
        {
            m_models[static_cast<size_t>(weapon.m_id)] = LoadModel(weapon.m_modelPath, weapon.m_element, solidAsset, glowAsset);
        }
        m_arrow = LoadModel("weapons/arrow", GetWeaponDef(WeaponId::Bow).m_element, solidAsset, glowAsset);
    }

    ArsenalVisuals::Model ArsenalVisuals::LoadModel(const char* path, PowerElement element,
        const AZ::Data::Asset<AZ::RPI::MaterialAsset>& solidAsset, const AZ::Data::Asset<AZ::RPI::MaterialAsset>& glowAsset)
    {
        Model model;
        // Older engine versions leave the source extension out of the product name
        AZ::Data::Asset<AZ::RPI::ModelAsset> asset;
        for (const char* extension : { ".glb.azmodel", ".azmodel" })
        {
            if (!asset.IsReady())
            {
                asset = AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::ModelAsset>(
                    (AZStd::string(path) + extension).c_str(), AZ::RPI::AssetUtils::TraceLevel::None);
            }
        }
        if (!asset.IsReady())
        {
            AZ_Error("Arsenal", false, "Could not load the weapon model %s", path);
            return model;
        }

        AZ::Render::CustomMaterialMap materials;
        for (const auto& [slotId, slot] : asset->GetMaterialSlots())
        {
            const MaterialLook* look = FindLook(slot.m_displayName.GetStringView());
            const auto& materialAsset = look != nullptr ? solidAsset : glowAsset;
            AZ::Data::Instance<AZ::RPI::Material> material =
                materialAsset.IsReady() ? AZ::RPI::Material::Create(materialAsset) : AZ::Data::Instance<AZ::RPI::Material>();
            if (!material)
            {
                continue; // The model has a plain material of its own
            }

            const AZ::Color color = look != nullptr ? look->m_color : GetGlowColor(element);
            material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("baseColor.color")), color);
            if (look != nullptr)
            {
                material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("metallic.factor")), look->m_metallic);
                material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("roughness.factor")), look->m_roughness);
            }
            else
            {
                const float glow = cl_WeaponsGlow;
                material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("emissive.color")), color);
                material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("emissive.intensity")), glow);
            }
            material->Compile();
            materials[AZ::Render::CustomMaterialId(AZ::Render::DefaultCustomMaterialLodIndex, slotId)] = { material, {} };
        }

        AZ::Render::MeshHandleDescriptor descriptor(asset, materials);
        descriptor.m_isRayTracingEnabled = false;
        model.m_mesh = m_meshes->AcquireMesh(descriptor);
        m_meshes->SetVisible(model.m_mesh, false);

        // The files have Y up. Depending on its settings, the asset pipeline turns that to Z or leaves it.
        const AZ::Vector3 size = asset->GetAabb().GetExtents();
        model.m_rotation = size.GetY() > size.GetZ() ? AZ::Quaternion::CreateRotationX(AZ::Constants::HalfPi) : AZ::Quaternion::CreateIdentity();
        return model;
    }

    PowerEffects& ArsenalVisuals::GetEffects()
    {
        return m_effects;
    }

    void ArsenalVisuals::StartAttack(WeaponId weapon, uint32_t step)
    {
        ShowWeapon(weapon);
        m_isAttacking = true;
        m_attackStep = step;
        m_attackSeconds = 0.0f;
        m_attackStart = m_lastPose;
        m_hitStopSeconds = 0.0f;
        m_hadHitStop = false;
        m_equipAmount = 1.0f;
        m_equipSeconds = EquipSeconds;
        m_isCasting = false;
        if (m_recordings.HasWeapon(weapon))
        {
            m_recordings.Play(GetAttackMotion(weapon, step), GetWeaponDef(weapon).m_attacks[step].m_hitSeconds, 0.16f);
        }
    }

    void ArsenalVisuals::StartCast(PowerId power, const AZ::Vector3& direction)
    {
        m_isCasting = true;
        m_castPower = power;
        m_castSeconds = 0.0f;
        m_castDirection = AZ::Vector3(direction.GetX(), direction.GetY(), 0.0f).GetNormalizedSafe();
    }

    void ArsenalVisuals::OnWeaponHit()
    {
        if (!m_isAttacking || m_weapon == WeaponId::None)
        {
            return;
        }
        const AttackDef& attack = GetWeaponDef(m_weapon).m_attacks[m_attackStep];
        // The word from the server can be late. A stop long after the hit would only look like a hitch.
        constexpr float LateSeconds = 0.12f;
        if (attack.m_hit.m_kind != PowerKind::Projectile && !m_hadHitStop && m_attackSeconds >= attack.m_hitSeconds &&
            m_attackSeconds < attack.m_hitSeconds + LateSeconds)
        {
            m_hitStopSeconds = m_weapon == WeaponId::Hammer ? 0.06f : 0.035f;
            m_hadHitStop = true;
        }
    }

    float ArsenalVisuals::GetMoveScale() const
    {
        if (!m_isAttacking || m_weapon == WeaponId::None)
        {
            return 1.0f;
        }
        const WeaponDef& weapon = GetWeaponDef(m_weapon);
        return m_attackSeconds < weapon.m_attacks[m_attackStep].m_seconds ? weapon.m_moveScale : 1.0f;
    }

    void ArsenalVisuals::ShowWeapon(WeaponId weapon)
    {
        if (weapon == m_weapon || m_meshes == nullptr)
        {
            return;
        }

        // The new weapon shows up once it is in the hand
        HideWeapon();
        const WeaponId lastWeapon = m_weapon;
        m_weapon = weapon;
        m_isAttacking = false;
        m_equipAmount = 0.0f;
        m_equipSeconds = 0.0f;
        // The arm goes on from the last weapon, unless the new one is for the other hand
        const bool isSameHand = lastWeapon != WeaponId::None && (lastWeapon == WeaponId::Bow) == (weapon == WeaponId::Bow);
        if (weapon != WeaponId::None && !isSameHand)
        {
            m_lastPose = GetEquipPose(weapon, 0.0f, GetCarryPose(weapon, m_runAmount, m_idleSeconds));
        }
    }

    void ArsenalVisuals::HideWeapon()
    {
        if (m_weapon != WeaponId::None && m_models[static_cast<size_t>(m_weapon)].m_mesh.IsValid())
        {
            m_meshes->SetVisible(m_models[static_cast<size_t>(m_weapon)].m_mesh, false);
        }
        if (m_arrow.m_mesh.IsValid())
        {
            m_meshes->SetVisible(m_arrow.m_mesh, false);
        }
    }

    void ArsenalVisuals::Update(WeaponId weapon, const Movement& movement, float deltaTime)
    {
        if (m_meshes == nullptr)
        {
            return;
        }

        m_effects.Tick(deltaTime);
        const float follow = AZ::GetClamp(deltaTime * 10.0f, 0.0f, 1.0f);
        m_runAmount += (AZ::GetClamp(movement.m_runAmount, 0.0f, 1.0f) - m_runAmount) * follow;
        m_groundAmount += ((movement.m_isOnGround ? 1.0f : 0.0f) - m_groundAmount) * follow;
        m_idleSeconds += deltaTime;
        m_castSeconds += deltaTime;
        const bool isRecorded = m_recordings.HasWeapon(weapon);
        // Update() of the recordings knows when a recorded power is over
        m_isCasting = m_isCasting && (isRecorded || m_castSeconds < GetCastSeconds(m_castPower));
        ShowWeapon(weapon);

        EMotionFX::ActorInstance* actorInstance = nullptr;
        EMotionFX::Integration::ActorComponentRequestBus::EventResult(
            actorInstance, m_playerId, &EMotionFX::Integration::ActorComponentRequestBus::Events::GetActorInstance);
        if (actorInstance == nullptr)
        {
            return;
        }
        // The player may have moved since the animations ran
        actorInstance->UpdateWorldTransform();
        ActorSkeleton skeleton(*actorInstance);
        if (!skeleton.IsComplete())
        {
            AZ_WarningOnce("Arsenal", false, "The player's skeleton has no Mixamo joints, so it can't hold weapons");
            return;
        }

        if (m_weapon == WeaponId::None)
        {
            MoveBody(*actorInstance, skeleton, movement);
            actorInstance->UpdateSkinningMatrices();
            return;
        }

        const float lastAttackSeconds = m_attackSeconds;
        if (isRecorded)
        {
            if (movement.m_isDying)
            {
                HideWeapon();
                MoveBody(*actorInstance, skeleton, movement);
                actorInstance->UpdateSkinningMatrices();
                return;
            }
            const WeaponPose recorded = UpdateRecording(*actorInstance, movement, deltaTime);
            const AZ::Vector3 center = (skeleton.GetPosition(PoseJoint::LeftArm) + skeleton.GetPosition(PoseJoint::RightArm)) * 0.5f;
            const AZ::Vector3 grip = center + recorded.m_grip;
            const AZ::Transform player = MoveBody(*actorInstance, skeleton, movement);
            actorInstance->UpdateSkinningMatrices();
            DrawWeapon(player, grip, recorded, deltaTime);
            if (m_weapon == WeaponId::Bow)
            {
                DrawBow(player, grip, recorded);
            }
            else
            {
                DrawRecordedSwing(player, grip, recorded, lastAttackSeconds);
            }
            return;
        }

        const WeaponPose carry = GetCarryPose(m_weapon, m_runAmount, m_idleSeconds);
        WeaponPose pose = carry;
        if (m_isAttacking)
        {
            constexpr float HitStopSpeed = 0.08f;
            m_attackSeconds += deltaTime * (m_hitStopSeconds > 0.0f ? HitStopSpeed : 1.0f);
            m_hitStopSeconds -= deltaTime;
            pose = GetAttackPose(m_weapon, m_attackStep, m_attackSeconds, m_attackStart, carry);
            m_isAttacking = m_attackSeconds < GetAttackPoseSeconds(m_weapon, m_attackStep);
        }
        else if (m_equipSeconds < EquipSeconds)
        {
            m_equipSeconds += deltaTime;
            pose = WeaponPose::Blend(m_lastPose, GetEquipPose(m_weapon, m_equipSeconds, carry), AZ::GetClamp(deltaTime * 25.0f, 0.0f, 1.0f));
        }
        else
        {
            pose = WeaponPose::Blend(m_lastPose, carry, AZ::GetClamp(deltaTime * 12.0f, 0.0f, 1.0f));
        }
        m_lastPose = pose;

        const AZ::Transform player = GetDrawnPlayer(*actorInstance, movement);
        // The animation has the legs while the player runs or jumps
        const float standing = m_groundAmount * (1.0f - AZ::GetClamp(m_runAmount * 4.0f, 0.0f, 1.0f));
        if (m_isCasting && m_castPower != PowerId::Dash)
        {
            AddCastPose(pose, m_weapon, m_castPower, m_castSeconds, AZ::Vector3::CreateZero());
        }
        pose.m_stance *= standing;
        pose.m_hipTwist *= 0.4f + 0.6f * standing;
        pose.m_hips = AZ::Vector3(0.0f, 0.0f, pose.m_hips.GetZ() * 0.4f).Lerp(pose.m_hips, standing);
        if (m_isCasting && m_castPower == PowerId::Dash)
        {
            AddCastPose(pose, m_weapon, m_castPower, m_castSeconds, player.GetRotation().GetInverseFast().TransformVector(m_castDirection));
        }
        if (m_weapon == WeaponId::Bow)
        {
            // Aim up and down as far as the bow is raised
            pose.Pitch(movement.m_aimPitch * pose.m_stringHold);
            pose.m_lean -= movement.m_aimPitch * pose.m_stringHold * 0.4f;
        }

        if (movement.m_isDying)
        {
            // The falling body lets go of the weapon
            HideWeapon();
            MoveBody(*actorInstance, skeleton, movement);
            actorInstance->UpdateSkinningMatrices();
            return;
        }

        const AZ::Vector3 grip = ApplyWeaponPose(skeleton, m_weapon, pose);
        MoveBody(*actorInstance, skeleton, movement);
        actorInstance->UpdateSkinningMatrices();
        const AZ::Vector3 lastCenter = m_lastCenter;
        m_lastCenter = player.TransformPoint(grip - pose.m_grip);

        DrawWeapon(player, grip, pose, deltaTime);
        if (m_weapon == WeaponId::Bow)
        {
            DrawBow(player, grip, pose);
        }
        else if (m_isAttacking)
        {
            DrawSwing(player, grip, pose, carry, lastAttackSeconds, lastCenter);
        }
    }

    void ArsenalVisuals::DrawWeapon(const AZ::Transform& player, const AZ::Vector3& grip, const WeaponPose& pose, float deltaTime)
    {
        const Model& model = m_models[static_cast<size_t>(m_weapon)];
        if (model.m_mesh.IsValid())
        {
            // A new weapon grows into the hand
            m_equipAmount = AZStd::min(m_equipAmount + deltaTime * 6.0f, 1.0f);
            const AZ::Vector3 scale(AZStd::max(m_equipAmount, 0.05f));
            const AZ::Transform inHand = AZ::Transform::CreateFromQuaternionAndTranslation(pose.m_rotation * model.m_rotation, grip);
            m_meshes->SetVisible(model.m_mesh, true);
            m_meshes->SetTransform(model.m_mesh, player * inHand, scale);
        }
    }

    RecordedMotion ArsenalVisuals::GetBaseMotion(const Movement& movement, const AZ::Vector3& velocity, float deltaTime)
    {
        const float speed = velocity.GetLength();
        if (!movement.m_isInAir)
        {
            m_airSeconds = 0.0f;
            m_airMotion = RecordedMotion::None;
        }
        else if (m_recordings.Has(RecordedMotion::JumpStanding) && m_recordings.Has(RecordedMotion::JumpRunning) &&
            m_recordings.Has(RecordedMotion::Fall))
        {
            // Steps and slopes lift the feet for a moment, too. That is no fall yet.
            constexpr float StepSeconds = 0.2f;
            constexpr float JumpMotionSeconds = 0.9f;
            constexpr float JumpSpeed = 1.5f;
            m_airSeconds += deltaTime;
            if (m_airMotion == RecordedMotion::None && movement.m_verticalSpeed > JumpSpeed)
            {
                m_airMotion = speed > 1.0f ? RecordedMotion::JumpRunning : RecordedMotion::JumpStanding;
                m_airSeconds = 0.0f;
            }
            else if (m_airSeconds > (m_airMotion == RecordedMotion::None ? StepSeconds : JumpMotionSeconds))
            {
                m_airMotion = RecordedMotion::Fall;
            }
            if (m_airMotion != RecordedMotion::None)
            {
                return m_airMotion;
            }
        }

        if (movement.m_isCrouching)
        {
            return GetIdleMotion(m_weapon);
        }
        const RecordedMotion lastLegs =
            m_recordings.GetPlayingLegs() != RecordedMotion::None ? m_recordings.GetPlayingLegs() : m_recordings.GetPlaying();
        if (speed < (m_recordings.GetRunSpeed(lastLegs) > 0.0f ? 0.4f : 0.7f))
        {
            return GetIdleMotion(m_weapon);
        }
        const bool isForward = velocity.GetY() > AZStd::abs(velocity.GetX()) * 0.7f;
        if (isForward && speed > (lastLegs == RecordedMotion::Sprint ? 5.0f : 5.4f) && m_recordings.Has(RecordedMotion::Sprint))
        {
            return RecordedMotion::Sprint;
        }
        return GetRunMotion(m_weapon, velocity);
    }

    bool ArsenalVisuals::CanLeaveAction() const
    {
        if (m_isAttacking)
        {
            return m_attackSeconds >= GetWeaponDef(m_weapon).m_attacks[m_attackStep].m_seconds;
        }
        return m_castSeconds >= (m_castPower == PowerId::Dash ? 0.30f : 0.42f);
    }

    AZ::Vector3 ArsenalVisuals::GetLean(const AZ::Transform& player, const AZ::Vector3& velocity, float deltaTime)
    {
        const AZ::Vector3 front = player.GetBasisY();
        const float heading = AZStd::atan2(-front.GetX(), front.GetY());
        const float turn = AZStd::atan2(sinf(heading - m_lastHeading), cosf(heading - m_lastHeading));
        m_lastHeading = heading;
        const float turnSpeed = deltaTime > 0.001f ? AZ::GetClamp(turn / deltaTime, -6.0f, 6.0f) : 0.0f;

        const AZ::Vector3 change = velocity - m_smoothVelocity;
        m_smoothVelocity += change * AZ::GetClamp(deltaTime * 7.0f, 0.0f, 1.0f);
        // The body leans to where the force pushes it, or it would fall over
        const AZ::Vector3 inTurn(-turnSpeed * velocity.GetY(), turnSpeed * velocity.GetX(), 0.0f);
        const AZ::Vector3 force = change * 0.028f + inTurn * 0.006f;
        AZ::Vector3 wanted(-force.GetY(), force.GetX(), 0.0f);
        constexpr float LargestLean = 0.14f;
        const float length = wanted.GetLength();
        wanted *= length > LargestLean ? LargestLean / length : 1.0f;
        m_lean += (wanted - m_lean) * AZ::GetClamp(deltaTime * 9.0f, 0.0f, 1.0f);
        return m_lean;
    }

    WeaponPose ArsenalVisuals::UpdateRecording(EMotionFX::ActorInstance& actorInstance, const Movement& movement, float deltaTime)
    {
        const AZ::Transform player = actorInstance.GetWorldSpaceTransform().ToAZTransform();
        if (m_isCasting && m_castSeconds <= deltaTime)
        {
            const AZ::Vector3 direction = player.GetRotation().GetInverseFast().TransformVector(m_castDirection);
            constexpr float CastHitSeconds = 0.12f;
            const RecordedMotion cast = GetCastMotion(m_castPower, direction);
            m_isCasting = m_recordings.Has(cast);
            // A power interrupts an attack only for the eye
            m_isAttacking = m_isAttacking && !m_isCasting;
            m_recordings.Play(cast, CastHitSeconds, 0.14f);
        }

        const bool isDashing = m_isCasting && m_castPower == PowerId::Dash;
        // An attack slows the player down
        const AZ::Vector3 velocity = isDashing && !CanLeaveAction() ? AZ::Vector3::CreateZero() : movement.m_velocity * GetMoveScale();
        const RecordedMotion idle = GetIdleMotion(m_weapon);
        const RecordedMotion base = GetBaseMotion(movement, velocity, deltaTime);
        constexpr float JumpRiseSeconds = 0.40f;
        const bool isJump = base == RecordedMotion::JumpRunning || base == RecordedMotion::JumpStanding;
        const float baseHitSeconds = isJump ? JumpRiseSeconds : 0.0f;

        // Nobody stands still to the end of a movement when they want to go on. And a loop is never an attack.
        if ((m_isAttacking || m_isCasting) &&
            (m_recordings.IsFinished() || m_recordings.IsLoop() || (base != idle && CanLeaveAction())))
        {
            m_isAttacking = false;
            m_isCasting = false;
        }
        if (m_isAttacking || m_isCasting)
        {
            // The legs keep running or jumping. Standing people and a dash use the whole body.
            const bool isWholeBody = base == idle || (m_isCasting && m_castPower == PowerId::Dash);
            m_recordings.PlayLegs(isWholeBody ? RecordedMotion::None : base, baseHitSeconds, 0.22f);
        }
        else
        {
            const bool wasActing = !m_recordings.IsLoop() && m_recordings.GetPlaying() != base;
            if (m_recordings.GetPlaying() != base)
            {
                m_recordings.Play(base, baseHitSeconds, isJump ? 0.14f : wasActing ? 0.32f : 0.24f);
            }
            m_recordings.PlayLegs(RecordedMotion::None, 0.0f, 0.24f);
        }

        RecordedMotions::Step step;
        step.m_deltaTime = deltaTime;
        if (m_isAttacking)
        {
            constexpr float HitStopSpeed = 0.15f;
            step.m_bodyRate = m_hitStopSeconds > 0.0f ? HitStopSpeed : 1.0f;
            m_hitStopSeconds -= deltaTime;
            m_attackSeconds += deltaTime * step.m_bodyRate;
        }
        const auto getRunRate = [&](RecordedMotion motion, float otherwise)
        {
            // The feet keep up with the ground
            const float recordedSpeed = m_recordings.GetRunSpeed(motion);
            return recordedSpeed > 0.0f ? AZ::GetClamp(velocity.GetLength() / recordedSpeed, 0.5f, 1.5f) : otherwise;
        };
        step.m_bodyRate = getRunRate(m_recordings.GetPlaying(), step.m_bodyRate);
        step.m_legRate = getRunRate(m_recordings.GetPlayingLegs(), 1.0f);

        // Only crouching is left to the animation graph, and jumping if there is no recording of it
        const float follow = AZ::GetClamp(deltaTime * 12.0f, 0.0f, 1.0f);
        const bool hasLegs = !movement.m_isCrouching && (!movement.m_isInAir || m_recordings.Has(RecordedMotion::Fall));
        m_legAmount += ((isDashing || hasLegs ? 1.0f : 0.0f) - m_legAmount) * follow;
        step.m_legAmount = m_legAmount;
        // Diagonal runs turn the legs, while the chest keeps looking ahead
        const bool isRunning = m_recordings.GetRunSpeed(base) > 0.0f;
        const float runTurn = !isRunning ? 0.0f
            : base == RecordedMotion::Sprint ? AZStd::atan2(-velocity.GetX(), velocity.GetY())
                                             : GetRunTurn(velocity);
        m_runTurn += (runTurn - m_runTurn) * follow;
        step.m_legTurn = m_runTurn;
        m_recordings.Update(actorInstance, step);

        ActorSkeleton skeleton(actorInstance);
        const AZ::Vector3 lean = GetLean(player, movement.m_isInAir || isDashing ? AZ::Vector3::CreateZero() : velocity, deltaTime);
        if (lean.GetLength() > 0.002f)
        {
            // Around the feet
            const AZ::Quaternion rotation = AZ::Quaternion::CreateFromScaledAxisAngle(lean);
            const AZ::Vector3 hips = skeleton.GetPosition(PoseJoint::Hips);
            skeleton.Move(PoseJoint::Hips, rotation.TransformVector(hips) - hips);
            skeleton.Rotate(PoseJoint::Hips, rotation);
        }

        const float hitSeconds = GetWeaponDef(m_weapon).m_attacks[m_attackStep].m_hitSeconds;
        const bool isShooting = m_weapon == WeaponId::Bow && m_isAttacking;
        const bool isDrawing = isShooting && m_attackSeconds < hitSeconds;
        m_aimAmount += ((isShooting && m_attackSeconds < hitSeconds + 0.2f ? 1.0f : 0.0f) - m_aimAmount) * follow;
        if (m_aimAmount > 0.01f)
        {
            // Aim up and down with the back
            const AZ::Quaternion third = AZ::Quaternion::CreateRotationX(movement.m_aimPitch * m_aimAmount / 3.0f);
            skeleton.Rotate(PoseJoint::Spine, third);
            skeleton.Rotate(PoseJoint::Spine1, third);
            skeleton.Rotate(PoseJoint::Spine2, third);
        }
        return ReadWeaponPose(skeleton, m_weapon, isDrawing);
    }

    void ArsenalVisuals::DrawRecordedSwing(
        const AZ::Transform& player, const AZ::Vector3& grip, const WeaponPose& pose, float fromSeconds)
    {
        const WeaponDef& weapon = GetWeaponDef(m_weapon);
        const AZ::Vector3 worldGrip = player.TransformPoint(grip);
        const AZ::Vector3 worldTip = player.TransformVector(pose.GetTipDirection());
        const AZ::Vector3 lastGrip = m_lastGrip;
        const AZ::Vector3 lastTip = m_lastTip;
        m_lastGrip = worldGrip;
        m_lastTip = worldTip;

        const AttackDef& attack = weapon.m_attacks[m_attackStep];
        if (!m_isAttacking || attack.m_hit.m_kind == PowerKind::Projectile || m_attackSeconds < attack.m_hitSeconds - 0.09f ||
            fromSeconds > attack.m_hitSeconds + 0.13f || worldTip.Dot(lastTip) < -0.9f)
        {
            return;
        }

        // Go around in small steps, because a fast swing turns far within one frame
        const float innerLength = weapon.m_length * (m_weapon == WeaponId::Sword ? 0.25f : 0.60f);
        constexpr int Steps = 8;
        for (int i = 0; i < Steps; ++i)
        {
            const auto at = [&](int step, float length)
            {
                const float amount = static_cast<float>(step) / static_cast<float>(Steps);
                return lastGrip.Lerp(worldGrip, amount) + lastTip.Slerp(worldTip, amount) * length;
            };
            m_effects.PlaySwing(weapon.m_element, at(i, innerLength), at(i, weapon.m_length), at(i + 1, innerLength), at(i + 1, weapon.m_length));
        }
    }

    void ArsenalVisuals::DrawBow(const AZ::Transform& player, const AZ::Vector3& grip, const WeaponPose& pose)
    {
        // The string follows the hand until it lets go
        const bool isDrawing = m_isAttacking && pose.m_stringHold > 0.9f &&
            m_attackSeconds < GetWeaponDef(WeaponId::Bow).m_attacks[m_attackStep].m_hitSeconds;
        const AZ::Vector3 forward = pose.GetEdgeDirection();
        const AZ::Vector3 nock = isDrawing ? grip + pose.GetNock() : grip - forward * BowStringDistance;
        const AZ::Vector3 limb = pose.GetTipDirection() * GetWeaponDef(WeaponId::Bow).m_length;
        for (const float side : { 1.0f, -1.0f })
        {
            const AZ::Vector3 limbTip = grip - forward * BowStringDistance + limb * side;
            m_effects.PlayLine(PowerElement::Wind, player.TransformPoint(limbTip), player.TransformPoint(nock), 0.007f);
        }

        if (m_arrow.m_mesh.IsValid())
        {
            m_meshes->SetVisible(m_arrow.m_mesh, isDrawing);
            if (isDrawing)
            {
                const AZ::Quaternion toFront = AZ::Quaternion::CreateShortestArc(AZ::Vector3::CreateAxisZ(), forward);
                const AZ::Transform onString = AZ::Transform::CreateFromQuaternionAndTranslation(toFront * m_arrow.m_rotation, nock);
                m_meshes->SetTransform(m_arrow.m_mesh, player * onString);
            }
        }
    }

    void ArsenalVisuals::DrawSwing(
        const AZ::Transform& player, const AZ::Vector3& grip, const WeaponPose& pose, const WeaponPose& carry, float fromSeconds,
        const AZ::Vector3& fromCenter)
    {
        const WeaponDef& weapon = GetWeaponDef(m_weapon);
        const AttackDef& attack = weapon.m_attacks[m_attackStep];
        if (attack.m_hit.m_kind == PowerKind::Projectile)
        {
            return;
        }

        const float swingStart = attack.m_hitSeconds - 0.07f;
        const float swingEnd = attack.m_hitSeconds + 0.11f;
        const float from = AZStd::max(fromSeconds, swingStart);
        const float to = AZStd::min(m_attackSeconds, swingEnd);
        if (to <= from)
        {
            return;
        }

        // A swing takes only a few frames, so draw it in smaller steps to get a round trail
        const float innerLength = weapon.m_length * (m_weapon == WeaponId::Sword ? 0.25f : 0.60f);
        const int steps = AZ::GetClamp(static_cast<int>((to - from) / 0.004f) + 1, 1, 12);
        const AZ::Vector3 center = player.TransformPoint(grip - pose.m_grip);
        const float frameSeconds = m_attackSeconds - fromSeconds;
        AZ::Vector3 lastInner;
        AZ::Vector3 lastOuter;
        for (int i = 0; i <= steps; ++i)
        {
            const float seconds = AZ::Lerp(from, to, static_cast<float>(i) / static_cast<float>(steps));
            const WeaponPose stepPose = GetAttackPose(m_weapon, m_attackStep, seconds, m_attackStart, carry);
            // The body moves within a frame, too
            const AZ::Vector3 stepCenter = fromCenter.Lerp(center, (seconds - fromSeconds) / frameSeconds);
            const AZ::Vector3 tip = stepPose.GetTipDirection();
            const AZ::Vector3 inner = stepCenter + player.TransformVector(stepPose.m_grip + tip * innerLength);
            const AZ::Vector3 outer = stepCenter + player.TransformVector(stepPose.m_grip + tip * weapon.m_length);
            if (i > 0)
            {
                m_effects.PlaySwing(weapon.m_element, lastInner, lastOuter, inner, outer);
            }
            lastInner = inner;
            lastOuter = outer;
        }
    }
}
