/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Powers/HudCanvas.h>

namespace MultiplayerSample
{
    //! Energy bar and power slots at the bottom of the local player's screen. Built in code, so a new power shows up by itself.
    class PowersHud
    {
    public:
        void Create();
        void Destroy();
        void Update(float energy, const AZStd::array<float, PowerCount>& cooldowns);

    private:
        struct Slot
        {
            AZ::EntityId m_background;
            AZ::EntityId m_cooldownCover;
            AZ::EntityId m_key;
        };

        HudCanvas m_canvas;
        AZ::EntityId m_energyFill;
        AZStd::array<Slot, PowerCount> m_slots;
    };
}
