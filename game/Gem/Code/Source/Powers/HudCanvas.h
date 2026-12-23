/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Powers/PowerTypes.h>
#include <AzCore/Component/EntityId.h>
#include <AzCore/Math/Color.h>
#include <AzCore/Math/Vector2.h>

namespace MultiplayerSample
{
    //! A screen overlay that gets built in code. Positions are in pixels, relative to the middle of the bottom edge of the screen.
    class HudCanvas
    {
    public:
        static const AZ::Color PanelColor;
        static AZ::Color GetSlotColor(PowerElement element);

        void Create();
        void Destroy();
        bool IsValid() const;
        //! Canvases with a higher order are in front. This one also stays when another level gets loaded.
        void SetOrder(int order);
        AZ::Vector2 GetSize() const;

        AZ::EntityId AddImage(const char* name, float left, float top, float right, float bottom, const AZ::Color& color);
        AZ::EntityId AddText(const char* name, float left, float top, float right, float bottom, const char* text, float size);

        static void Place(AZ::EntityId element, float left, float top, float right, float bottom);
        //! Returns false when there is no such picture.
        static bool SetPicture(AZ::EntityId image, const char* path);
        static void SetImageColor(AZ::EntityId image, const AZ::Color& color);
        static void SetTextColor(AZ::EntityId text, const AZ::Color& color);

    private:
        AZ::EntityId m_canvas;
    };
}
