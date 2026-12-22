/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Powers/PowerTypes.h>

namespace MultiplayerSample
{
    namespace
    {
        // HUD names in Russian, as UTF-8 bytes: the Windows compiler would read plain Cyrillic text in the system code page
        constexpr const char* NameDash = "\xD0\xA0\xD1\x8B\xD0\xB2\xD0\xBE\xD0\xBA";
        constexpr const char* NameFire = "\xD0\x9E\xD0\xB3\xD0\xBE\xD0\xBD\xD1\x8C";
        constexpr const char* NameShield = "\xD0\xA9\xD0\xB8\xD1\x82";
        constexpr const char* NameLightning = "\xD0\x9C\xD0\xBE\xD0\xBB\xD0\xBD\xD0\xB8\xD1\x8F";
    }

    const AZStd::array<PowerDef, PowerCount>& GetPowerDefs()
    {
        static const AZStd::array<PowerDef, PowerCount> s_powers = []
        {
            AZStd::array<PowerDef, PowerCount> powers{};

            PowerDef dash{ PowerId::Dash, PowerKind::Dash, PowerElement::Wind, "power_dash", "Q", NameDash };
            dash.m_energyCost = 15.0f;
            dash.m_cooldown = 0.8f;
            dash.m_duration = 0.22f;
            dash.m_speed = 28.0f;

            PowerDef fireball{ PowerId::Fireball, PowerKind::Projectile, PowerElement::Fire, "power_fireball", "F", NameFire };
            fireball.m_energyCost = 20.0f;
            fireball.m_cooldown = 0.6f;
            fireball.m_speed = 26.0f;
            fireball.m_range = 45.0f;
            fireball.m_size = 0.35f;
            fireball.m_radius = 2.5f;
            fireball.m_damage = 30.0f;
            fireball.m_knockback = 6.0f;

            PowerDef shield{ PowerId::Shield, PowerKind::Shield, PowerElement::Guard, "power_shield", "R", NameShield };
            shield.m_energyCost = 30.0f;
            shield.m_cooldown = 8.0f;
            shield.m_duration = 3.0f;

            PowerDef lightning{
                PowerId::LightningStrike, PowerKind::AreaStrike, PowerElement::Lightning, "power_lightning", "C", NameLightning };
            lightning.m_energyCost = 45.0f;
            lightning.m_cooldown = 5.0f;
            lightning.m_delay = 0.45f;
            lightning.m_range = 25.0f;
            lightning.m_radius = 5.0f;
            lightning.m_damage = 45.0f;
            lightning.m_knockback = 9.0f;

            for (const PowerDef& power : { dash, fireball, shield, lightning })
            {
                powers[static_cast<size_t>(power.m_id)] = power;
            }
            return powers;
        }();
        return s_powers;
    }

    const PowerDef& GetPowerDef(PowerId id)
    {
        return GetPowerDefs()[static_cast<size_t>(id)];
    }
}
