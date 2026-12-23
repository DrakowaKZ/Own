/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 * 
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzCore/Component/ComponentApplicationBus.h>
#include <Source/Components/NetworkAiComponent.h>
#include <Source/Components/NetworkSimplePlayerCameraComponent.h>
#include <AzCore/Component/TransformBus.h>
#include <AzFramework/Components/CameraBus.h>
#include <AzFramework/Physics/PhysicsScene.h>
#include <AzFramework/Physics/Common/PhysicsSceneQueries.h>
#include <Multiplayer/IMultiplayer.h> 

#if AZ_TRAIT_CLIENT
#   include <DebugDraw/DebugDrawBus.h>
#   include <AzFramework/Input/Devices/Mouse/InputDeviceMouse.h>
#   include <Source/Components/NetworkPlayerMovementComponent.h>
#endif

namespace MultiplayerSample
{
    AZ_CVAR(AZ::Vector3, cl_cameraOffset, AZ::Vector3(0.5f, 0.f, 1.5f), nullptr, AZ::ConsoleFunctorFlags::DontReplicate, "Offset to use for the player camera");
    AZ_CVAR(AZ::Vector3, cl_cameraColliderSize, AZ::Vector3(0.5f, 0.1f, 0.3f), nullptr, AZ::ConsoleFunctorFlags::DontReplicate, "Temporary collider size for player camera");
    AZ_CVAR(bool, cl_drawCameraCollider, false, nullptr, AZ::ConsoleFunctorFlags::DontReplicate, "Draw the camera collider");
    AZ_CVAR(bool, cl_cameraBlendingEnabled, false, nullptr, AZ::ConsoleFunctorFlags::DontReplicate, "When active, blends the camera aim angles.");
    AZ_CVAR(float, cl_cameraFovSprintModifier, 10.0f, nullptr, AZ::ConsoleFunctorFlags::DontReplicate, "Controls how much to adjust camera FOV when sprinting");
    AZ_CVAR(float, cl_cameraZoomSprintModifier, -0.3f, nullptr, AZ::ConsoleFunctorFlags::DontReplicate, "Controls how much to adjust camera zoom when sprinting");
    AZ_CVAR(float, cl_cameraSprintBlendRate, 0.25f, nullptr, AZ::ConsoleFunctorFlags::DontReplicate, "The rate at which to blend into sprint camera");

    NetworkSimplePlayerCameraComponentController::NetworkSimplePlayerCameraComponentController(NetworkSimplePlayerCameraComponent& parent)
        : NetworkSimplePlayerCameraComponentControllerBase(parent)
    {
        ;
    }

    void NetworkSimplePlayerCameraComponentController::OnActivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        m_physicsSceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();
        if (m_physicsSceneInterface)
        {
            m_physicsSceneHandle = m_physicsSceneInterface->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName);
        }

        // Synchronize aim angles with initial transform
        AZ::Vector3& aimAngles = ModifyAimAngles();
        aimAngles.SetZ(GetEntity()->GetTransform()->GetLocalRotation().GetZ());
        SetSyncAimImmediate(true);

        m_springArmDist = GetMaxFollowDistance();

        if (IsNetEntityRoleAutonomous())
        {
            m_aiEnabled = FindComponent<NetworkAiComponent>()->GetEnabled();
            if (!m_aiEnabled)
            {
                m_waitingForCamera = !FindActiveCamera();
#if AZ_TRAIT_CLIENT
                m_wantedDistance = m_viewDistance = GetMaxFollowDistance();
                AzFramework::InputChannelEventListener::Connect();
#endif
            }
        }

        AZ::TickBus::Handler::BusConnect();
    }

    bool NetworkSimplePlayerCameraComponentController::FindActiveCamera()
    {
        AZ::EntityId activeCameraId;
        Camera::CameraSystemRequestBus::BroadcastResult(activeCameraId, &Camera::CameraSystemRequestBus::Events::GetActiveCamera);
        AZ::Entity* camera = AZ::Interface<AZ::ComponentApplicationRequests>::Get()->FindEntity(activeCameraId);
        if (camera == nullptr || camera->GetState() != AZ::Entity::State::Active)
        {
            return false;
        }

        m_activeCameraEntity = camera;
        m_activeCameraId = activeCameraId;
        Camera::CameraRequestBus::EventResult(m_originalFov, activeCameraId, &Camera::CameraRequestBus::Events::GetFovDegrees);
        m_currentFov = m_originalFov;
        return true;
    }

    void NetworkSimplePlayerCameraComponentController::OnDeactivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
#if AZ_TRAIT_CLIENT
        AzFramework::InputChannelEventListener::Disconnect();
#endif
        if(AZ::TickBus::Handler::BusIsConnected())
        { 
            AZ::TickBus::Handler::BusDisconnect();
        }
    }

    float NetworkSimplePlayerCameraComponentController::GetCameraYaw() const
    {
        return GetAimAngles().GetZ();
    }

    float NetworkSimplePlayerCameraComponentController::GetCameraPitch() const
    {
        return GetAimAngles().GetX();
    }

    float NetworkSimplePlayerCameraComponentController::GetCameraRoll() const
    {
        return GetAimAngles().GetY();
    }

    float NetworkSimplePlayerCameraComponentController::GetCameraYawPrevious() const
    {
        return GetAimAnglesPrevious().GetZ();
    }

    float NetworkSimplePlayerCameraComponentController::GetCameraPitchPrevious() const
    {
        return GetAimAnglesPrevious().GetX();
    }

    float NetworkSimplePlayerCameraComponentController::GetCameraRollPrevious() const
    {
        return GetAimAnglesPrevious().GetY();
    }

    AZ::Transform NetworkSimplePlayerCameraComponentController::GetCameraTransform(bool collisionEnabled) const
    {
        // exclude roll from any rotation calculations
        const AZ::Quaternion targetYaw = AZ::Quaternion::CreateRotationZ(GetCameraYaw());
        const AZ::Quaternion targetRotation = targetYaw * AZ::Quaternion::CreateRotationX(GetCameraPitch());
        AZ::Quaternion aimRotation = targetRotation;

        if (IsNetEntityRoleAutonomous() && cl_cameraBlendingEnabled)
        {
            const float blendFactor = Multiplayer::GetMultiplayer()->GetCurrentBlendFactor();

            if (!GetSyncAimImmediate() && !AZ::IsClose(blendFactor, 1.0f))
            {
                const AZ::Quaternion prevRotation = AZ::Quaternion::CreateRotationZ(GetCameraYawPrevious()) * AZ::Quaternion::CreateRotationX(GetCameraPitchPrevious());
                if (!prevRotation.IsClose(targetRotation))
                {
                    aimRotation = prevRotation.Slerp(targetRotation, blendFactor).GetNormalized();
                }
            }
        }

        const AZ::Vector3 targetTranslation = GetEntity()->GetTransform()->GetWorldTM().GetTranslation();
        const AZ::Vector3 cameraPivotOffset = targetYaw.TransformVector(cl_cameraOffset);

        if (collisionEnabled)
        { 
            AZ::Transform cameraTransform = AZ::Transform::CreateFromQuaternionAndTranslation(aimRotation, targetTranslation + cameraPivotOffset);
            ApplySpringArm(cameraTransform, GetMaxFollowDistance());
            return cameraTransform;
        }
        else
        { 
            const AZ::Vector3 cameraOffset = cameraPivotOffset + aimRotation.TransformVector(AZ::Vector3(0.f, GetMaxFollowDistance(), 0.f));
            return AZ::Transform::CreateFromQuaternionAndTranslation(aimRotation, targetTranslation + cameraOffset);
        }
    }

    void NetworkSimplePlayerCameraComponentController::SetSprintMode(bool sprintMode)
    {
        m_sprinting = sprintMode;
    }

    void NetworkSimplePlayerCameraComponentController::OnTick([[maybe_unused]] float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
        if (m_activeCameraEntity != nullptr &&
            AZ::Interface<AZ::ComponentApplicationRequests>::Get()->FindEntity(m_activeCameraId) != m_activeCameraEntity)
        {
            // The camera left together with its level, the next level brings its own
            m_activeCameraEntity = nullptr;
            m_waitingForCamera = true;
        }

        if (m_waitingForCamera)
        {
            m_waitingForCamera = !FindActiveCamera();
        }

        if (m_activeCameraEntity != nullptr && m_activeCameraEntity->GetState() == AZ::Entity::State::Active)
        {
            const float targetZoom = m_sprinting ? cl_cameraZoomSprintModifier : 0.0f;
            m_currentZoom += (targetZoom - m_currentZoom) * cl_cameraSprintBlendRate;
            const float targetFov = m_sprinting ? m_originalFov + cl_cameraFovSprintModifier : m_originalFov;
            m_currentFov += (targetFov - m_currentFov) * cl_cameraSprintBlendRate;
            Camera::CameraRequestBus::Event(m_activeCameraEntity->GetId(), &Camera::CameraRequestBus::Events::SetFovDegrees, m_currentFov);

#if AZ_TRAIT_CLIENT
            const AZ::Transform transform = GetViewTransform(deltaTime);
#else
            const AZ::Transform transform = GetCameraTransform(GetEnableCollision());
#endif
            m_activeCameraEntity->GetTransform()->SetWorldTM(transform);
        }

        if (GetSyncAimImmediate())
        {
            SetSyncAimImmediate(false);

            if (!m_activeCameraEntity && !m_waitingForCamera)
            {
                // the server no longer needs to tick after the initial sync
                AZ::TickBus::Handler::BusDisconnect();
            }
        }
    }

#if AZ_TRAIT_CLIENT
    bool NetworkSimplePlayerCameraComponentController::OnInputChannelEventFiltered(const AzFramework::InputChannel& inputChannel)
    {
        if (inputChannel.GetInputChannelId() == AzFramework::InputDeviceMouse::Movement::Z && inputChannel.GetValue() != 0.0f)
        {
            constexpr float NearestDistance = 1.2f;
            constexpr float FarthestDistance = 8.0f;
            constexpr float NotchFactor = 1.16f;
            // Turning the wheel away from the hand brings the camera closer. Some mice report many small turns instead of notches.
            constexpr float NotchValue = 120.0f;
            const float notches = AZ::GetClamp(inputChannel.GetValue() / NotchValue, -4.0f, 4.0f);
            m_wantedDistance = AZ::GetClamp(m_wantedDistance * powf(NotchFactor, -notches), NearestDistance, FarthestDistance);
        }
        return false;
    }

    AZ::Transform NetworkSimplePlayerCameraComponentController::GetViewTransform(float deltaTime)
    {
        NetworkPlayerMovementComponentController::SmoothView view;
        if (const auto* movement = NetworkPlayerMovementComponentController::FindAutonomous(*GetEntity()))
        {
            view = movement->GetSmoothView();
        }
        AZ::Vector3 feet = GetEntity()->GetTransform()->GetWorldTranslation() + view.m_offset;

        // The camera follows jumps and steps softly
        constexpr float HeightSpeed = 16.0f;
        constexpr float LargestDelay = 0.6f;
        constexpr float TeleportHeight = 3.0f;
        if (!m_hasViewHeight || AZStd::abs(feet.GetZ() - m_viewHeight) > TeleportHeight)
        {
            m_viewHeight = feet.GetZ();
            m_hasViewHeight = true;
        }
        m_viewHeight += (feet.GetZ() - m_viewHeight) * (1.0f - expf(-HeightSpeed * deltaTime));
        m_viewHeight = AZ::GetClamp(m_viewHeight, feet.GetZ() - LargestDelay, feet.GetZ() + LargestDelay);
        feet.SetZ(m_viewHeight);

        constexpr float ZoomSpeed = 10.0f;
        m_viewDistance += (m_wantedDistance - m_viewDistance) * (1.0f - expf(-ZoomSpeed * deltaTime));

        const AZ::Quaternion yaw = AZ::Quaternion::CreateRotationZ(GetCameraYaw() + view.m_yaw);
        AZ::Transform transform = AZ::Transform::CreateFromQuaternionAndTranslation(
            yaw * AZ::Quaternion::CreateRotationX(GetCameraPitch() + view.m_pitch), feet + yaw.TransformVector(cl_cameraOffset));
        if (GetEnableCollision())
        {
            ApplySpringArm(transform, m_viewDistance);
        }
        else
        {
            transform.SetTranslation(transform.GetTranslation() - transform.GetBasisY() * m_viewDistance);
        }
        return transform;
    }
#endif

    void NetworkSimplePlayerCameraComponentController::ApplySpringArm(AZ::Transform& inOutTransform, float maxDistance) const
    {
        // TODO replace cl_cameraColliderSize with dynamic box based on the camera near plane world dimensions
        const AZ::EntityId ignoreEntityId = GetEntityId();
        const AZ::Vector3 cameraPivot = inOutTransform.GetTranslation();
        const AZ::Vector3 direction = -inOutTransform.GetBasisY();
        float distance = maxDistance + m_currentZoom;

        // trace from the target to the camera position
        auto request = AzPhysics::ShapeCastRequestHelpers::CreateBoxCastRequest(
                    cl_cameraColliderSize, inOutTransform, direction, maxDistance,
                    AzPhysics::SceneQuery::QueryType::StaticAndDynamic,
                    AzPhysics::CollisionGroup::All, 
                    [ignoreEntityId](const AzPhysics::SimulatedBody* body, [[maybe_unused]] const Physics::Shape* shape)
                    {
                        return body->GetEntityId() != ignoreEntityId ? AzPhysics::SceneQuery::QueryHitType::Block
                                                             : AzPhysics::SceneQuery::QueryHitType::None;
                    });
        AzPhysics::SceneQueryHits result = m_physicsSceneInterface->QueryScene(m_physicsSceneHandle, &request);
        if (result && !result.m_hits.empty())
        {
            // include the collision offset so we are not intersecting the surface
            distance = result.m_hits[0].m_distance - GetCollisionOffset();
            distance = AZ::GetClamp(distance, GetMinFollowDistance(), maxDistance);
        }
        m_springArmDist = (m_springArmDist + distance) * 0.5f;

        inOutTransform.SetTranslation(cameraPivot + direction * m_springArmDist);

#if AZ_TRAIT_CLIENT
        if (cl_drawCameraCollider && distance < maxDistance)
        {
            if (auto debugDraw = DebugDraw::DebugDrawRequestBus::FindFirstHandler(); debugDraw != nullptr)
            {
                const AZ::Vector3 colliderSize = cl_cameraColliderSize;
                debugDraw->DrawObb(
                    AZ::Obb::CreateFromPositionRotationAndHalfLengths(
                        inOutTransform.GetTranslation(),
                        inOutTransform.GetRotation(),
                        colliderSize * 0.5f),
                    AZ::Color(1.f,0.f,0.f,0.1f), 
                    1.f);
            }

            inOutTransform.SetTranslation(cameraPivot + direction * maxDistance);
        }
#endif
    }

    int NetworkSimplePlayerCameraComponentController::GetTickOrder()
    {
        return AZ::TICK_PRE_RENDER;
    }
}
