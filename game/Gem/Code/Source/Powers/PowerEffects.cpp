/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Powers/PowerEffects.h>

#include <Atom/RPI.Public/Scene.h>
#include <Atom/RPI.Reflect/Asset/AssetUtils.h>
#include <Atom/RPI.Reflect/Material/MaterialAsset.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Console/IConsole.h>
#include <AzCore/Interface/Interface.h>
#include <AzFramework/Physics/PhysicsScene.h>
#include <AzFramework/Physics/Common/PhysicsSceneQueries.h>

namespace MultiplayerSample
{
    AZ_CVAR(float, cl_PowersGlow, 7.0f, nullptr, AZ::ConsoleFunctorFlags::DontReplicate, "Brightness of power effects in EV100. Applies to players that spawn after the change");
    AZ_CVAR(float, cl_PowersLightScale, 1.0f, nullptr, AZ::ConsoleFunctorFlags::DontReplicate, "Scale of the light that powers cast on the world");

    namespace
    {
        constexpr const char* GlowMaterialPath = "materials/powers/power_glow.azmaterial";
        constexpr float DashTrailSeconds = 0.012f;
        constexpr int ShieldPlateRows = 3;
        constexpr int ShieldPlatesPerRow = 8;

        struct ElementColors
        {
            AZ::Color m_core;
            AZ::Color m_edge;
        };

        const ElementColors& GetElementColors(PowerElement element)
        {
            static const AZStd::array<ElementColors, static_cast<size_t>(PowerElement::Count)> s_colors = { {
                { AZ::Color(0.55f, 1.0f, 0.95f, 1.0f), AZ::Color(0.05f, 0.55f, 0.75f, 1.0f) }, // Wind
                { AZ::Color(1.0f, 0.62f, 0.12f, 1.0f), AZ::Color(1.0f, 0.10f, 0.01f, 1.0f) }, // Fire
                { AZ::Color(1.0f, 0.80f, 0.30f, 1.0f), AZ::Color(0.95f, 0.40f, 0.04f, 1.0f) }, // Guard
                { AZ::Color(0.75f, 0.85f, 1.0f, 1.0f), AZ::Color(0.25f, 0.12f, 1.0f, 1.0f) }, // Lightning
                { AZ::Color(0.80f, 0.95f, 1.0f, 1.0f), AZ::Color(0.10f, 0.35f, 1.0f, 1.0f) }, // Steel
                { AZ::Color(1.0f, 0.60f, 0.95f, 1.0f), AZ::Color(0.65f, 0.05f, 0.80f, 1.0f) }, // Arcane
                { AZ::Color(1.0f, 0.75f, 0.35f, 1.0f), AZ::Color(0.80f, 0.22f, 0.02f, 1.0f) }, // Earth
            } };
            return s_colors[static_cast<size_t>(element)];
        }

        // Rotation that turns the Y axis to the given direction
        AZ::Quaternion AlignY(const AZ::Vector3& direction)
        {
            return AZ::Quaternion::CreateShortestArc(AZ::Vector3::CreateAxisY(), direction.GetNormalizedSafe());
        }

        float GetDistanceToWorld(const AZ::Vector3& start, const AZ::Vector3& direction, float range)
        {
            if (auto* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get())
            {
                const AzPhysics::SceneHandle sceneHandle = sceneInterface->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName);
                if (sceneHandle != AzPhysics::InvalidSceneHandle)
                {
                    AzPhysics::RayCastRequest request;
                    request.m_start = start;
                    request.m_direction = direction;
                    request.m_distance = range;
                    request.m_queryType = AzPhysics::SceneQuery::QueryType::Static;
                    const AzPhysics::SceneQueryHits result = sceneInterface->QueryScene(sceneHandle, &request);
                    if (result && result.m_hits[0].IsValid())
                    {
                        return result.m_hits[0].m_distance;
                    }
                }
            }
            return range;
        }
    }

    void PowerEffects::Activate(AZ::EntityId casterId)
    {
        m_casterId = casterId;
        m_random.SetSeed(static_cast<AZ::u64>(casterId));

        auto* meshes = AZ::RPI::Scene::GetFeatureProcessorForEntity<AZ::Render::MeshFeatureProcessorInterface>(casterId);
        if (meshes == nullptr)
        {
            return; // Nothing gets rendered here, such as on a headless server
        }

        // Older engine versions leave the source extension out of the product name
        const AZStd::array<AZStd::array<const char*, 2>, ShapeCount> modelPaths = { {
            { { "objects/ico_sphere.fbx.azmodel", "objects/ico_sphere.azmodel" } },
            { { "objects/cube.fbx.azmodel", "objects/cube.azmodel" } },
        } };
        for (size_t i = 0; i < ShapeCount; ++i)
        {
            Model& model = m_models[i];
            for (const char* path : modelPaths[i])
            {
                if (!model.m_asset.IsReady())
                {
                    model.m_asset = AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::ModelAsset>(path, AZ::RPI::AssetUtils::TraceLevel::None);
                }
            }
            if (!model.m_asset.IsReady())
            {
                AZ_Error("Powers", false, "Power effects are off: could not load %s", modelPaths[i][0]);
                return;
            }
            const AZ::Aabb& bounds = model.m_asset->GetAabb();
            model.m_center = bounds.GetCenter();
            model.m_size = bounds.GetExtents().GetMax(AZ::Vector3(0.001f));
        }

        const auto materialAsset = AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::MaterialAsset>(GlowMaterialPath, AZ::RPI::AssetUtils::TraceLevel::None);
        if (!materialAsset.IsReady())
        {
            AZ_Error("Powers", false, "Power effects are off: could not load %s", GlowMaterialPath);
            return;
        }
        for (size_t element = 0; element < ElementCount; ++element)
        {
            const ElementColors& colors = GetElementColors(static_cast<PowerElement>(element));
            for (size_t tone = 0; tone < ToneCount; ++tone)
            {
                const AZ::Color color = static_cast<Tone>(tone) == Tone::Core ? colors.m_core : colors.m_edge;
                AZ::Data::Instance<AZ::RPI::Material> material = AZ::RPI::Material::Create(materialAsset);
                if (!material)
                {
                    AZ_Error("Powers", false, "Power effects are off: could not create a material");
                    return;
                }
                const float glow = cl_PowersGlow;
                material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("baseColor.color")), color);
                material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("emissive.color")), color);
                material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("emissive.intensity")), glow);
                material->Compile();
                m_materials[element * ToneCount + tone] = material;
            }
        }

        m_lightProcessor = AZ::RPI::Scene::GetFeatureProcessorForEntity<AZ::Render::PointLightFeatureProcessorInterface>(casterId);
        m_meshes = meshes;
    }

    void PowerEffects::Deactivate()
    {
        if (m_meshes)
        {
            for (Particle& particle : m_particles)
            {
                m_meshes->ReleaseMesh(particle.m_mesh);
            }
            for (MeshHandle& plate : m_shieldPlates)
            {
                m_meshes->ReleaseMesh(plate);
            }
            for (auto& pool : m_freeMeshes)
            {
                for (MeshHandle& mesh : pool)
                {
                    m_meshes->ReleaseMesh(mesh);
                }
                pool.clear();
            }
        }
        if (m_lightProcessor)
        {
            for (Light& light : m_lights)
            {
                m_lightProcessor->ReleaseLight(light.m_handle);
            }
            for (Projectile& projectile : m_projectiles)
            {
                if (projectile.m_light.IsValid())
                {
                    m_lightProcessor->ReleaseLight(projectile.m_light);
                }
            }
        }
        m_particles.clear();
        m_shieldPlates.clear();
        m_lights.clear();
        m_projectiles.clear();
        m_strikes.clear();
        m_materials = {};
        m_models = {};
        m_meshes = nullptr;
        m_lightProcessor = nullptr;
        m_shielded = false;
        m_dashSecondsLeft = 0.0f;
    }

    void PowerEffects::PlayCast(const PowerDef& power, uint16_t castId, const AZ::Vector3& origin, const AZ::Vector3& target)
    {
        if (m_meshes == nullptr)
        {
            return;
        }

        const AZ::Vector3 direction = (target - origin).GetNormalizedSafe();
        switch (power.m_kind)
        {
        case PowerKind::Dash:
            m_dashSecondsLeft = power.m_duration;
            m_dashDirection = direction;
            SpawnGroundRing(power.m_element, GetCasterPosition(), 1.2f);
            SpawnFlash(power.m_element, origin, 40.0f, 0.25f, 5.0f);
            break;

        case PowerKind::Projectile:
        {
            Projectile projectile{ &power, castId, origin, direction, GetDistanceToWorld(origin, direction, power.m_range) };
            if (m_lightProcessor)
            {
                projectile.m_light = m_lightProcessor->AcquireLight();
                const AZ::Color color = GetElementColors(power.m_element).m_core * (60.0f * cl_PowersLightScale);
                m_lightProcessor->SetPosition(projectile.m_light, origin);
                m_lightProcessor->SetAttenuationRadius(projectile.m_light, 9.0f);
                m_lightProcessor->SetRgbIntensity(
                    projectile.m_light, AZ::Render::PhotometricColor<AZ::Render::PointLightFeatureProcessorInterface::PhotometricUnitType>(color));
            }
            m_projectiles.push_back(projectile);
            SpawnBurst(power.m_element, origin, 0.5f, 8);
            break;
        }

        case PowerKind::Shield:
            SpawnGroundRing(power.m_element, GetCasterPosition(), 1.8f);
            SpawnFlash(power.m_element, origin, 60.0f, 0.4f, 6.0f);
            break;

        case PowerKind::AreaStrike:
            m_strikes.push_back({ power.m_id, target, power.m_delay, 0.35f });
            SpawnBurst(power.m_element, origin, 0.6f, 8);
            break;

        case PowerKind::Slash:
            break; // The trail of the weapon is the effect

        case PowerKind::Slam:
            Explode(power, target);
            break;
        }
    }

    void PowerEffects::PlayImpact(const PowerDef& power, uint16_t castId, const AZ::Vector3& position)
    {
        if (m_meshes == nullptr)
        {
            return;
        }

        // When the projectile is gone, it already exploded here against the world
        for (size_t i = 0; i < m_projectiles.size(); ++i)
        {
            if (m_projectiles[i].m_castId == castId && m_projectiles[i].m_power == &power)
            {
                if (m_projectiles[i].m_light.IsValid())
                {
                    m_lightProcessor->ReleaseLight(m_projectiles[i].m_light);
                }
                m_projectiles.erase(m_projectiles.begin() + i);
                Explode(power, position);
                return;
            }
        }
    }

    void PowerEffects::PlayHit(PowerElement element, const AZ::Vector3& position)
    {
        if (m_meshes != nullptr)
        {
            SpawnBurst(element, position, 0.55f, 14);
            SpawnFlash(element, position, 50.0f, 0.15f, 4.0f);
        }
    }

    void PowerEffects::PlaySwing(PowerElement element, const AZ::Vector3& fromInner, const AZ::Vector3& fromOuter, const AZ::Vector3& toInner, const AZ::Vector3& toOuter)
    {
        const AZ::Vector3 inner = (fromInner + toInner) * 0.5f;
        const AZ::Vector3 outer = (fromOuter + toOuter) * 0.5f;
        const AZ::Vector3 along = (outer - inner).GetNormalizedSafe();
        AZ::Vector3 swept = toOuter - fromOuter;
        swept -= along * swept.Dot(along);
        const float width = swept.GetLength();
        if (m_meshes == nullptr || along.IsZero() || width < 0.005f)
        {
            return;
        }

        const AZ::Vector3 side = swept / width;
        const AZ::Quaternion rotation = AZ::Quaternion::CreateFromBasis(along, side, along.Cross(side));
        const float length = (outer - inner).GetLength();

        // A wide dark sheet with a bright rim at the tip of the weapon
        Particle sheet;
        sheet.m_shape = Shape::Box;
        sheet.m_element = element;
        sheet.m_tone = Tone::Edge;
        sheet.m_position = inner + along * length * 0.6f;
        sheet.m_rotation = rotation;
        sheet.m_startSize = AZ::Vector3(length * 0.7f, width * 1.05f, 0.006f);
        sheet.m_endSize = AZ::Vector3(0.0f, width * 1.05f, 0.006f);
        sheet.m_life = 0.14f;
        SpawnParticle(AZStd::move(sheet));

        Particle rim;
        rim.m_shape = Shape::Box;
        rim.m_element = element;
        rim.m_tone = Tone::Core;
        rim.m_position = outer;
        rim.m_rotation = rotation;
        rim.m_startSize = AZ::Vector3(AZStd::min(0.12f, length * 0.3f), width * 1.15f, 0.014f);
        rim.m_endSize = AZ::Vector3(0.0f, width * 1.15f, 0.0f);
        rim.m_life = 0.2f;
        SpawnParticle(AZStd::move(rim));
    }

    void PowerEffects::PlayLine(PowerElement element, const AZ::Vector3& from, const AZ::Vector3& to, float width)
    {
        const float length = (to - from).GetLength();
        if (m_meshes == nullptr || length < 0.001f)
        {
            return;
        }

        Particle line;
        line.m_shape = Shape::Box;
        line.m_element = element;
        line.m_position = (from + to) * 0.5f;
        line.m_rotation = AlignY(to - from);
        line.m_startSize = AZ::Vector3(width, length, width);
        line.m_endSize = line.m_startSize;
        line.m_life = 0.0001f;
        SpawnParticle(AZStd::move(line));
    }

    void PowerEffects::SetCasterOffset(const AZ::Vector3& offset)
    {
        m_casterOffset = offset;
    }

    void PowerEffects::SetShielded(bool shielded)
    {
        if (m_meshes == nullptr || shielded == m_shielded)
        {
            return;
        }

        m_shielded = shielded;
        m_shieldAge = 0.0f;
        if (shielded)
        {
            for (int i = 0; i < ShieldPlateRows * ShieldPlatesPerRow; ++i)
            {
                m_shieldPlates.push_back(TakeMesh(Shape::Box, PowerElement::Guard, i % 4 == 0 ? Tone::Core : Tone::Edge));
            }
            TickShield(0.0f);
        }
        else
        {
            for (MeshHandle& plate : m_shieldPlates)
            {
                m_meshes->ReleaseMesh(plate);
            }
            m_shieldPlates.clear();
            SpawnBurst(PowerElement::Guard, GetCasterPosition() + AZ::Vector3::CreateAxisZ(1.0f), 1.2f, 18);
        }
    }

    void PowerEffects::Tick(float deltaTime)
    {
        if (m_meshes == nullptr)
        {
            return;
        }

        TickDash(deltaTime);
        TickProjectiles(deltaTime);
        TickStrikes(deltaTime);
        TickShield(deltaTime);
        TickParticles(deltaTime);
        TickLights(deltaTime);
    }

    void PowerEffects::TickParticles(float deltaTime)
    {
        for (size_t i = 0; i < m_particles.size();)
        {
            Particle& particle = m_particles[i];
            particle.m_age += deltaTime;
            if (particle.m_age >= particle.m_life)
            {
                ReturnMesh(particle);
                m_particles[i] = AZStd::move(m_particles.back());
                m_particles.pop_back();
                continue;
            }

            particle.m_velocity.SetZ(particle.m_velocity.GetZ() - particle.m_gravity * deltaTime);
            particle.m_position += particle.m_velocity * deltaTime;
            const float progress = particle.m_age / particle.m_life;
            PlaceMesh(particle.m_mesh, particle.m_shape, particle.m_position, particle.m_rotation,
                particle.m_startSize.Lerp(particle.m_endSize, progress * progress));
            ++i;
        }
    }

    void PowerEffects::TickLights(float deltaTime)
    {
        for (size_t i = 0; i < m_lights.size();)
        {
            Light& light = m_lights[i];
            light.m_age += deltaTime;
            if (light.m_age >= light.m_life)
            {
                m_lightProcessor->ReleaseLight(light.m_handle);
                m_lights[i] = AZStd::move(m_lights.back());
                m_lights.pop_back();
                continue;
            }
            const float strength = light.m_candela * (1.0f - light.m_age / light.m_life) * cl_PowersLightScale;
            m_lightProcessor->SetRgbIntensity(light.m_handle,
                AZ::Render::PhotometricColor<AZ::Render::PointLightFeatureProcessorInterface::PhotometricUnitType>(light.m_color * strength));
            ++i;
        }
    }

    void PowerEffects::TickProjectiles(float deltaTime)
    {
        for (size_t i = 0; i < m_projectiles.size();)
        {
            Projectile& projectile = m_projectiles[i];
            const PowerDef& power = *projectile.m_power;
            const float step = AZStd::min(power.m_speed * deltaTime, projectile.m_distanceLeft);
            projectile.m_position += projectile.m_direction * step;
            projectile.m_distanceLeft -= step;

            if (projectile.m_distanceLeft <= 0.0f)
            {
                const AZ::Vector3 position = projectile.m_position;
                if (projectile.m_light.IsValid())
                {
                    m_lightProcessor->ReleaseLight(projectile.m_light);
                }
                m_projectiles.erase(m_projectiles.begin() + i);
                Explode(power, position);
                continue;
            }

            if (projectile.m_light.IsValid())
            {
                m_lightProcessor->SetPosition(projectile.m_light, projectile.m_position);
            }

            if (power.m_isArrow)
            {
                const AZ::Vector3 tail = projectile.m_position - projectile.m_direction * 0.9f;
                PlayLine(power.m_element, tail, projectile.m_position, power.m_size * 0.5f);

                // One long streak for the way since the last frame
                Particle streak;
                streak.m_shape = Shape::Box;
                streak.m_element = power.m_element;
                streak.m_tone = Tone::Edge;
                streak.m_position = tail - projectile.m_direction * step * 0.5f;
                streak.m_rotation = AlignY(projectile.m_direction);
                streak.m_startSize = AZ::Vector3(power.m_size * 0.7f, step * 1.05f, power.m_size * 0.7f);
                streak.m_endSize = AZ::Vector3(0.0f, step * 1.05f, 0.0f);
                streak.m_life = 0.22f;
                SpawnParticle(AZStd::move(streak));
                ++i;
                continue;
            }

            // The ball itself is redrawn every tick with particles that live for about one frame
            Particle core;
            core.m_element = power.m_element;
            core.m_position = projectile.m_position;
            core.m_startSize = AZ::Vector3(power.m_size * 2.0f * GetRandom(0.9f, 1.15f));
            core.m_endSize = core.m_startSize * 0.6f;
            core.m_rotation = AlignY(GetRandomDirection());
            core.m_life = 0.05f;
            SpawnParticle(AZStd::move(core));

            projectile.m_trailSeconds += deltaTime;
            while (projectile.m_trailSeconds > 0.0f)
            {
                projectile.m_trailSeconds -= 0.012f;
                Particle ember;
                ember.m_element = power.m_element;
                ember.m_tone = GetRandom(0.0f, 1.0f) < 0.3f ? Tone::Core : Tone::Edge;
                ember.m_position = projectile.m_position - projectile.m_direction * GetRandom(0.0f, step + 0.2f) +
                    GetRandomDirection() * power.m_size * 0.5f;
                ember.m_velocity = GetRandomDirection() * 0.8f + AZ::Vector3::CreateAxisZ(0.8f);
                ember.m_startSize = AZ::Vector3(power.m_size * GetRandom(0.7f, 1.6f));
                ember.m_endSize = AZ::Vector3::CreateZero();
                ember.m_rotation = AlignY(GetRandomDirection());
                ember.m_life = GetRandom(0.2f, 0.45f);
                SpawnParticle(AZStd::move(ember));
            }
            ++i;
        }
    }

    void PowerEffects::TickStrikes(float deltaTime)
    {
        for (size_t i = 0; i < m_strikes.size();)
        {
            Strike& strike = m_strikes[i];
            const PowerDef& power = GetPowerDef(strike.m_power);
            strike.m_nextBoltSeconds -= deltaTime;

            if (strike.m_secondsLeft > 0.0f)
            {
                // Warning: sparks run around the edge of the area that is about to be hit
                strike.m_secondsLeft -= deltaTime;
                if (strike.m_nextBoltSeconds <= 0.0f)
                {
                    strike.m_nextBoltSeconds = 0.03f;
                    for (int spark = 0; spark < 6; ++spark)
                    {
                        const float angle = GetRandom(0.0f, AZ::Constants::TwoPi);
                        const AZ::Vector3 edge(AZ::Cos(angle) * power.m_radius, AZ::Sin(angle) * power.m_radius, 0.1f);
                        Particle particle;
                        particle.m_shape = Shape::Box;
                        particle.m_element = power.m_element;
                        particle.m_tone = spark % 2 == 0 ? Tone::Core : Tone::Edge;
                        particle.m_position = strike.m_position + edge;
                        particle.m_velocity = AZ::Vector3::CreateAxisZ(GetRandom(1.0f, 4.0f));
                        particle.m_startSize = AZ::Vector3(0.06f, 0.06f, GetRandom(0.3f, 0.9f));
                        particle.m_life = 0.25f;
                        SpawnParticle(AZStd::move(particle));
                    }
                }
                ++i;
                continue;
            }

            if (!strike.m_hasHit)
            {
                strike.m_hasHit = true;
                strike.m_nextBoltSeconds = 0.0f;
                Explode(power, strike.m_position);
            }

            strike.m_boltSecondsLeft -= deltaTime;
            if (strike.m_boltSecondsLeft <= 0.0f)
            {
                m_strikes.erase(m_strikes.begin() + i);
                continue;
            }

            if (strike.m_nextBoltSeconds <= 0.0f)
            {
                // New bolts every few frames make the lightning flicker
                strike.m_nextBoltSeconds = 0.06f;
                for (int bolt = 0; bolt < 3; ++bolt)
                {
                    const float angle = GetRandom(0.0f, AZ::Constants::TwoPi);
                    const float distance = bolt == 0 ? 0.0f : GetRandom(0.3f, 0.9f) * power.m_radius;
                    const AZ::Vector3 ground = strike.m_position + AZ::Vector3(AZ::Cos(angle) * distance, AZ::Sin(angle) * distance, 0.0f);
                    const AZ::Vector3 sky = strike.m_position + AZ::Vector3(GetRandom(-2.0f, 2.0f), GetRandom(-2.0f, 2.0f), 14.0f);
                    SpawnBolt(power.m_element, sky, ground);
                }
            }
            ++i;
        }
    }

    void PowerEffects::TickDash(float deltaTime)
    {
        if (m_dashSecondsLeft <= 0.0f)
        {
            return;
        }

        const AZ::Vector3 feet = GetCasterPosition();
        const int streaks = AZStd::clamp(static_cast<int>(AZStd::min(deltaTime, m_dashSecondsLeft) / DashTrailSeconds) + 1, 1, 6);
        for (int i = 0; i < streaks * 2; ++i)
        {
            Particle streak;
            streak.m_shape = Shape::Box;
            streak.m_element = PowerElement::Wind;
            streak.m_tone = i % 2 == 0 ? Tone::Core : Tone::Edge;
            streak.m_position = feet + AZ::Vector3(GetRandom(-0.35f, 0.35f), GetRandom(-0.35f, 0.35f), GetRandom(0.1f, 1.7f));
            streak.m_velocity = m_dashDirection * -2.0f;
            streak.m_rotation = AlignY(m_dashDirection);
            streak.m_startSize = AZ::Vector3(0.04f, GetRandom(0.8f, 1.8f), 0.04f);
            streak.m_endSize = AZ::Vector3(0.0f, 0.4f, 0.0f);
            streak.m_life = GetRandom(0.2f, 0.4f);
            SpawnParticle(AZStd::move(streak));
        }
        m_dashSecondsLeft -= deltaTime;
    }

    void PowerEffects::TickShield(float deltaTime)
    {
        if (!m_shielded)
        {
            return;
        }

        // Plates fly in from outside and then circle the caster, neighbouring rows in opposite directions
        m_shieldAge += deltaTime;
        const float arrival = AZStd::min(m_shieldAge / 0.2f, 1.0f);
        const float radius = AZ::Lerp(2.4f, 1.1f, arrival);
        // The wall closes for a moment and then narrows to thin blades, so that the player still sees the fight
        const float opening = AZ::GetClamp((m_shieldAge - 0.35f) / 0.3f, 0.0f, 1.0f);
        const AZ::Vector3 plateSize(0.03f, AZ::Lerp(0.38f, 0.06f, opening), AZ::Lerp(0.42f, 0.30f, opening));
        const AZ::Vector3 feet = GetCasterPosition();
        for (size_t i = 0; i < m_shieldPlates.size(); ++i)
        {
            const int row = static_cast<int>(i) / ShieldPlatesPerRow;
            const int column = static_cast<int>(i) % ShieldPlatesPerRow;
            const float spin = (row % 2 == 0 ? 1.6f : -1.6f) * m_shieldAge;
            const float angle = AZ::Constants::TwoPi * (static_cast<float>(column) + 0.5f * static_cast<float>(row)) / ShieldPlatesPerRow + spin;
            const float rowRadius = row == 1 ? radius : radius * 0.85f;
            const AZ::Vector3 offset(AZ::Cos(angle) * rowRadius, AZ::Sin(angle) * rowRadius, 0.35f + 0.65f * static_cast<float>(row));
            PlaceMesh(m_shieldPlates[i], Shape::Box, feet + offset, AZ::Quaternion::CreateRotationZ(angle),
                plateSize * arrival);
        }
    }

    void PowerEffects::Explode(const PowerDef& power, const AZ::Vector3& position)
    {
        SpawnBurst(power.m_element, position, power.m_radius, 36);
        SpawnGroundRing(power.m_element, position, power.m_radius);
        SpawnFlash(power.m_element, position + AZ::Vector3::CreateAxisZ(0.5f), 250.0f, 0.35f, power.m_radius * 4.0f);
    }

    void PowerEffects::SpawnBurst(PowerElement element, const AZ::Vector3& position, float radius, int count)
    {
        Particle flash;
        flash.m_element = element;
        flash.m_position = position;
        flash.m_startSize = AZ::Vector3(radius * 1.1f);
        flash.m_life = 0.16f;
        SpawnParticle(AZStd::move(flash));

        for (int i = 0; i < count; ++i)
        {
            const float life = GetRandom(0.25f, 0.55f);
            const AZ::Vector3 direction = GetRandomDirection();
            Particle shard;
            shard.m_shape = i % 3 == 0 ? Shape::Box : Shape::Sphere;
            shard.m_element = element;
            shard.m_tone = i % 3 == 1 ? Tone::Core : Tone::Edge;
            shard.m_position = position;
            shard.m_velocity = direction * (radius / life) * GetRandom(0.6f, 1.2f);
            shard.m_gravity = 5.0f;
            shard.m_rotation = AlignY(direction);
            const float size = radius * GetRandom(0.06f, 0.16f);
            shard.m_startSize = shard.m_shape == Shape::Box ? AZ::Vector3(size * 0.4f, size * 3.5f, size * 0.4f) : AZ::Vector3(size * 1.6f);
            shard.m_life = life;
            SpawnParticle(AZStd::move(shard));
        }
    }

    void PowerEffects::SpawnGroundRing(PowerElement element, const AZ::Vector3& position, float radius)
    {
        constexpr int Segments = 28;
        constexpr float Life = 0.35f;
        const float segmentLength = AZ::Constants::TwoPi * radius / Segments;
        for (int i = 0; i < Segments; ++i)
        {
            const float angle = AZ::Constants::TwoPi * static_cast<float>(i) / Segments;
            const AZ::Vector3 outward(AZ::Cos(angle), AZ::Sin(angle), 0.0f);
            Particle segment;
            segment.m_shape = Shape::Box;
            segment.m_element = element;
            segment.m_tone = i % 2 == 0 ? Tone::Core : Tone::Edge;
            segment.m_position = position + outward * radius * 0.15f + AZ::Vector3::CreateAxisZ(0.1f);
            segment.m_velocity = outward * (radius * 0.85f / Life);
            segment.m_rotation = AZ::Quaternion::CreateRotationZ(angle);
            segment.m_startSize = AZ::Vector3(0.12f, segmentLength * 0.9f, 0.08f);
            segment.m_endSize = AZ::Vector3(0.0f, segmentLength * 0.9f, 0.0f);
            segment.m_life = Life;
            SpawnParticle(AZStd::move(segment));
        }
    }

    void PowerEffects::SpawnBolt(PowerElement element, const AZ::Vector3& from, const AZ::Vector3& to)
    {
        constexpr int Segments = 9;
        AZ::Vector3 start = from;
        for (int i = 1; i <= Segments; ++i)
        {
            AZ::Vector3 end = from.Lerp(to, static_cast<float>(i) / Segments);
            if (i < Segments)
            {
                end += AZ::Vector3(GetRandom(-0.7f, 0.7f), GetRandom(-0.7f, 0.7f), 0.0f);
            }
            Particle segment;
            segment.m_shape = Shape::Box;
            segment.m_element = element;
            segment.m_tone = i % 3 == 0 ? Tone::Edge : Tone::Core;
            segment.m_position = (start + end) * 0.5f;
            segment.m_rotation = AlignY(end - start);
            const float length = (end - start).GetLength();
            segment.m_startSize = AZ::Vector3(0.14f, length, 0.14f);
            segment.m_endSize = AZ::Vector3(0.0f, length, 0.0f);
            segment.m_life = 0.12f;
            SpawnParticle(AZStd::move(segment));
            start = end;
        }
    }

    void PowerEffects::SpawnFlash(PowerElement element, const AZ::Vector3& position, float candela, float life, float radius)
    {
        if (m_lightProcessor == nullptr)
        {
            return;
        }

        Light light;
        light.m_handle = m_lightProcessor->AcquireLight();
        light.m_life = life;
        light.m_candela = candela;
        light.m_color = GetElementColors(element).m_core;
        m_lightProcessor->SetPosition(light.m_handle, position);
        m_lightProcessor->SetAttenuationRadius(light.m_handle, radius);
        m_lights.push_back(light);
    }

    void PowerEffects::SpawnParticle(Particle&& particle)
    {
        if (m_particles.size() >= MaxParticles)
        {
            return;
        }
        particle.m_mesh = TakeMesh(particle.m_shape, particle.m_element, particle.m_tone);
        PlaceMesh(particle.m_mesh, particle.m_shape, particle.m_position, particle.m_rotation, particle.m_startSize);
        m_particles.push_back(AZStd::move(particle));
    }

    size_t PowerEffects::GetPoolIndex(Shape shape, PowerElement element, Tone tone) const
    {
        return (static_cast<size_t>(shape) * ElementCount + static_cast<size_t>(element)) * ToneCount + static_cast<size_t>(tone);
    }

    PowerEffects::MeshHandle PowerEffects::TakeMesh(Shape shape, PowerElement element, Tone tone)
    {
        auto& pool = m_freeMeshes[GetPoolIndex(shape, element, tone)];
        if (!pool.empty())
        {
            MeshHandle mesh = AZStd::move(pool.back());
            pool.pop_back();
            m_meshes->SetVisible(mesh, true);
            return mesh;
        }

        const auto& material = m_materials[static_cast<size_t>(element) * ToneCount + static_cast<size_t>(tone)];
        AZ::Render::MeshHandleDescriptor descriptor(m_models[static_cast<size_t>(shape)].m_asset, material);
        descriptor.m_isRayTracingEnabled = false;
        descriptor.m_excludeFromReflectionCubeMaps = true;
        return m_meshes->AcquireMesh(descriptor);
    }

    void PowerEffects::ReturnMesh(Particle& particle)
    {
        m_meshes->SetVisible(particle.m_mesh, false);
        m_freeMeshes[GetPoolIndex(particle.m_shape, particle.m_element, particle.m_tone)].push_back(AZStd::move(particle.m_mesh));
    }

    void PowerEffects::PlaceMesh(
        const MeshHandle& mesh, Shape shape, const AZ::Vector3& position, const AZ::Quaternion& rotation, const AZ::Vector3& size)
    {
        // Models can have any size and pivot, so fit them to the wanted size and center. A zero scale can't be inverted by the renderer.
        const Model& model = m_models[static_cast<size_t>(shape)];
        const AZ::Vector3 scale = size.GetMax(AZ::Vector3(0.002f)) / model.m_size;
        const AZ::Vector3 offset = rotation.TransformVector(model.m_center * scale);
        m_meshes->SetTransform(mesh, AZ::Transform::CreateFromQuaternionAndTranslation(rotation, position - offset), scale);
    }

    AZ::Vector3 PowerEffects::GetCasterPosition() const
    {
        AZ::Vector3 position = AZ::Vector3::CreateZero();
        AZ::TransformBus::EventResult(position, m_casterId, &AZ::TransformBus::Events::GetWorldTranslation);
        return position + m_casterOffset;
    }

    AZ::Vector3 PowerEffects::GetRandomDirection()
    {
        const float z = GetRandom(-1.0f, 1.0f);
        const float angle = GetRandom(0.0f, AZ::Constants::TwoPi);
        const float flat = AZ::Sqrt(AZStd::max(0.0f, 1.0f - z * z));
        return AZ::Vector3(AZ::Cos(angle) * flat, AZ::Sin(angle) * flat, z);
    }

    float PowerEffects::GetRandom(float low, float high)
    {
        return low + (high - low) * m_random.GetRandomFloat();
    }
}
