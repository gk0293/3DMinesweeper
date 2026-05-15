#pragma once
#pragma once

#include "GameTypes.h"

namespace Minesweeper3D
{
    bool InitializeRenderer(HWND hwnd, int width, int height);
    void ShutdownRenderer();
    void ResizeRenderer(int width, int height);
    void RenderFrame(GameState& state);
    bool ScreenToGroundPoint(GameState const& state, POINT pt, float& worldX, float& worldZ);
    bool ScreenToBoardTile(GameState const& state, POINT pt, int& tileX, int& tileY);
}
