/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Components/AmbienceComponents.h>

#include <Atom/RPI.Public/Material/Material.h>
#include <Atom/RPI.Public/Scene.h>
#include <Atom/RPI.Public/View.h>
#include <Atom/RPI.Public/ViewportContext.h>
#include <Atom/RPI.Public/ViewportContextBus.h>
#include <Atom/RPI.Reflect/Asset/AssetUtils.h>
#include <Atom/RPI.Reflect/Material/MaterialAsset.h>
#include <Atom/RPI.Reflect/Model/ModelAsset.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Interface/Interface.h>
#include <AzCore/Math/MathUtils.h>
#include <AzCore/Serialization/SerializeContext.h>

namespace MultiplayerSample
{
    void FloatingComponent::Reflect(AZ::ReflectContext* context)
    {
        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<FloatingComponent, AZ::Component>()
                ->Version(1)
                ->Field("Height", &FloatingComponent::m_height)
                ->Field("Seconds", &FloatingComponent::m_seconds)
                ->Field("Spin", &FloatingComponent::m_spin);
        }
    }

    void FloatingComponent::Activate()
    {
#if AZ_TRAIT_CLIENT
        m_home = GetEntity()->GetTransform()->GetWorldTM();
        m_age = m_home.GetTranslation().GetX() * 0.37f; // Neighbours don't move together
        AZ::TickBus::Handler::BusConnect();
#endif
    }

    void FloatingComponent::Deactivate()
    {
        AZ::TickBus::Handler::BusDisconnect();
    }

    void FloatingComponent::OnTick(float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
        m_age += deltaTime;
        const float wave = AZ::Constants::TwoPi * m_age / AZStd::max(m_seconds, 0.1f);
        AZ::Transform world = m_home;
        world.SetTranslation(m_home.GetTranslation() + AZ::Vector3::CreateAxisZ(m_height * sinf(wave)));
        world.SetRotation(
            AZ::Quaternion::CreateRotationZ(AZ::DegToRad(m_spin) * m_age) * AZ::Quaternion::CreateRotationX(0.025f * sinf(wave * 0.7f)) * m_home.GetRotation());
        GetEntity()->GetTransform()->SetWorldTM(world);
    }

    void DriftComponent::Reflect(AZ::ReflectContext* context)
    {
        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<DriftComponent, AZ::Component>()
                ->Version(1)
                ->Field("Petals", &DriftComponent::m_petals);
        }
    }

    void DriftComponent::Activate()
    {
#if AZ_TRAIT_CLIENT
        m_meshes = AZ::RPI::Scene::GetFeatureProcessorForEntity<AZ::Render::MeshFeatureProcessorInterface>(GetEntityId());
        if (m_meshes == nullptr)
        {
            return; // Nothing gets rendered here
        }
        m_random.SetSeed(20350101);
        AddFlakes("petal_crimson", m_petals * 3 / 5);
        AddFlakes("petal_gold", m_petals * 2 / 5);
        AddFlakes("snowflake", 12);
        AZ::TickBus::Handler::BusConnect();
#endif
    }

    void DriftComponent::Deactivate()
    {
        AZ::TickBus::Handler::BusDisconnect();
        for (Flake& flake : m_flakes)
        {
            m_meshes->ReleaseMesh(flake.m_mesh);
        }
        m_flakes.clear();
        m_meshes = nullptr;
    }

    void DriftComponent::AddFlakes(const char* name, int count)
    {
        // The model of the snow is a whole cloud of flakes
        const bool isSnow = AZStd::string_view(name) == "snowflake";
        const AZStd::string modelPath = AZStd::string::format("zones/zone1/%s_%s.glb.azmodel", isSnow ? "snowflakes" : name, name);
        const AZStd::string materialPath = AZStd::string::format("zones/zone1/%s.azmaterial", name);
        const auto model = AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::ModelAsset>(modelPath.c_str(), AZ::RPI::AssetUtils::TraceLevel::Warning);
        const auto materialAsset = AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::MaterialAsset>(materialPath.c_str(), AZ::RPI::AssetUtils::TraceLevel::Warning);
        if (!model.IsReady() || !materialAsset.IsReady())
        {
            return;
        }
        const AZ::Data::Instance<AZ::RPI::Material> material = AZ::RPI::Material::FindOrCreate(materialAsset);
        const auto range = [this](float low, float high)
        {
            return low + (high - low) * m_random.GetRandomFloat();
        };
        for (int i = 0; i < count; ++i)
        {
            AZ::Render::MeshHandleDescriptor descriptor(model, material);
            descriptor.m_isRayTracingEnabled = false;
            descriptor.m_excludeFromReflectionCubeMaps = true;
            Flake flake;
            flake.m_mesh = m_meshes->AcquireMesh(descriptor);
            flake.m_box = isSnow ? AZ::Vector3(28.0f, 28.0f, 14.0f) : AZ::Vector3(34.0f, 34.0f, 13.0f);
            flake.m_place = flake.m_box * AZ::Vector3(m_random.GetRandomFloat(), m_random.GetRandomFloat(), m_random.GetRandomFloat());
            flake.m_axis = AZ::Vector3(range(-1.0f, 1.0f), range(-1.0f, 1.0f), range(-0.4f, 0.4f)).GetNormalizedSafe();
            flake.m_fall = isSnow ? range(0.5f, 0.9f) : range(0.25f, 0.7f);
            flake.m_wind = isSnow ? range(0.7f, 1.1f) : range(0.6f, 1.6f);
            flake.m_turn = isSnow ? 0.0f : range(1.2f, 4.5f);
            flake.m_phase = range(0.0f, AZ::Constants::TwoPi);
            flake.m_scale = isSnow ? 1.0f : range(0.6f, 1.25f);
            flake.m_sway = isSnow ? 0.15f : range(0.2f, 0.7f);
            m_flakes.push_back(AZStd::move(flake));
        }
    }

    void DriftComponent::OnTick(float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
        const auto* viewports = AZ::RPI::ViewportContextRequests::Get();
        const AZ::RPI::ViewportContextPtr viewport = viewports ? viewports->GetDefaultViewportContext() : nullptr;
        const AZ::RPI::ViewPtr view = viewport ? viewport->GetDefaultView() : nullptr;
        if (!view)
        {
            return;
        }
        m_age += deltaTime;
        const AZ::Vector3 camera = view->GetCameraTransform().GetTranslation();
        // Gusts come and go
        const float gust = 1.0f + 0.5f * sinf(m_age * 0.31f) + 0.3f * sinf(m_age * 0.83f);
        const AZ::Vector3 wind = AZ::Vector3(1.1f, 0.45f, 0.0f) * gust * deltaTime;
        for (Flake& flake : m_flakes)
        {
            flake.m_place += wind * flake.m_wind - AZ::Vector3::CreateAxisZ(flake.m_fall * deltaTime);
            const float wave = m_age * 1.3f + flake.m_phase;
            const AZ::Vector3 place = flake.m_place + AZ::Vector3(sinf(wave), cosf(wave * 0.8f), 0.4f * sinf(wave * 1.7f)) * flake.m_sway;

            // The box repeats in all directions, and the nearest copy of each flake is the one to draw
            AZ::Vector3 away = place - camera;
            for (int axis = 0; axis < 3; ++axis)
            {
                const float size = flake.m_box.GetElement(axis);
                away.SetElement(axis, away.GetElement(axis) - size * floorf(away.GetElement(axis) / size + 0.5f));
            }
            // Petals shrink at the sides of the box, so that nobody sees them jump
            float scale = flake.m_scale;
            if (flake.m_turn > 0.0f)
            {
                const AZ::Vector3 rim = (AZ::Vector3::CreateOne() - (away / (flake.m_box * 0.5f)).GetAbs()) * 5.0f;
                scale *= AZ::GetClamp(rim.GetMinElement(), 0.01f, 1.0f);
            }
            const AZ::Quaternion turn = AZ::Quaternion::CreateFromAxisAngle(flake.m_axis, flake.m_phase + m_age * flake.m_turn);
            m_meshes->SetTransform(flake.m_mesh, AZ::Transform::CreateFromQuaternionAndTranslation(turn, camera + away), AZ::Vector3(scale));
        }
    }
}
