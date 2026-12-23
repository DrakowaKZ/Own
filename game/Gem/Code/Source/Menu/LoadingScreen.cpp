/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Menu/LoadingScreen.h>

#include <Source/Components/Powers/PlayerPowersComponent.h>
#include <Multiplayer/IMultiplayer.h>
#include <AzCore/Interface/Interface.h>

namespace MultiplayerSample
{
    namespace
    {
        constexpr int DrawOrder = 1000;
        constexpr float FarAway = 5000.0f; // Covers any screen

        // The picture of the game's owner. It is not a part of the public repository; without it the screen is plain.
        constexpr const char* PicturePath = "uicanvases/splashscreen/kokdala_loading.png";
        constexpr float PictureWidth = 1672.0f;
        constexpr float PictureHeight = 941.0f;
        // The inside of the bar that is painted on the picture, in its pixels
        constexpr float BarLeft = 58.0f;
        constexpr float BarRight = 731.0f;
        constexpr float BarTop = 882.0f;
        constexpr float BarBottom = 890.0f;

        // Russian text as UTF-8 bytes: the Windows compiler would read plain Cyrillic text in the system code page
        constexpr const char* TextLoading = "\xD0\x9A\xD3\xA8\xD0\x9A \xD0\x94\xD0\x90\xD0\x9B\xD0\x90. \xD0\x97\xD0\xB0\xD0\xB3\xD1\x80\xD1\x83\xD0\xB7\xD0\xBA\xD0\xB0 \xD0\xBC\xD0\xB8\xD1\x80\xD0\xB0";

        AZ::Color WithAlpha(float r, float g, float b, float alpha)
        {
            return AZ::Color(r, g, b, alpha);
        }
    }

    void LoadingScreen::Activate()
    {
        AzFramework::LevelSystemLifecycleNotificationBus::Handler::BusConnect();
    }

    void LoadingScreen::Deactivate()
    {
        AzFramework::LevelSystemLifecycleNotificationBus::Handler::BusDisconnect();
        m_canvas.Destroy();
    }

    void LoadingScreen::OnLoadingStart([[maybe_unused]] const char* levelName)
    {
        // Also when a later level gets loaded
        if (!m_isLoading)
        {
            m_isLoading = true;
            m_shown = 0.0f;
        }
        m_isLevelLoading = true;
        m_isLevelReady = false;
        m_heroSeconds = 0.0f;
        m_calmSeconds = 0.0f;
        m_alpha = 1.0f;
    }

    void LoadingScreen::OnLoadingComplete([[maybe_unused]] const char* levelName)
    {
        m_isLevelReady = true;
    }

    float LoadingScreen::GetProgress(float deltaTime)
    {
        const auto* multiplayer = AZ::Interface<Multiplayer::IMultiplayer>::Get();
        const bool isConnected = multiplayer && multiplayer->GetAgentType() != Multiplayer::MultiplayerAgentType::Uninitialized;
        if (m_isLevelReady && !isConnected)
        {
            return 1.0f; // A level without a hero, such as the start menu
        }

        bool hasHero = false;
        for (const PlayerPowersComponent* player : PlayerPowersComponent::GetAll())
        {
            hasHero = hasHero || player->IsNetEntityRoleAutonomous();
        }
        if (m_isLevelReady && hasHero)
        {
            // Models and pictures still arrive now, which makes the frames uneven. Go on when they are calm.
            m_heroSeconds += deltaTime;
            m_calmSeconds = deltaTime < 0.05f ? m_calmSeconds + deltaTime : 0.0f;
            if (m_calmSeconds > 1.0f || m_heroSeconds > 8.0f)
            {
                return 1.0f;
            }
            return 0.80f + 0.15f * AZ::GetClamp(m_calmSeconds, 0.0f, 1.0f);
        }
        if (m_isLevelReady)
        {
            return 0.65f;
        }
        if (m_isLevelLoading)
        {
            return 0.40f;
        }
        return isConnected ? 0.25f : 0.10f;
    }

    void LoadingScreen::Show()
    {
        m_canvas.Create();
        if (!m_canvas.IsValid())
        {
            return;
        }
        m_canvas.SetOrder(DrawOrder);
        m_back = m_canvas.AddImage("Back", -FarAway, -FarAway, FarAway, FarAway, AZ::Color(0.02f, 0.03f, 0.07f, 1.0f));
        m_picture = m_canvas.AddImage("Picture", 0.0f, 0.0f, 1.0f, 1.0f, AZ::Color(1.0f, 1.0f, 1.0f, 1.0f));
        m_hasPicture = HudCanvas::SetPicture(m_picture, PicturePath);
        m_text = m_canvas.AddText("Text", 0.0f, 0.0f, 1.0f, 1.0f, TextLoading, 40.0f);
        m_track = m_canvas.AddImage("Track", 0.0f, 0.0f, 1.0f, 1.0f, AZ::Color(1.0f, 1.0f, 1.0f, 1.0f));
        m_fill = m_canvas.AddImage("Fill", 0.0f, 0.0f, 1.0f, 1.0f, AZ::Color(1.0f, 1.0f, 1.0f, 1.0f));
    }

    void LoadingScreen::Layout()
    {
        // The picture covers the whole screen and keeps its shape. It stays at the left and the bottom, where the bar is.
        m_size = m_canvas.GetSize();
        const float scale = AZStd::max(m_size.GetX() / PictureWidth, m_size.GetY() / PictureHeight);
        const float left = -m_size.GetX() * 0.5f;
        const float top = -PictureHeight * scale;
        HudCanvas::Place(m_picture, left, top, left + PictureWidth * scale, 0.0f);
        const float barLeft = left + BarLeft * scale;
        const float barWidth = (BarRight - BarLeft) * scale;
        HudCanvas::Place(m_text, left, -m_size.GetY() * 0.5f - 60.0f, -left, -m_size.GetY() * 0.5f + 60.0f);
        HudCanvas::Place(m_track, barLeft, top + BarTop * scale, barLeft + barWidth, top + BarBottom * scale);
        HudCanvas::Place(m_fill, barLeft, top + BarTop * scale, barLeft + barWidth * m_shown, top + BarBottom * scale);

        HudCanvas::SetImageColor(m_back, WithAlpha(0.02f, 0.03f, 0.07f, m_alpha));
        HudCanvas::SetImageColor(m_picture, WithAlpha(1.0f, 1.0f, 1.0f, m_hasPicture ? m_alpha : 0.0f));
        HudCanvas::SetTextColor(m_text, WithAlpha(1.0f, 1.0f, 1.0f, m_hasPicture ? 0.0f : m_alpha));
        HudCanvas::SetImageColor(m_track, WithAlpha(0.129f, 0.165f, 0.216f, m_alpha));
        HudCanvas::SetImageColor(m_fill, WithAlpha(0.012f, 0.99f, 0.965f, m_alpha));
    }

    void LoadingScreen::Update(float deltaTime)
    {
        if (!m_isLoading)
        {
            return;
        }
        if (!m_canvas.IsValid())
        {
            Show();
            if (!m_canvas.IsValid())
            {
                return;
            }
        }

        const float progress = GetProgress(deltaTime);
        // The bar never jumps and never goes back
        const float step = AZStd::min(deltaTime, 0.1f);
        m_shown = AZStd::max(m_shown, AZStd::min(progress, m_shown + step * (progress >= 1.0f ? 1.5f : 0.45f)));
        if (m_shown >= 1.0f)
        {
            m_alpha -= step / 0.6f;
        }
        if (m_alpha <= 0.0f)
        {
            m_isLoading = false;
            m_canvas.Destroy();
            return;
        }
        Layout();
    }
}
