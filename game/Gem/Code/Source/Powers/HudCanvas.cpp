/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Powers/HudCanvas.h>

#include <vector>
#include <AzCore/Component/Entity.h>
#include <LyShine/UiBase.h>
#include <LyShine/UiComponentTypes.h>
#include <LyShine/Bus/UiCanvasBus.h>
#include <LyShine/Bus/UiCanvasManagerBus.h>
#include <LyShine/Bus/UiImageBus.h>
#include <LyShine/Bus/UiTextBus.h>
#include <LyShine/Bus/UiTransform2dBus.h>
#include <LyShine/Bus/UiTransformBus.h>

namespace MultiplayerSample
{
    namespace
    {
        void AddComponent(AZ::Entity& element, const AZ::TypeId& type)
        {
            element.Deactivate();
            element.CreateComponent(type);
            element.Activate();
        }

        AZ::Entity* AddElement(AZ::EntityId canvas, const char* name, const AZ::TypeId& visual)
        {
            AZ::Entity* element = nullptr;
            UiCanvasBus::EventResult(element, canvas, &UiCanvasBus::Events::CreateChildElement, name);
            if (element)
            {
                AddComponent(*element, LyShine::UiTransform2dComponentUuid);
                AddComponent(*element, visual);
                UiTransform2dBus::Event(element->GetId(), &UiTransform2dBus::Events::SetAnchors,
                    UiTransform2dInterface::Anchors(0.5f, 1.0f, 0.5f, 1.0f), false, false);
            }
            return element;
        }
    }

    const AZ::Color HudCanvas::PanelColor(0.03f, 0.04f, 0.08f, 0.75f);

    AZ::Color HudCanvas::GetSlotColor(PowerElement element)
    {
        switch (element)
        {
        case PowerElement::Fire:
            return AZ::Color(0.75f, 0.20f, 0.04f, 0.9f);
        case PowerElement::Guard:
            return AZ::Color(0.70f, 0.48f, 0.08f, 0.9f);
        case PowerElement::Lightning:
            return AZ::Color(0.32f, 0.22f, 0.85f, 0.9f);
        case PowerElement::Steel:
            return AZ::Color(0.16f, 0.32f, 0.62f, 0.9f);
        case PowerElement::Arcane:
            return AZ::Color(0.55f, 0.12f, 0.58f, 0.9f);
        case PowerElement::Earth:
            return AZ::Color(0.58f, 0.27f, 0.06f, 0.9f);
        default:
            return AZ::Color(0.05f, 0.48f, 0.58f, 0.9f);
        }
    }

    void HudCanvas::Create()
    {
        Destroy();
        UiCanvasManagerBus::BroadcastResult(m_canvas, &UiCanvasManagerBus::Events::CreateCanvas);
    }

    void HudCanvas::Destroy()
    {
        if (m_canvas.IsValid())
        {
            UiCanvasManagerBus::Broadcast(&UiCanvasManagerBus::Events::UnloadCanvas, m_canvas);
            m_canvas.SetInvalid();
        }
    }

    bool HudCanvas::IsValid() const
    {
        return m_canvas.IsValid();
    }

    void HudCanvas::SetOrder(int order)
    {
        UiCanvasBus::Event(m_canvas, &UiCanvasBus::Events::SetDrawOrder, order);
        UiCanvasBus::Event(m_canvas, &UiCanvasBus::Events::SetKeepLoadedOnLevelUnload, true);
    }

    AZ::Vector2 HudCanvas::GetSize() const
    {
        AZ::Vector2 size(1920.0f, 1080.0f);
        UiCanvasBus::EventResult(size, m_canvas, &UiCanvasBus::Events::GetCanvasSize);
        return size;
    }

    bool HudCanvas::SetPicture(AZ::EntityId image, const char* path)
    {
        bool isFound = false;
        UiImageBus::EventResult(isFound, image, &UiImageBus::Events::SetSpritePathnameIfExists, AZStd::string(path));
        return isFound;
    }

    void HudCanvas::Place(AZ::EntityId element, float left, float top, float right, float bottom)
    {
        UiTransform2dBus::Event(element, &UiTransform2dBus::Events::SetOffsets, UiTransform2dInterface::Offsets(left, top, right, bottom));
    }

    void HudCanvas::SetImageColor(AZ::EntityId image, const AZ::Color& color)
    {
        UiImageBus::Event(image, &UiImageBus::Events::SetColor, color);
    }

    void HudCanvas::SetTextColor(AZ::EntityId text, const AZ::Color& color)
    {
        UiTextBus::Event(text, &UiTextBus::Events::SetColor, color);
    }

    AZ::EntityId HudCanvas::AddImage(const char* name, float left, float top, float right, float bottom, const AZ::Color& color)
    {
        AZ::Entity* element = AddElement(m_canvas, name, LyShine::UiImageComponentUuid);
        if (element == nullptr)
        {
            return AZ::EntityId();
        }
        Place(element->GetId(), left, top, right, bottom);
        UiImageBus::Event(element->GetId(), &UiImageBus::Events::SetColor, color);
        return element->GetId();
    }

    AZ::EntityId HudCanvas::AddText(const char* name, float left, float top, float right, float bottom, const char* text, float size)
    {
        AZ::Entity* element = AddElement(m_canvas, name, LyShine::UiTextComponentUuid);
        if (element == nullptr)
        {
            return AZ::EntityId();
        }
        const AZ::EntityId id = element->GetId();
        Place(id, left, top, right, bottom);
        UiTextBus::Event(id, &UiTextBus::Events::SetFont, "fonts/roboto/roboto-regular.font");
        UiTextBus::Event(id, &UiTextBus::Events::SetFontSize, size);
        UiTextBus::Event(id, &UiTextBus::Events::SetTextAlignment, IDraw2d::HAlign::Center, IDraw2d::VAlign::Center);
        UiTextBus::Event(id, &UiTextBus::Events::SetColor, AZ::Color(1.0f, 1.0f, 1.0f, 1.0f));
        UiTextBus::Event(id, &UiTextBus::Events::SetText, text);
        return id;
    }
}
