#pragma once
#pragma once

#include <windows.h>
#include <vector>

namespace Minesweeper3D
{
    void Init(HWND hwnd);
    void Shutdown();
    void OnPaint(HDC hdc, RECT const& rc);
    void OnLButtonDown(POINT pt);
    void OnLButtonUp(POINT pt);
    void OnRButtonDown(POINT pt);
    void OnRButtonUp(POINT pt);
    void OnMouseMove(POINT pt, WPARAM buttons);
    void OnKeyDown(WPARAM wParam);
    void OnMouseWheel(short delta);
    void OnResize(int width, int height);
    void OnTimer();
}
