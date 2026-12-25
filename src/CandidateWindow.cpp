/* DIME IME for Windows 7/8/10/11

BSD 3-Clause License

Copyright (c) 2022, Jeremy Wu
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its
   contributors may be used to endorse or promote products derived from
   this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

//#define DEBUG_PRINT
//#define ALWAYS_SHOW_SCROLL
#include "Globals.h"
#include "UIConstants.h"
#include "BaseWindow.h"
#include "CandidateWindow.h"
#include "Emoji.h"
#include <memory> // Include for smart pointers

#define NO_ANIMATION
//#define NO_WINDOW_SHADOW
//+---------------------------------------------------------------------------
//
// ctor
//
//----------------------------------------------------------------------------

CCandidateWindow::CCandidateWindow(_In_ CANDWNDCALLBACK pfnCallback, _In_ void *pv, _In_ CCandidateRange *pIndexRange, _In_ BOOL isStoreAppMode)
{
	
	debugPrint(L"CCandidateWindow::CCandidateWindow() gdiObjects = %d", GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));

	_brshBkColor = nullptr;

    _currentSelection = 0;

    _SetTextColor(CANDWND_ITEM_COLOR, GetSysColor(COLOR_WINDOW));    // text color is black
    _SetFillColor(GetSysColor(COLOR_3DHIGHLIGHT));

    _pIndexRange = pIndexRange;

    _pfnCallback = pfnCallback;
    _pObj = pv;

    _pShadowWnd = nullptr;

    _cyRow = UI::CANDIDATE_ROW_WIDTH;
    _padding = 0;
    _cxTitle = 0;

    _pVScrollBarWnd = nullptr;

    _wndWidth = 0;

    _dontAdjustOnEmptyItemPage = FALSE;

    _isStoreAppMode = isStoreAppMode;
    _isTrackingCandMouse = FALSE;

	_fontSize = _TextMetric.tmHeight;

	_x = UI::DEFAULT_WINDOW_X;
	_y = UI::DEFAULT_WINDOW_Y;

	_cornerRadiusBase = 10;

}

//+---------------------------------------------------------------------------
//
// dtor
//
//----------------------------------------------------------------------------

CCandidateWindow::~CCandidateWindow()
{
    _StopWheelTracking();
	if(_brshBkColor) DeleteObject(_brshBkColor);
    _ClearList();
    _DeleteShadowWnd();
    _DeleteVScrollBarWnd();
	debugPrint(L"CCandidateWindow::~CCandidateWindow() gdiObjects = %d", GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
}

//+---------------------------------------------------------------------------
//
// _Create
//
// CandidateWindow is the top window
//----------------------------------------------------------------------------

BOOL CCandidateWindow::_Create(_In_ UINT wndWidth, _In_ UINT fontSize, _In_opt_ HWND parentWndHandle)
{
    BOOL ret = FALSE;
    _wndWidth = wndWidth;
	_fontSize = fontSize;

    ret = _CreateMainWindow(parentWndHandle);
    if (FALSE == ret)
    {
        goto Exit;
    }
#ifndef NO_WINDOW_SHADOW
    ret = _CreateBackGroundShadowWindow();
    if (FALSE == ret)
    {
        goto Exit;
    }
#endif

    ret = _CreateVScrollWindow();
    if (FALSE == ret)
    {
        goto Exit;
    }

    _ResizeWindow();

Exit:
    return TRUE;
}


BOOL CCandidateWindow::_CreateMainWindow(_In_opt_ HWND parentWndHandle)
{
    _SetUIWnd(this);

    if (!CBaseWindow::_Create(Global::AtomCandidateWindow,
        WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        WS_POPUP | WS_CLIPCHILDREN,
        NULL, 0, 0, parentWndHandle))
    {
        return FALSE;
    }

    return TRUE;
}

BOOL CCandidateWindow::_CreateBackGroundShadowWindow()
{
    _pShadowWnd = std::make_unique<CShadowWindow>(this);
    if (!_pShadowWnd)
    {
        return FALSE;
    }

    if (!_pShadowWnd->_Create(Global::AtomCandidateShadowWindow,
        WS_EX_TOPMOST | 
		WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT, // A click on the shadow goes to the application.
        WS_DISABLED | WS_POPUP, this))
    {
        _DeleteShadowWnd();
        return FALSE;
    }


    return TRUE;
}

BOOL CCandidateWindow::_CreateVScrollWindow()
{
    BOOL ret = FALSE;

    SHELL_MODE shellMode = _isStoreAppMode ? STOREAPP : DESKTOP;
    CScrollBarWindowFactory* pFactory = CScrollBarWindowFactory::Instance();
	if(pFactory == nullptr) return ret;
    _pVScrollBarWnd = std::unique_ptr<CScrollBarWindow>(pFactory->MakeScrollBarWindow(shellMode));

    if (!_pVScrollBarWnd)
    {
        goto Exit;
    }

    _pVScrollBarWnd->_SetUIWnd(this);

    debugPrint(L"CCandidateWindow::_CreateVScrollWindow() atom=%d parentHwnd=%p", Global::AtomCandidateScrollBarWindow, _GetWnd());
    SetLastError(0);
    if (!_pVScrollBarWnd->_Create(Global::AtomCandidateScrollBarWindow,
		WS_EX_TOPMOST | WS_EX_TOOLWINDOW , WS_CHILD , this))
    {
        debugPrint(L"CCandidateWindow::_CreateVScrollWindow() FAILED, GetLastError=%d", GetLastError());
        _DeleteVScrollBarWnd();
        goto Exit;
    }
    
    ret = TRUE;

Exit:
    pFactory->Release();
    return ret;
}

const int PageCountPosition = 1;
const int StringPosition = 2;


UINT CCandidateWindow::_GetWidth()
{
	int sbWidth = _pVScrollBarWnd ? _pVScrollBarWnd->_GetHoverWidth() : MulDiv(SCROLLBAR_HOVER_WIDTH, CConfig::GetDpiForHwnd(_GetWnd()), USER_DEFAULT_SCREEN_DPI);
	return _cxTitle + sbWidth + CANDWND_BORDER_WIDTH *2;
}

void CCandidateWindow::_ResizeWindow()
{

	if(_pIndexRange == nullptr) return;
    int candidateListPageCnt = _pIndexRange->Count();
	int VScrollWidth = _pVScrollBarWnd ? _pVScrollBarWnd->_GetHoverWidth() : MulDiv(SCROLLBAR_HOVER_WIDTH, CConfig::GetDpiForHwnd(_GetWnd()), USER_DEFAULT_SCREEN_DPI);
	int topPadding = _cyRow / 3;
	int bottomPadding = _padding;
	int totalW = _cxTitle + VScrollWidth + CANDWND_BORDER_WIDTH*2;
	int totalH = topPadding + _cyRow * candidateListPageCnt + bottomPadding + CANDWND_BORDER_WIDTH*2;
	debugPrint(L"CCandidateWindow::_ResizeWindow() _cxTitle=%d pageCnt=%d w=%d h=%d pos=(%d,%d)", _cxTitle, candidateListPageCnt, totalW, totalH, _x, _y);
	// The list gets its final width when it draws a long phrase. Fit the new size to the text again.
	if (_anchored)
	{
		RECT bounds = { 0, 0, totalW, totalH };
		POINT pos = {};
		if (SUCCEEDED(_GetWindowExtent(&_anchor, &bounds, &pos)))
		{
			_x = pos.x;
			_y = pos.y;
		}
	}
	CBaseWindow::_Resize(_x, _y, totalW, totalH);

    RECT rcCandRect = {0, 0, 0, 0};
    _GetClientRect(&rcCandRect);

    UINT dpi = CConfig::GetDpiForHwnd(_GetWnd());
    int arcRadius = MulDiv(_cornerRadiusBase / 2, dpi, USER_DEFAULT_SCREEN_DPI);
    int left = rcCandRect.right - VScrollWidth;
    int top = rcCandRect.top + arcRadius;
    int width = VScrollWidth;
    int height = rcCandRect.bottom - rcCandRect.top - arcRadius * 2;

	if(_pVScrollBarWnd)
	{
		// Shorten scrollbar vertically by the corner arc radius at top and bottom so it
		// never overlaps the rounded corner areas. No SetWindowRgn needed on the scrollbar.
		_pVScrollBarWnd->_Resize(left, top, width, height);
	}
}

//+---------------------------------------------------------------------------
//
// _Move
//
//----------------------------------------------------------------------------

void CCandidateWindow::_Move(int x, int y)
{
	debugPrint(L"CCandidateWindow::_Move() x =%d, y=%d", x,y);
    
	if (_x == x && _y == y) return;

	_x = x;
	_y = y;
	CBaseWindow::_Move(x, y);
    // Animation removed: SetLayeredWindowAttributes auto-adds WS_EX_LAYERED on Win8+,
    // which causes DWM to ignore SetWindowRgn (candidate corners become rectangular).
}

void CCandidateWindow::_OnTimerID(UINT_PTR timerID)
{   //animate the window faded out with layered transparency
	debugPrint(L"CCandidateWindow::_OnTimer(): timerID = %d,  _animationStage = %d", timerID, _animationStage);
	switch (timerID)
	{
	case UI::ANIMATION_TIMER_ID:
		_EndTimer(UI::ANIMATION_TIMER_ID);
		break;
	}
}

//+---------------------------------------------------------------------------
//
// Wheel events, and clicks outside the list
//
// The list does not hold the mouse, so the application gets each click outside the list.
// The hook only sees the click. It closes a list of suggestions after the application handles the click.
// CDIME::_ClickHook ends open text before the application handles the click.
//----------------------------------------------------------------------------

namespace
{
    // Only the active candidate on this UI thread needs wheel events.
    thread_local CCandidateWindow* wheelOwner = nullptr;
    thread_local HHOOK wheelHook = nullptr;
    constexpr UINT candidateWheel = WM_APP + 158;
    constexpr UINT cancelAfterWheel = WM_APP + 159;
    constexpr UINT endAfterClick = WM_APP + 160;

    bool IsButtonDown(WPARAM message)
    {
        switch (message)
        {
        case WM_LBUTTONDOWN: case WM_MBUTTONDOWN: case WM_RBUTTONDOWN: case WM_XBUTTONDOWN:
        case WM_NCLBUTTONDOWN: case WM_NCMBUTTONDOWN: case WM_NCRBUTTONDOWN: case WM_NCXBUTTONDOWN:
            return true;
        }
        return false;
    }

    bool IsDimeWindow(HWND window)
    {
        const ATOM atom = static_cast<ATOM>(GetClassWord(window, GCW_ATOM));
        return atom && (atom == Global::AtomCandidateWindow || atom == Global::AtomCandidateShadowWindow ||
            atom == Global::AtomCandidateScrollBarWindow || atom == Global::AtomNotifyWindow || atom == Global::AtomNotifyShadowWindow);
    }
}

bool CCandidateWindow::_IsOutsideClick(int code, WPARAM message, LPARAM data)
{
    return code == HC_ACTION && data && IsButtonDown(message) &&
        !IsDimeWindow(reinterpret_cast<const MOUSEHOOKSTRUCT*>(data)->hwnd);
}

void CCandidateWindow::_StopWheelTracking()
{
    _wheelPending = false;
    if (wheelOwner != this) return;
    wheelOwner = nullptr;
    UnhookWindowsHookEx(wheelHook);
    wheelHook = nullptr;
}

void CCandidateWindow::_ObserveWheel(POINT point)
{
    RECT bounds = {};
    if (!_wheelPending && _GetWindowRect(&bounds) && !PtInRect(&bounds, point))
    {
        // Let the host finish the wheel event before we request a TSF write session.
        _wheelPending = true;
        if (_GetWnd() && !PostMessageW(_GetWnd(), cancelAfterWheel, 0, 0))
            _wheelPending = false;
    }
}

bool CCandidateWindow::_ApplyWheelDismissal()
{
    if (!_wheelPending) return false;
    _wheelPending = false;
    // Cancellation can destroy this window. Do not access its members afterward.
    if (_pfnCallback)
        _pfnCallback(_pObj, CANDWND_ACTION::CAND_CANCEL);
    else
        _Show(FALSE);
    return true;
}

LRESULT CALLBACK CCandidateWindow::_WheelHook(int code, WPARAM message, LPARAM data)
{
    if (wheelOwner && wheelOwner->_GetWnd() && _IsOutsideClick(code, message, data))
        PostMessageW(wheelOwner->_GetWnd(), endAfterClick, 0, 0);
    if (code == HC_ACTION && wheelOwner && data &&
        (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL))
    {
        auto* mouse = reinterpret_cast<const MOUSEHOOKSTRUCT*>(data);
        // Some hosts end composition when they process a wheel event for our list.
        // Queue selection on the list and let the original event through if posting fails.
        if (message == WM_MOUSEWHEEL && mouse->hwnd == wheelOwner->_GetWnd())
        {
            RECT bounds = {};
            if (GetWindowRect(mouse->hwnd, &bounds) && PtInRect(&bounds, mouse->pt))
            {
                const DWORD delta = static_cast<const MOUSEHOOKSTRUCTEX*>(mouse)->mouseData & 0xffff0000u;
                if (PostMessageW(mouse->hwnd, candidateWheel, delta, 0))
                    return 1;
            }
        }
        HWND focus = GetFocus();
        if (focus && GetAncestor(mouse->hwnd, GA_ROOT) == GetAncestor(focus, GA_ROOT))
            wheelOwner->_ObserveWheel(mouse->pt);
    }
    return CallNextHookEx(nullptr, code, message, data);
}

void CCandidateWindow::_Show(BOOL isShowWnd)
{
    _wheelPending = false;
    if (!isShowWnd) _StopWheelTracking();
    debugPrint(L"CCandidateWindow::_Show(%d) hwnd=%p visible=%d pos=(%d,%d)", isShowWnd, _GetWnd(), _GetWnd() ? IsWindowVisible(_GetWnd()) : -1, _x, _y);
    if (isShowWnd)
    {
        // Ensure window has a non-zero size before showing.
        // Without WS_BORDER, a 0x0 popup gets no WM_PAINT, so _ResizeWindow
        // inside _DrawList would never fire.
        RECT rc0 = {0, 0, 0, 0};
        GetClientRect(_GetWnd(), &rc0);
        if (rc0.right - rc0.left == 0 || rc0.bottom - rc0.top == 0)
        {
            debugPrint(L"  _Show: window is 0x0, calling _ResizeWindow()");
            _ResizeWindow();
        }
    }
    if (_pShadowWnd)
		_pShadowWnd->_Show(isShowWnd);
	if (_pVScrollBarWnd)
		_pVScrollBarWnd->_Show(isShowWnd && _pVScrollBarWnd->_IsEnabled());
    CBaseWindow::_Show(isShowWnd);
    if (isShowWnd)
    {
        // Re-apply rounded region AFTER window is visible.
        // Win11 DWM silently discards SetWindowRgn on hidden windows (same as Root Cause #8).
        RECT rc = {0, 0, 0, 0};
        GetClientRect(_GetWnd(), &rc);
        int cx = rc.right - rc.left;
        int cy = rc.bottom - rc.top;
        if (cx > 0 && cy > 0)
        {
            UINT dpi = CConfig::GetDpiForHwnd(_GetWnd());
            int radius = MulDiv(_cornerRadiusBase, dpi, USER_DEFAULT_SCREEN_DPI);
            HRGN hRgn = CreateRoundRectRgn(0, 0, cx + 1, cy + 1, radius, radius);
            SetWindowRgn(_GetWnd(), hRgn, TRUE);
        }
        debugPrint(L"  _Show: after SetWindowRgn, visible=%d, rect=(%d,%d,%d,%d) cx=%d cy=%d",
            IsWindowVisible(_GetWnd()), rc.left, rc.top, rc.right, rc.bottom, cx, cy);
    }
	// #135: keep candidate above any host WS_EX_TOPMOST popup that opens async
	// after our show (Firefox autocomplete races our show by ~50-500ms). Re-stamp
	// HWND_TOPMOST every STAY_ON_TOP_TICK_MS while window is visible. Using a raw
	// TIMERPROC instead of _StartTimer / _OnTimerID because the latter's WM_TIMER
	// dispatch path silently drops timer events on the candidate HWND for reasons
	// not yet root-caused — but raw TIMERPROC on the same HWND fires reliably
	// (proven by the diagnostic DELAYED Z-snap that lives on this HWND too).
	// SetTimer with an existing ID just resets the period — no stacking.
	if (isShowWnd)
	{
		HWND h = _GetWnd();
		if (h)
		{
			if (!wheelHook)
                wheelHook = SetWindowsHookExW(WH_MOUSE, _WheelHook, nullptr, GetCurrentThreadId());
            if (wheelHook) wheelOwner = this;
            SetTimer(h, UI::STAY_ON_TOP_TIMER_ID, UI::STAY_ON_TOP_TICK_MS,
				[](HWND hwnd, UINT, UINT_PTR, DWORD) -> void
				{
					if (!IsWindow(hwnd) || !IsWindowVisible(hwnd)) return;

					// Only re-stamp when a visible non-trivial NON-DIME window is above
					// us in the topmost band. Walks GW_HWNDPREV chain and ignores:
					// (a) system helpers (tiny rects like ThumbnailDeviceHelperWnd),
					// (b) DIME's own window classes — notify, notify-shadow,
					// candidate-shadow, scrollbar — identified by class atom.
					// Note: PID-based filtering would NOT work because DIME is a TSF
					// IME DLL loaded in-process into the host (firefox.exe), so DIME
					// windows and Firefox's autocomplete popup share the same PID.
					// #135 follow-up: with reverse-lookup notify on, our notify
					// (WS_EX_TOPMOST) sits above the candidate. The pre-fix check
					// treated it as a competitor and re-stamped every 30 ms, cascading
					// through WM_WINDOWPOSCHANGED → shadow _OnOwnerWndMoved (visible
					// flicker) and starving the budget meant to beat Firefox.
					HWND cur = GetWindow(hwnd, GW_HWNDPREV);
					int  depth = 0;
					while (cur && depth < 20)
					{
						if (IsWindowVisible(cur))
						{
							ATOM cls = (ATOM)GetClassWord(cur, GCW_ATOM);
							BOOL isOurs = (cls == Global::AtomCandidateWindow
							            || cls == Global::AtomCandidateShadowWindow
							            || cls == Global::AtomCandidateScrollBarWindow
							            || cls == Global::AtomNotifyWindow
							            || cls == Global::AtomNotifyShadowWindow);
							if (!isOurs)
							{
								RECT rc;
								if (GetWindowRect(cur, &rc))
								{
									int w = rc.right - rc.left;
									int hgt = rc.bottom - rc.top;
									if (w > 8 && hgt > 8)
									{
										// Real non-DIME visible competitor — re-stamp ourselves.
										SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
											SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
										return;
									}
								}
							}
						}
						cur = GetWindow(cur, GW_HWNDPREV);
						depth++;
					}
				});
		}
	}
	else
	{
		HWND h = _GetWnd();
        if (h)
        {
            KillTimer(h, UI::STAY_ON_TOP_TIMER_ID);
            // The user can still hold the scroll bar or the list.
            if (GetCapture() == h) ReleaseCapture();
        }
	}
}

//+---------------------------------------------------------------------------
//
// _SetTextColor
// _SetFillColor
//
//----------------------------------------------------------------------------

VOID CCandidateWindow::_SetNumberColor(_In_ COLORREF crColor, _In_ COLORREF crBkColor)
{
    _crNumberColor = _AdjustTextColor(crColor, crBkColor);
    _crNumberBkColor = crBkColor;
}


VOID CCandidateWindow::_SetTextColor(_In_ COLORREF crColor, _In_ COLORREF crBkColor)
{
    _crTextColor = _AdjustTextColor(crColor, crBkColor);
    _crBkColor = crBkColor;
}

VOID CCandidateWindow::_SetSelectedTextColor(_In_ COLORREF crColor, _In_ COLORREF crBkColor)
{
    _crSelectedTextColor = _AdjustTextColor(crColor, crBkColor);
    _crSelectedBkColor = crBkColor;
}


VOID CCandidateWindow::_SetFillColor(_In_ COLORREF fiColor)
{
	if(_brshBkColor) DeleteObject(_brshBkColor);
	_brshBkColor = CreateSolidBrush(fiColor);

}

//+---------------------------------------------------------------------------
//
// _WindowProcCallback
//
// Cand window proc.
//----------------------------------------------------------------------------

LRESULT CALLBACK CCandidateWindow::_WindowProcCallback(_In_ HWND wndHandle, UINT uMsg, _In_ WPARAM wParam, _In_ LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_CREATE:
        {
			debugPrint(L"CCandidateWindow::_WindowProcCallback():WM_CREATE gdiObjects = %d", GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
            HDC dcHandle = nullptr;

            dcHandle = GetDC(wndHandle);
            if (dcHandle)
            {
                HFONT hFontOld = (HFONT)SelectObject(dcHandle, Global::defaultlFontHandle);

				PWCHAR pwszTestString = new (std::nothrow) WCHAR[_wndWidth + 1];

				if (pwszTestString == NULL) return 0;

				pwszTestString[0] = L'\0';
				for (UINT i = 0; i < _wndWidth; i++) StringCchCatN(pwszTestString, static_cast<size_t>(_wndWidth) + 1, L"國", 1);

				SIZE candSize;
				GetTextExtentPoint32(dcHandle, pwszTestString, _wndWidth, &candSize); //don't trust the TextMetrics. Measurement the font height and width directly.
				delete[]pwszTestString;

				_cxTitle = candSize.cx + StringPosition * (candSize.cx / _wndWidth);
				_cyRow = candSize.cy * 5 / 4;
				_padding = _cyRow / 2;  // match _DrawList (line 947) so _ResizeWindow produces consistent height

                SelectObject(dcHandle, hFontOld);
                ReleaseDC(wndHandle, dcHandle);
            }
			debugPrint(L"CCandidateWindow::_WindowProcCallback():WM_CREATE ended. gdiObjects = %d", GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
        }
        return 0;

    case WM_DESTROY:
        _StopWheelTracking();
        _DeleteShadowWnd();
        return 0;

    case WM_WINDOWPOSCHANGED:
        {
            WINDOWPOS* pWndPos = (WINDOWPOS*)lParam;

            // move shadow
            if (_pShadowWnd && pWndPos)
            {
                _pShadowWnd->_OnOwnerWndMoved((pWndPos->flags & SWP_NOSIZE) == 0);
            }

            // move v-scroll
            if (_pVScrollBarWnd && pWndPos)
            {
                _pVScrollBarWnd->_OnOwnerWndMoved((pWndPos->flags & SWP_NOSIZE) == 0);
            }
			if(pWndPos)
				_FireMessageToLightDismiss(wndHandle, pWndPos);
        }
        break;

    case WM_WINDOWPOSCHANGING:
        {
            WINDOWPOS* pWndPos = (WINDOWPOS*)lParam;

            // show/hide shadow
            if (_pShadowWnd && pWndPos)
            {
                if ((pWndPos->flags & SWP_HIDEWINDOW) != 0)
                {
                    _pShadowWnd->_Show(FALSE);
                }

                // don't go behind of shadow
                if (((pWndPos->flags & SWP_NOZORDER) == 0) && (pWndPos->hwndInsertAfter == _pShadowWnd->_GetWnd()))
                {
                    pWndPos->flags |= SWP_NOZORDER;
                }

                _pShadowWnd->_OnOwnerWndMoved((pWndPos->flags & SWP_NOSIZE) == 0);
            }

            // show/hide v-scroll
            if (_pVScrollBarWnd && pWndPos)
            {
                if ((pWndPos->flags & SWP_HIDEWINDOW) != 0)
                {
                    _pVScrollBarWnd->_Show(FALSE);
                }

                _pVScrollBarWnd->_OnOwnerWndMoved((pWndPos->flags & SWP_NOSIZE) == 0);
            }
        }
        break;

    case WM_SHOWWINDOW:
        // show/hide shadow
        if (_pShadowWnd)
        {
            _pShadowWnd->_Show((BOOL)wParam);
        }
		if (_pVScrollBarWnd)
		{
			// Only show scrollbar if multi-page; always hide when candidate hides
			_pVScrollBarWnd->_Show((BOOL)wParam && _pVScrollBarWnd->_IsEnabled());
		}
        break;

    case WM_ERASEBKGND:
        return 1;  // suppress background erase to prevent flicker during scrolling

    case WM_CTLCOLORSCROLLBAR:
        // Scrollbar child asks for background brush — return our background brush
        // so its track area matches the candidate window background in all color modes.
        if (_brshBkColor) return (LRESULT)_brshBkColor;
        break;

    case WM_PAINT:
        {
			debugPrint(L"CCandidateWindow::_WindowProcCallback():WM_PAINT gdiObjects = %d", GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
            PAINTSTRUCT ps;
            HDC dcHandle = BeginPaint(wndHandle, &ps);

            // Double-buffer: compose entire frame off-screen then blit once
            RECT rcClient = {0,0,0,0};
            GetClientRect(wndHandle, &rcClient);
            int w = rcClient.right - rcClient.left;
            int h = rcClient.bottom - rcClient.top;
            HDC hdcMem = CreateCompatibleDC(dcHandle);
            HBITMAP hBmp = CreateCompatibleBitmap(dcHandle, w, h);
            HBITMAP hOldBmp = (HBITMAP)SelectObject(hdcMem, hBmp);

            PAINTSTRUCT psMem = ps;
            psMem.rcPaint = rcClient;
            _OnPaint(hdcMem, &psMem);

            BitBlt(dcHandle, 0, 0, w, h, hdcMem, 0, 0, SRCCOPY);

            SelectObject(hdcMem, hOldBmp);
            DeleteObject(hBmp);
            DeleteDC(hdcMem);

            // No custom border drawn on any version — CShadowWindow provides visual
            // separation on all supported Windows versions (Win7+).
            EndPaint(wndHandle, &ps);
			debugPrint(L"CCandidateWindow::_WindowProcCallback():WM_PAINT ended. gdiObjects = %d", GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
        }

        return 0;

    case WM_SETCURSOR:
        {
            POINT cursorPoint;

            // Windows sends the button message itself after this message. Only a movement sets the cursor.
            if (HIWORD(lParam) == WM_MOUSEMOVE && GetCursorPos(&cursorPoint))
            {
                MapWindowPoints(NULL, wndHandle, &cursorPoint, 1);
                _HandleMouseMsg(WM_MOUSEMOVE, cursorPoint);
            }
        }
        return 1;

    case WM_MOUSELEAVE:
        _isTrackingCandMouse = FALSE;
        if (_pVScrollBarWnd)
            _pVScrollBarWnd->_SetCandidateMouseIn(FALSE);
        return 0;

    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_MBUTTONUP:
    case WM_RBUTTONUP:
        {
            POINT point = { 0, 0 };;

            POINTSTOPOINT(point, MAKEPOINTS(lParam));

            // handle mouse message
            _HandleMouseMsg(uMsg, point);
        }
		// we processes this message, it should return zero. 
        return 0;

    case WM_MOUSEACTIVATE:
        {
            WORD mouseEvent = HIWORD(lParam);
            if (mouseEvent == WM_LBUTTONDOWN || 
                mouseEvent == WM_RBUTTONDOWN || 
                mouseEvent == WM_MBUTTONDOWN) 
            {
                return MA_NOACTIVATE;
            }
        }
        break;

    case WM_POINTERACTIVATE:
        return PA_NOACTIVATE;

    case cancelAfterWheel:
        _ApplyWheelDismissal();
        return 0;

    case endAfterClick:
        // The callback can destroy this window.
        if (_pfnCallback) _pfnCallback(_pObj, CANDWND_ACTION::CAND_CLICK_OUTSIDE);
        return 0;

    case candidateWheel:
    case WM_MOUSEWHEEL:
        {
            if (uMsg == candidateWheel && !IsWindowVisible(wndHandle)) return 0;
            short zDelta = GET_WHEEL_DELTA_WPARAM(wParam);
            if (_HandleGridWheel(zDelta)) return 0;
            INT prevSelection = _currentSelection;
            if (zDelta > 0)
                _SetSelectionOffset(-1);
            else if (zDelta < 0)
                _SetSelectionOffset(+1);
            if (_currentSelection != prevSelection)
            {
                if (_pVScrollBarWnd)
                {
                    _pVScrollBarWnd->_OnScrollActivity();
                    _pVScrollBarWnd->_ShiftPosition(_currentSelection, FALSE);
                }
                _InvalidateRect();
            }
        }
        return 0;

    case WM_VSCROLL:
        _OnVScroll(LOWORD(wParam), HIWORD(wParam));
        return 0;

    case WM_DPICHANGED:
    {
        // Recreate font at the new monitor DPI
        CConfig::SetDefaultTextFont(wndHandle);
        // Use the suggested new window rect from Windows
        RECT* prcNew = reinterpret_cast<RECT*>(lParam);
        if (prcNew)
        {
            SetWindowPos(wndHandle, NULL,
                prcNew->left, prcNew->top,
                prcNew->right - prcNew->left,
                prcNew->bottom - prcNew->top,
                SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    }
    }

    return DefWindowProc(wndHandle, uMsg, wParam, lParam);
}

//+---------------------------------------------------------------------------
//
// _HandleMouseMsg
//
//----------------------------------------------------------------------------

void CCandidateWindow::_HandleMouseMsg(_In_ UINT mouseMsg, _In_ POINT point)
{
    switch (mouseMsg)
    {
    case WM_MOUSEMOVE:
        _OnMouseMove(point);
        break;
    case WM_LBUTTONDOWN:
        _OnLButtonDown(point);
        break;
    case WM_LBUTTONUP:
        _OnLButtonUp(point);
        break;
    }
}

//+---------------------------------------------------------------------------
//
// _OnPaint
//
//----------------------------------------------------------------------------

void CCandidateWindow::_OnPaint(_In_ HDC dcHandle, _In_ PAINTSTRUCT *pPaintStruct)
{
	debugPrint(L"CCandidateWindow::_OnPaint()\n");

	if(pPaintStruct == nullptr) return;

    SetBkMode(dcHandle, TRANSPARENT);

    HFONT hFontOld = (HFONT)SelectObject(dcHandle, Global::defaultlFontHandle);
	
	if(_brshBkColor) 
	{
		FillRect(dcHandle, &pPaintStruct->rcPaint,_brshBkColor);
	}

    UINT currentPageIndex = 0;
    UINT currentPage = 0;

    if (FAILED(_GetCurrentPage(&currentPage)))
    {
        goto cleanup;
    }

    _AdjustPageIndex(currentPage, currentPageIndex);

    _DrawList(dcHandle, currentPageIndex, &pPaintStruct->rcPaint);
    _DrawPageIndicator(dcHandle, currentPage, &pPaintStruct->rcPaint);


cleanup:
    SelectObject(dcHandle, hFontOld);
}

//+---------------------------------------------------------------------------
//
// _OnLButtonDown
//
//----------------------------------------------------------------------------

void CCandidateWindow::_OnLButtonDown(POINT pt)
{
	// Safety check: ensure window is still valid
	if (!IsWindow(_GetWnd()))
	{
		return;
	}

	if(_pIndexRange == nullptr) return;

    RECT rcWindow = {0, 0, 0, 0};;
    _GetClientRect(&rcWindow);

    int cyLine = _cyRow;
    
    UINT candidateListPageCnt = _pIndexRange->Count();
    UINT index = 0;
    int currentPage = 0;

    if (FAILED(_GetCurrentPage(&currentPage)))
    {
        return;
    }

    // Hit test on list items
    index = *_PageIndex.GetAt(currentPage);


	RECT rc = {0, 0, 0, 0};
	rc.left = rcWindow.left + _padding;
    rc.right = rcWindow.right  - (_pVScrollBarWnd ? _pVScrollBarWnd->_GetHoverWidth() : MulDiv(SCROLLBAR_HOVER_WIDTH, CConfig::GetDpiForHwnd(_GetWnd()), USER_DEFAULT_SCREEN_DPI)) - CANDWND_BORDER_WIDTH;

    for (UINT pageCount = 0; (index < _candidateList.Count()) && (pageCount < candidateListPageCnt); index++, pageCount++)
    {	
        rc.top = rcWindow.top + cyLine / 3 + (pageCount * cyLine);
        rc.bottom = rcWindow.top + cyLine / 3 + ((pageCount + 1) * cyLine);

        if (PtInRect(&rc, pt) && _pfnCallback)
        {
            SetCursor(LoadCursor(NULL, IDC_HAND));
            _firstPagePreselection = -1;
            _currentSelection = index;
            // Store callback pointer before calling to prevent use-after-free
            CANDWNDCALLBACK pfnCallback = _pfnCallback;
            void* pObj = _pObj;
            pfnCallback(pObj, CANDWND_ACTION::CAND_ITEM_SELECT);
            return;
        }
    }

    SetCursor(LoadCursor(NULL, IDC_ARROW));

    if (_pVScrollBarWnd && _pVScrollBarWnd->_IsEnabled())
    {
        rc = {0, 0, 0, 0};

        _pVScrollBarWnd->_GetClientRect(&rc);
        MapWindowPoints(_GetWnd(), _pVScrollBarWnd->_GetWnd(), &pt, 1);

        if (PtInRect(&rc, pt))
        {
            _pVScrollBarWnd->_OnLButtonDown(pt);
			return;
        }
    }
	_pfnCallback(_pObj, CANDWND_ACTION::CAND_CANCEL);
}

//+---------------------------------------------------------------------------
//
// _OnLButtonUp
//
//----------------------------------------------------------------------------

void CCandidateWindow::_OnLButtonUp(POINT pt)
{
    if (nullptr == _pVScrollBarWnd)
    {
        return;
    }

    RECT rc = {0, 0, 0, 0};
    _pVScrollBarWnd->_GetClientRect(&rc);
    MapWindowPoints(_GetWnd(), _pVScrollBarWnd->_GetWnd(), &pt, 1);

    if (_IsCapture())
    {
        _pVScrollBarWnd->_OnLButtonUp(pt);
    }
    else if (PtInRect(&rc, pt))
    {
        _pVScrollBarWnd->_OnLButtonUp(pt);
    }
}

//+---------------------------------------------------------------------------
//
// _OnMouseMove
//
//----------------------------------------------------------------------------

void CCandidateWindow::_OnMouseMove(POINT pt)
{
	RECT rcWindow = { 0, 0, 0, 0 }, rc = { 0, 0, 0, 0 };
	_GetClientRect(&rcWindow);

	int scrollWidth = (_pVScrollBarWnd ? _pVScrollBarWnd->_GetHoverWidth() : MulDiv(SCROLLBAR_HOVER_WIDTH, CConfig::GetDpiForHwnd(_GetWnd()), USER_DEFAULT_SCREEN_DPI));
	// Mouse in scrollbar column → full scrollbar; outside → thin line after 2s delay (handled in scrollbar).
	if (_pVScrollBarWnd)
	{
		RECT rcScroll = { rcWindow.right - scrollWidth - CANDWND_BORDER_WIDTH, rcWindow.top, rcWindow.right, rcWindow.bottom };
		_pVScrollBarWnd->_SetCandidateMouseIn(PtInRect(&rcScroll, pt));
	}

	if (!_isTrackingCandMouse)
	{
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, _GetWnd(), 0 };
		TrackMouseEvent(&tme);
		_isTrackingCandMouse = TRUE;
	}

	rc.left = rcWindow.left;
	rc.right = rcWindow.right - scrollWidth - CANDWND_BORDER_WIDTH;

	rc.top = rcWindow.top;
	rc.bottom = rcWindow.bottom;

	if (PtInRect(&rc, pt))
	{
		SetCursor(LoadCursor(NULL, IDC_HAND));
	}
	else
	{
		SetCursor(LoadCursor(NULL, IDC_ARROW));

		if (_pVScrollBarWnd)
		{
			_pVScrollBarWnd->_GetClientRect(&rc);
			MapWindowPoints(_GetWnd(), _pVScrollBarWnd->_GetWnd(), &pt, 1);

			if (PtInRect(&rc, pt))
			{
				_pVScrollBarWnd->_OnMouseMove(pt);
			}
		}
	}
}

//+---------------------------------------------------------------------------
//
// _OnVScroll
//
//----------------------------------------------------------------------------

void CCandidateWindow::_OnVScroll(DWORD dwSB, _In_ DWORD nPos)
{
    // _OnVScroll handles scrollbar-originated events only (not keyboard).
    // Scrollbar navigation stops at boundaries (non-circular).
    // Keyboard navigation (via _MovePage directly) wraps circularly.
    INT prevSelection = _currentSelection;
    switch (dwSB)
    {
    case SB_LINEDOWN:
        _SetSelectionOffset(+1);  // stops at last item
        break;
    case SB_LINEUP:
        _SetSelectionOffset(-1);  // stops at first item
        break;
    case SB_PAGEDOWN:
        {
            int currentPage = 0;
            if (SUCCEEDED(_GetCurrentPage(&currentPage)) &&
                currentPage < static_cast<int>(_PageIndex.Count()) - 1)
                _MovePage(+1, FALSE);  // only if not on last page
        }
        break;
    case SB_PAGEUP:
        {
            int currentPage = 0;
            if (SUCCEEDED(_GetCurrentPage(&currentPage)) && currentPage > 0)
                _MovePage(-1, FALSE);  // only if not on first page
        }
        break;
    case SB_THUMBPOSITION:
        _SetSelection(nPos, FALSE);
        break;
    case SB_THUMBTRACK:
        _SetSelection(nPos, FALSE);
        break;
    }
    // Update scrollbar thumb and repaint only if selection actually changed
    if (_currentSelection != prevSelection)
    {
        if (_pVScrollBarWnd) _pVScrollBarWnd->_ShiftPosition(_currentSelection, FALSE);
        _InvalidateRect();
    }
}

//+---------------------------------------------------------------------------
//
// _DrawList
//
//----------------------------------------------------------------------------

void CCandidateWindow::_DrawList(_In_ HDC dcHandle, _In_ UINT currentPageIndex, _In_ RECT *prc)
{
	debugPrint(L"CCandidateWindow::_DrawList(), _wndWidth = %d", _wndWidth);

	if(_pIndexRange == nullptr || prc == nullptr) return;
	
    int indexInPage = 0;
    int candidateListPageCnt = _pIndexRange->Count();
	int VScrollWidth = (_pVScrollBarWnd ? _pVScrollBarWnd->_GetHoverWidth() : MulDiv(SCROLLBAR_HOVER_WIDTH, CConfig::GetDpiForHwnd(_GetWnd()), USER_DEFAULT_SCREEN_DPI));

    RECT rc = { 0,0,0,0 };
	const size_t numStringLen = 2;
	
	GetTextMetrics(dcHandle, &_TextMetric);
	SIZE candSize = { 0,0 };
	PWCHAR pwszTestString = new (std::nothrow) WCHAR[_wndWidth + 1];
	if (pwszTestString)
	{
		pwszTestString[0] = L'\0';
		for (UINT i = 0; i < _wndWidth; i++) StringCchCatN(pwszTestString, static_cast<size_t>(_wndWidth) + 1, L"國", 1);
		GetTextExtentPoint32(dcHandle, pwszTestString, _wndWidth, &candSize); //don't trust the TextMetrics. Measurement the font height and width directly.
		delete[]pwszTestString;

	}

	
	int cxLine = max((int)_TextMetric.tmAveCharWidth, (int)candSize.cx / (int)_wndWidth);
	int cyLine = candSize.cy * 5 / 4; 

	int fistLineOffset = cyLine / 3;
	int leftPadding = cyLine / 2;

	_cxTitle = candSize.cx + (leftPadding + cxLine);
	_cyRow = cyLine;
	_padding = cyLine / 2;

	int cyOffset = candSize.cy / 8 + fistLineOffset; //offset in line + blank before 1st line.
	

    // RC26: Reset scrollbar selection highlight before drawing rows (non-layered only)
    if (_pVScrollBarWnd && _pVScrollBarWnd->_GetWnd() &&
        !(GetWindowLong(_pVScrollBarWnd->_GetWnd(), GWL_EXSTYLE) & WS_EX_LAYERED))
    {
        RECT rcEmpty = {0};
        _pVScrollBarWnd->_SetSelectionHighlight(rcEmpty, -1, 0);
    }

    Emoji::Font emojiFont(dcHandle);
    for (;
		(currentPageIndex < _candidateList.Count()) && (indexInPage < candidateListPageCnt);
		currentPageIndex++, indexInPage++)
    {
        WCHAR wszNumString[numStringLen] = {'\0'};
        CCandidateListItem* pItemList = nullptr;

		rc.top = prc->top + indexInPage * cyLine + fistLineOffset;
        rc.bottom = rc.top + cyLine;

        BOOL isSelected = (_currentSelection == (INT)currentPageIndex);

        if (isSelected)
        {
            // Selected row: fill entire row with normal bg, then draw rounded highlight
            // Symmetric margins: same as padding on both sides
            int hMargin = leftPadding;
            RECT rcFullRow = { prc->left, rc.top, prc->right, rc.bottom };
            if (_brshBkColor) FillRect(dcHandle, &rcFullRow, _brshBkColor);

            UINT dpiSel = CConfig::GetDpiForHwnd(_GetWnd());
            int vInset = MulDiv(1, dpiSel, USER_DEFAULT_SCREEN_DPI);
            int cornerR = MulDiv(4, dpiSel, USER_DEFAULT_SCREEN_DPI);

            // Rounded selection highlight with symmetric left/right margin
            RECT rcHighlight = { prc->left + hMargin, rc.top + vInset,
                                 prc->right - hMargin, rc.bottom - vInset };
            HBRUSH hSelBrush = CreateSolidBrush(_crSelectedBkColor);
            HPEN hSelPen = (HPEN)GetStockObject(NULL_PEN);
            HBRUSH hOldBr = (HBRUSH)SelectObject(dcHandle, hSelBrush);
            HPEN hOldPen = (HPEN)SelectObject(dcHandle, hSelPen);
            RoundRect(dcHandle, rcHighlight.left, rcHighlight.top,
                      rcHighlight.right, rcHighlight.bottom, cornerR, cornerR);
            SelectObject(dcHandle, hOldBr);
            SelectObject(dcHandle, hOldPen);
            DeleteObject(hSelBrush);

            // RC26: Pass full selection RoundRect to scrollbar (in scrollbar client coords)
            // so the highlight visually extends over the scrollbar with its original shape.
            // Only needed on non-layered windows (legacy apps).
            if (_pVScrollBarWnd && _pVScrollBarWnd->_GetWnd() &&
                !(GetWindowLong(_pVScrollBarWnd->_GetWnd(), GWL_EXSTYLE) & WS_EX_LAYERED))
            {
                RECT rcSB = {0};
                _pVScrollBarWnd->_GetWindowRect(&rcSB);
                POINT ptSB = { rcSB.left, rcSB.top };
                ScreenToClient(_GetWnd(), &ptSB);
                RECT rcSelSB = { rcHighlight.left - ptSB.x, rcHighlight.top - ptSB.y,
                                 rcHighlight.right - ptSB.x, rcHighlight.bottom - ptSB.y };
                _pVScrollBarWnd->_SetSelectionHighlight(rcSelSB, cornerR, _crSelectedBkColor);
            }

            // Draw number with transparent background
            SetBkMode(dcHandle, TRANSPARENT);
            SetTextColor(dcHandle, _crSelectedTextColor);
            rc.left = prc->left + leftPadding;
            rc.right = prc->left + (leftPadding + cxLine);
            StringCchPrintf(wszNumString, ARRAYSIZE(wszNumString), L"%c", _KeyLabel(indexInPage, currentPageIndex));
            ExtTextOut(dcHandle, leftPadding, indexInPage * cyLine + cyOffset, 0, &rc, wszNumString, numStringLen, NULL);

            // Set up for candidate text (transparent bg)
            rc.left = prc->left + (leftPadding + cxLine);
            rc.right = prc->right - VScrollWidth;
            SetTextColor(dcHandle, _crSelectedTextColor);
        }
        else
        {
            // Non-selected row: standard opaque drawing
            rc.left = prc->left + leftPadding;
            rc.right = prc->left + (leftPadding + cxLine);
            SetTextColor(dcHandle, _crNumberColor);
            SetBkColor(dcHandle, _crNumberBkColor);
            SetBkMode(dcHandle, OPAQUE);
            StringCchPrintf(wszNumString, ARRAYSIZE(wszNumString), L"%c", _KeyLabel(indexInPage, currentPageIndex));
            ExtTextOut(dcHandle, leftPadding, indexInPage * cyLine + cyOffset, ETO_OPAQUE, &rc, wszNumString, numStringLen, NULL);

            rc.left = prc->left + (leftPadding + cxLine);
            rc.right = prc->right - VScrollWidth;
            SetTextColor(dcHandle, _crTextColor);
            SetBkColor(dcHandle, _crBkColor);
        }

		pItemList = _candidateList.GetAt(currentPageIndex);
		if(pItemList == nullptr) continue;
		SIZE size;
		WCHAR itemText[MAX_CAND_ITEM_LENGTH + 3] = { '\0' };
		int itemLength = (int)pItemList->_ItemString.GetLength();
		if (itemLength > MAX_CAND_ITEM_LENGTH) // if the length of item text > MAX_CAND_ITEM_LENGTH (13) , truncate the item text as "First 6 chars of itemtext"+"..."+"last 6 chars of itemtext"
		{
			// Do not cut a surrogate pair.
			const WCHAR* text = pItemList->_ItemString.Get();
			const int head = IS_HIGH_SURROGATE(text[5]) ? 5 : 6;
			const int rest = IS_LOW_SURROGATE(text[itemLength - 6]) ? 5 : 6;
			StringCchCatN(itemText, MAX_CAND_ITEM_LENGTH + 3, text, head);
            StringCchCatN(itemText, MAX_CAND_ITEM_LENGTH + 3, L"…", 1);
			StringCchCatN(itemText, MAX_CAND_ITEM_LENGTH + 3, text + itemLength - rest, rest);
			itemLength = head + 1 + rest;
		}
		else
			StringCchCopyN(itemText, MAX_CAND_ITEM_LENGTH + 3, pItemList->_ItemString.Get(), itemLength);

		int emojiOffset = 0;
		if (pItemList->_IsEmoji)
		{
			// The number of code units says nothing about the width of an emoji.
			emojiFont.Use(true);
			TEXTMETRIC metric = {};
			if (GetTextMetrics(dcHandle, &metric)) emojiOffset = (int)_TextMetric.tmAscent - (int)metric.tmAscent;
			GetTextExtentPoint32(dcHandle, itemText, itemLength, &size);
			if (_cxTitle < (int)size.cx + (leftPadding + cxLine))
			{
				_cxTitle = size.cx + (leftPadding + cxLine);
				_wndWidth = 1 + size.cx / cxLine;
			}
		}
		else if (itemLength > (int)_wndWidth)
		{
			GetTextExtentPoint32(dcHandle, pItemList->_ItemString.Get(), (int)pItemList->_ItemString.GetLength(), &size);
			if (_cxTitle < (int)size.cx + (leftPadding + cxLine))
			{
				_cxTitle = size.cx + (leftPadding + cxLine);
				_wndWidth = itemLength;
			}
		}

		ExtTextOut(dcHandle, (leftPadding + cxLine), indexInPage * cyLine + cyOffset + emojiOffset, isSelected ? 0 : ETO_OPAQUE, &rc, itemText, (DWORD)itemLength, NULL);
		emojiFont.Use(false);
		if (isSelected) SetBkMode(dcHandle, OPAQUE); // restore for next row
	
    }
	for (; (indexInPage < candidateListPageCnt); indexInPage++)
    {
		rc.top = prc->top + indexInPage * cyLine + fistLineOffset;
        rc.bottom = rc.top + cyLine;

        rc.left   = prc->left + leftPadding;
        rc.right  = prc->left + (leftPadding + cxLine);

        if(_brshBkColor) FillRect(dcHandle, &rc, _brshBkColor);
    }

	if(_cxTitle != prc->right - prc->left - VScrollWidth) _ResizeWindow();
}

//+---------------------------------------------------------------------------
//
// _DrawPageIndicator
//
//----------------------------------------------------------------------------
void CCandidateWindow::_DrawPageIndicator(_In_ HDC dcHandle, _In_ UINT currentPage, _In_ RECT *prc)
{
	if (_pIndexRange == nullptr || _PageIndex.Count() <= 1 || prc == nullptr) return;

	int candidateListPageCnt = _pIndexRange->Count();
	int cyLine = _cyRow;

	// Use absolute client coordinates — do not rely on prc (the paint dirty rect),
	// which may reflect a stale window size when _ResizeWindow() was called mid-paint.
	RECT rcClient = { 0, 0, 0, 0 };
	_GetClientRect(&rcClient);

	RECT rcIndicator;
	rcIndicator.left   = rcClient.left;
	rcIndicator.right  = rcClient.right;
	rcIndicator.top    = cyLine / 3 + candidateListPageCnt * cyLine;
	rcIndicator.bottom = rcClient.bottom;

	WCHAR wszPageInfo[16] = { L'\0' };
	StringCchPrintf(wszPageInfo, ARRAYSIZE(wszPageInfo), L"%u/%u",
		currentPage + 1, (UINT)_PageIndex.Count());

	// Create a 60% size font for the page indicator
	LOGFONT lf = { 0 };
	if (GetObject(Global::defaultlFontHandle, sizeof(LOGFONT), &lf))
	{
		lf.lfHeight = MulDiv(lf.lfHeight, 70, 100);
		HFONT hSmallFont = CreateFontIndirect(&lf);
		if (hSmallFont)
		{
			SelectObject(dcHandle, hSmallFont);

			// Right-aligned, compact, with padding from edges
			int VScrollWidth = (_pVScrollBarWnd ? _pVScrollBarWnd->_GetHoverWidth() : MulDiv(SCROLLBAR_HOVER_WIDTH, CConfig::GetDpiForHwnd(_GetWnd()), USER_DEFAULT_SCREEN_DPI));
			UINT dpiInd = CConfig::GetDpiForHwnd(_GetWnd());
			int hPad = MulDiv(4, dpiInd, USER_DEFAULT_SCREEN_DPI);
			rcIndicator.right -= (VScrollWidth + hPad);
			SetTextColor(dcHandle, _crNumberColor);
			SetBkMode(dcHandle, TRANSPARENT);
			DrawText(dcHandle, wszPageInfo, -1, &rcIndicator, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
			SetBkMode(dcHandle, OPAQUE);

			SelectObject(dcHandle, Global::defaultlFontHandle);
			DeleteObject(hSmallFont);
		}
	}
}

//+---------------------------------------------------------------------------
//
// _DrawBorder
//
//----------------------------------------------------------------------------
void CCandidateWindow::_DrawBorder(_In_ HWND wndHandle, _In_ int cx)
{
    RECT rcWnd;

    HDC dcHandle = GetWindowDC(wndHandle);
    if (!dcHandle)
    {
        return;
    }

    GetWindowRect(wndHandle, &rcWnd);
    // zero based
    OffsetRect(&rcWnd, -rcWnd.left, -rcWnd.top); 

    // Derive border color from actual window background so it adapts to dark/light/custom themes.
    int lum = (299 * (int)GetRValue(_crBkColor) + 587 * (int)GetGValue(_crBkColor) + 114 * (int)GetBValue(_crBkColor)) / 1000;
    COLORREF borderColor;
    if (lum > 128)  // light background: darken 30%
        borderColor = RGB((BYTE)(GetRValue(_crBkColor) * 70 / 100),
                          (BYTE)(GetGValue(_crBkColor) * 70 / 100),
                          (BYTE)(GetBValue(_crBkColor) * 70 / 100));
    else            // dark background: lighten 30%
        borderColor = RGB((BYTE)min(255, (int)GetRValue(_crBkColor) + (255 - (int)GetRValue(_crBkColor)) * 30 / 100),
                          (BYTE)min(255, (int)GetGValue(_crBkColor) + (255 - (int)GetGValue(_crBkColor)) * 30 / 100),
                          (BYTE)min(255, (int)GetBValue(_crBkColor) + (255 - (int)GetBValue(_crBkColor)) * 30 / 100));
    HPEN hPen = CreatePen(PS_SOLID, cx, borderColor);
    if (hPen)
    {
        HPEN hPenOld = (HPEN)SelectObject(dcHandle, hPen);
        HBRUSH hBorderBrush = (HBRUSH)GetStockObject(NULL_BRUSH);
        HBRUSH hBorderBrushOld = (HBRUSH)SelectObject(dcHandle, hBorderBrush);

        UINT dpi = CConfig::GetDpiForHwnd(wndHandle);
        int radius = MulDiv(_cornerRadiusBase, dpi, USER_DEFAULT_SCREEN_DPI);
        RoundRect(dcHandle, rcWnd.left, rcWnd.top, rcWnd.right, rcWnd.bottom, radius, radius);

        SelectObject(dcHandle, hPenOld);
        SelectObject(dcHandle, hBorderBrushOld);
        DeleteObject(hPen);
    }
    ReleaseDC(wndHandle, dcHandle);

}

//+---------------------------------------------------------------------------
//
// _AddString
//
//----------------------------------------------------------------------------

void CCandidateWindow::_AddString(_Inout_ CCandidateListItem *pCandidateItem, _In_ BOOL isAddFindKeyCode)
{
	debugPrint(L"CCandidateWindow::_AddString()");
	if(pCandidateItem == nullptr) return;

    // Use smart pointers for automatic cleanup
    std::unique_ptr<WCHAR[]> pwchString;
    DWORD_PTR dwItemString = pCandidateItem->_ItemString.GetLength();
    if (dwItemString)
    {
        pwchString = std::make_unique<WCHAR[]>(dwItemString);
        if (!pwchString)
        {
            return;
        }
        memcpy(pwchString.get(), pCandidateItem->_ItemString.Get(), dwItemString * sizeof(WCHAR));
    }

    std::unique_ptr<WCHAR[]> pwchWildcard;
    DWORD_PTR itemWildcard = pCandidateItem->_FindKeyCode.GetLength();
    if (itemWildcard && isAddFindKeyCode)
    {
        pwchWildcard = std::make_unique<WCHAR[]>(itemWildcard);
        if (!pwchWildcard)
        {
            return;
        }
        memcpy(pwchWildcard.get(), pCandidateItem->_FindKeyCode.Get(), itemWildcard * sizeof(WCHAR));
    }

    CCandidateListItem* pLI = _candidateList.Append();
    if (!pLI)
    {
        return;
    }

    if (pwchString && pLI)
    {
        pLI->_ItemString.Set(pwchString.release(), dwItemString);
    }
    if (pwchWildcard && pLI)
    {
        pLI->_FindKeyCode.Set(pwchWildcard.release(), itemWildcard);
    }
    pLI->_IsEmoji = pCandidateItem->_IsEmoji;
    return;
}

//+---------------------------------------------------------------------------
//
// _ClearList
//
//----------------------------------------------------------------------------

void CCandidateWindow::_ClearList()
{
    for (UINT index = 0; index < _candidateList.Count(); index++)
    {
        CCandidateListItem* pItemList = _candidateList.GetAt(index);
        if (pItemList)
        {
            const WCHAR* pItemString = pItemList->_ItemString.Get();
            const WCHAR* pFindKeyCode = pItemList->_FindKeyCode.Get();
            
            if (pItemString)
            {
                delete[] pItemString;
                pItemList->_ItemString.Set(nullptr, 0);
            }
            if (pFindKeyCode)
            {
                delete[] pFindKeyCode;
                pItemList->_FindKeyCode.Set(nullptr, 0);
            }
        }
    }
    _firstPagePreselection = -1;
    _dontAdjustOnEmptyItemPage = FALSE;
    _currentSelection = 0;
    _candidateList.Clear();
    _PageIndex.Clear();
}

//+---------------------------------------------------------------------------
//
// _SetScrollInfo
//
//----------------------------------------------------------------------------

void CCandidateWindow::_SetScrollInfo(_In_ int nMax, _In_ int nPage)
{
    CScrollInfo si;
    si.nMax = nMax;
    si.nPage = nPage;
    si.nPos = 0;

    if (_pVScrollBarWnd)
    {
        _pVScrollBarWnd->_SetScrollInfo(&si);
    }
}

//+---------------------------------------------------------------------------
//
// _GetCandidateString
//
//----------------------------------------------------------------------------

DWORD CCandidateWindow::_GetCandidateString(_In_ int iIndex, _Inout_opt_ const WCHAR **ppwchCandidateString)
{
    CCandidateListItem* pItemList = nullptr;

    if (iIndex < 0)
    {
		if (ppwchCandidateString)
			*ppwchCandidateString = nullptr;
        return 0;
    }

    UINT index = static_cast<UINT>(iIndex);
	
	if (index >= _candidateList.Count() )
    {
		if(ppwchCandidateString)
			*ppwchCandidateString = nullptr;
        return 0;
    }

    pItemList = _candidateList.GetAt(iIndex);
	if(pItemList == nullptr) return 0;
    if (ppwchCandidateString)
    {
        *ppwchCandidateString = pItemList->_ItemString.Get();
    }
    return (DWORD)pItemList->_ItemString.GetLength();
}

//+---------------------------------------------------------------------------
//
// _GetSelectedCandidateString
//
//----------------------------------------------------------------------------

DWORD CCandidateWindow::_GetSelectedCandidateString(_Inout_opt_ const WCHAR **ppwchCandidateString)
{
    CCandidateListItem* pItemList = nullptr;

    if (_currentSelection < 0 || (UINT) _currentSelection >= _candidateList.Count())
    {
		if(ppwchCandidateString)
			*ppwchCandidateString = nullptr;
        return 0;
    }

    pItemList = _candidateList.GetAt(_currentSelection);
	if(pItemList == nullptr) return 0;
    if (ppwchCandidateString)
    {
        *ppwchCandidateString = pItemList->_ItemString.Get();
    }
    return (DWORD)pItemList->_ItemString.GetLength();
}

WCHAR CCandidateWindow::_KeyLabel(UINT place, UINT item)
{
    const auto* key = _pIndexRange->GetAt(place);
    return _emojiKeypad && item < _candidateList.Count() && _candidateList.GetAt(item)->_IsEmoji ? WCHAR(L'0' + key->Index) : key->CandIndex;
}

UINT CCandidateWindow::_GetWordCount(UINT first, UINT count)
{
    UINT words = 0;
    for (UINT i = first; i < _candidateList.Count() && i - first < count; ++i)
        if (!_candidateList.GetAt(i)->_IsEmoji) ++words;
    return words;
}

bool CCandidateWindow::_IsEmojiSelected()
{
    return _currentSelection >= 0 && (UINT)_currentSelection < _candidateList.Count() &&
        _candidateList.GetAt(_currentSelection)->_IsEmoji;
}

// +-------------------------------------------------------------------------- -
//
// _GetSelectedCandidateKeyCode
//
//----------------------------------------------------------------------------

DWORD CCandidateWindow::_GetSelectedCandidateKeyCode(_Inout_opt_ const WCHAR **ppwchCandidateString)
{
	CCandidateListItem* pItemList = nullptr;

	if (_currentSelection < 0 || (UINT)_currentSelection >= _candidateList.Count())
	{
		if(ppwchCandidateString)
			*ppwchCandidateString = nullptr;
		return 0;
	}

	pItemList = _candidateList.GetAt(_currentSelection);
	if (pItemList == nullptr) return 0;
	if (ppwchCandidateString)
	{
		*ppwchCandidateString = pItemList->_FindKeyCode.Get();
	}
	return (DWORD)pItemList->_FindKeyCode.GetLength();
}

//+---------------------------------------------------------------------------
//
// _SetSelectionInPage
//
//----------------------------------------------------------------------------

BOOL CCandidateWindow::_SetSelectionInPage(int nPos)
{	
    if (nPos < 0)
    {
        return FALSE;
    }

    UINT pos = static_cast<UINT>(nPos);

    if (pos >= _candidateList.Count())
    {
        return FALSE;
    }

    int currentPage = 0;
    if (FAILED(_GetCurrentPage(&currentPage)))
    {
        return FALSE;
    }

    const UINT start = *_PageIndex.GetAt(currentPage);
    if (start >= _candidateList.Count() || pos >= _candidateList.Count() - start ||
        (_pIndexRange && nPos >= _pIndexRange->Count()))
        return FALSE;
    _firstPagePreselection = -1;
    _currentSelection = start + pos;

    return TRUE;
}

//+---------------------------------------------------------------------------
//
// _MoveSelection
//
//----------------------------------------------------------------------------

BOOL CCandidateWindow::_MoveSelection(_In_ int offSet, _In_ BOOL isNotify)
{
    if (_currentSelection + offSet >= (INT) _candidateList.Count() || _currentSelection + offSet <0)
    {
        return FALSE;
    }

    _firstPagePreselection = -1;
    _currentSelection += offSet;

    _dontAdjustOnEmptyItemPage = TRUE;

    if (_pVScrollBarWnd && isNotify)
    {
        _pVScrollBarWnd->_ShiftLine(offSet, isNotify);
    }

    return TRUE;
}

//+---------------------------------------------------------------------------
//
// _SetSelection
//
//----------------------------------------------------------------------------

BOOL CCandidateWindow::_SetSelection(_In_ int selectedIndex, _In_ BOOL isNotify, bool preselected, bool inlinePreview)
{
    if (selectedIndex == -2)
    {
        selectedIndex = _candidateList.Count() - 1;
    }

    if (selectedIndex < -2) //-1 is used for phrase candidates
    {
        return FALSE;
    }

    int candCnt = static_cast<int>(_candidateList.Count());
    if (selectedIndex >= candCnt)
    {
        return FALSE;
    }

    _firstPagePreselection = preselected ? selectedIndex : -1;
    _currentSelection = static_cast<UINT>(selectedIndex);

    // 智慧選字可標示任一頁的候選字。保留原分頁，讓數字鍵仍對應該頁的順序。
    if (inlinePreview) _dontAdjustOnEmptyItemPage = TRUE;
    BOOL ret = (preselected || inlinePreview) ? TRUE : _AdjustPageIndexForSelection();

    if (_pVScrollBarWnd && isNotify)
    {
        _pVScrollBarWnd->_ShiftPosition(selectedIndex, isNotify);
    }

    return ret;
}

//+---------------------------------------------------------------------------
//
// _SetSelection
//
//----------------------------------------------------------------------------
void CCandidateWindow::_SetSelection(_In_ int nIndex)
{
    _firstPagePreselection = -1;
    _currentSelection = nIndex;
}

//+---------------------------------------------------------------------------
//
// _MovePage
//
//----------------------------------------------------------------------------

BOOL CCandidateWindow::_MovePage(_In_ int offSet, _In_ BOOL isNotify)
{
    if (offSet == 0)
    {
        return TRUE;
    }

    if (!_pIndexRange || !_pIndexRange->Count() || !_candidateList.Count())
        return FALSE;
    int currentPage = 0;
    int selectionOffset = 0;
    int newPage = 0;

    if (FAILED(_GetCurrentPage(&currentPage)))
    {
        return FALSE;
    }

    BOOL wrapped = FALSE;
    newPage = currentPage + offSet;
    if (newPage < 0)
	{
		newPage = static_cast<int>(_PageIndex.Count()) - 1;  // wrap to last page
		wrapped = TRUE;
	}
	else if(newPage >= static_cast<int>(_PageIndex.Count()))
    {
		newPage = 0;  // wrap to first page
		wrapped = TRUE;
    }
	if(_currentSelection <0 ) _currentSelection = 0;//reset the selection position for phrase cand (_currentselection is -1);

    // If current selection is at the top of the page AND 
    // we are on the "default" page border, then we don't
    // want adjustment to eliminate empty entries.
    //
    // We do this for keeping behavior inline with down level.
    if (_currentSelection % _pIndexRange->Count() == 0 &&
        _currentSelection == (INT) *_PageIndex.GetAt(currentPage)) 
    {
        _dontAdjustOnEmptyItemPage = TRUE;
    }

    // 手動改選後沿用頁內位置。自動預選只適用於第一頁。
    if (_firstPagePreselection >= 0)
        selectionOffset = newPage == 0 ? _firstPagePreselection : 0;
    else
        selectionOffset = _currentSelection - *_PageIndex.GetAt(currentPage);
    _currentSelection = *_PageIndex.GetAt(newPage) + selectionOffset;
    _currentSelection = _candidateList.Count() > (UINT)_currentSelection ? _currentSelection : _candidateList.Count() - 1;

    // adjust scrollbar position
    if (_pVScrollBarWnd && isNotify)
    {
        if (wrapped || _firstPagePreselection >= 0)
            _pVScrollBarWnd->_ShiftPosition(_currentSelection, FALSE);
        else
            _pVScrollBarWnd->_ShiftPage(offSet, isNotify);
    }

    return TRUE;
}

//+---------------------------------------------------------------------------
//
// _SetSelectionOffset
//
//----------------------------------------------------------------------------

BOOL CCandidateWindow::_SetSelectionOffset(_In_ int offSet)
{
	if (_currentSelection + offSet >=(INT) _candidateList.Count() || _currentSelection + offSet <0)
    {
        return FALSE;
    }

    BOOL fCurrentPageHasEmptyItems = FALSE;
    BOOL fAdjustPageIndex = TRUE;

    _CurrentPageHasEmptyItems(&fCurrentPageHasEmptyItems);

    int newOffset = _currentSelection + offSet;

    // For SB_LINEUP and SB_LINEDOWN, we need to special case if CurrentPageHasEmptyItems.
    // CurrentPageHasEmptyItems if we are on the last page.
    if ((offSet == 1 || offSet == -1) &&
        fCurrentPageHasEmptyItems && _PageIndex.Count() > 1)
    {
        int iPageIndex = *_PageIndex.GetAt(static_cast<size_t>(_PageIndex.Count()) - 1);
        // Moving on the last page and last page has empty items.
        if (newOffset >= iPageIndex)
        {
            fAdjustPageIndex = FALSE;
        }
        // Moving across page border.
        else if (newOffset < iPageIndex)
        {
            fAdjustPageIndex = TRUE;
        }

        _dontAdjustOnEmptyItemPage = TRUE;
    }

    _firstPagePreselection = -1;
    _currentSelection = newOffset;

    if (fAdjustPageIndex)
    {
        return _AdjustPageIndexForSelection();
    }

    return TRUE;
}

//+---------------------------------------------------------------------------
//
// _GetPageIndex
//
//----------------------------------------------------------------------------

HRESULT CCandidateWindow::_GetPageIndex(UINT *pIndex, _In_ UINT uSize, _Inout_ UINT *puPageCnt)
{
    HRESULT hr = S_OK;

    if (uSize > _PageIndex.Count())
    {
        uSize = _PageIndex.Count();
    }
    else
    {
        hr = S_FALSE;
    }

    if (pIndex)
    {
        for (UINT i = 0; i < uSize; i++)
        {
            *pIndex = *_PageIndex.GetAt(i);
            pIndex++;
        }
    }

    *puPageCnt = _PageIndex.Count();

    return hr;
}

//+---------------------------------------------------------------------------
//
// _SetPageIndex
//
//----------------------------------------------------------------------------

HRESULT CCandidateWindow::_SetPageIndex(UINT *pIndex, _In_ UINT uPageCnt)
{
    uPageCnt;

    _PageIndex.Clear();

    for (UINT i = 0; i < uPageCnt; i++)
    {
        UINT *pLastNewPageIndex = _PageIndex.Append();
        if (pLastNewPageIndex != nullptr)
        {
            *pLastNewPageIndex = *pIndex;
            pIndex++;
        }
    }

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _GetCurrentPage
//
//----------------------------------------------------------------------------

HRESULT CCandidateWindow::_GetCurrentPage(_Inout_ UINT *pCurrentPage)
{
    HRESULT hr = S_OK;

    if (pCurrentPage == nullptr)
    {
        hr = E_INVALIDARG;
        goto Exit;
    }

    *pCurrentPage = 0;

    if (_PageIndex.Count() == 0)
    {
        hr = E_UNEXPECTED;
        goto Exit;
    }

    if (_PageIndex.Count() == 1 || _currentSelection <0)
    {
        *pCurrentPage = 0;
         goto Exit;
    }

    UINT i = 0;
    for (i = 1; i < _PageIndex.Count(); i++)
    {
        UINT uPageIndex = *_PageIndex.GetAt(i);

        if (uPageIndex >(UINT) _currentSelection)
        {
            break;
        }
    }

    *pCurrentPage = i - 1;

Exit:
    return hr;
}

//+---------------------------------------------------------------------------
//
// _GetCurrentPage
//
//----------------------------------------------------------------------------

HRESULT CCandidateWindow::_GetCurrentPage(_Inout_ int *pCurrentPage)
{
    HRESULT hr = E_FAIL;
    UINT needCastCurrentPage = 0;
    
    if (nullptr == pCurrentPage)
    {
        goto Exit;
    }

    *pCurrentPage = 0;

    hr = _GetCurrentPage(&needCastCurrentPage);
    if (FAILED(hr))
    {
       goto Exit;
    }

    hr = UIntToInt(needCastCurrentPage, pCurrentPage);
    if (FAILED(hr))
    {
        goto Exit;
    }

Exit:
    return hr;
}

//+---------------------------------------------------------------------------
//
// _AdjustPageIndexForSelection
//
//----------------------------------------------------------------------------

BOOL CCandidateWindow::_AdjustPageIndexForSelection()
{
	if (_pIndexRange == nullptr) return FALSE;
    const UINT candidateListPageCnt = _pIndexRange->Count();
    if (!candidateListPageCnt)
        return FALSE;
    UINT* pNewPageIndex = nullptr;
    UINT newPageCnt = 0;

    if (_candidateList.Count() < candidateListPageCnt)
    {
        // no needed to reconstruct page index
        return TRUE;
    }

    // B is number of pages before the current page
    // A is number of pages after the current page
    // uNewPageCount is A + B + 1;
    // A is (uItemsAfter - 1) / candidateListPageCnt + 1 -> 
    //      (_CandidateListCount - _currentSelection - CandidateListPageCount - 1) / candidateListPageCnt + 1->
    //      (_CandidateListCount - _currentSelection - 1) / candidateListPageCnt
    // B is (uItemsBefore - 1) / candidateListPageCnt + 1 ->
    //      (_currentSelection - 1) / candidateListPageCnt + 1
    // A + B is (_CandidateListCount - 2) / candidateListPageCnt + 1

	BOOL isBefore = _currentSelection > 0; //has to consider _currentSelection = -1 for associated phrase
	BOOL isAfter = (_currentSelection <0 && _candidateList.Count() > candidateListPageCnt) || _candidateList.Count() > _currentSelection + candidateListPageCnt;

    // only have current page
    if (!isBefore && !isAfter) 
    {
        newPageCnt = 1;
    }
    // only have after pages; just count the total number of pages
    else if (!isBefore && isAfter)
    {
        newPageCnt = (_candidateList.Count() - 1) / candidateListPageCnt + 1;
    }
    // we are at the last page
    else if (isBefore && !isAfter)
    {
        newPageCnt = 2 + (_currentSelection - 1) / candidateListPageCnt;
    }
    else if (isBefore && isAfter)
    {
        newPageCnt = (_candidateList.Count() - 2) / candidateListPageCnt + 2;
    }

    pNewPageIndex = new (std::nothrow) UINT[ newPageCnt ];
    if (pNewPageIndex == nullptr)
    {
        return FALSE;
    }
    pNewPageIndex[0] = 0;
	UINT firstPage = (_currentSelection < 0) ? candidateListPageCnt : _currentSelection % candidateListPageCnt;
	if (firstPage && newPageCnt > 1)
    {
        pNewPageIndex[1] = firstPage;
    }

    for (UINT i = firstPage ? 2 : 1; i < newPageCnt; ++i)
    {
        pNewPageIndex[i] = pNewPageIndex[i - 1] + candidateListPageCnt;
    }

    _SetPageIndex(pNewPageIndex, newPageCnt);

    delete [] pNewPageIndex;

    return TRUE;
}

//+---------------------------------------------------------------------------
//
// _AdjustTextColor
//
//----------------------------------------------------------------------------

COLORREF _AdjustTextColor(_In_ COLORREF crColor, _In_ COLORREF crBkColor)
{
    if (!Global::IsTooSimilar(crColor, crBkColor))
    {
        return crColor;
    }
    else
    {
        return crColor ^ RGB(255, 255, 255);
    }
}

//+---------------------------------------------------------------------------
//
// _CurrentPageHasEmptyItems
//
//----------------------------------------------------------------------------

HRESULT CCandidateWindow::_CurrentPageHasEmptyItems(_Inout_ BOOL *hasEmptyItems)
{
	if(_pIndexRange == nullptr) return E_FAIL;
    int candidateListPageCnt = _pIndexRange->Count();
    UINT currentPage = 0;

    if (FAILED(_GetCurrentPage(&currentPage)))
    {
        return S_FALSE;
    }

    if ((currentPage == 0 || currentPage == _PageIndex.Count()-1) &&
        (_PageIndex.Count() > 0) &&
        (*_PageIndex.GetAt(currentPage) > (UINT)(_candidateList.Count() - candidateListPageCnt)))
    {
        *hasEmptyItems = TRUE;
    }
    else 
    {
        *hasEmptyItems = FALSE;
    }

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _FireMessageToLightDismiss
//      fire EVENT_OBJECT_IME_xxx to let LightDismiss know about IME window.
//----------------------------------------------------------------------------

void CCandidateWindow::_FireMessageToLightDismiss(_In_ HWND wndHandle, _In_opt_ WINDOWPOS *pWndPos)
{
    if (nullptr == pWndPos)
    {
        return;
    }

    BOOL isShowWnd = ((pWndPos->flags & SWP_SHOWWINDOW) != 0);
    BOOL isHide = ((pWndPos->flags & SWP_HIDEWINDOW) != 0);
    BOOL needResize = ((pWndPos->flags & SWP_NOSIZE) == 0);
    BOOL needMove = ((pWndPos->flags & SWP_NOMOVE) == 0);
    BOOL needRedraw = ((pWndPos->flags & SWP_NOREDRAW) == 0);

    if (isShowWnd)
    {
        NotifyWinEvent(EVENT_OBJECT_IME_SHOW, wndHandle, OBJID_CLIENT, CHILDID_SELF);
    }
    else if (isHide)
    {
        NotifyWinEvent(EVENT_OBJECT_IME_HIDE, wndHandle, OBJID_CLIENT, CHILDID_SELF);
    }
    else if (needResize || needMove || needRedraw)
    {
        if (IsWindowVisible(wndHandle))
        {
            NotifyWinEvent(EVENT_OBJECT_IME_CHANGE, wndHandle, OBJID_CLIENT, CHILDID_SELF);
        }
    }

}

HRESULT CCandidateWindow::_AdjustPageIndex(_Inout_ UINT & currentPage, _Inout_ UINT & currentPageIndex)
{
    HRESULT hr = E_FAIL;
	if(_pIndexRange == nullptr) return hr;
    UINT candidateListPageCnt = _pIndexRange->Count();

    currentPageIndex = *_PageIndex.GetAt(currentPage);

    BOOL hasEmptyItems = FALSE;
    if (FAILED(_CurrentPageHasEmptyItems(&hasEmptyItems)))
    {
        goto Exit; 
    }

    if (FALSE == hasEmptyItems)
    {
        goto Exit;
    }

    if (_firstPagePreselection >= 0 || TRUE == _dontAdjustOnEmptyItemPage)
    {
        goto Exit;
    }

    UINT tempSelection = _currentSelection;

    // Last page
    UINT candNum = _candidateList.Count();
    UINT pageNum = _PageIndex.Count();

    if ((currentPageIndex > candNum - candidateListPageCnt) && (pageNum > 0) && (currentPage == (pageNum - 1)))
    {
        _currentSelection = candNum - candidateListPageCnt;

        _AdjustPageIndexForSelection();

        _currentSelection = tempSelection;

        if (FAILED(_GetCurrentPage(&currentPage)))
        {
            goto Exit;
        }

        currentPageIndex = *_PageIndex.GetAt(currentPage);
    }
    // First page
    else if ((currentPageIndex < candidateListPageCnt) && (currentPage == 0))
    {
        _currentSelection = 0;

        _AdjustPageIndexForSelection();

        _currentSelection = tempSelection;
    }

    _dontAdjustOnEmptyItemPage = FALSE;
    hr = S_OK;

Exit:
    return hr;
}
void CCandidateWindow::_DeleteShadowWnd()
{
	debugPrint(L"CCandidateWindow::_DeleteShadowWnd(), gdiObjects = %d", GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
    _pShadowWnd.reset();
}

void CCandidateWindow::_DeleteVScrollBarWnd()
{
	debugPrint(L"CCandidateWindow::_DeleteVScrollBarWnd(), gdiObjects = %d", GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
    _pVScrollBarWnd.reset();
}