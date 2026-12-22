/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Math/Color.h>
#include <AzCore/std/containers/array.h>

namespace MultiplayerSample
{
    //! Every power a player can cast. The value is also the power's slot on the HUD and its bit in the network input.
    //! To add a power: add it here, describe it in PowerTypes.cpp, bind its input event in player.inputbindings.
    enum class PowerId : uint8_t
    {
        Dash,
        Fireball,
        Shield,
        LightningStrike,
        Count
    };

    constexpr uint32_t PowerCount = static_cast<uint32_t>(PowerId::Count);
    static_assert(PowerCount <= 16, "Requested powers are sent as a 16 bit mask");

    //! How a power behaves. Powers that only differ in numbers and looks share a kind.
    enum class PowerKind : uint8_t
    {
        Dash,       //!< Moves the caster quickly: speed, duration
        Projectile, //!< Flies along the aim direction and explodes: speed, range, size, radius
        Shield,     //!< Blocks all damage to the caster: duration
        AreaStrike, //!< Hits an aimed area after a short warning: range, delay, radius
        Slash,      //!< Hits everything in front of the attacker: radius, halfAngle
        Slam        //!< Hits the ground in front of the attacker: range, radius
    };

    //! What a power looks like.
    enum class PowerElement : uint8_t
    {
        Wind,
        Fire,
        Guard,
        Lightning,
        Steel,
        Arcane,
        Earth,
        Count
    };

    struct PowerDef
    {
        PowerId m_id = PowerId::Count; //!< Count for attacks with weapons
        PowerKind m_kind = PowerKind::Slash;
        PowerElement m_element = PowerElement::Wind;
        const char* m_inputEvent = "";  //!< Event name in player.inputbindings
        const char* m_keyLabel = "";    //!< Key shown on the HUD
        const char* m_displayName = ""; //!< Name shown on the HUD
        float m_energyCost = 0.0f;
        float m_cooldown = 0.0f;     //!< Seconds
        float m_duration = 0.0f;     //!< Seconds
        float m_delay = 0.0f;        //!< Seconds between the cast and the hit
        float m_speed = 0.0f;        //!< Meters per second
        float m_range = 0.0f;        //!< Meters
        float m_size = 0.0f;         //!< Projectile radius in meters
        float m_radius = 0.0f;       //!< Radius of the hit area in meters
        float m_halfAngle = 180.0f;  //!< Degrees to each side of the attacker's front that a slash reaches
        float m_damage = 0.0f;       //!< Damage in the center, half of it at the edge. A slash does full damage everywhere
        float m_knockback = 0.0f;    //!< Speed given to hit players, meters per second
        bool m_isArrow = false;      //!< A projectile that looks like an arrow instead of a ball
    };

    constexpr float MaxEnergy = 100.0f;
    constexpr float EnergyPerSecond = 14.0f;

    const AZStd::array<PowerDef, PowerCount>& GetPowerDefs();
    const PowerDef& GetPowerDef(PowerId id);
}
