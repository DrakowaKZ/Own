/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Components/Enemies/EnemyComponent.h>

#include <Source/Components/NetworkHealthComponent.h>
#include <Source/Components/Powers/PlayerPowersComponent.h>
#include <Multiplayer/Components/NetBindComponent.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Interface/Interface.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Time/ITime.h>
#include <AzFramework/Physics/PhysicsScene.h>
#include <AzFramework/Physics/RigidBodyBus.h>
#include <AzFramework/Physics/Common/PhysicsSceneQueries.h>

namespace MultiplayerSample
{
    namespace
    {
        AZStd::vector<EnemyComponent*> s_enemies;

#if AZ_TRAIT_SERVER
        constexpr AZ::TimeMs UpdateMs{ 33 };

        AZ::Vector3 Flat(const AZ::Vector3& v)
        {
            return AZ::Vector3(v.GetX(), v.GetY(), 0.0f);
        }

        AzPhysics::SceneQueryHits QueryWorld(const AzPhysics::SceneQueryRequest& request)
        {
            if (auto* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get())
            {
                const AzPhysics::SceneHandle sceneHandle = sceneInterface->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName);
                if (sceneHandle != AzPhysics::InvalidSceneHandle)
                {
                    return sceneInterface->QueryScene(sceneHandle, &request);
                }
            }
            return {};
        }

        bool FindGround(const AZ::Vector3& place, float& outHeight)
        {
            constexpr float Up = 1.3f;
            AzPhysics::RayCastRequest request;
            request.m_start = place + AZ::Vector3::CreateAxisZ(Up);
            request.m_direction = AZ::Vector3::CreateAxisZ(-1.0f);
            request.m_distance = Up + 1.6f;
            request.m_queryType = AzPhysics::SceneQuery::QueryType::Static;
            const AzPhysics::SceneQueryHits result = QueryWorld(request);
            if (!result || !result.m_hits[0].IsValid())
            {
                return false;
            }
            outHeight = result.m_hits[0].m_position.GetZ();
            return true;
        }

        bool IsBlocked(const AZ::Vector3& place, const AZ::Vector3& direction, float distance, float radius)
        {
            const AZ::Vector3 start = place + AZ::Vector3::CreateAxisZ(radius + 0.65f);
            const AzPhysics::ShapeCastRequest request = AzPhysics::ShapeCastRequestHelpers::CreateSphereCastRequest(radius,
                AZ::Transform::CreateTranslation(start), direction, distance, AzPhysics::SceneQuery::QueryType::Static);
            const AzPhysics::SceneQueryHits result = QueryWorld(request);
            return result && result.m_hits[0].IsValid();
        }
#endif
    }

    void EnemyComponent::Reflect(AZ::ReflectContext* context)
    {
        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<EnemyComponent, EnemyComponentBase>()
                ->Version(1);
        }
        EnemyComponentBase::Reflect(context);
    }

    void EnemyComponent::OnActivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        s_enemies.push_back(this);
#if AZ_TRAIT_CLIENT
        m_isSolid = true;
        m_visuals.Activate(GetEntityId(), GetDef());
        AZ::TickBus::Handler::BusConnect();
#endif
    }

    void EnemyComponent::OnDeactivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
#if AZ_TRAIT_CLIENT
        AZ::TickBus::Handler::BusDisconnect();
        m_visuals.Deactivate();
#endif
        s_enemies.erase(AZStd::remove(s_enemies.begin(), s_enemies.end(), this), s_enemies.end());
    }

    const EnemyDef& EnemyComponent::GetDef() const
    {
        return GetEnemyDef(static_cast<EnemyKind>(GetKind()));
    }

    EnemyState EnemyComponent::GetEnemyState() const
    {
        return static_cast<EnemyState>(GetState());
    }

    bool EnemyComponent::IsAnyAwakeNear(const AZ::Vector3& position, float distance)
    {
        for (const EnemyComponent* enemy : s_enemies)
        {
            const EnemyState state = enemy->GetEnemyState();
            if (state != EnemyState::Sleep && state != EnemyState::Dead &&
                enemy->GetEntity()->GetTransform()->GetWorldTranslation().GetDistance(position) < distance)
            {
                return true;
            }
        }
        return false;
    }

#if AZ_TRAIT_CLIENT
    void EnemyComponent::OnTick(float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
        const auto* health = GetEntity()->FindComponent<NetworkHealthComponent>();
        m_visuals.Update(GetEnemyState(), GetStateCount(), GetAttackIndex(), health->GetHealth() / GetDef().m_health, static_cast<float>(GetArmor()) * 0.01f, deltaTime);

        // Nobody bumps into the remains. The controller does the same on the server.
        const bool solid = GetEnemyState() != EnemyState::Dead;
        if (solid != m_isSolid && !HasController())
        {
            m_isSolid = solid;
            Physics::RigidBodyRequestBus::Event(GetEntityId(),
                solid ? &Physics::RigidBodyRequestBus::Events::EnablePhysics : &Physics::RigidBodyRequestBus::Events::DisablePhysics);
        }
    }
#endif

#if AZ_TRAIT_CLIENT
    void EnemyComponent::HandleRPC_Shot([[maybe_unused]] AzNetworking::IConnection* invokingConnection, const uint8_t& attack,
        const uint16_t& shotId, const AZ::Vector3& origin, const AZ::Vector3& target)
    {
        m_visuals.PlayShot(attack, shotId, origin, target);
    }

    void EnemyComponent::HandleRPC_ShotImpact([[maybe_unused]] AzNetworking::IConnection* invokingConnection, const uint8_t& attack,
        const uint16_t& shotId, const AZ::Vector3& position)
    {
        m_visuals.PlayShotImpact(attack, shotId, position);
    }
#endif

    EnemyComponentController::EnemyComponentController(EnemyComponent& parent)
        : EnemyComponentControllerBase(parent)
    {
    }

    void EnemyComponentController::OnActivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
#if AZ_TRAIT_SERVER
        if (IsNetEntityRoleAuthority())
        {
            const AZ::Transform& place = GetEntity()->GetTransform()->GetWorldTM();
            m_home = place.GetTranslation();
            m_position = m_home;
            const AZ::Vector3 front = place.GetBasisY();
            m_homeHeading = AZ::Atan2(-front.GetX(), front.GetY());
            m_heading = m_homeHeading;
            m_random.SetSeed(static_cast<AZ::u64>(GetEntityId()));
            GetNetworkHealthComponentController()->SetHealth(GetParent().GetDef().m_health);
            SetArmorLeft(GetParent().GetDef().m_armor);
            m_circleSide = m_random.GetRandomFloat() < 0.5f ? -1.0f : 1.0f;
            m_lastUpdateMs = AZ::GetElapsedTimeMs();
            m_updateEvent.Enqueue(UpdateMs, true);
        }
#endif
    }

    void EnemyComponentController::OnDeactivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
#if AZ_TRAIT_SERVER
        m_updateEvent.RemoveFromQueue();
        m_shots.clear();
#endif
    }

#if AZ_TRAIT_SERVER
    void EnemyComponentController::SetEnemyState(EnemyState state)
    {
        SetState(static_cast<uint8_t>(state));
        SetStateCount(static_cast<uint8_t>(GetStateCount() + 1));
        m_stateSeconds = 0.0f;
        m_hitCount = 0;
        if (state == EnemyState::Wake)
        {
            WakePack();
        }
    }

    AZ::Vector3 EnemyComponentController::GetFront() const
    {
        return AZ::Vector3(-AZ::Sin(m_heading), AZ::Cos(m_heading), 0.0f);
    }

    void EnemyComponentController::SetArmorLeft(float armor)
    {
        const float full = GetParent().GetDef().m_armor;
        m_armorLeft = AZStd::max(0.0f, armor);
        // The last bit still counts as armor
        SetArmor(full > 0.0f ? static_cast<uint8_t>(AZStd::min(100.0f, ceilf(100.0f * m_armorLeft / full))) : 0);
    }

    void EnemyComponentController::WakePack()
    {
        const EnemyDef& def = GetParent().GetDef();
        for (EnemyComponent* other : s_enemies)
        {
            if (other != &GetParent() && other->GetKind() == GetParent().GetKind() && other->GetEnemyState() == EnemyState::Sleep &&
                other->GetEntity()->GetTransform()->GetWorldTranslation().GetDistance(m_position) < def.m_packDistance)
            {
                if (auto* controller = static_cast<EnemyComponentController*>(other->GetController()))
                {
                    controller->m_targetId = m_targetId;
                    controller->SetEnemyState(EnemyState::Wake); // This one wakes those who are near it
                }
            }
        }
    }

    bool EnemyComponentController::CanAttackNow() const
    {
        const uint32_t limit = GetParent().GetDef().m_packAttackers;
        uint32_t attackers = 0;
        for (EnemyComponent* other : s_enemies)
        {
            if (limit > 0 && other != &GetParent() && other->GetKind() == GetParent().GetKind() && other->GetEnemyState() == EnemyState::Attack)
            {
                const auto* controller = static_cast<const EnemyComponentController*>(other->GetController());
                // The next one may start when the last one has hit
                attackers += controller && controller->m_targetId == m_targetId && controller->m_hitCount == 0 ? 1 : 0;
            }
        }
        return limit == 0 || attackers < limit;
    }

    bool EnemyComponentController::CanSee(const AZ::Vector3& targetPlace) const
    {
        const EnemyAttackDef& attack = GetParent().GetDef().m_attacks[0];
        if (attack.m_hit.m_kind != PowerKind::Projectile)
        {
            return true;
        }
        AzPhysics::RayCastRequest request;
        request.m_start = m_position + AZ::Vector3::CreateAxisZ(m_lift + attack.m_shotOrigin.GetZ());
        const AZ::Vector3 way = targetPlace + AZ::Vector3::CreateAxisZ(1.1f) - request.m_start;
        request.m_distance = way.GetLength();
        request.m_direction = way.GetNormalizedSafe();
        request.m_queryType = AzPhysics::SceneQuery::QueryType::Static;
        const AzPhysics::SceneQueryHits result = QueryWorld(request);
        return !(result && result.m_hits[0].IsValid());
    }

    PlayerPowersComponent* EnemyComponentController::FindTarget(float maxDistance) const
    {
        const EnemyDef& def = GetParent().GetDef();
        PlayerPowersComponent* nearest = nullptr;
        float nearestDistance = maxDistance;
        for (PlayerPowersComponent* player : PlayerPowersComponent::GetAll())
        {
            const AZ::Vector3 place = player->GetEntity()->GetTransform()->GetWorldTranslation();
            const float distance = place.GetDistance(m_position);
            if (player->IsNetEntityRoleAuthority() && !player->IsDown() && distance < nearestDistance &&
                place.GetDistance(m_home) < def.m_leashDistance)
            {
                nearest = player;
                nearestDistance = distance;
            }
        }
        return nearest;
    }

    PlayerPowersComponent* EnemyComponentController::GetTarget() const
    {
        // Players come and go, so look for the one with this id instead of keeping a pointer
        for (PlayerPowersComponent* player : PlayerPowersComponent::GetAll())
        {
            if (player->GetEntityId() == m_targetId && !player->IsDown())
            {
                const AZ::Vector3 place = player->GetEntity()->GetTransform()->GetWorldTranslation();
                return place.GetDistance(m_home) < GetParent().GetDef().m_leashDistance ? player : nullptr;
            }
        }
        return nullptr;
    }

    float EnemyComponentController::TurnTo(const AZ::Vector3& place, float deltaTime, float speedScale)
    {
        const AZ::Vector3 way = Flat(place - m_position);
        if (way.GetLength() < 0.05f)
        {
            return 0.0f;
        }
        const float left = AZ::Wrap(AZ::Atan2(-way.GetX(), way.GetY()) - m_heading, -AZ::Constants::Pi, AZ::Constants::Pi);
        const float turn = AZ::DegToRad(GetParent().GetDef().m_turnSpeed) * speedScale * deltaTime;
        m_heading = AZ::Wrap(m_heading + AZ::GetClamp(left, -turn, turn), -AZ::Constants::Pi, AZ::Constants::Pi);
        return AZ::Abs(left);
    }

    bool EnemyComponentController::Move(const AZ::Vector3& step)
    {
        const float length = step.GetLength();
        if (length < 0.0001f)
        {
            return true;
        }
        const float radius = GetParent().GetDef().m_radius;
        // Straight ahead first, then around what stands in the way
        for (const float angle : { 0.0f, 35.0f, -35.0f, 70.0f, -70.0f })
        {
            const AZ::Vector3 direction = AZ::Quaternion::CreateRotationZ(AZ::DegToRad(angle)).TransformVector(step / length);
            const AZ::Vector3 place = m_position + direction * length;
            float height = 0.0f;
            if (IsBlocked(m_position, direction, length + 0.35f, radius) || !FindGround(place, height) ||
                AZ::Abs(height - m_position.GetZ()) > 0.35f + length * 1.2f)
            {
                continue;
            }
            m_position = AZ::Vector3(place.GetX(), place.GetY(), height);
            return true;
        }
        return false;
    }

    AZ::Vector3 EnemyComponentController::GetSeparation() const
    {
        // Keep some room between two enemies
        AZ::Vector3 way = AZ::Vector3::CreateZero();
        for (const EnemyComponent* other : s_enemies)
        {
            if (other == &GetParent() || other->GetEnemyState() == EnemyState::Dead)
            {
                continue;
            }
            const AZ::Vector3 apart = Flat(m_position - other->GetEntity()->GetTransform()->GetWorldTranslation());
            const float distance = apart.GetLength();
            const float room = GetParent().GetDef().m_radius + other->GetDef().m_radius + 0.8f;
            if (distance > 0.01f && distance < room)
            {
                way += apart / distance * (1.0f - distance / room) * 1.6f;
            }
        }
        return way;
    }

    void EnemyComponentController::Circle(const AZ::Vector3& targetPlace, float distance, float deltaTime)
    {
        const EnemyDef& def = GetParent().GetDef();
        if (def.m_circleSpeed <= 0.0f || distance < 0.05f)
        {
            return;
        }
        const AZ::Vector3 forward = Flat(targetPlace - m_position) / distance;
        const AZ::Vector3 side(-forward.GetY(), forward.GetX(), 0.0f);
        // A pack stays around its prey, the others only care about not being too near
        const float approach = AZ::GetClamp((distance - def.m_keepDistance) * 0.6f, -1.5f, def.m_packAttackers > 0 ? 1.0f : 0.0f);
        const AZ::Vector3 way = side * m_circleSide + forward * approach + GetSeparation();
        if (!Move(way.GetNormalizedSafe() * def.m_circleSpeed * (approach < -0.5f ? 1.4f : 1.0f) * deltaTime))
        {
            m_circleSide = -m_circleSide;
        }
    }

    void EnemyComponentController::WalkTo(const AZ::Vector3& place, float deltaTime)
    {
        const EnemyDef& def = GetParent().GetDef();
        const float angle = TurnTo(place, deltaTime, 1.0f);
        AZ::Vector3 way = Flat(place - m_position).GetNormalizedSafe();
        way += GetSeparation();
        const float speed = def.m_speed * AZStd::max(0.0f, AZ::Cos(AZStd::min(angle, AZ::Constants::HalfPi)));
        const AZ::Vector3 before = m_position;
        Move(way.GetNormalizedSafe() * speed * deltaTime);
        m_strandedSeconds = m_position.GetDistance(before) > speed * deltaTime * 0.2f ? 0.0f : m_strandedSeconds + deltaTime;
    }

    void EnemyComponentController::StartAttack(float distance)
    {
        const EnemyDef& def = GetParent().GetDef();
        SetAttackIndex(m_random.GetRandomFloat() < (distance < def.m_closeDistance ? def.m_closeChance : def.m_farChance) ? 1 : 0);
        SetEnemyState(EnemyState::Attack);
    }

    void EnemyComponentController::Hit()
    {
        const PowerDef& hit = GetParent().GetDef().m_attacks[GetAttackIndex()].m_hit;
        const AZ::Vector3 front = GetFront();
        const bool isSlam = hit.m_kind == PowerKind::Slam;
        HitArea(GetEntityId(), hit, m_position + front * (isSlam ? hit.m_range : 0.0f) + AZ::Vector3::CreateAxisZ(isSlam ? 0.0f : 1.0f), front);
    }

    void EnemyComponentController::Shoot(const PlayerPowersComponent* target)
    {
        const uint8_t index = GetAttackIndex();
        const EnemyAttackDef& attack = GetParent().GetDef().m_attacks[index];
        const AZ::Vector3 origin = m_position + AZ::Vector3::CreateAxisZ(m_lift) +
            AZ::Quaternion::CreateRotationZ(m_heading).TransformVector(attack.m_shotOrigin);
        AZ::Vector3 direction = GetFront();
        if (target)
        {
            // Never backwards, even when the target has run around it
            const AZ::Vector3 way = target->GetEntity()->GetTransform()->GetWorldTranslation() + AZ::Vector3::CreateAxisZ(1.0f) - origin;
            direction = way.GetNormalizedSafe().Dot(direction) > 0.4f ? way.GetNormalizedSafe() : direction;
        }
        ++m_shotId;
        m_shots.push_back({ index, { &attack.m_hit, m_shotId, origin, direction, attack.m_hit.m_range } });
        RPC_Shot(index, m_shotId, origin, origin + direction * attack.m_hit.m_range);
    }

    void EnemyComponentController::UpdateShots(float deltaTime)
    {
        for (size_t i = 0; i < m_shots.size();)
        {
            if (AdvanceProjectile(GetEntityId(), m_shots[i].m_projectile, deltaTime))
            {
                ++i;
                continue;
            }
            const Shot shot = m_shots[i];
            m_shots.erase(m_shots.begin() + i);
            RPC_ShotImpact(shot.m_attack, shot.m_projectile.m_castId, shot.m_projectile.m_position);
            HitArea(GetEntityId(), *shot.m_projectile.m_power, shot.m_projectile.m_position);
        }
    }

    float EnemyComponentController::GetDamage(PowerElement element, float damage, const AZ::Vector3& attackerPlace)
    {
        constexpr float ThroughArmor = 0.15f;
        const EnemyDef& def = GetParent().GetDef();
        if (GetParent().GetEnemyState() == EnemyState::Dead)
        {
            return 0.0f;
        }
        const float scaled = element == def.m_weakElement ? damage * def.m_weakScale : damage;
        if (def.m_armor <= 0.0f)
        {
            return scaled;
        }
        const AZ::Vector3 way = Flat(attackerPlace - m_position);
        const bool isFront = way.GetLength() < 0.05f || way.GetNormalized().Dot(GetFront()) > 0.2f;
        if (m_armorLeft <= 0.0f || !isFront)
        {
            return damage;
        }
        SetArmorLeft(m_armorLeft - scaled);
        if (m_armorLeft <= 0.0f)
        {
            m_staggerPause = def.m_staggerPause;
            SetEnemyState(EnemyState::Stagger);
        }
        return damage * ThroughArmor;
    }

    void EnemyComponentController::OnBlocked()
    {
        const EnemyDef& def = GetParent().GetDef();
        const EnemyState state = GetParent().GetEnemyState();
        if (state == EnemyState::Dead || state == EnemyState::Stagger)
        {
            return;
        }
        SetArmorLeft(m_armorLeft - def.m_armor * 0.5f);
        m_staggerPause = def.m_staggerPause;
        SetEnemyState(EnemyState::Stagger);
    }

    void EnemyComponentController::OnHit(AZ::EntityId attackerId, float damage, const AZ::Vector3& pushVelocity)
    {
        const EnemyDef& def = GetParent().GetDef();
        const EnemyState state = GetParent().GetEnemyState();
        if (state == EnemyState::Dead)
        {
            return;
        }
        m_push = Flat(pushVelocity) * def.m_pushScale;
        m_targetId = attackerId;
        if (state == EnemyState::Sleep || state == EnemyState::Return)
        {
            SetEnemyState(state == EnemyState::Sleep ? EnemyState::Wake : EnemyState::Chase);
        }
        else if (state != EnemyState::Wake && damage >= def.m_staggerDamage && m_staggerPause <= 0.0f)
        {
            m_staggerPause = def.m_staggerPause;
            SetEnemyState(EnemyState::Stagger);
        }
    }

    void EnemyComponentController::SetSolid(bool solid)
    {
        Physics::RigidBodyRequestBus::Event(GetEntityId(),
            solid ? &Physics::RigidBodyRequestBus::Events::EnablePhysics : &Physics::RigidBodyRequestBus::Events::DisablePhysics);
    }

    void EnemyComponentController::Update()
    {
        const AZ::TimeMs now = AZ::GetElapsedTimeMs();
        const float deltaTime = AZStd::min(AZ::TimeMsToSeconds(now - m_lastUpdateMs), 0.2f);
        m_lastUpdateMs = now;

        const EnemyDef& def = GetParent().GetDef();
        auto* health = GetNetworkHealthComponentController();
        EnemyState state = GetParent().GetEnemyState();
        m_stateSeconds += deltaTime;
        m_staggerPause -= deltaTime;
        m_pauseSeconds -= deltaTime;
        UpdateShots(deltaTime);

        // Machines take off when they wake up, and sink when something hits them hard
        const bool isDown = state == EnemyState::Sleep || state == EnemyState::Dead;
        const float lift = isDown ? 0.0f : state == EnemyState::Stagger ? def.m_hoverHeight * 0.25f : def.m_hoverHeight;
        const float climb = (state == EnemyState::Dead ? 9.0f : state == EnemyState::Stagger ? 4.0f : 2.2f) * deltaTime;
        m_lift += AZ::GetClamp(lift - m_lift, -climb, climb);

        if (state != EnemyState::Dead && health->GetHealth() <= 0.0f)
        {
            SetEnemyState(EnemyState::Dead);
            SetSolid(false);
            m_push = AZ::Vector3::CreateZero();
            state = EnemyState::Dead;
        }

        if (state != EnemyState::Dead && m_push.GetLength() > 0.1f)
        {
            Move(m_push * deltaTime);
            m_push *= AZStd::max(0.0f, 1.0f - 6.0f * deltaTime);
        }

        PlayerPowersComponent* target = GetTarget();
        const AZ::Vector3 targetPlace = target ? target->GetEntity()->GetTransform()->GetWorldTranslation() : m_home;
        const float distance = Flat(targetPlace - m_position).GetLength();
        switch (state)
        {
        case EnemyState::Sleep:
            m_searchSeconds -= deltaTime;
            if (m_searchSeconds <= 0.0f)
            {
                m_searchSeconds = 0.25f;
                if (const PlayerPowersComponent* found = FindTarget(def.m_wakeDistance))
                {
                    m_targetId = found->GetEntityId();
                    SetEnemyState(EnemyState::Wake);
                }
            }
            break;

        case EnemyState::Wake:
            TurnTo(targetPlace, deltaTime, 0.7f);
            if (m_stateSeconds >= def.m_wakeSeconds)
            {
                SetEnemyState(EnemyState::Chase);
            }
            break;

        case EnemyState::Chase:
            if (target == nullptr || m_strandedSeconds > 6.0f)
            {
                const PlayerPowersComponent* next = m_strandedSeconds > 6.0f ? nullptr : FindTarget(def.m_wakeDistance);
                m_strandedSeconds = 0.0f;
                if (next != nullptr)
                {
                    m_targetId = next->GetEntityId();
                }
                else
                {
                    SetEnemyState(EnemyState::Return);
                }
            }
            else if (distance > def.m_attackDistance * (m_isCircling ? 1.0f : 0.85f) || !CanSee(targetPlace))
            {
                m_isCircling = false;
                WalkTo(targetPlace, deltaTime);
            }
            else
            {
                m_strandedSeconds = 0.0f;
                m_isCircling = def.m_circleSpeed > 0.0f;
                const bool isInReach = def.m_attacks[0].m_hit.m_kind == PowerKind::Projectile || AZ::Abs(targetPlace.GetZ() - m_position.GetZ()) < 2.5f;
                if (TurnTo(targetPlace, deltaTime, 1.0f) < 0.5f && m_pauseSeconds <= 0.0f && isInReach && CanAttackNow())
                {
                    StartAttack(distance);
                }
                else
                {
                    Circle(targetPlace, distance, deltaTime);
                }
            }
            break;

        case EnemyState::Attack:
        {
            const EnemyAttackDef& attack = def.m_attacks[GetAttackIndex()];
            const bool isShot = attack.m_hit.m_kind == PowerKind::Projectile;
            // It follows the target only in the first part of the windup, so that a step aside works
            if (m_stateSeconds < attack.m_hitSeconds * 0.6f || isShot)
            {
                TurnTo(targetPlace, deltaTime, 0.8f);
            }
            else if (m_hitCount == 0 && m_stateSeconds < attack.m_hitSeconds && distance > 1.6f)
            {
                Move(GetFront() * attack.m_lungeSpeed * deltaTime);
            }
            if (m_hitCount < attack.m_shotCount && m_stateSeconds >= attack.m_hitSeconds + attack.m_shotSeconds * static_cast<float>(m_hitCount))
            {
                ++m_hitCount;
                if (isShot)
                {
                    Shoot(target);
                }
                else
                {
                    Hit(); // A shield can stop it, which ends this attack
                }
            }
            if (GetParent().GetEnemyState() == EnemyState::Attack && m_stateSeconds >= attack.m_seconds)
            {
                m_pauseSeconds = def.m_pauseSeconds * m_random.GetRandomFloat() * 2.0f;
                m_circleSide = m_random.GetRandomFloat() < 0.5f ? -1.0f : 1.0f;
                SetEnemyState(EnemyState::Chase);
            }
            break;
        }

        case EnemyState::Stagger:
            if (m_stateSeconds >= def.m_staggerSeconds)
            {
                SetEnemyState(EnemyState::Chase);
            }
            break;

        case EnemyState::Return:
            health->SetHealth(AZStd::min(def.m_health, health->GetHealth() + 25.0f * deltaTime));
            if (const PlayerPowersComponent* found = m_stateSeconds > 3.0f ? FindTarget(def.m_wakeDistance * 0.7f) : nullptr)
            {
                m_targetId = found->GetEntityId();
                SetEnemyState(EnemyState::Chase);
            }
            else if (Flat(m_home - m_position).GetLength() > 0.6f && m_strandedSeconds < 5.0f)
            {
                WalkTo(m_home, deltaTime);
            }
            else
            {
                m_strandedSeconds = 0.0f;
                health->SetHealth(def.m_health);
                SetArmorLeft(def.m_armor);
                SetEnemyState(EnemyState::Sleep);
            }
            break;

        case EnemyState::Dead:
            if (m_stateSeconds >= def.m_deadSeconds)
            {
                m_stateSeconds = def.m_deadSeconds - 3.0f; // Look again a bit later
                m_position = m_home;
                m_heading = m_homeHeading;
                if (FindTarget(30.0f) == nullptr)
                {
                    health->SetHealth(def.m_health);
                    SetArmorLeft(def.m_armor);
                    SetEnemyState(EnemyState::Sleep);
                    SetSolid(true);
                }
            }
            break;
        }

        const AZ::Transform place = AZ::Transform::CreateFromQuaternionAndTranslation(AZ::Quaternion::CreateRotationZ(m_heading),
            m_position + AZ::Vector3::CreateAxisZ(m_lift));
        if (!GetEntity()->GetTransform()->GetWorldTM().IsClose(place, 0.0005f))
        {
            GetEntity()->GetTransform()->SetWorldTM(place);
        }
    }
#endif
}
