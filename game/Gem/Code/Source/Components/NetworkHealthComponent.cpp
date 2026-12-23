/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Source/Components/NetworkHealthComponent.h>
#include <Source/Components/Powers/PlayerPowersComponent.h>

namespace MultiplayerSample
{
    NetworkHealthComponentController::NetworkHealthComponentController(NetworkHealthComponent& parent)
        : NetworkHealthComponentControllerBase(parent)
    {
    }

    void NetworkHealthComponentController::OnActivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        ;
    }

    void NetworkHealthComponentController::OnDeactivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        ;
    }

#if AZ_TRAIT_SERVER
    void NetworkHealthComponentController::HandleSendHealthDelta([[maybe_unused]] AzNetworking::IConnection* invokingConnection, const float& healthDelta)
    {
        auto* powers = GetEntity()->FindComponent<PlayerPowersComponent>();
        if (healthDelta < 0.0f && powers && (powers->IsShielded() || powers->IsDown()))
        {
            return;
        }

        float health = GetHealth();
        health = AZStd::max(0.0f, AZStd::min(GetMaxHealth(), health + healthDelta));
        SetHealth(health);

        auto* controller = powers ? static_cast<PlayerPowersComponentController*>(powers->GetController()) : nullptr;
        if (healthDelta < 0.0f && controller)
        {
            controller->OnHurt(health);
        }
    }
#endif
}
