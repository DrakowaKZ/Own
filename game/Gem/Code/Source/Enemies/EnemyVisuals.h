/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Enemies/EnemyRig.h>
#include <Source/Enemies/EnemyTypes.h>
#include <Source/Powers/PowerEffects.h>
#include <Atom/Feature/CoreLights/PointLightFeatureProcessorInterface.h>
#include <Atom/Feature/Mesh/MeshFeatureProcessorInterface.h>
#include <Atom/RPI.Public/Material/Material.h>
#include <AzCore/Component/EntityId.h>
#include <AzCore/std/containers/vector.h>

namespace MultiplayerSample
{
    //! Draws one enemy: a body of loose pieces that its magic holds together, its hits and its health. Client only.
    class EnemyVisuals
    {
    public:
        void Activate(AZ::EntityId enemyId, const EnemyDef& def);
        void Deactivate();

        //! health, armor: from 0 to 1. Call it once in every frame.
        void Update(EnemyState state, uint8_t stateCount, uint8_t attack, float health, float armor, float deltaTime);

        void PlayShot(uint8_t attack, uint16_t shotId, const AZ::Vector3& origin, const AZ::Vector3& target);
        void PlayShotImpact(uint8_t attack, uint16_t shotId, const AZ::Vector3& position);

    private:
        using MeshHandle = AZ::Render::MeshFeatureProcessorInterface::MeshHandle;
        using LightHandle = AZ::Render::PointLightFeatureProcessorInterface::LightHandle;

        enum class PieceKind : uint8_t
        {
            Body,
            Glow, //!< Goes out together with the enemy
            Plate //!< Breaks off with the armor
        };

        struct Piece
        {
            BodyPart m_part;
            PieceKind m_kind;
            MeshHandle m_mesh;
        };

        //! A rock in the hand or in the air
        struct Rock
        {
            MeshHandle m_mesh;
            bool m_isFlying = false;
            uint16_t m_shotId = 0;
            AZ::Vector3 m_position = AZ::Vector3::CreateZero();
            AZ::Vector3 m_velocity = AZ::Vector3::CreateZero();
            float m_secondsLeft = 0.0f;
        };

        void OnStateChanged(EnemyState state);
        void UpdateBody(EnemyState state, uint8_t attack, float deltaTime);
        void DrawBody(const AZ::Transform& place, const BodyTransforms& body, float light, float sink);
        void DrawRock(const AZ::Transform& place, const BodyTransforms& body, EnemyState state, uint8_t attack, float deltaTime);
        void DrawHealth(const AZ::Vector3& head, bool visible, float health);
        void PlaceBar(MeshHandle& bar, const AZ::Transform& place, const AZ::Vector3& size);

        AZ::EntityId m_enemyId;
        const EnemyDef* m_def = nullptr;
        AZ::Render::MeshFeatureProcessorInterface* m_meshes = nullptr;
        AZ::Render::PointLightFeatureProcessorInterface* m_lights = nullptr;
        AZStd::vector<Piece> m_pieces;
        PowerEffects m_effects;

        LightHandle m_light;
        MeshHandle m_healthBar;
        MeshHandle m_healthBack;
        AZ::Vector3 m_barSize = AZ::Vector3::CreateOne();
        AZ::Vector3 m_barCenter = AZ::Vector3::CreateZero();

        bool m_isFirstUpdate = true;
        uint8_t m_stateCount = 0;
        float m_stateSeconds = 0.0f;
        float m_totalSeconds = 0.0f;
        bool m_hasShownHit = false;

        AZ::Vector3 m_lastPlace = AZ::Vector3::CreateZero();
        float m_walkCycle = 0.0f;
        float m_walkAmount = 0.0f;
        float m_built = 0.0f;       //!< 0 is a heap, 1 stands
        float m_glow = 0.0f;
        float m_health = 1.0f;      //!< The drawn one, which follows the real one
        float m_lastHealth = 1.0f;
        float m_flinch = 0.0f;      //!< How far the last hit still bends the body
        float m_flinchSpeed = 0.0f;
        BodyPose m_lastPose;

        Rock m_rock;
        float m_armor = 0.0f;
        float m_guard = 0.0f;       //!< How much it covers itself, follows the armor
        float m_spin = 0.0f;        //!< Degrees of the rotors
    };
}
