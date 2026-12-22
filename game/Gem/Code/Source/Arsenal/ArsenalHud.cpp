/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Arsenal/ArsenalHud.h>

namespace MultiplayerSample
{
    namespace
    {
        constexpr float WeaponSlotSize = 56.0f;
        constexpr float WeaponSlotGap = 18.0f;
        constexpr float WeaponSlotBottom = -40.0f;
        constexpr float WeaponSlotTop = WeaponSlotBottom - WeaponSlotSize;
        constexpr float DistanceToPowers = 48.0f;
        constexpr float PowersWidth = PowerCount * 72.0f + (PowerCount - 1) * 12.0f; // See PowersHud.cpp
        constexpr float WeaponSlotsLeft = -PowersWidth * 0.5f - DistanceToPowers - WeaponCount * WeaponSlotSize - (WeaponCount - 1) * WeaponSlotGap;
    }

    void ArsenalHud::Create()
    {
        m_canvas.Create();
        if (!m_canvas.IsValid())
        {
            return;
        }

        m_shown = WeaponId::Count;
        for (const WeaponDef& weapon : GetWeaponDefs())
        {
            const size_t index = static_cast<size_t>(weapon.m_id);
            const float left = WeaponSlotsLeft + static_cast<float>(index) * (WeaponSlotSize + WeaponSlotGap);
            const float right = left + WeaponSlotSize;
            Slot& slot = m_slots[index];
            slot.m_background = m_canvas.AddImage("Weapon", left, WeaponSlotTop, right, WeaponSlotBottom, HudCanvas::GetSlotColor(weapon.m_element));
            slot.m_marker = m_canvas.AddImage("Equipped", left, WeaponSlotTop - 8.0f, right, WeaponSlotTop - 3.0f, AZ::Color(1.0f, 1.0f, 1.0f, 1.0f));
            slot.m_key = m_canvas.AddText("Key", left, WeaponSlotTop, right, WeaponSlotBottom, weapon.m_keyLabel, 28.0f);
            slot.m_name =
                m_canvas.AddText("Name", left - 14.0f, WeaponSlotBottom + 2.0f, right + 14.0f, WeaponSlotBottom + 26.0f, weapon.m_displayName, 17.0f);
        }
    }

    void ArsenalHud::Destroy()
    {
        m_canvas.Destroy();
    }

    void ArsenalHud::Update(WeaponId equipped)
    {
        if (!m_canvas.IsValid() || equipped == m_shown)
        {
            return;
        }

        m_shown = equipped;
        for (const WeaponDef& weapon : GetWeaponDefs())
        {
            const Slot& slot = m_slots[static_cast<size_t>(weapon.m_id)];
            const float alpha = weapon.m_id == equipped ? 1.0f : 0.4f;
            AZ::Color background = HudCanvas::GetSlotColor(weapon.m_element);
            background.SetA(background.GetA() * alpha);
            HudCanvas::SetImageColor(slot.m_background, background);
            HudCanvas::SetImageColor(slot.m_marker, AZ::Color(1.0f, 1.0f, 1.0f, weapon.m_id == equipped ? 1.0f : 0.0f));
            HudCanvas::SetTextColor(slot.m_key, AZ::Color(1.0f, 1.0f, 1.0f, alpha));
            HudCanvas::SetTextColor(slot.m_name, AZ::Color(1.0f, 1.0f, 1.0f, alpha));
        }
    }
}
