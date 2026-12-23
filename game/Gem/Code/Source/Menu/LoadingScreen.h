/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Powers/HudCanvas.h>
#include <AzFramework/API/ApplicationAPI.h>

namespace MultiplayerSample
{
    //! Covers the screen from the start of the game until the hero stands in the world. Client only.
    class LoadingScreen
        : private AzFramework::LevelSystemLifecycleNotificationBus::Handler
    {
    public:
        void Activate();
        void Deactivate();
        void Update(float deltaTime);

    private:
        // AzFramework::LevelSystemLifecycleNotificationBus
        void OnLoadingStart(const char* levelName) override;
        void OnLoadingComplete(const char* levelName) override;

        void Show();
        void Layout();
        //! The engine's status text would lie on top of the picture.
        void HideStatusText();
        void RestoreStatusText();
        //! How far the loading really is, from 0 to 1.
        float GetProgress(float deltaTime);

        HudCanvas m_canvas;
        AZ::EntityId m_back;
        AZ::EntityId m_picture;
        AZ::EntityId m_frame;
        AZ::EntityId m_track;
        AZ::EntityId m_fill;
        AZ::EntityId m_text;
        AZ::Vector2 m_size = AZ::Vector2::CreateZero();
        bool m_hasPicture = false;
        bool m_isLoading = true;
        bool m_isLevelLoading = false;
        bool m_isLevelReady = false;
        float m_shown = 0.0f;
        float m_heroSeconds = 0.0f;
        float m_calmSeconds = 0.0f;
        float m_alpha = 1.0f;
        int m_displayInfo = 0;
        bool m_hasConnectionStatus = false;
    };
}
