/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 * 
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/AutoGen/NetworkSimplePlayerCameraComponent.AutoComponent.h>
#include <AzCore/Component/TickBus.h>
#include <AzFramework/Physics/Common/PhysicsTypes.h>

#if AZ_TRAIT_CLIENT
#   include <AzFramework/Input/Events/InputChannelEventListener.h>
#endif

namespace AzPhysics
{
    class SceneInterface;
}

namespace MultiplayerSample
{
    class NetworkSimplePlayerCameraComponentController
        : public NetworkSimplePlayerCameraComponentControllerBase
        , private AZ::TickBus::Handler
#if AZ_TRAIT_CLIENT
        , private AzFramework::InputChannelEventListener
#endif
    {
    public:
        NetworkSimplePlayerCameraComponentController(NetworkSimplePlayerCameraComponent& parent);

        void OnActivate(Multiplayer::EntityIsMigrating entityIsMigrating);
        void OnDeactivate(Multiplayer::EntityIsMigrating entityIsMigrating);

        float GetCameraYaw() const;
        float GetCameraPitch() const;
        float GetCameraRoll() const;

        float GetCameraYawPrevious() const;
        float GetCameraPitchPrevious() const;
        float GetCameraRollPrevious() const;

        AZ::Transform GetCameraTransform(bool collisionEnabled) const;

        void SetSprintMode(bool sprintMode);

    private:
        //! AZ::TickBus interface
        //! @{
        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;
        int GetTickOrder() override;
        //! @}

        //! Takes over the level's camera. In a small level the player can appear before the camera does.
        bool FindActiveCamera();

        //! maxDistance: how far the camera may go from the player.
        void ApplySpringArm(AZ::Transform& inOutTransform, float maxDistance) const;

#if AZ_TRAIT_CLIENT
        //! AzFramework::InputChannelEventListener interface
        bool OnInputChannelEventFiltered(const AzFramework::InputChannel& inputChannel) override;

        //! Where the camera is drawn: smooth between two network inputs, and as far away as the mouse wheel says.
        AZ::Transform GetViewTransform(float deltaTime);

        float m_wantedDistance = 0.0f; //!< Meters, set by the mouse wheel
        float m_viewDistance = 0.0f; //!< On its way to the wanted distance
        float m_viewHeight = 0.0f; //!< Height of the feet that the camera follows softly
        bool m_hasViewHeight = false;
#endif

        AZ::EntityId m_activeCameraId;
        AZ::Entity* m_activeCameraEntity = nullptr;
        bool m_waitingForCamera = false;
        bool m_aiEnabled = false;
        bool m_sprinting = false;
        float m_originalFov = 0.0f;
        float m_currentFov = 0.0f;
        float m_currentZoom = 0.0f;
        AzPhysics::SceneInterface* m_physicsSceneInterface = nullptr;
        AzPhysics::SceneHandle m_physicsSceneHandle = AzPhysics::InvalidSceneHandle;
        mutable float m_springArmDist = 0.0f;
    };
}
