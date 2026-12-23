/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Arsenal/ArsenalTypes.h>
#include <Source/Arsenal/RecordedMotions.h>
#include <Source/Arsenal/WeaponPose.h>
#include <Source/Powers/PowerEffects.h>

namespace MultiplayerSample
{
    //! Puts the weapon into the hands of one player and swings it. Client only, and never affects gameplay.
    class ArsenalVisuals
    {
    public:
        void Activate(AZ::EntityId playerId);
        void Deactivate();

        void StartAttack(WeaponId weapon, uint32_t step);
        //! Moves the body for a power. The direction in the world only matters for a dash.
        void StartCast(PowerId power, const AZ::Vector3& direction);
        //! The weapon got stuck in an enemy for a moment.
        void OnWeaponHit();

        struct Movement
        {
            float m_runAmount = 0.0f; //!< Speed compared to a sprint
            AZ::Vector3 m_velocity = AZ::Vector3::CreateZero(); //!< On the ground in the space of the character, meters per second
            float m_aimPitch = 0.0f; //!< Angle in radians that the player looks up
            bool m_isOnGround = true; //!< And neither jumping nor crouching, so the feet can take a stance
            bool m_isInAir = false;
            bool m_isCrouching = false;
            float m_verticalSpeed = 0.0f; //!< Meters per second
            bool m_isDying = false;
            //! From the player's real place to the drawn one, which is between two network inputs
            AZ::Vector3 m_offset = AZ::Vector3::CreateZero(); //!< In the world
            float m_yawOffset = 0.0f;
        };
        void Update(WeaponId weapon, const Movement& movement, float deltaTime);

        //! How fast the legs should move compared to the speed that the player asked for.
        float GetMoveScale() const;

        PowerEffects& GetEffects();

    private:
        using MeshHandle = AZ::Render::MeshFeatureProcessorInterface::MeshHandle;

        struct Model
        {
            MeshHandle m_mesh;
            AZ::Quaternion m_rotation = AZ::Quaternion::CreateIdentity(); //!< Turns the tip of the model to Z
        };

        void LoadModels();
        Model LoadModel(const char* path, PowerElement element, const AZ::Data::Asset<AZ::RPI::MaterialAsset>& solidAsset,
            const AZ::Data::Asset<AZ::RPI::MaterialAsset>& glowAsset);
        void ShowWeapon(WeaponId weapon);
        void HideWeapon();
        //! Plays the movements of real people. Returns the weapon in their hands.
        WeaponPose UpdateRecording(EMotionFX::ActorInstance& actorInstance, const Movement& movement, float deltaTime);
        //! What the body does while there is no attack and no power.
        RecordedMotion GetBaseMotion(const Movement& movement, const AZ::Vector3& velocity, float deltaTime);
        //! Whether the character is done with the attack or the power so far that it can walk away from it.
        bool CanLeaveAction() const;
        //! How far the body leans into a turn or a new speed, as axis times angle.
        AZ::Vector3 GetLean(const AZ::Transform& player, const AZ::Vector3& velocity, float deltaTime);
        void DrawWeapon(const AZ::Transform& player, const AZ::Vector3& grip, const WeaponPose& pose, float deltaTime);
        void DrawRecordedSwing(const AZ::Transform& player, const AZ::Vector3& grip, const WeaponPose& pose, float fromSeconds);
        void DrawBow(const AZ::Transform& player, const AZ::Vector3& grip, const WeaponPose& pose);
        void DrawSwing(const AZ::Transform& player, const AZ::Vector3& grip, const WeaponPose& pose, const WeaponPose& carry, float fromSeconds,
            const AZ::Vector3& fromCenter);

        AZ::EntityId m_playerId;
        PowerEffects m_effects;
        AZ::Render::MeshFeatureProcessorInterface* m_meshes = nullptr;
        AZStd::array<Model, WeaponCount> m_models;

        Model m_arrow; //!< The arrow on the bow
        WeaponId m_weapon = WeaponId::None; //!< The weapon in the hands
        float m_equipAmount = 0.0f; //!< Size of a weapon that just came into the hand
        float m_equipSeconds = 0.0f;
        float m_runAmount = 0.0f;
        float m_groundAmount = 1.0f;
        float m_idleSeconds = 0.0f;
        bool m_isAttacking = false;
        uint32_t m_attackStep = 0;
        float m_attackSeconds = 0.0f;
        WeaponPose m_attackStart; //!< Pose at the start of the attack, which can be the end of another attack
        WeaponPose m_lastPose;
        RecordedMotions m_recordings;
        float m_runTurn = 0.0f; //!< Angle in radians of the legs while running diagonally
        float m_legAmount = 1.0f; //!< How much the legs follow a recording
        float m_aimAmount = 0.0f; //!< How much the back follows the aim up and down
        RecordedMotion m_airMotion = RecordedMotion::None; //!< Jump or fall, while the player is in the air
        float m_airSeconds = 0.0f;
        AZ::Vector3 m_smoothVelocity = AZ::Vector3::CreateZero();
        AZ::Vector3 m_lean = AZ::Vector3::CreateZero();
        float m_lastHeading = 0.0f;
        AZ::Vector3 m_lastGrip = AZ::Vector3::CreateZero(); //!< In the world, for the trail of a recorded swing
        AZ::Vector3 m_lastTip = AZ::Vector3::CreateZero();
        float m_hitStopSeconds = 0.0f;
        bool m_hadHitStop = false; //!< One attack stops only once, however many enemies it hits
        AZ::Vector3 m_lastCenter = AZ::Vector3::CreateZero(); //!< Middle between the shoulders in the world

        bool m_isCasting = false;
        PowerId m_castPower = PowerId::Dash;
        float m_castSeconds = 0.0f;
        AZ::Vector3 m_castDirection = AZ::Vector3::CreateZero();
    };
}
