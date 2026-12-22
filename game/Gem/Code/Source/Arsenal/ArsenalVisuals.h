/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Arsenal/ArsenalTypes.h>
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
        //! aimPitch is the angle in radians that the player looks up.
        void Update(WeaponId weapon, float runAmount, float aimPitch, bool isDying, float deltaTime);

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
        void DrawBow(const AZ::Transform& player, const AZ::Vector3& grip, const WeaponPose& pose);
        void DrawSwing(const AZ::Transform& player, const AZ::Vector3& grip, const WeaponPose& pose, const WeaponPose& carry, float fromSeconds);

        AZ::EntityId m_playerId;
        PowerEffects m_effects;
        AZ::Render::MeshFeatureProcessorInterface* m_meshes = nullptr;
        AZStd::array<Model, WeaponCount> m_models;

        Model m_arrow; //!< The arrow on the bow
        WeaponId m_weapon = WeaponId::None; //!< The weapon in the hands
        float m_equipAmount = 0.0f; //!< How far the arms moved from the animation to the weapon
        float m_runAmount = 0.0f;
        bool m_isAttacking = false;
        uint32_t m_attackStep = 0;
        float m_attackSeconds = 0.0f;
        WeaponPose m_attackStart; //!< Pose at the start of the attack, which can be the end of another attack
        WeaponPose m_lastPose;
    };
}
