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

#include "Private.h"
#include "Globals.h"
#include "BaseWindow.h"
#include "Define.h"
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWCP_ROUNDSMALL
#define DWMWCP_ROUNDSMALL 3
#endif


//+---------------------------------------------------------------------------
//
// CBaseWindow::ctor
//
//----------------------------------------------------------------------------

CBaseWindow::CBaseWindow()
{
    _wndHandle = nullptr;
    _pParentWnd = nullptr;
    _pUIWnd = nullptr;

    _pTimerUIObj = nullptr;
    _pUIObjCapture = nullptr;

    _enableVirtualWnd = TRUE;
    _visibleVirtualWnd = TRUE;
    _skipRoundedRegion = FALSE;
    _cornerRadiusBase = 10;
    _useDwmCorners = FALSE;
    _RectOfVirtualWnd.left = 0;
    _RectOfVirtualWnd.top = 0;
    _RectOfVirtualWnd.right = 0;
    _RectOfVirtualWnd.bottom = 0;
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::dtor
//
//----------------------------------------------------------------------------

CBaseWindow::~CBaseWindow()
{
    _SetThis(_wndHandle, nullptr);
}

// A class with this name can already exist: an earlier DIME.dll at the same address could not remove it, because a window still
// used it. This class must not stop the load of the DLL. Use it only if it calls the code of this DLL.
static ATOM RegisterOwnClass(const WNDCLASS& wc)
{
    ATOM atom = RegisterClass(&wc);
    if (atom || GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return atom;
    UnregisterClass(wc.lpszClassName, wc.hInstance);
    atom = RegisterClass(&wc);
    if (atom) return atom;
    WNDCLASSEX old = { sizeof(old) };
    atom = (ATOM)GetClassInfoEx(wc.hInstance, wc.lpszClassName, &old);
    return old.lpfnWndProc == wc.lpfnWndProc ? atom : 0;
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_InitWindowClass
//
//----------------------------------------------------------------------------

/* static */
BOOL CBaseWindow::_InitWindowClass(_In_ LPCWSTR lpwszClassName, _Out_ ATOM *patom)
{
    WNDCLASS wc;

    wc.style         = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW | CS_IME;
    wc.lpfnWndProc   = CBaseWindow::_WindowProc;
    wc.cbClsExtra    = 0;
    wc.cbWndExtra    = 0;
    wc.hInstance     = Global::dllInstanceHandle;
    wc.hIcon         = nullptr;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(LTGRAY_BRUSH);
    wc.lpszMenuName  = nullptr;
    wc.lpszClassName = lpwszClassName;

    *patom = RegisterOwnClass(wc);

    return (*patom != 0);
}

/* static */
BOOL CBaseWindow::_InitPopupWindowClass(_In_ LPCWSTR lpwszClassName, _Out_ ATOM *patom)
{
    // Popup window class used by CCandidateWindow, CNotifyWindow, and CShadowWindow.
    // CScrollBarWindow is WS_CHILD of the candidate and uses _InitWindowClass instead.
    //
    // CS_IME is required. TSF examines each top-level window that a thread destroys. If the class has
    // no CS_IME, TSF can take it for the last application window and deactivate DIME on that thread (#139).
    // no CS_DROPSHADOW — renders only on bottom-right, not suppressed by SetWindowRgn;
    //              CShadowWindow provides all-around even shadow instead.
    WNDCLASS wc;

    wc.style         = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW | CS_IME;
    wc.lpfnWndProc   = CBaseWindow::_WindowProc;
    wc.cbClsExtra    = 0;
    wc.cbWndExtra    = 0;
    wc.hInstance     = Global::dllInstanceHandle;
    wc.hIcon         = nullptr;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(LTGRAY_BRUSH);
    wc.lpszMenuName  = nullptr;
    wc.lpszClassName = lpwszClassName;

    *patom = RegisterOwnClass(wc);

    return (*patom != 0);
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_UninitClass
//
//----------------------------------------------------------------------------

/* static */
void CBaseWindow::_UninitWindowClass(ATOM atom)
{
    if (atom != 0)
    {
        UnregisterClass((LPCTSTR)atom, Global::dllInstanceHandle);
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_Create
//
//----------------------------------------------------------------------------

BOOL CBaseWindow::_Create(ATOM atom, DWORD dwExStyle, DWORD dwStyle, _In_opt_ CBaseWindow *pParentWnd, int wndWidth, int wndHeight, _In_opt_ HWND parentWndHandle)
{
    _pParentWnd = pParentWnd;

    if (atom != 0)
    {
        // create real window
        // Set per-monitor DPI awareness only for apps that are already DPI-aware.
        // DPI-unaware apps use virtualized coordinates; overriding the context would
        // put the IME window in physical-pixel space while caret positions remain
        // virtualized, causing the candidate window to appear at the wrong location.
        DPI_AWARENESS_CONTEXT _prevDpiCtx = nullptr;
        auto _setThreadDpiCtx = CConfig::GetSetThreadDpiAwarenessContext();
        if (_setThreadDpiCtx)
        {
            BOOL skipOverride = FALSE;
            HWND hParent = _pParentWnd ? _pParentWnd->_GetWnd() : parentWndHandle;
            if (hParent)
            {
                // These APIs are available on the same Win10 1607+ as SetThreadDpiAwarenessContext,
                // but load dynamically to avoid link-time dependency on newer user32.
                typedef DPI_AWARENESS_CONTEXT (WINAPI *_T_GetWindowDpiAwarenessContext)(HWND);
                typedef BOOL (WINAPI *_T_AreDpiAwarenessContextsEqual)(DPI_AWARENESS_CONTEXT, DPI_AWARENESS_CONTEXT);
                static _T_GetWindowDpiAwarenessContext s_getWndDpiCtx = reinterpret_cast<_T_GetWindowDpiAwarenessContext>(
                    GetProcAddress(GetModuleHandle(L"user32.dll"), "GetWindowDpiAwarenessContext"));
                static _T_AreDpiAwarenessContextsEqual s_areDpiCtxEqual = reinterpret_cast<_T_AreDpiAwarenessContextsEqual>(
                    GetProcAddress(GetModuleHandle(L"user32.dll"), "AreDpiAwarenessContextsEqual"));
                if (s_getWndDpiCtx && s_areDpiCtxEqual)
                {
                    DPI_AWARENESS_CONTEXT parentCtx = s_getWndDpiCtx(hParent);
                    if (parentCtx && s_areDpiCtxEqual(parentCtx, DPI_AWARENESS_CONTEXT_UNAWARE))
                        skipOverride = TRUE;
                }
            }
            if (!skipOverride)
                _prevDpiCtx = _setThreadDpiCtx(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        }

        _wndHandle = CreateWindowEx(dwExStyle,
            (LPCTSTR)atom,
            NULL,
            dwStyle,
            0, 0,
            wndWidth, wndHeight,
            _pParentWnd ? _pParentWnd->_GetWnd() : parentWndHandle,    // parentWndHandle
            NULL,
            Global::dllInstanceHandle,
            this);   // lpParam

        if (_prevDpiCtx && _setThreadDpiCtx)
            _setThreadDpiCtx(_prevDpiCtx);

        if (!_wndHandle)
        {
            return FALSE;
        }

    }

    return TRUE;
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_Destroy
//
//----------------------------------------------------------------------------

void CBaseWindow::_Destroy()
{
    if (_wndHandle != nullptr)
    {
        DestroyWindow(_wndHandle);
        _wndHandle = nullptr;
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_Move
//
//----------------------------------------------------------------------------

void CBaseWindow::_Move(int x, int y)
{
    if (_wndHandle != nullptr)
    {
		// do not alter zorder to  to avoid bounce back on child windows (like office share->email)
        SetWindowPos(_wndHandle, NULL, x, y, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE |SWP_NOZORDER);
    }
    else
    {
        int dx = x - _RectOfVirtualWnd.left;
        int dy = y - _RectOfVirtualWnd.top;

        _RectOfVirtualWnd.left += dx;
        _RectOfVirtualWnd.top += dy;
        _RectOfVirtualWnd.right += dx;
        _RectOfVirtualWnd.bottom += dy;
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_Resize
//
//----------------------------------------------------------------------------

void CBaseWindow::_Resize(int x, int y, int cx, int cy)
{
    if (_wndHandle != nullptr)
    {
        MoveWindow(_wndHandle, x, y, cx, cy, TRUE);

        // Rounded corners via SetWindowRgn — only on pre-Win11 (Win11 uses DWM native corners)
        LONG style = GetWindowLong(_wndHandle, GWL_STYLE);
        if ((style & WS_POPUP) && !_skipRoundedRegion && cx > 0 && cy > 0)
        {
            UINT dpi = CConfig::GetDpiForHwnd(_wndHandle);
            int radius = MulDiv(_cornerRadiusBase, dpi, USER_DEFAULT_SCREEN_DPI);
            HRGN hRgn = CreateRoundRectRgn(0, 0, cx + 1, cy + 1, radius, radius);
            SetWindowRgn(_wndHandle, hRgn, TRUE);
        }
    }
    else
    {
        _RectOfVirtualWnd.left = x;
        _RectOfVirtualWnd.top = y;
        _RectOfVirtualWnd.right = x + cx;
        _RectOfVirtualWnd.bottom = y + cy;
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_Show
//
//----------------------------------------------------------------------------

void CBaseWindow::_Show(BOOL isShowWnd)
{
    if (_wndHandle != nullptr)
    {
        if (isShowWnd)
        {
			SetWindowPos(_wndHandle,  NULL, 0, 0, 0, 0, 
				SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE | SWP_SHOWWINDOW |SWP_NOZORDER); 
        }
        else
        {
           SetWindowPos(_wndHandle,  NULL, 0, 0, 0, 0, 
				SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE | SWP_HIDEWINDOW |SWP_NOZORDER); 
        }
    }
    else
    {
        _visibleVirtualWnd = isShowWnd;
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_IsWindowVisible
//
//----------------------------------------------------------------------------

BOOL CBaseWindow::_IsWindowVisible()
{
    if (_wndHandle != nullptr)
    {
        return IsWindowVisible(_wndHandle);
    }
    else
    {
        return _visibleVirtualWnd;
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_Enable
//
//----------------------------------------------------------------------------

void CBaseWindow::_Enable(BOOL enableWindowReceiveInput)
{
    if (_wndHandle != nullptr)
    {
        EnableWindow(_wndHandle, enableWindowReceiveInput);
    }
    else
    {
        _enableVirtualWnd = enableWindowReceiveInput;
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_IsEnabled
//
//----------------------------------------------------------------------------

BOOL CBaseWindow::_IsEnabled()
{
    if (_wndHandle != nullptr)
    {
        return IsWindowEnabled(_wndHandle);
    }
    else
    {
        return _enableVirtualWnd;
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_InvalidateRect
//
//----------------------------------------------------------------------------

void CBaseWindow::_InvalidateRect()
{
    if (_wndHandle != nullptr)
    {
        InvalidateRect(_wndHandle, NULL, FALSE);
    }
    else
    {
        CBaseWindow *pobj = _pParentWnd;
        while (pobj != nullptr)
        {
            if (pobj->_wndHandle)
            {
                InvalidateRect(pobj->_wndHandle, &_RectOfVirtualWnd, FALSE);
                break;
            }
            pobj = pobj->_pParentWnd;
        }
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_GetWindowRect
//
//----------------------------------------------------------------------------

BOOL CBaseWindow::_GetWindowRect(_Inout_ LPRECT lpRect)
{
    if (_wndHandle != nullptr)
    {
        return GetWindowRect(_wndHandle, lpRect);
    }
    else
    {
        *lpRect = _RectOfVirtualWnd;
        return TRUE;
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_GetClientRect
//
//----------------------------------------------------------------------------

BOOL CBaseWindow::_GetClientRect(_Inout_ LPRECT lpRect)
{
    if (_wndHandle != nullptr)
    {
        return GetClientRect(_wndHandle, lpRect);
    }
    else
    {
        *lpRect = _RectOfVirtualWnd;
        return TRUE;
    }
}

//+---------------------------------------------------------------------------
//
// _GetWindowExtent
//
//----------------------------------------------------------------------------

HRESULT CBaseWindow::_GetWindowExtent(_In_ const RECT *prcTextExtent, _In_opt_ RECT *prcCandidateExtent, _Inout_ POINT *pptCandidate)
{
	if (prcTextExtent)
		debugPrint(L"CBaseWindow::_GetWindowExtent, prcTextExtent top = %d, bottom = %d, right = %d, left = %d",
			prcTextExtent->top, prcTextExtent->bottom, prcTextExtent->right, prcTextExtent->left);
	else
		debugPrint(L"CBaseWindow::_GetWindowExtent, prcTextExtent is null");
	if (prcCandidateExtent)
		debugPrint(L"CBaseWindow::_GetWindowExtent, prcCandidateExtent top = %d, bottom = %d, right = %d, left = %d",
			prcCandidateExtent->top, prcCandidateExtent->bottom, prcCandidateExtent->right, prcCandidateExtent->left);
	else
		debugPrint(L"CBaseWindow::_GetWindowExtent, prcCandidateExtent is null");

	if (prcTextExtent == nullptr || prcCandidateExtent == nullptr)
		return E_INVALIDARG;
	const RECT rcWorkArea = GetTextWorkArea(*prcTextExtent, prcCandidateExtent->right - prcCandidateExtent->left);
	// Calc candidate window extent
	CalcFitPointAroundTextExtent(prcTextExtent, &rcWorkArea, prcCandidateExtent, pptCandidate);
	
	return S_OK;


}

//+---------------------------------------------------------------------------
//
// CalcFitPointAroundTextExtent
//
//----------------------------------------------------------------------------

// The complete window stays in the work area and does not cover the text line. The window goes below the text, or above it
// if there is no room below. If there is no room at the right of the text, the window moves left only as much as necessary.
// A window that is wider than the work area starts at the left edge, so that the first candidate stays visible.
void CBaseWindow::CalcFitPointAroundTextExtent(_In_ const RECT *prcTextExtent, _In_ const RECT *prcWorkArea, _In_ const RECT *prcWindow, _Out_ POINT *ppt)
{
	if (prcTextExtent == nullptr || prcWorkArea == nullptr || prcWindow == nullptr || ppt == nullptr) return;

	const RECT& text = *prcTextExtent;
	const RECT& work = *prcWorkArea;
	const LONG width = prcWindow->right - prcWindow->left;
	const LONG height = prcWindow->bottom - prcWindow->top;
	const LONG below = text.bottom + SHADOW_SPREAD / 2;
	const LONG above = text.top - SHADOW_SPREAD / 2 - height;

	// A text extent wider than the window is a large area instead of the caret or the composition range, like firefox 32bit.
	LONG x = (text.right - text.left > width) ? text.left : text.right;
	LONG y = below;
	if (below < work.top || below + height > work.bottom)
	{
		if (above >= work.top && above + height <= work.bottom)
			y = above;
		else if (text.right + width <= work.right)
			x = text.right; // No room below or above. The window goes beside the text.
		else if (text.left - width >= work.left)
			x = text.left - width;
	}

	ppt->x = max(work.left, min(x, work.right - width));
	ppt->y = max(work.top, min(y, work.bottom - height));
	debugPrint(L"CBaseWindow::CalcFitPointAroundTextExtent, work = (%d,%d,%d,%d), width = %d, height = %d, x = %d, y = %d",
		work.left, work.top, work.right, work.bottom, width, height, ppt->x, ppt->y);
}

//+---------------------------------------------------------------------------
//
// FitStackAroundText
//
//----------------------------------------------------------------------------

// Fit a stack of notifications. prcStack has the place that the caller wants, and gets a different place only if the stack
// leaves the work area, or covers the text line or the candidate list. The result is true if the place changed.
bool CBaseWindow::FitStackAroundText(_In_ const RECT& text, _In_ const RECT& work, _In_opt_ const RECT *prcList, _Inout_ RECT *prcStack)
{
	const LONG gap = SHADOW_SPREAD / 2;
	const LONG width = prcStack->right - prcStack->left;
	const LONG height = prcStack->bottom - prcStack->top;
	const POINT wanted = { prcStack->left, prcStack->top };
	POINT places[4] = { wanted };
	int count = 1;
	if (prcList)
	{
		const bool listAbove = prcList->top < text.top;
		const LONG x = max(work.left, min(prcList->left, work.right - width));
		places[count++] = { prcList->right + gap, wanted.y };
		places[count++] = { x, listAbove ? prcList->top - gap - height : prcList->bottom + gap };
		places[count++] = { x, listAbove ? text.bottom + gap : text.top - gap - height };
	}
	else
	{
		const RECT size = { 0, 0, width, height };
		CalcFitPointAroundTextExtent(&text, &work, &size, &places[count++]);
	}

	// Some programs give the complete text area as the text line. The second pass does not use the line.
	for (const bool useLine : { true, false })
	{
		for (int i = 0; i < count; ++i)
		{
			const RECT place = { places[i].x, places[i].y, places[i].x + width, places[i].y + height };
			RECT common;
			if (place.left < work.left || place.top < work.top || place.right > work.right || place.bottom > work.bottom) continue;
			if (prcList && IntersectRect(&common, &place, prcList)) continue;
			if (useLine && place.top < text.bottom && place.bottom > text.top &&
				place.left <= text.right && place.right >= text.left) continue; // Beside the text it covers the next characters.
			*prcStack = place;
			return i != 0;
		}
	}
	const LONG x = max(work.left, min(wanted.x, work.right - width));
	const LONG y = max(work.top, min(wanted.y, work.bottom - height));
	*prcStack = { x, y, x + width, y + height };
	return x != wanted.x || y != wanted.y;
}

//+---------------------------------------------------------------------------
//
// TextPoint, GetTextWorkArea
//
//----------------------------------------------------------------------------

// The point that selects the monitor of the text. The right and bottom edges of a RECT are outside the text,
// and can be on the next monitor.
POINT CBaseWindow::TextPoint(_In_ const RECT& text)
{
	return { max(text.left, text.right - 1), max(text.top, text.bottom - 1) };
}

RECT CBaseWindow::GetTextWorkArea(_In_ const RECT& text, _In_ LONG windowWidth)
{
	RECT work = { 0, 0, 0, 0 };
	// A text extent wider than the window is a large area instead of the caret or the composition range, like firefox 32bit.
	GetWorkAreaFromPoint((text.right - text.left > windowWidth) ? POINT{ text.left, text.top } : TextPoint(text), &work);
	return work;
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_NotifyCommand
//
//----------------------------------------------------------------------------

LRESULT CBaseWindow::_NotifyCommand(UINT uMsg, DWORD dwSB, int nPos)
{
    CBaseWindow* pUIWnd = _GetUIWnd();
    if (pUIWnd && pUIWnd->_GetWnd())
    {
        WPARAM wParam = MAKEWPARAM(dwSB, nPos);
        if (pUIWnd->_GetWnd())
        {
            return SendMessage(pUIWnd->_GetWnd(), uMsg, wParam, (LPARAM)0);
        }
    }
    return 0;
}

//+---------------------------------------------------------------------------
//
// _SetCaptureObject
//
//----------------------------------------------------------------------------

void CBaseWindow::_SetCaptureObject(_In_opt_ CBaseWindow *pUIObj)
{
    CBaseWindow* pUIWnd = _GetTopmostUIWnd();
    if (nullptr == pUIWnd)
    {
        return;
    }

    pUIWnd->_pUIObjCapture = pUIObj;
    if (pUIObj != nullptr)
    { 
        SetCapture(pUIWnd->_GetWnd());
    }
    else
    {
        ReleaseCapture();
    }
}

//+---------------------------------------------------------------------------
//
// _SetTimerObject
//
//----------------------------------------------------------------------------

void CBaseWindow::_SetTimerObject(_In_opt_ CBaseWindow *pUIObj, UINT uElapse, _In_opt_ UINT_PTR timerID)
{
    CBaseWindow* pUIWnd = _GetTopmostUIWnd();
    if (nullptr == pUIWnd)
    {
        return;
    }

  
    if (pUIObj != nullptr)
    {
		pUIWnd->_pTimerUIObj = pUIObj;
        SetTimer(pUIWnd->_GetWnd(), timerID, uElapse,  NULL);
    }
    else
    {
		if(timerID == DEFAULT_TIMER_ID) pUIWnd->_pTimerUIObj = nullptr;
        KillTimer(pUIWnd->_GetWnd(), timerID);
    }
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::_WindowProc
//
// CBaseWindow window proc.
//----------------------------------------------------------------------------

/* static */
LRESULT CALLBACK CBaseWindow::_WindowProc(_In_ HWND wndHandle, UINT uMsg, _In_ WPARAM wParam, _In_ LPARAM lParam)
{
	if (uMsg == WM_CREATE && lParam)
	{
		_SetThis(wndHandle, ((CREATESTRUCT*)lParam)->lpCreateParams);
	}

	CBaseWindow* pv = _GetThis(wndHandle);
	if (wndHandle == nullptr || pv == nullptr)
	{
		return DefWindowProc(wndHandle, uMsg, wParam, lParam);
	}

	if (uMsg == WM_TIMER)
	{
		switch (wParam)
		{
		case DEFAULT_TIMER_ID:
			if (pv->_GetTimerObject())
			{
				pv->_GetTimerObject()->_OnTimer();
			}
			break;
		default:
			if (pv->_GetTimerObject())
			{
				pv->_GetTimerObject()->_OnTimerID((UINT_PTR)wParam);
			}
		}
		return 0;
	}
	else if (pv->_pUIWnd != nullptr)
	{
		return pv->_WindowProcCallback(wndHandle, uMsg, wParam, lParam);
	}
	// The owner destroys its shadow. Let Windows answer other messages, including Java's component probe.
	if (uMsg == WM_CLOSE) return 0;
	return DefWindowProc(wndHandle, uMsg, wParam, lParam);
}

//+---------------------------------------------------------------------------
//
// CBaseWindow::GetWorkAreaFromPoint
//
//----------------------------------------------------------------------------

void CBaseWindow::GetWorkAreaFromPoint(_In_ const POINT& ptPoint, _Out_ LPRECT lprcWorkArea)
{
	debugPrint(L"CBaseWindow::GetWorkAreaFromPoint, point = x = %d, y = %d", ptPoint.x, ptPoint.y);

	
    if (lprcWorkArea == nullptr)
    {
        return;
    }

    lprcWorkArea->left = 0;
    lprcWorkArea->top = 0;
    lprcWorkArea->right = 0;
    lprcWorkArea->bottom = 0;

	
    HMONITOR hMonitor = MonitorFromPoint(ptPoint, MONITOR_DEFAULTTONEAREST);
    if (hMonitor)
    {
        MONITORINFO MonitorInfo = {0};

        MonitorInfo.cbSize = sizeof(MONITORINFO);
        if (GetMonitorInfo(hMonitor, &MonitorInfo))
        {
			debugPrint(L"CBaseWindow::GetWorkAreaFromPoint from GetMonitorInfo rcmonitor top = %d, bottom = %d, right = %d, left = %d",
				MonitorInfo.rcMonitor.top, MonitorInfo.rcMonitor.bottom, MonitorInfo.rcMonitor.right, MonitorInfo.rcMonitor.left);
            *lprcWorkArea = MonitorInfo.rcWork;

			if(! (ptPoint.x < lprcWorkArea->right && ptPoint.x > lprcWorkArea->left))  // in store app snapeed view. rcworkarea is the desktop view, but not current app
			{
				if(ptPoint.x > lprcWorkArea->right)
					lprcWorkArea->right = MonitorInfo.rcMonitor.right;
				if(ptPoint.x < lprcWorkArea->left)
					lprcWorkArea->left = MonitorInfo.rcMonitor.left;
			}

			debugPrint(L"CBaseWindow::GetWorkAreaFromPoint from GetMonitorInfo rect top = %d, bottom = %d, right = %d, left = %d",
					lprcWorkArea->top, lprcWorkArea->bottom, lprcWorkArea->right, lprcWorkArea->left);
	
            return;
        }
    }
	

    SystemParametersInfo(SPI_GETWORKAREA, 0, lprcWorkArea, 0);
	debugPrint(L"CBaseWindow::GetWorkAreaFromPoint from SystemParametersInfo rect top = %d, bottom = %d, right = %d, left = %d",
					lprcWorkArea->top, lprcWorkArea->bottom, lprcWorkArea->right, lprcWorkArea->left);
	
    return;
}

BOOL CBaseWindow::_IsTimer()
{
    CBaseWindow* pobj = _GetTopmostUIWnd();
    if (pobj)
    {
        return (pobj->_pTimerUIObj != nullptr);
    }
    return FALSE;
}

BOOL CBaseWindow::_IsCapture()
{
    CBaseWindow* pobj = _GetTopmostUIWnd();
    if (pobj)
    {
        return (pobj->_pUIObjCapture != nullptr);
    }
    return FALSE;
}

CBaseWindow* CBaseWindow::_GetTopmostUIWnd()
{
    CBaseWindow* pobj = this;

    while (pobj->_pParentWnd)
    {
        pobj = pobj->_pParentWnd;
    }

    return pobj->_pUIWnd;
}