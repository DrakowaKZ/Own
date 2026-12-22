/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Source/Powers/PowerTypes.h>

namespace MultiplayerSample
{
    //! What a player holds. The value is also the slot on the HUD.
    //! To add a weapon: add it here, describe it in ArsenalTypes.cpp and WeaponPose.cpp, bind its input event in player.inputbindings.
    enum class WeaponId : uint8_t
    {
        Sword,
        Staff,
        Hammer,
        Bow,
        Count,
        None = Count //!< Leaves the character to NetworkWeaponsComponent, such as for computer players
    };

    constexpr uint32_t WeaponCount = static_cast<uint32_t>(WeaponId::Count);
    constexpr uint32_t AttackStepCount = 3;

    //! One attack out of a combo.
    struct AttackDef
    {
        PowerDef m_hit;                 //!< What the attack does. Attacks are free, so energy and cooldown are not used.
        float m_seconds = 0.5f;         //!< Until the next attack can start
        float m_hitSeconds = 0.2f;      //!< Until the attack hits
        float m_lungeSpeed = 0.0f;      //!< Speed to the front until the attack hits, meters per second
        float m_shotDistance = 1.0f;    //!< Where a shot starts: meters in front of the player
        float m_shotHeight = 1.75f;     //!< Where a shot starts: meters above the ground
    };

    struct WeaponDef
    {
        WeaponId m_id;
        PowerElement m_element;
        const char* m_inputEvent;       //!< Event name in player.inputbindings
        const char* m_keyLabel;         //!< Key shown on the HUD
        const char* m_displayName;      //!< Name shown on the HUD
        const char* m_modelPath;        //!< Product path without an extension
        float m_length = 0.0f;          //!< From the grip to the tip in meters
        float m_moveScale = 0.4f;       //!< Movement speed during an attack
        AZStd::array<AttackDef, AttackStepCount> m_attacks;
    };

    constexpr float ComboSeconds = 0.6f; //!< Time to continue a combo after an attack

    const AZStd::array<WeaponDef, WeaponCount>& GetWeaponDefs();
    const WeaponDef& GetWeaponDef(WeaponId id);
}
