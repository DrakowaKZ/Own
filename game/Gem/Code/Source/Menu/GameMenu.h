/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Powers/HudCanvas.h>
#include <AzFramework/Input/Buses/Requests/InputSystemCursorRequestBus.h>
#include <AzFramework/Input/Events/InputChannelEventListener.h>
#include <AzCore/std/containers/array.h>

namespace MultiplayerSample
{
    //! The menu that the Escape key opens, in every level. Client only. The world goes on behind it.
    class GameMenu
        : private AzFramework::InputChannelEventListener
    {
    public:
        GameMenu();

        void Activate();
        void Deactivate();
        void Update();

        //! The hero stands still while the menu is open.
        static bool IsOpen();

    private:
        enum class Button : uint8_t
        {
            Resume,
            Quit,
            Count
        };
        static constexpr size_t ButtonCount = static_cast<size_t>(Button::Count);

        bool OnInputChannelEventFiltered(const AzFramework::InputChannel& inputChannel) override;

        void Open();
        void Close();
        void Press(Button button);
        Button FindButtonAtCursor() const;

        HudCanvas m_canvas;
        AZStd::array<AZ::EntityId, ButtonCount> m_buttons;
        AZ::Vector2 m_size = AZ::Vector2::CreateZero();
        Button m_marked = Button::Count;
        Button m_pressed = Button::Count; //!< Where the mouse button went down
        AzFramework::SystemCursorState m_cursorBefore = AzFramework::SystemCursorState::Unknown;
    };
}
