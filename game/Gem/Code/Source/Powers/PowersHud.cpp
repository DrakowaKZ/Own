/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Powers/PowersHud.h>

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
        // Pixels relative to the middle of the bottom edge of the screen
        constexpr float SlotSize = 72.0f;
        constexpr float SlotGap = 12.0f;
        constexpr float SlotBottom = -40.0f;
        constexpr float SlotTop = SlotBottom - SlotSize;
        constexpr float BarWidth = PowerCount * SlotSize + (PowerCount - 1) * SlotGap;
        constexpr float BarBottom = SlotTop - 14.0f;
        constexpr float BarTop = BarBottom - 12.0f;

        const AZ::Color PanelColor(0.03f, 0.04f, 0.08f, 0.75f);
        const AZ::Color EnergyColor(0.25f, 0.75f, 1.0f, 1.0f);

        AZ::Color GetSlotColor(PowerElement element)
        {
            switch (element)
            {
            case PowerElement::Fire:
                return AZ::Color(0.75f, 0.20f, 0.04f, 0.9f);
            case PowerElement::Guard:
                return AZ::Color(0.70f, 0.48f, 0.08f, 0.9f);
            case PowerElement::Lightning:
                return AZ::Color(0.32f, 0.22f, 0.85f, 0.9f);
            default:
                return AZ::Color(0.05f, 0.48f, 0.58f, 0.9f);
            }
        }

        void AddComponent(AZ::Entity& element, const AZ::TypeId& type)
        {
            element.Deactivate();
            element.CreateComponent(type);
            element.Activate();
        }

        void Place(AZ::EntityId element, float left, float top, float right, float bottom)
        {
            UiTransform2dBus::Event(element, &UiTransform2dBus::Events::SetOffsets, UiTransform2dInterface::Offsets(left, top, right, bottom));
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

    void PowersHud::Create()
    {
        Destroy();
        UiCanvasManagerBus::BroadcastResult(m_canvas, &UiCanvasManagerBus::Events::CreateCanvas);
        if (!m_canvas.IsValid())
        {
            return;
        }

        const float left = -BarWidth * 0.5f;
        AddImage("EnergyPanel", left - 2.0f, BarTop - 2.0f, -left + 2.0f, BarBottom + 2.0f, PanelColor);
        m_energyFill = AddImage("EnergyFill", left, BarTop, -left, BarBottom, EnergyColor);

        for (const PowerDef& power : GetPowerDefs())
        {
            const size_t index = static_cast<size_t>(power.m_id);
            const float slotLeft = left + static_cast<float>(index) * (SlotSize + SlotGap);
            const float slotRight = slotLeft + SlotSize;
            Slot& slot = m_slots[index];
            slot.m_background = AddImage("Slot", slotLeft, SlotTop, slotRight, SlotBottom, GetSlotColor(power.m_element));
            slot.m_cooldownCover = AddImage("Cooldown", slotLeft, SlotTop, slotRight, SlotTop, PanelColor);
            slot.m_key = AddText("Key", slotLeft, SlotTop, slotRight, SlotBottom, power.m_keyLabel, 34.0f);
            AddText("Name", slotLeft - 6.0f, SlotBottom + 2.0f, slotRight + 6.0f, SlotBottom + 26.0f, power.m_displayName, 18.0f);
        }
    }

    void PowersHud::Destroy()
    {
        if (m_canvas.IsValid())
        {
            UiCanvasManagerBus::Broadcast(&UiCanvasManagerBus::Events::UnloadCanvas, m_canvas);
            m_canvas.SetInvalid();
        }
    }

    void PowersHud::Update(float energy, const AZStd::array<float, PowerCount>& cooldowns)
    {
        if (!m_canvas.IsValid())
        {
            return;
        }

        const float left = -BarWidth * 0.5f;
        Place(m_energyFill, left, BarTop, left + BarWidth * AZStd::clamp(energy / MaxEnergy, 0.0f, 1.0f), BarBottom);

        for (const PowerDef& power : GetPowerDefs())
        {
            const size_t index = static_cast<size_t>(power.m_id);
            const Slot& slot = m_slots[index];
            const float slotLeft = left + static_cast<float>(index) * (SlotSize + SlotGap);
            const float waiting = power.m_cooldown > 0.0f ? AZStd::clamp(cooldowns[index] / power.m_cooldown, 0.0f, 1.0f) : 0.0f;
            Place(slot.m_cooldownCover, slotLeft, SlotTop, slotLeft + SlotSize, SlotTop + SlotSize * waiting);

            // Powers that cost more energy than is left look faded
            const float alpha = energy >= power.m_energyCost ? 1.0f : 0.3f;
            AZ::Color slotColor = GetSlotColor(power.m_element);
            slotColor.SetA(slotColor.GetA() * alpha);
            UiImageBus::Event(slot.m_background, &UiImageBus::Events::SetColor, slotColor);
            UiTextBus::Event(slot.m_key, &UiTextBus::Events::SetColor, AZ::Color(1.0f, 1.0f, 1.0f, alpha));
        }
    }

    AZ::EntityId PowersHud::AddImage(const char* name, float left, float top, float right, float bottom, const AZ::Color& color)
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

    AZ::EntityId PowersHud::AddText(const char* name, float left, float top, float right, float bottom, const AZStd::string& text, float size)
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
