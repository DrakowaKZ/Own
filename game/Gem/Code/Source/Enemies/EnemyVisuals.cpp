/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Enemies/EnemyVisuals.h>

#include <Atom/RPI.Public/Scene.h>
#include <Atom/RPI.Public/View.h>
#include <Atom/RPI.Public/ViewportContext.h>
#include <Atom/RPI.Public/ViewportContextBus.h>
#include <Atom/RPI.Reflect/Asset/AssetUtils.h>
#include <Atom/RPI.Reflect/Material/MaterialAsset.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Interface/Interface.h>
#include <AzCore/Math/MathUtils.h>

namespace MultiplayerSample
{
    namespace
    {
        constexpr AZStd::array<const char*, BodyPartCount> PartNames = {
            { "pelvis", "chest", "head", "arm_l", "fist_l", "arm_r", "fist_r", "thigh_l", "shin_l", "thigh_r", "shin_r" }
        };
        constexpr float HealthBarWidth = 1.1f;

        AZ::Data::Asset<AZ::RPI::ModelAsset> LoadEnemyModel(const AZStd::string& path)
        {
            return AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::ModelAsset>(path.c_str(), AZ::RPI::AssetUtils::TraceLevel::None);
        }

        AZ::Data::Asset<AZ::RPI::MaterialAsset> LoadEnemyMaterial(const AZStd::string& path)
        {
            return AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::MaterialAsset>(path.c_str(), AZ::RPI::AssetUtils::TraceLevel::Warning);
        }
    }

    void EnemyVisuals::Activate(AZ::EntityId enemyId, const EnemyDef& def)
    {
        m_enemyId = enemyId;
        m_def = &def;
        m_isFirstUpdate = true;
        m_meshes = AZ::RPI::Scene::GetFeatureProcessorForEntity<AZ::Render::MeshFeatureProcessorInterface>(enemyId);
        if (m_meshes == nullptr)
        {
            return; // Nothing gets rendered here, such as on a headless server
        }
        m_effects.Activate(enemyId);

        const auto acquire = [this](const AZ::Data::Asset<AZ::RPI::ModelAsset>& model, const AZ::Data::Instance<AZ::RPI::Material>& material)
        {
            AZ::Render::MeshHandleDescriptor descriptor(model, material);
            descriptor.m_isRayTracingEnabled = false;
            descriptor.m_excludeFromReflectionCubeMaps = true;
            return m_meshes->AcquireMesh(descriptor);
        };
        for (const PieceKind kind : { PieceKind::Body, PieceKind::Glow, PieceKind::Plate })
        {
            const char* materialName = kind == PieceKind::Body ? def.m_bodyMaterial : kind == PieceKind::Glow ? def.m_glowMaterial : def.m_plateMaterial;
            if (materialName[0] == '\0')
            {
                continue;
            }
            const auto materialAsset = LoadEnemyMaterial(AZStd::string::format("zones/zone1/%s.azmaterial", materialName));
            if (!materialAsset.IsReady())
            {
                AZ_Error("Enemies", false, "Could not load the material %s", materialName);
                continue;
            }
            const AZ::Data::Instance<AZ::RPI::Material> material = AZ::RPI::Material::FindOrCreate(materialAsset);
            for (size_t i = 0; i < BodyPartCount; ++i)
            {
                // Not every piece has crystals or plates
                const auto model = LoadEnemyModel(AZStd::string::format("%s%s_%s.glb.azmodel", def.m_modelPath, PartNames[i], materialName));
                if (model.IsReady())
                {
                    m_pieces.push_back({ static_cast<BodyPart>(i), kind, acquire(model, material) });
                }
            }
            if (kind == PieceKind::Body)
            {
                // Only those who throw have one
                const auto rock = LoadEnemyModel(AZStd::string::format("%srock_%s.glb.azmodel", def.m_modelPath, materialName));
                if (rock.IsReady())
                {
                    m_rock.m_mesh = acquire(rock, material);
                    m_meshes->SetVisible(m_rock.m_mesh, false);
                }
            }
        }
        AZ_Error("Enemies", !m_pieces.empty(), "Could not load the models %s", def.m_modelPath);

        // Older engine versions leave the source extension out of the product name
        auto cube = LoadEnemyModel("objects/cube.fbx.azmodel");
        if (!cube.IsReady())
        {
            cube = LoadEnemyModel("objects/cube.azmodel");
        }
        const auto glow = LoadEnemyMaterial("materials/powers/power_glow.azmaterial");
        if (cube.IsReady() && glow.IsReady())
        {
            m_barCenter = cube->GetAabb().GetCenter();
            m_barSize = cube->GetAabb().GetExtents().GetMax(AZ::Vector3(0.001f));
            const auto makeBar = [&](const AZ::Color& color, float power)
            {
                const AZ::Data::Instance<AZ::RPI::Material> material = AZ::RPI::Material::Create(glow);
                material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("baseColor.color")), color);
                material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("emissive.color")), color);
                material->SetPropertyValue(material->FindPropertyIndex(AZ::Name("emissive.intensity")), power);
                material->Compile();
                AZ::Render::MeshHandleDescriptor descriptor(cube, material);
                descriptor.m_isRayTracingEnabled = false;
                descriptor.m_excludeFromReflectionCubeMaps = true;
                MeshHandle mesh = m_meshes->AcquireMesh(descriptor);
                m_meshes->SetVisible(mesh, false);
                return mesh;
            };
            m_healthBar = makeBar(AZ::Color(0.95f, 0.07f, 0.10f, 1.0f), 3.6f);
            m_healthBack = makeBar(AZ::Color(0.03f, 0.01f, 0.04f, 1.0f), 0.0f);
        }

        m_lights = AZ::RPI::Scene::GetFeatureProcessorForEntity<AZ::Render::PointLightFeatureProcessorInterface>(enemyId);
        if (m_lights)
        {
            m_light = m_lights->AcquireLight();
            m_lights->SetAttenuationRadius(m_light, 6.0f);
        }
    }

    void EnemyVisuals::Deactivate()
    {
        if (m_meshes)
        {
            for (Piece& piece : m_pieces)
            {
                m_meshes->ReleaseMesh(piece.m_mesh);
            }
            for (MeshHandle* bar : { &m_healthBar, &m_healthBack, &m_rock.m_mesh })
            {
                if (bar->IsValid())
                {
                    m_meshes->ReleaseMesh(*bar);
                }
            }
        }
        if (m_lights && m_light.IsValid())
        {
            m_lights->ReleaseLight(m_light);
        }
        m_effects.Deactivate();
        m_pieces.clear();
        m_rock = {};
        m_meshes = nullptr;
        m_lights = nullptr;
    }

    void EnemyVisuals::Update(EnemyState state, uint8_t stateCount, uint8_t attack, float health, float armor, float deltaTime)
    {
        if (m_meshes == nullptr || m_pieces.empty())
        {
            return;
        }

        AZ::Vector3 place = AZ::Vector3::CreateZero();
        AZ::TransformBus::EventResult(place, m_enemyId, &AZ::TransformBus::Events::GetWorldTranslation);
        attack = AZStd::min<uint8_t>(attack, EnemyAttackCount - 1);
        if (m_isFirstUpdate)
        {
            // Somebody who joins later sees everybody as they are now
            m_isFirstUpdate = false;
            m_stateCount = stateCount;
            m_stateSeconds = 100.0f;
            m_hasShownHit = true;
            m_built = state == EnemyState::Sleep || state == EnemyState::Dead ? 0.0f : 1.0f;
            m_lastPlace = place;
            m_health = health;
            m_lastHealth = health;
            m_armor = armor;
            m_guard = armor > 0.0f ? 1.0f : 0.0f;
            m_lastPose = GetStandPose(m_def->m_kind, 0.0f, m_guard);
        }
        m_stateSeconds += deltaTime;
        m_totalSeconds += deltaTime;
        if (stateCount != m_stateCount)
        {
            m_stateCount = stateCount;
            m_stateSeconds = 0.0f;
            m_hasShownHit = false;
            OnStateChanged(state);
        }

        if (health < m_lastHealth - 0.001f)
        {
            m_flinchSpeed = 5.0f + 14.0f * AZStd::min(m_lastHealth - health, 0.4f);
            m_glow = 1.0f;
        }
        m_lastHealth = health;
        m_health = health > m_health ? health : AZ::Lerp(m_health, health, AZStd::min(deltaTime * 9.0f, 1.0f));

        if (m_armor > 0.0f && armor <= 0.0f)
        {
            PowerDef crash;
            crash.m_kind = PowerKind::Slam;
            crash.m_element = PowerElement::Earth;
            crash.m_radius = 1.6f;
            const AZ::Vector3 middle = place + AZ::Vector3::CreateAxisZ(m_def->m_bodyHeight);
            m_effects.PlayCast(crash, 0, middle, middle);
        }
        m_armor = armor;
        m_guard = AZ::Lerp(m_guard, armor > 0.0f ? 1.0f : 0.0f, AZStd::min(deltaTime * 6.0f, 1.0f));

        // Steps follow the way that it really went
        const AZ::Vector3 moved = place - m_lastPlace;
        m_lastPlace = place;
        const float distance = AZ::Vector3(moved.GetX(), moved.GetY(), 0.0f).GetLength();
        const float speed = deltaTime > 0.0f && distance < 2.0f ? distance / deltaTime : 0.0f;
        const float walk = state == EnemyState::Chase || state == EnemyState::Return ? AZ::GetClamp(speed / (m_def->m_speed * 0.7f), 0.0f, 1.0f) : 0.0f;
        m_walkAmount = AZ::Lerp(m_walkAmount, walk, AZStd::min(deltaTime * 7.0f, 1.0f));
        m_walkCycle += AZStd::min(distance, 0.5f) / m_def->m_strideLength;
        m_walkCycle = m_walkCycle > 64.0f ? m_walkCycle - 64.0f : m_walkCycle;

        UpdateBody(state, attack, deltaTime);
        const bool showsHealth = state != EnemyState::Sleep && state != EnemyState::Dead && (health < 0.999f || state != EnemyState::Return);
        DrawHealth(place + AZ::Vector3::CreateAxisZ(m_def->m_barHeight), showsHealth, m_health);
        m_effects.Tick(deltaTime);
    }

    void EnemyVisuals::OnStateChanged(EnemyState state)
    {
        const AZ::Vector3 chest = m_lastPlace + AZ::Vector3::CreateAxisZ(m_def->m_bodyHeight + 0.2f);
        if (state == EnemyState::Wake)
        {
            m_glow = 1.0f;
            m_effects.PlayHit(m_def->m_element, m_lastPlace + AZ::Vector3::CreateAxisZ(0.4f));
        }
        else if (state == EnemyState::Stagger)
        {
            m_effects.PlayHit(PowerElement::Lightning, chest);
        }
        else if (state == EnemyState::Dead)
        {
            PowerDef burst;
            burst.m_kind = PowerKind::Slam;
            burst.m_element = m_def->m_element;
            burst.m_radius = 1.8f;
            m_effects.PlayCast(burst, 0, chest, chest);
        }
    }

    void EnemyVisuals::UpdateBody(EnemyState state, uint8_t attack, float deltaTime)
    {
        AZ::Transform place = AZ::Transform::CreateIdentity();
        AZ::TransformBus::EventResult(place, m_enemyId, &AZ::TransformBus::Events::GetWorldTM);
        place.SetUniformScale(1.0f);

        // The pose
        BodyPose pose = GetStandPose(m_def->m_kind, m_totalSeconds, m_guard);
        AddWalk(m_def->m_kind, pose, m_walkCycle, m_walkAmount);
        float charge = 0.0f;
        if (state == EnemyState::Attack)
        {
            const EnemyAttackDef& def = m_def->m_attacks[attack];
            pose = GetAttackPose(m_def->m_kind, attack, def, m_stateSeconds, pose);
            charge = m_stateSeconds < def.m_hitSeconds ? m_stateSeconds / def.m_hitSeconds : 0.0f;
            if (!m_hasShownHit && m_stateSeconds >= def.m_hitSeconds)
            {
                m_hasShownHit = true;
                if (def.m_hit.m_kind == PowerKind::Slam)
                {
                    const AZ::Vector3 target = place.TransformPoint(AZ::Vector3(0.0f, def.m_hit.m_range, 0.1f));
                    m_effects.PlayCast(def.m_hit, 0, target, target);
                }
            }
        }
        else if (state == EnemyState::Stagger)
        {
            pose = GetStaggerPose(m_def->m_kind, m_stateSeconds, m_def->m_staggerSeconds, pose);
        }
        // An attack has its own timing; everything else flows into each other
        const bool isExact = state == EnemyState::Attack && m_stateSeconds > 0.15f;
        m_lastPose = isExact ? pose : BodyPose::Blend(m_lastPose, pose, AZStd::min(deltaTime * 14.0f, 1.0f));

        // A hit shakes the upper body, as a spring
        m_flinchSpeed += (-m_flinch * 260.0f - m_flinchSpeed * 14.0f) * AZStd::min(deltaTime, 0.03f);
        m_flinch += m_flinchSpeed * AZStd::min(deltaTime, 0.03f);
        BodyPose drawn = m_lastPose;
        const bool isMachine = m_def->m_kind == EnemyKind::Drone;
        drawn[isMachine ? BodyPart::Pelvis : BodyPart::Chest] += AZ::Vector3(38.0f, 10.0f, 16.0f) * m_flinch;
        drawn[BodyPart::Head] += AZ::Vector3(50.0f, -14.0f, 0.0f) * m_flinch;

        // Between a heap and a body: the pieces rise one after another, and fall all at once
        const bool isStanding = state != EnemyState::Sleep && state != EnemyState::Dead;
        const float buildSpeed = isStanding ? 1.0f / (m_def->m_wakeSeconds * 0.9f) : 1.0f / 0.75f;
        m_built = AZ::GetClamp(m_built + (isStanding ? buildSpeed : -buildSpeed) * deltaTime, 0.0f, 1.0f);

        const bool isLoose = IsLoose(m_def->m_kind);
        if (!isLoose)
        {
            drawn = BodyPose::Blend(GetRestPose(m_def->m_kind), drawn, EaseInOut(m_built));
        }
        if (isMachine)
        {
            m_spin = AZ::Wrap(m_spin + 1500.0f * m_built * m_built * deltaTime, 0.0f, 360.0f);
            AddSpin(drawn, m_spin);
        }
        const BodyTransforms& heap = GetHeap();
        BodyTransforms body = GetBody(m_def->m_kind, drawn);
        for (size_t i = 0; isLoose && i < BodyPartCount; ++i)
        {
            // Magic holds the pieces, so each of them floats a bit
            const float phase = m_totalSeconds * 2.1f + static_cast<float>(i) * 1.7f;
            body[i].SetTranslation(body[i].GetTranslation() + AZ::Vector3(0.0f, 0.0f, 0.012f * AZ::Sin(phase)));
            if (m_built >= 1.0f)
            {
                continue;
            }
            float amount = 0.0f;
            float arc = 0.0f;
            if (isStanding)
            {
                const float order = static_cast<float>((i * 5) % BodyPartCount) / BodyPartCount * 0.45f;
                amount = EaseInOut((m_built - order) / 0.55f);
                arc = 0.35f * AZ::Sin(amount * AZ::Constants::Pi);
            }
            else
            {
                // Falls like a stone
                const float fallen = 1.0f - m_built;
                amount = AZStd::max(0.0f, 1.0f - fallen * fallen * 1.25f);
            }
            const AZ::Vector3 position = heap[i].GetTranslation().Lerp(body[i].GetTranslation(), amount) + AZ::Vector3::CreateAxisZ(arc);
            body[i] = AZ::Transform::CreateFromQuaternionAndTranslation(heap[i].GetRotation().Slerp(body[i].GetRotation(), amount).GetNormalized(), position);
        }

        m_glow = AZStd::max(0.0f, m_glow - deltaTime * 3.0f);
        const float life = isStanding ? 1.0f : (state == EnemyState::Sleep ? 0.35f : AZStd::max(0.0f, 1.0f - m_stateSeconds * 1.6f));
        const float pulse = 0.85f + 0.15f * AZ::Sin(m_totalSeconds * (state == EnemyState::Sleep ? 1.3f : 3.5f));
        const float light = life * pulse * (1.0f + 1.6f * m_glow + 1.4f * charge * charge);
        // The remains go into the ground before it comes back
        const float sink = state == EnemyState::Dead ? EaseInOut((m_stateSeconds - m_def->m_sinkStart) / 4.0f) : 0.0f;
        DrawBody(place, body, light, sink);
        DrawRock(place, body, state, attack, deltaTime);
    }

    void EnemyVisuals::DrawBody(const AZ::Transform& place, const BodyTransforms& body, float light, float sink)
    {
        for (Piece& piece : m_pieces)
        {
            const bool visible = sink < 0.99f && !(piece.m_kind == PieceKind::Glow && light <= 0.01f) && !(piece.m_kind == PieceKind::Plate && m_armor <= 0.0f);
            m_meshes->SetVisible(piece.m_mesh, visible);
            if (visible)
            {
                AZ::Transform world = place * body[static_cast<size_t>(piece.m_part)];
                world.SetTranslation(world.GetTranslation() - AZ::Vector3::CreateAxisZ(sink * 0.9f));
                // The crystals grow a little with their light and shrink when it goes out
                const float scale = piece.m_kind == PieceKind::Glow ? AZ::GetClamp(0.75f + 0.25f * light, 0.05f, 1.3f) * AZStd::min(1.0f, light * 4.0f) : 1.0f;
                m_meshes->SetTransform(piece.m_mesh, world, AZ::Vector3(AZStd::max(scale, 0.01f)));
            }
        }
        if (m_lights && m_light.IsValid())
        {
            const AZ::Transform& chest = body[static_cast<size_t>(BodyPart::Chest)];
            m_lights->SetPosition(m_light, place.TransformPoint(chest.TransformPoint(AZ::Vector3(0.0f, 0.75f, 0.5f))));
            m_lights->SetRgbIntensity(m_light,
                AZ::Render::PhotometricColor<AZ::Render::PointLightFeatureProcessorInterface::PhotometricUnitType>(m_def->m_lightColor * (14.0f * light)));
        }
    }

    void EnemyVisuals::DrawRock(const AZ::Transform& place, const BodyTransforms& body, EnemyState state, uint8_t attack, float deltaTime)
    {
        if (!m_rock.m_mesh.IsValid())
        {
            return;
        }
        if (m_rock.m_isFlying)
        {
            m_rock.m_secondsLeft -= deltaTime;
            m_rock.m_isFlying = m_rock.m_secondsLeft > 0.0f;
            m_rock.m_position += m_rock.m_velocity * deltaTime;
            const AZ::Quaternion turn = AZ::Quaternion::CreateRotationX(m_totalSeconds * 9.0f) * AZ::Quaternion::CreateRotationZ(m_totalSeconds * 4.0f);
            m_meshes->SetTransform(m_rock.m_mesh, AZ::Transform::CreateFromQuaternionAndTranslation(turn, m_rock.m_position));
            m_meshes->SetVisible(m_rock.m_mesh, m_rock.m_isFlying);
            return;
        }

        // The hand pulls a rock out of the ground and lifts it
        const EnemyAttackDef& def = m_def->m_attacks[attack];
        const float grown = EaseInOut(m_stateSeconds / (def.m_hitSeconds * 0.5f));
        const bool isHeld = state == EnemyState::Attack && def.m_hit.m_kind == PowerKind::Projectile && !m_hasShownHit && grown > 0.05f;
        m_meshes->SetVisible(m_rock.m_mesh, isHeld);
        if (isHeld)
        {
            const AZ::Transform hand = place * body[static_cast<size_t>(BodyPart::RightFist)] * AZ::Transform::CreateTranslation(AZ::Vector3(0.0f, 0.12f, -1.02f));
            m_meshes->SetTransform(m_rock.m_mesh, hand, AZ::Vector3(grown));
        }
    }

    void EnemyVisuals::PlayShot(uint8_t attack, uint16_t shotId, const AZ::Vector3& origin, const AZ::Vector3& target)
    {
        if (m_meshes == nullptr || attack >= EnemyAttackCount)
        {
            return;
        }
        const PowerDef& hit = m_def->m_attacks[attack].m_hit;
        m_effects.PlayCast(hit, shotId, origin, target);
        if (m_rock.m_mesh.IsValid())
        {
            m_rock.m_isFlying = true;
            m_rock.m_shotId = shotId;
            m_rock.m_position = origin;
            m_rock.m_velocity = (target - origin).GetNormalizedSafe() * hit.m_speed;
            m_rock.m_secondsLeft = hit.m_range / hit.m_speed;
        }
    }

    void EnemyVisuals::PlayShotImpact(uint8_t attack, uint16_t shotId, const AZ::Vector3& position)
    {
        if (m_meshes == nullptr || attack >= EnemyAttackCount)
        {
            return;
        }
        m_effects.PlayImpact(m_def->m_attacks[attack].m_hit, shotId, position);
        if (m_rock.m_shotId == shotId)
        {
            m_rock.m_isFlying = false;
        }
    }

    void EnemyVisuals::DrawHealth(const AZ::Vector3& head, bool visible, float health)
    {
        if (!m_healthBar.IsValid() || !m_healthBack.IsValid())
        {
            return;
        }
        AZ::Transform camera = AZ::Transform::CreateIdentity();
        const auto* viewports = AZ::RPI::ViewportContextRequests::Get();
        const auto viewport = viewports ? viewports->GetDefaultViewportContext() : nullptr;
        if (viewport)
        {
            camera = viewport->GetCameraTransform();
        }
        visible = visible && viewport && camera.GetTranslation().GetDistance(head) < 40.0f;
        m_meshes->SetVisible(m_healthBack, visible);
        m_meshes->SetVisible(m_healthBar, visible && health > 0.005f);
        if (!visible)
        {
            return;
        }

        // Looks at the camera. The red part is a bit closer to it, and starts at the left end.
        const AZ::Quaternion rotation = camera.GetRotation();
        const AZ::Vector3 right = rotation.TransformVector(AZ::Vector3::CreateAxisX());
        const AZ::Vector3 back = rotation.TransformVector(AZ::Vector3::CreateAxisY(-1.0f));
        PlaceBar(m_healthBack, AZ::Transform::CreateFromQuaternionAndTranslation(rotation, head), AZ::Vector3(HealthBarWidth + 0.05f, 0.01f, 0.13f));
        const float width = HealthBarWidth * AZ::GetClamp(health, 0.005f, 1.0f);
        PlaceBar(m_healthBar, AZ::Transform::CreateFromQuaternionAndTranslation(rotation, head + back * 0.02f - right * ((HealthBarWidth - width) * 0.5f)),
            AZ::Vector3(width, 0.01f, 0.08f));
    }

    void EnemyVisuals::PlaceBar(MeshHandle& bar, const AZ::Transform& place, const AZ::Vector3& size)
    {
        const AZ::Vector3 scale = size / m_barSize;
        const AZ::Vector3 offset = place.GetRotation().TransformVector(m_barCenter * scale);
        m_meshes->SetTransform(bar, AZ::Transform::CreateFromQuaternionAndTranslation(place.GetRotation(), place.GetTranslation() - offset), scale);
    }
}
