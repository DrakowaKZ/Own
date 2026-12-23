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
        //! health: from 0 to 1
        void UpdateHealth(float health, bool isDown, float deltaTime);

    private:
        struct Slot
        {
            AZ::EntityId m_background;
            AZ::EntityId m_cooldownCover;
            AZ::EntityId m_key;
        };

        HudCanvas m_canvas;
        AZ::EntityId m_energyFill;
        AZ::EntityId m_healthFill;
        AZ::EntityId m_healthTrail; //!< Shows for a moment how much was lost
        AZ::EntityId m_pain;
        AZ::EntityId m_downText;
        float m_shownHealth = 1.0f;
        float m_lastHealth = 1.0f;
        float m_painAmount = 0.0f;
        float m_downAmount = 0.0f;
        AZStd::array<Slot, PowerCount> m_slots;
    };
}
