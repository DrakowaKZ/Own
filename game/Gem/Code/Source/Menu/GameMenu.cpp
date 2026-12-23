/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Menu/GameMenu.h>

#include <AzFramework/API/ApplicationAPI.h>
#include <AzFramework/Input/Devices/Keyboard/InputDeviceKeyboard.h>
#include <AzFramework/Input/Devices/Mouse/InputDeviceMouse.h>

namespace MultiplayerSample
{
    namespace
    {
        bool s_isOpen = false;

        constexpr int DrawOrder = 1100; // In front of the loading screen
        constexpr float ButtonWidth = 420.0f;
        constexpr float ButtonHeight = 72.0f;
        constexpr float ButtonStep = 92.0f;
        constexpr float FirstButton = -40.0f; // Its top, from the middle of the screen
        constexpr float FarAway = 5000.0f;    // Covers any screen

        const AZ::Color ShadeColor(0.01f, 0.01f, 0.04f, 0.72f);
        const AZ::Color ButtonColor(0.05f, 0.08f, 0.17f, 0.95f);
        const AZ::Color MarkedColor(0.05f, 0.42f, 0.55f, 0.95f);
        const AZ::Color TitleColor(0.72f, 0.90f, 1.0f, 1.0f);

        // Russian text as UTF-8 bytes: the Windows compiler would read plain Cyrillic text in the system code page
        constexpr const char* TextTitle = "\xD0\x9A\xD3\xA8\xD0\x9A \xD0\x94\xD0\x90\xD0\x9B\xD0\x90";
        constexpr const char* TextResume = "\xD0\x9F\xD1\x80\xD0\xBE\xD0\xB4\xD0\xBE\xD0\xBB\xD0\xB6\xD0\xB8\xD1\x82\xD1\x8C";
        constexpr const char* TextQuit = "\xD0\x92\xD1\x8B\xD0\xB9\xD1\x82\xD0\xB8 \xD0\xB8\xD0\xB7 \xD0\xB8\xD0\xB3\xD1\x80\xD1\x8B";
    }

    GameMenu::GameMenu()
        : AzFramework::InputChannelEventListener(false)
    {
    }

    bool GameMenu::IsOpen()
    {
        return s_isOpen;
    }

    void GameMenu::Activate()
    {
        Connect();
    }

    void GameMenu::Deactivate()
    {
        Disconnect();
        Close();
    }

    void GameMenu::Open()
    {
        m_canvas.Create();
        if (!m_canvas.IsValid())
        {
            return;
        }
        s_isOpen = true;
        m_canvas.SetOrder(DrawOrder);
        m_marked = Button::Count;
        m_pressed = Button::Count;
        m_size = m_canvas.GetSize();

        const float middle = -m_size.GetY() * 0.5f;
        m_canvas.AddImage("Shade", -FarAway, -FarAway, FarAway, FarAway, ShadeColor);
        const AZ::EntityId title = m_canvas.AddText("Title", -500.0f, middle - 210.0f, 500.0f, middle - 90.0f, TextTitle, 76.0f);
        HudCanvas::SetTextColor(title, TitleColor);
        const AZStd::array<const char*, ButtonCount> labels = { { TextResume, TextQuit } };
        for (size_t i = 0; i < ButtonCount; ++i)
        {
            const float top = middle + FirstButton + ButtonStep * static_cast<float>(i);
            m_buttons[i] = m_canvas.AddImage("Button", -ButtonWidth * 0.5f, top, ButtonWidth * 0.5f, top + ButtonHeight, ButtonColor);
            m_canvas.AddText("Label", -ButtonWidth * 0.5f, top, ButtonWidth * 0.5f, top + ButtonHeight, labels[i], 34.0f);
        }

        AzFramework::InputSystemCursorRequestBus::EventResult(m_cursorBefore, AzFramework::InputDeviceMouse::Id,
            &AzFramework::InputSystemCursorRequests::GetSystemCursorState);
        AzFramework::InputSystemCursorRequestBus::Event(AzFramework::InputDeviceMouse::Id,
            &AzFramework::InputSystemCursorRequests::SetSystemCursorState, AzFramework::SystemCursorState::UnconstrainedAndVisible);
    }

    void GameMenu::Close()
    {
        if (!s_isOpen)
        {
            return;
        }
        s_isOpen = false;
        m_canvas.Destroy();
        AzFramework::InputSystemCursorRequestBus::Event(AzFramework::InputDeviceMouse::Id,
            &AzFramework::InputSystemCursorRequests::SetSystemCursorState,
            m_cursorBefore == AzFramework::SystemCursorState::Unknown ? AzFramework::SystemCursorState::ConstrainedAndHidden : m_cursorBefore);
    }

    void GameMenu::Press(Button button)
    {
        if (button == Button::Resume)
        {
            Close();
        }
        else if (button == Button::Quit)
        {
            AzFramework::ApplicationRequests::Bus::Broadcast(&AzFramework::ApplicationRequests::ExitMainLoop);
        }
    }

    GameMenu::Button GameMenu::FindButtonAtCursor() const
    {
        AZ::Vector2 cursor = AZ::Vector2::CreateZero();
        AzFramework::InputSystemCursorRequestBus::EventResult(cursor, AzFramework::InputDeviceMouse::Id,
            &AzFramework::InputSystemCursorRequests::GetSystemCursorPositionNormalized);
        const float x = (cursor.GetX() - 0.5f) * m_size.GetX();
        const float y = (cursor.GetY() - 0.5f) * m_size.GetY();
        for (size_t i = 0; i < ButtonCount; ++i)
        {
            const float top = FirstButton + ButtonStep * static_cast<float>(i);
            if (AZ::Abs(x) <= ButtonWidth * 0.5f && y >= top && y <= top + ButtonHeight)
            {
                return static_cast<Button>(i);
            }
        }
        return Button::Count;
    }

    void GameMenu::Update()
    {
        if (!s_isOpen)
        {
            return;
        }
        if (!m_canvas.GetSize().IsClose(m_size, 0.5f))
        {
            // The window has another size now, so build everything again in its new middle
            Close();
            Open();
            return;
        }
        const Button marked = FindButtonAtCursor();
        if (marked != m_marked)
        {
            m_marked = marked;
            for (size_t i = 0; i < ButtonCount; ++i)
            {
                HudCanvas::SetImageColor(m_buttons[i], static_cast<Button>(i) == marked ? MarkedColor : ButtonColor);
            }
        }
    }

    bool GameMenu::OnInputChannelEventFiltered(const AzFramework::InputChannel& inputChannel)
    {
        const AzFramework::InputChannelId& channel = inputChannel.GetInputChannelId();
        if (channel == AzFramework::InputDeviceKeyboard::Key::Escape && inputChannel.IsStateBegan())
        {
            if (s_isOpen)
            {
                Close();
            }
            else
            {
                Open();
            }
        }
        else if (s_isOpen && channel == AzFramework::InputDeviceMouse::Button::Left)
        {
            // A button works when the mouse goes down and up on it, so that the click does not become an attack
            if (inputChannel.IsStateBegan())
            {
                m_pressed = FindButtonAtCursor();
            }
            else if (inputChannel.IsStateEnded())
            {
                const Button pressed = m_pressed;
                m_pressed = Button::Count;
                if (pressed != Button::Count && pressed == FindButtonAtCursor())
                {
                    Press(pressed);
                }
            }
        }
        // Everybody else may see the event too: a key that goes up while the menu is open must not stay down for the hero
        return false;
    }
}
