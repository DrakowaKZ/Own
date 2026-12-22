/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Arsenal/ArsenalTypes.h>
#include <Source/Powers/HudCanvas.h>

namespace MultiplayerSample
{
    //! Weapon slots next to the powers of the local player. The equipped weapon is bright.
    class ArsenalHud
    {
    public:
        void Create();
        void Destroy();
        void Update(WeaponId equipped);

    private:
        struct Slot
        {
            AZ::EntityId m_background;
            AZ::EntityId m_key;
            AZ::EntityId m_name;
            AZ::EntityId m_marker;
        };

        HudCanvas m_canvas;
        AZStd::array<Slot, WeaponCount> m_slots;
        WeaponId m_shown = WeaponId::Count;
    };
}
