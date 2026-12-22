/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Powers/PowersHud.h>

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

        const AZ::Color EnergyColor(0.25f, 0.75f, 1.0f, 1.0f);
    }

    void PowersHud::Create()
    {
        m_canvas.Create();
        if (!m_canvas.IsValid())
        {
            return;
        }

        const float left = -BarWidth * 0.5f;
        m_canvas.AddImage("EnergyPanel", left - 2.0f, BarTop - 2.0f, -left + 2.0f, BarBottom + 2.0f, HudCanvas::PanelColor);
        m_energyFill = m_canvas.AddImage("EnergyFill", left, BarTop, -left, BarBottom, EnergyColor);

        for (const PowerDef& power : GetPowerDefs())
        {
            const size_t index = static_cast<size_t>(power.m_id);
            const float slotLeft = left + static_cast<float>(index) * (SlotSize + SlotGap);
            const float slotRight = slotLeft + SlotSize;
            Slot& slot = m_slots[index];
            slot.m_background = m_canvas.AddImage("Slot", slotLeft, SlotTop, slotRight, SlotBottom, HudCanvas::GetSlotColor(power.m_element));
            slot.m_cooldownCover = m_canvas.AddImage("Cooldown", slotLeft, SlotTop, slotRight, SlotTop, HudCanvas::PanelColor);
            slot.m_key = m_canvas.AddText("Key", slotLeft, SlotTop, slotRight, SlotBottom, power.m_keyLabel, 34.0f);
            m_canvas.AddText("Name", slotLeft - 6.0f, SlotBottom + 2.0f, slotRight + 6.0f, SlotBottom + 26.0f, power.m_displayName, 18.0f);
        }
    }

    void PowersHud::Destroy()
    {
        m_canvas.Destroy();
    }

    void PowersHud::Update(float energy, const AZStd::array<float, PowerCount>& cooldowns)
    {
        if (!m_canvas.IsValid())
        {
            return;
        }

        const float left = -BarWidth * 0.5f;
        HudCanvas::Place(m_energyFill, left, BarTop, left + BarWidth * AZStd::clamp(energy / MaxEnergy, 0.0f, 1.0f), BarBottom);

        for (const PowerDef& power : GetPowerDefs())
        {
            const size_t index = static_cast<size_t>(power.m_id);
            const Slot& slot = m_slots[index];
            const float slotLeft = left + static_cast<float>(index) * (SlotSize + SlotGap);
            const float waiting = power.m_cooldown > 0.0f ? AZStd::clamp(cooldowns[index] / power.m_cooldown, 0.0f, 1.0f) : 0.0f;
            HudCanvas::Place(slot.m_cooldownCover, slotLeft, SlotTop, slotLeft + SlotSize, SlotTop + SlotSize * waiting);

            // Powers that cost more energy than is left look faded
            const float alpha = energy >= power.m_energyCost ? 1.0f : 0.3f;
            AZ::Color slotColor = HudCanvas::GetSlotColor(power.m_element);
            slotColor.SetA(slotColor.GetA() * alpha);
            HudCanvas::SetImageColor(slot.m_background, slotColor);
            HudCanvas::SetTextColor(slot.m_key, AZ::Color(1.0f, 1.0f, 1.0f, alpha));
        }
    }
}
