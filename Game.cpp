#include "Game.h"
#include "AudioSystem.h"
#include "GameLogic.h"
#include "Renderer3D.h"

namespace Minesweeper3D
{
    namespace
    {
        GameState g_state;
        ULONGLONG g_lastTick = 0;
    }

    void Init(HWND hwnd)
    {
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        InitializeAudio();
        InitializeGameState(g_state, hwnd, rc.right - rc.left, rc.bottom - rc.top);
        if (!InitializeRenderer(hwnd, rc.right - rc.left, rc.bottom - rc.top))
        {
            OutputDebugStringW(L"InitializeRenderer failed. Rendering is disabled.\n");
            return;
        }
        StartBackgroundMusic();
        g_lastTick = GetTickCount64();
    }

    void Shutdown()
    {
        ShutdownGameState(g_state);
        ShutdownRenderer();
        ShutdownAudio();
    }

    void OnPaint(HDC hdc, RECT const& rc)
    {
        UNREFERENCED_PARAMETER(hdc);
        UNREFERENCED_PARAMETER(rc);
        RenderFrame(g_state);
    }

    void OnLButtonDown(POINT pt)
    {
        BeginPanDrag(g_state, pt);
        SetCapture(g_state.hwnd);
        InvalidateRect(g_state.hwnd, nullptr, FALSE);
    }

    void OnLButtonUp(POINT pt)
    {
        int tileX = 0;
        int tileY = 0;
        bool boardHit = ScreenToBoardTile(g_state, pt, tileX, tileY);
        bool dragged = g_state.camera.panMoved;
        EndPanDrag(g_state, pt);
        if (GetCapture() == g_state.hwnd)
        {
            ReleaseCapture();
        }
        if (!dragged)
        {
            HandleLeftClick(g_state, pt, boardHit, tileX, tileY);
        }
        InvalidateRect(g_state.hwnd, nullptr, FALSE);
    }

    void OnRButtonDown(POINT pt)
    {
        BeginCameraDrag(g_state, pt);
        SetCapture(g_state.hwnd);
        InvalidateRect(g_state.hwnd, nullptr, FALSE);
    }

    void OnRButtonUp(POINT pt)
    {
        int tileX = 0;
        int tileY = 0;
        bool boardHit = ScreenToBoardTile(g_state, pt, tileX, tileY);
        bool dragged = g_state.camera.dragMoved;
        EndCameraDrag(g_state, pt);
        if (GetCapture() == g_state.hwnd)
        {
            ReleaseCapture();
        }
        if (!dragged)
        {
            HandleRightClickRelease(g_state, boardHit, tileX, tileY);
        }
        InvalidateRect(g_state.hwnd, nullptr, FALSE);
    }

    void OnMouseMove(POINT pt, WPARAM buttons)
    {
        if ((buttons & MK_LBUTTON) != 0 || g_state.camera.panning)
        {
            UpdatePanDrag(g_state, pt);
            InvalidateRect(g_state.hwnd, nullptr, FALSE);
        }
        if ((buttons & MK_RBUTTON) != 0 || g_state.camera.dragging)
        {
            UpdateCameraDrag(g_state, pt);
            InvalidateRect(g_state.hwnd, nullptr, FALSE);
        }
    }

    void OnKeyDown(WPARAM wParam)
    {
        HandleKeyDown(g_state, wParam);
        InvalidateRect(g_state.hwnd, nullptr, FALSE);
    }

    void OnMouseWheel(short delta)
    {
        HandleMouseWheel(g_state, delta);
        InvalidateRect(g_state.hwnd, nullptr, FALSE);
    }

    void OnResize(int width, int height)
    {
        ResizeGameState(g_state, width, height);
        ResizeRenderer(width, height);
        InvalidateRect(g_state.hwnd, nullptr, FALSE);
    }

    void OnTimer()
    {
        ULONGLONG now = GetTickCount64();
        if (g_lastTick == 0)
        {
            g_lastTick = now;
        }
        float dt = static_cast<float>(now - g_lastTick) / 1000.0f;
        g_lastTick = now;
        if (dt > 0.1f)
        {
            dt = 0.1f;
        }
        UpdateGame(g_state, dt);
    }
}

