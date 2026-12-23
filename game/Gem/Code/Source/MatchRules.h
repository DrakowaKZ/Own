/*
 * Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Interface/Interface.h>
#include <Source/Components/NetworkMatchComponent.h>
#if AZ_TRAIT_CLIENT
#   include <Source/Menu/GameMenu.h>
#endif

namespace MultiplayerSample
{
    //! What the player may do right now. The open world has no match and no rounds, so everything is allowed there.
    inline AllowedPlayerActions GetAllowedPlayerActions()
    {
#if AZ_TRAIT_CLIENT
        if (GameMenu::IsOpen())
        {
            return AllowedPlayerActions::None;
        }
#endif
        const INetworkMatch* networkMatch = AZ::Interface<INetworkMatch>::Get();
        return networkMatch ? networkMatch->PlayerActionsAllowed() : AllowedPlayerActions::All;
    }
}
