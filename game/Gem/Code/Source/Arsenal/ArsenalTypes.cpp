/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Arsenal/ArsenalTypes.h>

namespace MultiplayerSample
{
    namespace
    {
        // HUD names in Russian, as UTF-8 bytes: the Windows compiler would read plain Cyrillic text in the system code page
        constexpr const char* NameSword = "\xD0\x9C\xD0\xB5\xD1\x87";
        constexpr const char* NameStaff = "\xD0\x9F\xD0\xBE\xD1\x81\xD0\xBE\xD1\x85";
        constexpr const char* NameHammer = "\xD0\x9C\xD0\xBE\xD0\xBB\xD0\xBE\xD1\x82";
        constexpr const char* NameBow = "\xD0\x9B\xD1\x83\xD0\xBA";

        AttackDef MakeSlash(PowerElement element, float seconds, float hitSeconds, float lungeSpeed, float reach, float halfAngle, float damage, float knockback)
        {
            AttackDef attack;
            attack.m_hit.m_kind = PowerKind::Slash;
            attack.m_hit.m_element = element;
            attack.m_hit.m_radius = reach;
            attack.m_hit.m_halfAngle = halfAngle;
            attack.m_hit.m_damage = damage;
            attack.m_hit.m_knockback = knockback;
            attack.m_seconds = seconds;
            attack.m_hitSeconds = hitSeconds;
            attack.m_lungeSpeed = lungeSpeed;
            return attack;
        }

        AttackDef MakeShot(PowerElement element, float seconds, float hitSeconds, float speed, float size, float radius, float damage, float knockback)
        {
            AttackDef attack;
            attack.m_hit.m_kind = PowerKind::Projectile;
            attack.m_hit.m_element = element;
            attack.m_hit.m_speed = speed;
            attack.m_hit.m_range = 35.0f;
            attack.m_hit.m_size = size;
            attack.m_hit.m_radius = radius;
            attack.m_hit.m_damage = damage;
            attack.m_hit.m_knockback = knockback;
            attack.m_seconds = seconds;
            attack.m_hitSeconds = hitSeconds;
            return attack;
        }

        AttackDef MakeArrow(float seconds, float hitSeconds, float speed, float size, float radius, float damage, float knockback)
        {
            AttackDef attack = MakeShot(PowerElement::Wind, seconds, hitSeconds, speed, size, radius, damage, knockback);
            attack.m_hit.m_range = 60.0f;
            attack.m_hit.m_isArrow = true;
            attack.m_shotDistance = 0.9f;
            attack.m_shotHeight = 1.5f;
            return attack;
        }

        AttackDef MakeSlam(PowerElement element, float seconds, float hitSeconds, float lungeSpeed, float distance, float radius, float damage, float knockback)
        {
            AttackDef attack;
            attack.m_hit.m_kind = PowerKind::Slam;
            attack.m_hit.m_element = element;
            attack.m_hit.m_range = distance;
            attack.m_hit.m_radius = radius;
            attack.m_hit.m_damage = damage;
            attack.m_hit.m_knockback = knockback;
            attack.m_seconds = seconds;
            attack.m_hitSeconds = hitSeconds;
            attack.m_lungeSpeed = lungeSpeed;
            return attack;
        }
    }

    const AZStd::array<WeaponDef, WeaponCount>& GetWeaponDefs()
    {
        // The hit times match the third key of each attack in WeaponPose.cpp
        static const AZStd::array<WeaponDef, WeaponCount> s_weapons = { {
            { WeaponId::Sword, PowerElement::Steel, "weapon_sword", "1", NameSword, "weapons/sword", 1.05f, 0.5f, { {
                MakeSlash(PowerElement::Steel, 0.50f, 0.19f, 5.0f, 2.6f, 75.0f, 14.0f, 2.0f),
                MakeSlash(PowerElement::Steel, 0.52f, 0.19f, 5.0f, 2.6f, 85.0f, 14.0f, 2.0f),
                MakeSlash(PowerElement::Steel, 0.74f, 0.28f, 11.0f, 3.0f, 50.0f, 28.0f, 6.0f),
            } } },
            { WeaponId::Staff, PowerElement::Arcane, "weapon_staff", "2", NameStaff, "weapons/staff", 0.85f, 0.6f, { {
                MakeShot(PowerElement::Arcane, 0.58f, 0.20f, 30.0f, 0.16f, 1.0f, 10.0f, 1.5f),
                MakeShot(PowerElement::Arcane, 0.58f, 0.20f, 30.0f, 0.16f, 1.0f, 10.0f, 1.5f),
                MakeShot(PowerElement::Arcane, 0.95f, 0.40f, 22.0f, 0.34f, 2.4f, 26.0f, 6.0f),
            } } },
            { WeaponId::Hammer, PowerElement::Earth, "weapon_hammer", "3", NameHammer, "weapons/hammer", 0.80f, 0.35f, { {
                MakeSlash(PowerElement::Earth, 0.88f, 0.39f, 3.5f, 2.8f, 95.0f, 26.0f, 7.0f),
                MakeSlash(PowerElement::Earth, 0.88f, 0.37f, 3.5f, 2.8f, 95.0f, 26.0f, 7.0f),
                MakeSlam(PowerElement::Earth, 1.20f, 0.50f, 5.0f, 1.5f, 4.2f, 45.0f, 11.0f),
            } } },
            { WeaponId::Bow, PowerElement::Wind, "weapon_bow", "4", NameBow, "weapons/bow", 0.70f, 0.55f, { {
                MakeArrow(0.72f, 0.30f, 55.0f, 0.08f, 0.8f, 16.0f, 2.0f),
                MakeArrow(0.72f, 0.30f, 55.0f, 0.08f, 0.8f, 16.0f, 2.0f),
                MakeArrow(1.15f, 0.62f, 70.0f, 0.14f, 2.2f, 40.0f, 9.0f),
            } } },
        } };
        return s_weapons;
    }

    const WeaponDef& GetWeaponDef(WeaponId id)
    {
        return GetWeaponDefs()[static_cast<size_t>(id)];
    }
}
