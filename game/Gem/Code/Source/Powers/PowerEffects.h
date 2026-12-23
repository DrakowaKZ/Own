/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Powers/PowerTypes.h>
#include <Atom/Feature/CoreLights/PointLightFeatureProcessorInterface.h>
#include <Atom/Feature/Mesh/MeshFeatureProcessorInterface.h>
#include <Atom/RPI.Public/Material/Material.h>
#include <Atom/RPI.Reflect/Model/ModelAsset.h>
#include <AzCore/Component/EntityId.h>
#include <AzCore/Math/Quaternion.h>
#include <AzCore/Math/Random.h>
#include <AzCore/Math/Vector3.h>
#include <AzCore/std/containers/vector.h>

namespace MultiplayerSample
{
    //! Draws the powers of one player with glowing meshes and lights. Client only, and never affects gameplay.
    class PowerEffects
    {
    public:
        void Activate(AZ::EntityId casterId);
        void Deactivate();

        //! The effects keep a reference to the power, so it has to live forever, like the ones in the tables do.
        void PlayCast(const PowerDef& power, uint16_t castId, const AZ::Vector3& origin, const AZ::Vector3& target);
        void PlayImpact(const PowerDef& power, uint16_t castId, const AZ::Vector3& position);
        //! Sparks where a weapon hit something.
        void PlayHit(PowerElement element, const AZ::Vector3& position);
        //! One piece of the trail behind a swinging weapon, between two places of its inner and its outer end.
        void PlaySwing(PowerElement element, const AZ::Vector3& fromInner, const AZ::Vector3& fromOuter, const AZ::Vector3& toInner, const AZ::Vector3& toOuter);
        //! A thin glowing line that is gone in the next frame, so it has to be drawn again every frame.
        void PlayLine(PowerElement element, const AZ::Vector3& from, const AZ::Vector3& to, float width);
        void SetShielded(bool shielded);

        //! From the caster's real place to the one where the caster is drawn.
        void SetCasterOffset(const AZ::Vector3& offset);
        void Tick(float deltaTime);

    private:
        using MeshHandle = AZ::Render::MeshFeatureProcessorInterface::MeshHandle;
        using LightHandle = AZ::Render::PointLightFeatureProcessorInterface::LightHandle;

        enum class Shape : uint8_t
        {
            Sphere,
            Box,
            Count
        };

        //! Each element has a light and a dark tone, so that effects read as drawn rather than realistic
        enum class Tone : uint8_t
        {
            Core,
            Edge,
            Count
        };

        static constexpr size_t ShapeCount = static_cast<size_t>(Shape::Count);
        static constexpr size_t ToneCount = static_cast<size_t>(Tone::Count);
        static constexpr size_t ElementCount = static_cast<size_t>(PowerElement::Count);
        static constexpr size_t MaxParticles = 400;

        struct Model
        {
            AZ::Data::Asset<AZ::RPI::ModelAsset> m_asset;
            AZ::Vector3 m_center = AZ::Vector3::CreateZero();
            AZ::Vector3 m_size = AZ::Vector3::CreateOne();
        };

        struct Particle
        {
            Shape m_shape = Shape::Sphere;
            PowerElement m_element = PowerElement::Fire;
            Tone m_tone = Tone::Core;
            AZ::Vector3 m_position = AZ::Vector3::CreateZero();
            AZ::Vector3 m_velocity = AZ::Vector3::CreateZero();
            AZ::Quaternion m_rotation = AZ::Quaternion::CreateIdentity();
            AZ::Vector3 m_startSize = AZ::Vector3::CreateOne();
            AZ::Vector3 m_endSize = AZ::Vector3::CreateZero();
            float m_gravity = 0.0f;
            float m_age = 0.0f;
            float m_life = 0.3f;
            MeshHandle m_mesh;
        };

        struct Light
        {
            LightHandle m_handle;
            float m_age = 0.0f;
            float m_life = 0.2f;
            float m_candela = 0.0f;
            AZ::Color m_color = AZ::Colors::White;
        };

        struct Projectile
        {
            const PowerDef* m_power;
            uint16_t m_castId;
            AZ::Vector3 m_position;
            AZ::Vector3 m_direction;
            float m_distanceLeft;
            float m_trailSeconds = 0.0f;
            LightHandle m_light;
        };

        struct Strike
        {
            PowerId m_power;
            AZ::Vector3 m_position;
            float m_secondsLeft;
            float m_boltSecondsLeft;
            float m_nextBoltSeconds = 0.0f;
            bool m_hasHit = false;
        };

        void SpawnParticle(Particle&& particle);
        void SpawnBurst(PowerElement element, const AZ::Vector3& position, float radius, int count);
        void SpawnGroundRing(PowerElement element, const AZ::Vector3& position, float radius);
        void SpawnBolt(PowerElement element, const AZ::Vector3& from, const AZ::Vector3& to);
        void SpawnFlash(PowerElement element, const AZ::Vector3& position, float candela, float life, float radius);
        void Explode(const PowerDef& power, const AZ::Vector3& position);

        void TickParticles(float deltaTime);
        void TickLights(float deltaTime);
        void TickProjectiles(float deltaTime);
        void TickStrikes(float deltaTime);
        void TickDash(float deltaTime);
        void TickShield(float deltaTime);

        MeshHandle TakeMesh(Shape shape, PowerElement element, Tone tone);
        void ReturnMesh(Particle& particle);
        void PlaceMesh(const MeshHandle& mesh, Shape shape, const AZ::Vector3& position, const AZ::Quaternion& rotation, const AZ::Vector3& size);
        size_t GetPoolIndex(Shape shape, PowerElement element, Tone tone) const;

        AZ::Vector3 GetCasterPosition() const;
        AZ::Vector3 GetRandomDirection();
        float GetRandom(float low, float high);

        AZ::EntityId m_casterId;
        AZ::Vector3 m_casterOffset = AZ::Vector3::CreateZero();
        AZ::Render::MeshFeatureProcessorInterface* m_meshes = nullptr;
        AZ::Render::PointLightFeatureProcessorInterface* m_lightProcessor = nullptr;
        AZStd::array<Model, ShapeCount> m_models;
        AZStd::array<AZ::Data::Instance<AZ::RPI::Material>, ElementCount * ToneCount> m_materials;
        AZStd::array<AZStd::vector<MeshHandle>, ShapeCount * ElementCount * ToneCount> m_freeMeshes;

        AZStd::vector<Particle> m_particles;
        AZStd::vector<Light> m_lights;
        AZStd::vector<Projectile> m_projectiles;
        AZStd::vector<Strike> m_strikes;
        AZStd::vector<MeshHandle> m_shieldPlates;
        bool m_shielded = false;
        float m_shieldAge = 0.0f;
        float m_dashSecondsLeft = 0.0f;
        AZ::Vector3 m_dashDirection = AZ::Vector3::CreateAxisY();
        AZ::SimpleLcgRandom m_random;
    };
}
