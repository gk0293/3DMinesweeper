#pragma once
#pragma once

#include "GameTypes.h"

namespace Minesweeper3D
{
    void InitializeGameState(GameState& state, HWND hwnd, int width, int height);
    void ShutdownGameState(GameState& state);
    void ResizeGameState(GameState& state, int width, int height);
    void UpdateGame(GameState& state, float dt);
    void HandleLeftClick(GameState& state, POINT pt, bool boardHit, int tileX, int tileY);
    void BeginPanDrag(GameState& state, POINT pt);
    void UpdatePanDrag(GameState& state, POINT pt);
    void EndPanDrag(GameState& state, POINT pt);
    void HandleRightClick(GameState& state, bool boardHit, int tileX, int tileY);
    void HandleRightClickRelease(GameState& state, bool boardHit, int tileX, int tileY);
    void HandleKeyDown(GameState& state, WPARAM key);
    void HandleMouseWheel(GameState& state, short delta);
    void BeginCameraDrag(GameState& state, POINT pt);
    void UpdateCameraDrag(GameState& state, POINT pt);
    void EndCameraDrag(GameState& state, POINT pt);
    void SetCameraRotation(GameState& state, float yawDelta, float pitchDelta);
    void SetCameraZoom(GameState& state, float zoomDelta);
}
