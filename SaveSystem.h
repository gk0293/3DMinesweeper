#pragma once
#pragma once

#include "GameTypes.h"

namespace Minesweeper3D
{
    void LoadPersistentData(GameState& state);
    void SavePersistentData(GameState const& state);
    void LoadPersistentData(GameState& state, int slot);
    void SavePersistentData(GameState const& state, int slot);
    void RefreshSaveSlotMetadata(GameState& state);
}
