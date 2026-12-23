/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Atom/Feature/Mesh/MeshFeatureProcessorInterface.h>
#include <AzCore/Component/Component.h>
#include <AzCore/Component/TickBus.h>
#include <AzCore/Math/Random.h>
#include <AzCore/Math/Transform.h>
#include <AzCore/std/containers/vector.h>

namespace MultiplayerSample
{
    //! Lets an entity slowly rise, sink and turn. For the eye only: nothing that has a collider should use it.
    class FloatingComponent final
        : public AZ::Component
        , public AZ::TickBus::Handler
    {
    public:
        AZ_COMPONENT(MultiplayerSample::FloatingComponent, "{5C2D0B3E-6B1C-4B1B-9A6C-0E6B7E0F3D51}");
        static void Reflect(AZ::ReflectContext* context);

        void Activate() override;
        void Deactivate() override;

    private:
        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;

        float m_height = 0.5f; //!< Meters up and down
        float m_seconds = 10.0f; //!< The time of one rise and fall
        float m_spin = 0.0f; //!< Degrees in a second

        AZ::Transform m_home = AZ::Transform::CreateIdentity();
        float m_age = 0.0f;
    };

    //! Petals and snow that the wind carries around the camera. Draws nothing on a server.
    class DriftComponent final
        : public AZ::Component
        , public AZ::TickBus::Handler
    {
    public:
        AZ_COMPONENT(MultiplayerSample::DriftComponent, "{A4E1F0C7-93D5-4E0E-8C57-2F1B6D7A9E32}");
        AZ_DISABLE_COPY(DriftComponent);
        DriftComponent() = default;
        static void Reflect(AZ::ReflectContext* context);

        void Activate() override;
        void Deactivate() override;

    private:
        using MeshHandle = AZ::Render::MeshFeatureProcessorInterface::MeshHandle;

        struct Flake
        {
            MeshHandle m_mesh;
            AZ::Vector3 m_place = AZ::Vector3::CreateZero(); //!< In the box that repeats through the world
            AZ::Vector3 m_box = AZ::Vector3::CreateOne();
            AZ::Vector3 m_axis = AZ::Vector3::CreateAxisX();
            float m_fall = 0.5f;
            float m_wind = 1.0f;
            float m_turn = 1.0f;
            float m_phase = 0.0f;
            float m_scale = 1.0f;
            float m_sway = 0.0f;
        };

        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;
        void AddFlakes(const char* name, int count);

        int m_petals = 150;

        AZ::Render::MeshFeatureProcessorInterface* m_meshes = nullptr;
        AZStd::vector<Flake> m_flakes;
        AZ::SimpleLcgRandom m_random;
        float m_age = 0.0f;
    };
}
