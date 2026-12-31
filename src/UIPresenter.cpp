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
//May need to disable when debugging
#define CANCEL_CAND_ON_KILL_FOCUS

#include "Private.h"
#include "UIConstants.h"
#include "CandidateWindow.h"
#include "HorizontalCandidateWindow.h"
#include "ShadowWindow.h"
#include "UIPresenter.h"
#include "CompositionProcessorEngine.h"
#include "BaseStructure.h"
#include <memory>
#include <wrl/client.h>
#include <imm.h>
#pragma comment(lib, "imm32.lib")
#include "CaretPositionLog.h"

#ifdef DIME_CARET_LOG
#define CARET_LOG_SOURCE(source) (_caretLogSource = (source))
#define CARET_LOG(window, source, used, saved) _LogPlacement(window, source, used, saved)
#define CARET_LOG_NOTIFY_SOURCE(source) (logSource = (source))
#else
#define CARET_LOG_SOURCE(source) ((void)0)
#define CARET_LOG(window, source, used, saved) ((void)0)
#define CARET_LOG_NOTIFY_SOURCE(source) ((void)0)
#endif

//////////////////////////////////////////////////////////////////////
//
// UIPresenter class
//
//////////////////////////////////////////////////////////////////////+---------------------------------------------------------------------------
//
// ctor
//
//----------------------------------------------------------------------------

CUIPresenter::CUIPresenter(_In_ CDIME *pTextService, CCompositionProcessorEngine *pCompositionProcessorEngine)
    : CTfTextLayoutSink(pTextService), _pCandidateWnd(nullptr), _Category(KEYSTROKE_CATEGORY::CATEGORY_NONE), _pIndexRange(nullptr)
{
    debugPrint(L"CUIPresenter::CUIPresenter() constructor");
    _pTextService = pTextService;
    if (_pTextService)
        _pTextService->AddRef();

    if (pCompositionProcessorEngine)
        _pIndexRange = pCompositionProcessorEngine->GetCandidateListIndexRange();

    _parentWndHandle = nullptr;
    _updatedFlags = 0;
    _uiElementId = (DWORD)-1;
    _isShowMode = TRUE;

    // Initialize locations off-screen
    _candLocation = { UI::DEFAULT_WINDOW_X, UI::DEFAULT_WINDOW_Y };
    _notifyLocation = { UI::DEFAULT_WINDOW_X, UI::DEFAULT_WINDOW_Y };
    _rectCompRange = { UI::DEFAULT_WINDOW_X, UI::DEFAULT_WINDOW_Y, UI::DEFAULT_WINDOW_X, UI::DEFAULT_WINDOW_Y };
    _inFocus = FALSE;
}

//+---------------------------------------------------------------------------
//
// dtor
//
//----------------------------------------------------------------------------

CUIPresenter::~CUIPresenter()
{
    debugPrint(L"CUIPresenter::~CUIPresenter() destructor");
    Shutdown();
}

void CUIPresenter::Shutdown()
{
    if (_shutdown)
        return;
    _shutdown = true;
    _EndCandidateList();
    DisposeNotifyWindow();
    _pIndexRange = nullptr;
    if (_pTextService)
    {
        _pTextService->Release();
        _pTextService = nullptr;
    }
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::IUnknown::QueryInterface
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::QueryInterface(REFIID riid, _Outptr_ void **ppvObj)
{
    if (CTfTextLayoutSink::QueryInterface(riid, ppvObj) == S_OK)
    {
        return S_OK;
    }

    if (ppvObj == nullptr)
    {
        return E_INVALIDARG;
    }

    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_ITfUIElement) ||
        IsEqualIID(riid, IID_ITfCandidateListUIElement))
    {
        *ppvObj = (ITfCandidateListUIElement*)this;
    }
    else if (IsEqualIID(riid, IID_IUnknown) || 
        IsEqualIID(riid, IID_ITfCandidateListUIElementBehavior)) 
    {
        *ppvObj = (ITfCandidateListUIElementBehavior*)this;
    }
    else if (IsEqualIID(riid, __uuidof(ITfIntegratableCandidateListUIElement))) 
    {
        *ppvObj = (ITfIntegratableCandidateListUIElement*)this;
    }

    if (*ppvObj)
    {
        AddRef();
        return S_OK;
    }

    return E_NOINTERFACE;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::IUnknown::AddRef
//
//----------------------------------------------------------------------------

STDAPI_(ULONG) CUIPresenter::AddRef()
{
    return CTfTextLayoutSink::AddRef();
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::IUnknown::Release
//
//----------------------------------------------------------------------------

STDAPI_(ULONG) CUIPresenter::Release()
{
    return CTfTextLayoutSink::Release();
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::ITfUIElement::GetDescription
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::GetDescription(BSTR *pbstr)
{
    if (pbstr)
    {
        *pbstr = SysAllocString(L"Cand");
    }
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::ITfUIElement::GetGUID
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::GetGUID(GUID *pguid)
{
    *pguid = Global::DIMEGuidCandUIElement;
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfDIMEUIElement::ITfUIElement::Show
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::Show(BOOL showWindow)
{
	debugPrint(L"CUIPresenter::Show(), showWindow=%d", showWindow);
    if (showWindow)
    {
        ToShowUIWindows();
    }
    else
    {
        ToHideUIWindows();
    }
    return S_OK;
}

HRESULT CUIPresenter::ToShowUIWindows()
{
	debugPrint(L"CUIPresenter::ToShowUIWindows()");
    _MoveUIWindowsToTextExt();
    if (_pCandidateWnd && !_candidateHiddenByLayout) _pCandidateWnd->_Show(TRUE);
	// Re-show any compositional-hint slot that was created but is currently hidden.
	// Mode-state slot (NOTIFY_CHN_ENG) is excluded — its visibility is driven by
	// its own delay-/auto-hide timers, not by candidate-window UI cycling.
	for (size_t i = 0; i < _pNotifyWnds.size(); ++i)
	{
		if (i == (size_t)NOTIFY_TYPE::NOTIFY_CHN_ENG) continue;
		if (_pNotifyWnds[i]) _pNotifyWnds[i]->_Show(TRUE);
	}


    return S_OK;
}

HRESULT CUIPresenter::ToHideUIWindows()
{
    CKeepAlive keepAlive(this);
    _candidateHiddenByLayout = false;
	debugPrint(L"CUIPresenter::ToHideUIWindows()");
	if (_pCandidateWnd)	_pCandidateWnd->_Show(FALSE);
	ClearNotify();

    _updatedFlags = TF_CLUIE_SELECTION | TF_CLUIE_CURRENTPAGE;
    _UpdateUIElement();

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::ITfUIElement::IsShown
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::IsShown(BOOL *pIsShow)
{
	if(_pCandidateWnd)
		*pIsShow = _pCandidateWnd->_IsWindowVisible();
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::GetUpdatedFlags
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::GetUpdatedFlags(DWORD *pdwFlags)
{
	debugPrint(L"CUIPresenter::GetUpdatedFlags(), _updatedFlags = %x", _updatedFlags);
    *pdwFlags = _updatedFlags;
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::GetDocumentMgr
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::GetDocumentMgr(ITfDocumentMgr **ppdim)
{
	debugPrint(L"CUIPresenter::GetDocumentMgr()");
    *ppdim = nullptr;

    return E_NOTIMPL;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::GetCount
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::GetCount(UINT *pCandidateCount)
{
    if (_pCandidateWnd)
    {
        *pCandidateCount = _pCandidateWnd->_GetCount();
    }
    else
    {
        *pCandidateCount = 0;
    }
	debugPrint(L"CUIPresenter::GetCount(), *pCandidateCount = %d", *pCandidateCount);
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::GetSelection
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::GetSelection(UINT *pSelectedCandidateIndex)
{
    if (_pCandidateWnd)
    {
		INT selection = _pCandidateWnd->_GetSelection();
		if(selection >= 0 )
			*pSelectedCandidateIndex = selection;
		else 
			*pSelectedCandidateIndex = 0;
    }
    else
    {
        *pSelectedCandidateIndex = 0;
    }
	debugPrint(L"CUIPresenter::GetSelection(), *pSelectedCandidateIndex = %d", *pSelectedCandidateIndex);
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::GetString
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::GetString(UINT uIndex, BSTR *pbstr)
{
    if (_pCandidateWnd == nullptr || (uIndex > _pCandidateWnd->_GetCount()))
    {
        return E_FAIL;
    }

    DWORD candidateLen = 0;
    const WCHAR* pCandidateString = nullptr;

    candidateLen = _pCandidateWnd->_GetCandidateString(uIndex, &pCandidateString);

    *pbstr = (candidateLen == 0) ? nullptr : SysAllocStringLen(pCandidateString, candidateLen);
	//debugPrint(L"CUIPresenter::GetString(), uIndex = %d, pbstr = %s", uIndex, pbstr);  
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::GetPageIndex
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::GetPageIndex(UINT *pIndex, UINT uSize, UINT *puPageCnt)
{
	debugPrint(L"CUIPresenter::GetPageIndex()");
    if (_pCandidateWnd == nullptr)
    {
        if (pIndex)
        {
            *pIndex = 0;
        }
        *puPageCnt = 0;
        return S_OK;
    }
	
    return _pCandidateWnd->_GetPageIndex(pIndex, uSize, puPageCnt);
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::SetPageIndex
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::SetPageIndex(UINT *pIndex, UINT uPageCnt)
{
    // 修正：原本 debugPrint 的引數先解參考 *pIndex，而 _pCandidateWnd 的 null 檢查寫在之後。
    // debugPrint 只在 DiagnosticLogging 版（定義 DEBUG_PRINT）才會編譯進去，
    // 這是「檢查寫在使用之後」的同類地雷（與 GetCurrentPage 当機同一模式）。
    if (_pCandidateWnd == nullptr)
    {
        return E_FAIL;
    }
    if (pIndex != nullptr)
    {
        debugPrint(L"CUIPresenter::SetPageIndex(), index = %d, page count = %d", *pIndex, uPageCnt);
    }
    return _pCandidateWnd->_SetPageIndex(pIndex, uPageCnt);
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElement::GetCurrentPage
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::GetCurrentPage(UINT *puPage)
{
    // 修正：原本 debugPrint 的引數裡直接呼叫 _pCandidateWnd->_GetCurrentPage()，
    // 等於在 null 檢查「之前」就解參考 _pCandidateWnd。
    // 只在使用者開除錯日誌（/p:DiagnosticLogging=true，會定義 DEBUG_PRINT）時才會炸：
    // 《魔獸世界》內 CUIPresenter::BeginUIElement() 會同步回呼本函式，而那時候
    // MakeCandidateWindow() 還沒跑，_pCandidateWnd 仍是 nullptr
    // → ACCESS_VIOLATION（讀取 0x0000000000000088）。兩份崩潰報告（pid 3968／6392）
    // 都是同一個位置（DIME.dll RVA 0x61760）。
    if (_pCandidateWnd == nullptr)
    {
        debugPrint(L"CUIPresenter::GetCurrentPage(), _pCandidateWnd = nullptr");
        if (puPage != nullptr)
        {
            *puPage = 0;
        }
        return S_OK;
    }
    HRESULT hr = _pCandidateWnd->_GetCurrentPage(puPage);
    debugPrint(L"CUIPresenter::GetCurrentPage(), hresult = %d", hr);
    return hr;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElementBehavior::SetSelection
// It is related of the mouse clicking behavior upon the suggestion window
//----------------------------------------------------------------------------

STDAPI CUIPresenter::SetSelection(UINT nIndex)
{
	debugPrint(L"CUIPresenter::SetSelection(), nIndex =%d", nIndex);
    if (_pCandidateWnd)
    {
        _pCandidateWnd->_SetSelection(nIndex);
    }

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElementBehavior::Finalize
// It is related of the mouse clicking behavior upon the suggestion window
//----------------------------------------------------------------------------

STDAPI CUIPresenter::Finalize(void)
{
	debugPrint(L"CUIPresenter::Finalize()");
    _CandidateChangeNotification(CANDWND_ACTION::CAND_ITEM_SELECT);
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElementBehavior::Abort
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::Abort(void)
{
	debugPrint(L"CUIPresenter::Abort()");
    return E_NOTIMPL;
}

//+---------------------------------------------------------------------------
//
// ITfCandidateListUIElementBehavior::SetIntegrationStyle
// To show candidateNumbers on the suggestion window
//----------------------------------------------------------------------------

STDAPI CUIPresenter::SetIntegrationStyle(GUID guidIntegrationStyle)
{
	debugPrint(L"CUIPresenter::SetIntegrationStyle() ok? = %d", (guidIntegrationStyle == GUID_INTEGRATIONSTYLE_SEARCHBOX));
    return (guidIntegrationStyle == GUID_INTEGRATIONSTYLE_SEARCHBOX) ? S_OK : E_NOTIMPL;
}

//+---------------------------------------------------------------------------
//
// ITfIntegratableCandidateListUIElement::GetSelectionStyle
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::GetSelectionStyle(_Out_ TfIntegratableCandidateListSelectionStyle *ptfSelectionStyle)
{
	debugPrint(L"CUIPresenter::GetSelectionStyle()");
    *ptfSelectionStyle = STYLE_ACTIVE_SELECTION;
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfIntegratableCandidateListUIElement::OnKeyDown
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::OnKeyDown(_In_ WPARAM wParam, _In_ LPARAM lParam, _Out_ BOOL *pIsEaten)
{
	debugPrint(L"CUIPresenter::OnKeyDown()");
    wParam;
    lParam;

    *pIsEaten = TRUE;
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfIntegratableCandidateListUIElement::ShowCandidateNumbers
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::ShowCandidateNumbers(_Out_ BOOL *pIsShow)
{
	debugPrint(L"CUIPresenter::ShowCandidateNumbers()");
    *pIsShow = TRUE;
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfIntegratableCandidateListUIElement::FinalizeExactCompositionString
//
//----------------------------------------------------------------------------

STDAPI CUIPresenter::FinalizeExactCompositionString()
{
	debugPrint(L"CUIPresenter::FinalizeExactCompositionString()");
    return E_NOTIMPL;
}


static bool IsWorksheetWindow(HWND window, const WCHAR* expected)
{
    WCHAR name[32] = {};
    return window && GetClassNameW(window, name, ARRAYSIZE(name)) && wcscmp(name, expected) == 0;
}

static bool ReadGridSelection(HWND window, RECT& selection)
{
    GUITHREADINFO info = {};
    info.cbSize = sizeof(info);
    if (!GetGUIThreadInfo(GetCurrentThreadId(), &info) ||
        info.hwndFocus != window || info.hwndCaret != window || IsRectEmpty(&info.rcCaret))
        return false;

    selection = info.rcCaret;
    SetLastError(ERROR_SUCCESS);
    return MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&selection), 2) ||
        GetLastError() == ERROR_SUCCESS;
}

void CUIPresenter::WorksheetAnchor::Capture()
{
    HWND focus = GetFocus();
    RECT bounds = {};
    if (IsWorksheetWindow(focus, L"EXCEL7") && ReadGridSelection(focus, cell) &&
        GetWindowRect(focus, &bounds) && cell.top >= bounds.top && cell.bottom <= bounds.bottom)
    {
        grid = focus;
        gridTop = bounds.top;
    }
}

bool CUIPresenter::WorksheetAnchor::MatchesFocus() const
{
    HWND focus = GetFocus();
    if (focus == grid)
    {
        RECT current = {};
        return ReadGridSelection(grid, current) && EqualRect(&current, &cell);
    }
    return IsWorksheetWindow(focus, L"EXCEL6") &&
        GetAncestor(focus, GA_ROOT) == GetAncestor(grid, GA_ROOT);
}

RECT CUIPresenter::WorksheetAnchor::Resolve(const RECT& text)
{
    if (IsRectEmpty(&cell))
        return text;

    // The formula bar is above the worksheet. Its width can miss either edge column.
    if (IsRectEmpty(&editor) && text.bottom <= gridTop && text.right > text.left)
        return cell;

    // Ignore the cell border inset while the editor reports the same range.
    if (IsRectEmpty(&editor) && text.right > text.left && text.left >= cell.left &&
        text.top >= cell.top && text.right <= cell.right && text.bottom <= cell.bottom &&
        cell.right - text.right <= GetSystemMetrics(SM_CXEDGE) &&
        cell.bottom - text.bottom <= GetSystemMetrics(SM_CYEDGE))
        editor = text;

    if (!IsRectEmpty(&editor) && EqualRect(&text, &editor))
        return cell;

    *this = {};
    return text;
}

// A text rectangle has a height and ordered edges. Its width can be zero.
// An empty rectangle and a point are not positions, also when they are not at 0,0.
static bool HasTextPosition(const RECT& rect)
{
    return rect.bottom > rect.top && rect.right >= rect.left;
}

//+---------------------------------------------------------------------------
//
// _StartCandidateList
//
//----------------------------------------------------------------------------

HRESULT CUIPresenter::_StartCandidateList(TfClientId tfClientId, _In_ ITfDocumentMgr *pDocumentMgr, _In_ ITfContext *pContextDocument, TfEditCookie ec, _In_opt_ ITfRange *pRangeComposition, UINT wndWidth)
{
	debugPrint(L"\nCUIPresenter::_StartCandidateList()");
    CKeepAlive keepAlive(this);
	pDocumentMgr;tfClientId;
    HRESULT hr = E_FAIL;
	CStringRange notify;
	RECT rcTextExt = { 0,0,0,0 };

    _worksheet = {};
    if (pRangeComposition && !_pCandidateWnd)
        _worksheet.Capture();

    if (FAILED(_StartLayout(pContextDocument, pRangeComposition)))
    {
        goto Exit;
    }

    BeginUIElement();


    if (_pCandidateWnd)
    {
        // Candidate window already exists (e.g. reusing for phrase candidates after
        // commit — _ClearCandidateList + _SetCandidateText repopulated it). Skip
        // creation; MakeCandidateWindow returns E_FAIL when _pCandidateWnd != nullptr,
        // which would tear down the just-populated window via the Exit branch.
        // (Regression from f898dd6 that reverted a97d654's guard. See debug log
        //  pattern: phrase list shows briefly then _EndCandidateList fires with
        //  _StartCandidateList returning E_FAIL.)
        hr = S_OK;
    }
    else
    {
        hr = MakeCandidateWindow(pContextDocument, wndWidth);
        if (FAILED(hr))
        {
            goto Exit;
        }
    }

	Show(_isShowMode);


    // Only this edit session owns ec. Later updates request their own read access.
    if (pRangeComposition && _GetTextExt(ec, &rcTextExt) == S_OK && HasTextPosition(rcTextExt))
        _LayoutChangeNotification(&rcTextExt);
    else
        _PlaceWithoutTextExtent();

Exit:
    if (FAILED(hr))
    {
        _EndCandidateList();
    }
	debugPrint(L"CUIPresenter::_StartCandidateList(), hresult = %d\n", hr);
    return hr;
}

//+---------------------------------------------------------------------------
//
// _EndCandidateList
//
//----------------------------------------------------------------------------

void CUIPresenter::_EndCandidateList()
{
	debugPrint(L"CUIPresenter::_EndCandidateList()");
    if (_endingCandidates)
        return;
    CKeepAlive keepAlive(this);
    _endingCandidates = true;
    _worksheet = {};
    EndUIElement();
	_ClearCandidateList();
	//ClearNotify(); //should not clear notify to preserve array special code notify
	_UpdateUIElement();

    DisposeCandidateWindow();

    _EndLayout();
    _endingCandidates = false;
}

//+---------------------------------------------------------------------------
//
// _SetText
//
//----------------------------------------------------------------------------

void CUIPresenter::_SetCandidateText(_In_ CDIMEArray<CCandidateListItem> *pCandidateList,_In_ CCandidateRange* pIndexRange, BOOL isAddFindKeyCode, UINT candWidth, bool isPhraseMode)
{
	debugPrint(L"CUIPresenter::_SetCandidateText() candWidth = %d", candWidth);
	CConfig::ApplyIMEColorSet(this, isPhraseMode);

#ifdef DEBUG_PRINT
	// 守衛：除錯迴圈會解參考 pCandidateList（正式版因 DEBUG_PRINT 未定義而不執行）。
	if (pCandidateList != nullptr)
	{
		for (UINT i = 0; i < pCandidateList->Count(); i++)
		{
			debugPrint(L"Candidate item index=%d", i);
		}
	}
#endif

    AddCandidateToUI(pCandidateList, isAddFindKeyCode);

	_pIndexRange = pIndexRange;

	
    SetPageIndexWithScrollInfo(pCandidateList);

	if(_pCandidateWnd)
		_pCandidateWnd->_SetCandStringLength(candWidth);

	Show(_isShowMode);
    if (_isShowMode && _pCandidateWnd)
    {
		_pCandidateWnd->_InvalidateRect();
    }
    else
    {
        _updatedFlags = TF_CLUIE_COUNT       |
            TF_CLUIE_SELECTION   |
            TF_CLUIE_STRING      |
            TF_CLUIE_PAGEINDEX   |
            TF_CLUIE_CURRENTPAGE;
        _UpdateUIElement();
    }
}

void CUIPresenter::AddCandidateToUI(_In_ CDIMEArray<CCandidateListItem> *pCandidateList, BOOL isAddFindKeyCode)
{

	debugPrint(L"UIPresenter:AddCandidateToUI()");
	if(pCandidateList == nullptr || _pCandidateWnd == nullptr) return;
    for (UINT index = 0; index < pCandidateList->Count(); index++)
    {
		_pCandidateWnd->_AddString(pCandidateList->GetAt(index), isAddFindKeyCode);
    }

}

void CUIPresenter::SetPageIndexWithScrollInfo(_In_ CDIMEArray<CCandidateListItem> *pCandidateList)
{
    if (!_pCandidateWnd)
        return;

    _pCandidateWnd->_SetCandIndexRange(_pIndexRange);
    const UINT candCntInPage = _pIndexRange ? _pIndexRange->Count() : 0;
    if (!candCntInPage || !pCandidateList || !pCandidateList->Count())
    {
        _pCandidateWnd->_SetPageIndex(nullptr, 0);
        _pCandidateWnd->_SetScrollInfo(0, 0);
        return;
    }
    const UINT bufferSize = 1 + (pCandidateList->Count() - 1) / candCntInPage;
    std::vector<UINT> pageIndex(bufferSize);

    for (UINT i = 0; i < bufferSize; i++)
    {
        pageIndex[i] = i * candCntInPage;
    }

    _pCandidateWnd->_SetPageIndex(pageIndex.data(), bufferSize);
    _pCandidateWnd->_SetScrollInfo(pCandidateList->Count(), candCntInPage);
}

//+---------------------------------------------------------------------------
//
// _ClearList
//
//----------------------------------------------------------------------------

void CUIPresenter::_ClearCandidateList()
{
	if(_pCandidateWnd)
	{
		_pCandidateWnd->_ClearList();
		_pCandidateWnd->_InvalidateRect();
	}
}

//+---------------------------------------------------------------------------
//
// _SetTextColor
// _SetFillColor
//
//----------------------------------------------------------------------------
void CUIPresenter::_SetNotifyTextColor(COLORREF crColor, COLORREF crBkColor)
{
	for (auto& w : _pNotifyWnds)
	{
		if (!w) continue;
		w->_SetTextColor(crColor, crBkColor);
		w->_SetFillColor(crBkColor);
		w->_InvalidateRect();
	}
}


void CUIPresenter::_SetCandidateNumberColor(COLORREF crColor, COLORREF crBkColor)
{
	if(_pCandidateWnd)
		_pCandidateWnd->_SetNumberColor(crColor, crBkColor);
}


void CUIPresenter::_SetCandidateTextColor(COLORREF crColor, COLORREF crBkColor)
{
	if(_pCandidateWnd)
		_pCandidateWnd->_SetTextColor(crColor, crBkColor);
}

void CUIPresenter::_SetCandidateSelectedTextColor(COLORREF crColor, COLORREF crBkColor)
{
	if(_pCandidateWnd)
		_pCandidateWnd->_SetSelectedTextColor(crColor, crBkColor);
}


void CUIPresenter::_SetCandidateFillColor(COLORREF fiColor)
{
	if(_pCandidateWnd)
		_pCandidateWnd->_SetFillColor(fiColor);
}


// +-------------------------------------------------------------------------- -
//
// _GetSelectedCandidateKeyCode
//
//----------------------------------------------------------------------------

DWORD_PTR CUIPresenter::_GetSelectedCandidateKeyCode(_Inout_ const WCHAR **ppwchCandidateString)
{
	if (_pCandidateWnd)
		return _pCandidateWnd->_GetSelectedCandidateKeyCode(ppwchCandidateString);
	else
		return 0;
}


//+---------------------------------------------------------------------------
//
// _GetSelectedCandidateString
//
//----------------------------------------------------------------------------

DWORD_PTR CUIPresenter::_GetSelectedCandidateString(_Inout_ const WCHAR **ppwchCandidateString)
{
	if(_pCandidateWnd)
		return _pCandidateWnd->_GetSelectedCandidateString(ppwchCandidateString);
	else
		return 0;
}

//+---------------------------------------------------------------------------
//
// _MoveSelection
//
//----------------------------------------------------------------------------

BOOL CUIPresenter::_MoveCandidateSelection(_In_ int offSet)
{
	if(_pCandidateWnd == nullptr) return FALSE;
    BOOL ret = _pCandidateWnd->_MoveSelection(offSet, TRUE);
    if (ret)
    {
        if (_isShowMode)
        {
            _pCandidateWnd->_InvalidateRect();
        }
        else
        {
            _updatedFlags = TF_CLUIE_SELECTION;
            _UpdateUIElement();
        }
    }
    return ret;
}

//+---------------------------------------------------------------------------
//
// _SetCandidateSelection
//
//----------------------------------------------------------------------------

BOOL CUIPresenter::_SetCandidateSelection(_In_ int selectedIndex, _In_opt_ BOOL isNotify, bool preselected, bool userNavigation)
{
	debugPrint(L"CUIPresenter::_SetCandidateSelection(), selectedIndex = %d, isNotify = %d", selectedIndex, isNotify);
	if(_pCandidateWnd == nullptr) return FALSE;
    BOOL ret = _pCandidateWnd->_SetSelection(selectedIndex, isNotify, preselected, userNavigation);
    if (ret)
    {
        if (_isShowMode)
        {
            _pCandidateWnd->_InvalidateRect();
        }
        else
        {
            _updatedFlags = TF_CLUIE_SELECTION |
                TF_CLUIE_CURRENTPAGE;
            _UpdateUIElement();
        }
    }
    return ret;
}
//+---------------------------------------------------------------------------
//
// _GetCandidateSelection
//
//----------------------------------------------------------------------------
INT CUIPresenter::_GetCandidateSelection()
{	
	if (_pCandidateWnd)
		return _pCandidateWnd->_GetSelection();
	else
		return -1;
}

//+---------------------------------------------------------------------------
//
// _MovePage
//
//----------------------------------------------------------------------------

BOOL CUIPresenter::_MoveCandidatePage(_In_ int offSet)
{
	debugPrint(L"CUIPresenter::_MoveCandidatePage(), offSet = %d", offSet);
	if(_pCandidateWnd == nullptr) return FALSE;
    BOOL ret = _pCandidateWnd->_MovePage(offSet, TRUE);
    if (ret)
    {
        if (_isShowMode)
        {
            _pCandidateWnd->_InvalidateRect();
        }
        else
        {
            _updatedFlags = TF_CLUIE_SELECTION |
                TF_CLUIE_CURRENTPAGE;
            _UpdateUIElement();
        }
    }
    return ret;
}

//+---------------------------------------------------------------------------
//
// _MoveWindowToTextExt
//
//----------------------------------------------------------------------------

void CUIPresenter::_MoveUIWindowsToTextExt()
{
    if (_HasCompositionRange())
        _RequestLayout();
    else if (_rectCompRange.bottom > _rectCompRange.top)
    {
        CARET_LOG_SOURCE(L"saved");
        _MoveToTextRect(&_rectCompRange); // Phrase candidates after commit.
    }

	
	
}
//+---------------------------------------------------------------------------
//
// _LayoutChangeNotification
//
//----------------------------------------------------------------------------

VOID CUIPresenter::_LayoutChangeNotification(_In_ RECT *lpRect)
{
    if (!lpRect) return;

    // TSF returns four zeros for text outside the view. Keep the last valid position.
    // A store that never gave a position cannot say that the text left the view.
    if (!HasTextPosition(*lpRect))
    {
        if (!HasTextPosition(_rectCompRange))
        {
            // A program can give its position after the first key. Java gives it to IMM,
            // and TSF then returns it as a rectangle without height.
            _PlaceWithoutTextExtent();
            return;
        }
        if (!lpRect->top && !lpRect->bottom && !lpRect->left && !lpRect->right &&
            _pCandidateWnd && _pCandidateWnd->_IsWindowVisible())
        {
            _candidateHiddenByLayout = true;
            _pCandidateWnd->_Show(FALSE);
        }
        CARET_LOG(L"candidate", L"tsf-rejected", lpRect, &_rectCompRange);
        return;
    }
    _MoveToTextRect(lpRect);
    if (_candidateHiddenByLayout && _pCandidateWnd)
    {
        _candidateHiddenByLayout = false;
        _pCandidateWnd->_Show(TRUE);
    }
}
//+---------------------------------------------------------------------------
//
// _ReadTextPositionSources
//
// Read the screen rectangles that can locate the text when TSF cannot.
// An empty rectangle means that the source has nothing.
//----------------------------------------------------------------------------

void CUIPresenter::_ReadTextPositionSources(_In_opt_ ITfContext* pContext, _Out_ RECT& caret, _Out_ RECT& imm, _Out_ RECT& window)
{
    SetRectEmpty(&caret);
    SetRectEmpty(&imm);
    SetRectEmpty(&window);

    HWND focus = GetFocus();
    Microsoft::WRL::ComPtr<ITfContextView> view;
    if (!focus && pContext && SUCCEEDED(pContext->GetActiveView(&view)) && view)
        view->GetWnd(&focus);
    if (!focus)
        focus = GetForegroundWindow();
    const LONG line = MulDiv(16, CConfig::GetDpiForHwnd(focus), 96);
    const HWND root = focus ? GetAncestor(focus, GA_ROOT) : nullptr;

    // The system caret of this thread.
    GUITHREADINFO info = {};
    info.cbSize = sizeof(info);
    if (GetGUIThreadInfo(GetCurrentThreadId(), &info) && info.hwndCaret &&
        info.rcCaret.bottom > info.rcCaret.top)
    {
        caret = info.rcCaret;
        MapWindowPoints(info.hwndCaret, nullptr, reinterpret_cast<POINT*>(&caret), 2);
    }

    // The position that the program gave to IMM. Java sets it at the bottom of the text.
    HIMC himc = focus ? ImmGetContext(focus) : nullptr;
    if (himc)
    {
        CANDIDATEFORM candidate = {};
        COMPOSITIONFORM composition = {};
        POINT point = {};
        LONG above = 0; // Height of the text above the point.
        bool found = false;
        // Java sets the candidate position with CFS_POINT.
        if (ImmGetCandidateWindow(himc, 0, &candidate) &&
            (candidate.dwStyle == CFS_CANDIDATEPOS || candidate.dwStyle == CFS_EXCLUDE ||
             candidate.dwStyle == CFS_POINT))
        {
            point = candidate.ptCurrentPos;
            above = line;
            found = true;
        }
        else if (ImmGetCompositionWindow(himc, &composition) &&
            (composition.dwStyle & (CFS_POINT | CFS_FORCE_POSITION | CFS_RECT)))
        {
            point = composition.ptCurrentPos;
            found = true;
        }
        ImmReleaseContext(focus, himc);

        RECT bounds = {};
        if (found && ClientToScreen(focus, &point) && GetWindowRect(root, &bounds))
        {
            InflateRect(&bounds, line, line);
            // A text position is inside the window of its program.
            if (PtInRect(&bounds, point))
                SetRect(&imm, point.x, point.y - above, point.x, point.y - above + line);
        }
    }

    // The client area of the focused window. Java gives the focus to a window of one pixel.
    RECT client = {};
    HWND area = focus;
    if (area && GetClientRect(area, &client) && client.bottom - client.top < 3 * line)
        area = root;
    if (area && GetClientRect(area, &client) && !IsRectEmpty(&client))
    {
        window = client;
        MapWindowPoints(area, nullptr, reinterpret_cast<POINT*>(&window), 2);
    }
    else
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &window, 0);
}

//+---------------------------------------------------------------------------
//
// _PlaceWithoutTextExtent
//
// TSF gave no text position. Use the last position in this document, the system caret,
// the IMM position, or a place at the bottom left of the focused window, in this order.
//----------------------------------------------------------------------------

void CUIPresenter::_PlaceWithoutTextExtent()
{
    if (!_pCandidateWnd)
        return;
    if (HasTextPosition(_rectCompRange)) // ResetCompRange clears it for another document.
    {
        CARET_LOG_SOURCE(L"saved");
        _MoveToTextRect(&_rectCompRange);
        return;
    }

    RECT caret = {}, imm = {}, window = {};
    _ReadTextPositionSources(_GetContextDocument(), caret, imm, window);
    RECT estimate = HasTextPosition(caret) ? caret : imm;
    CARET_LOG_SOURCE(HasTextPosition(caret) ? L"system-caret" : L"imm");
    if (!HasTextPosition(estimate))
    {
        CARET_LOG_SOURCE(L"window-bottom-left");
        if (IsRectEmpty(&window))
        {
            CARET_LOG(L"candidate", L"none", nullptr, &_rectCompRange);
            CARET_LOG_SOURCE(L"tsf");
            return;
        }
        RECT size = {};
        _pCandidateWnd->_GetClientRect(&size);
        const LONG line = MulDiv(16, CConfig::GetDpiForHwnd(GetFocus()), 96);
        const LONG height = max(size.bottom - size.top, 3 * line);
        estimate.left = estimate.right = window.left + line;
        estimate.bottom = max(window.top + line, window.bottom - height - SHADOW_SPREAD);
        estimate.top = estimate.bottom - line;
    }

    // An estimate is not a text position. Do not save it.
    const RECT saved = _rectCompRange;
    _MoveToTextRect(&estimate);
    _rectCompRange = saved;
}

VOID CUIPresenter::_MoveToTextRect(_In_ RECT *lpRect)
{
	// 修正：null 檢查必須寫在 debugPrint 之前——debugPrint 的引數會先解參考 lpRect，
	// 而只有 DiagnosticLogging 版才會編譯進去（同 GetCurrentPage 的当機模式）。
	if (lpRect == nullptr || !HasTextPosition(*lpRect)) return;
	debugPrint(L"CUIPresenter::_MoveToTextRect(), top = %d, bottom = %d, right = %d, left = %d", lpRect->top, lpRect->bottom, lpRect->right, lpRect->left);

	RECT compRect = * lpRect;
#ifdef DIME_CARET_LOG
	const RECT logUsed = *lpRect;
	const RECT logSaved = _rectCompRange;
#endif
    RECT candRect = {0, 0, 0, 0};
	RECT notifyRect = {0, 0, 0, 0};
    POINT candPt = {0, 0};
	POINT notifyPt = {0, 0};

	ITfContext *pContext =  _GetContextDocument();
	Microsoft::WRL::ComPtr<ITfContextView> pView;
    HWND parentWndHandle = nullptr;
	POINT caretPt = { 0, 0 };
	
	if (pContext && SUCCEEDED(pContext->GetActiveView(&pView)) && pView)
	{
		debugPrint(L"parentWndHandle got from pContext");
		pView->GetWnd(&parentWndHandle);
	}
	else
	{
		parentWndHandle = GetForegroundWindow();
	}
		
	if (parentWndHandle)
	{
		GetCaretPos(&caretPt);
		ClientToScreen(parentWndHandle, &caretPt);
		debugPrint(L"current caret position from GetCaretPos, x = %d, y = %d", caretPt.x, caretPt.y);
		// Recreate font for fitting current monitor resolution and font size
		if (Global::isWindows8) CConfig::SetDefaultTextFont(parentWndHandle);

	}
	if (_pCandidateWnd && lpRect)
	{

		_pCandidateWnd->_GetClientRect(&candRect);
		if (((compRect.right - compRect.left) > (candRect.right - candRect.left)) && caretPt.x < compRect.right && caretPt.x >= compRect.left)
			compRect.left = caretPt.x;

        // Keep the temporary cell position out of the TSF range cache.
        if (_worksheet.grid && !_worksheet.MatchesFocus())
            _worksheet = {};
        const RECT placement = _worksheet.grid ? _worksheet.Resolve(compRect) : compRect;
        _pCandidateWnd->_SetGridAnchor(placement);
        _pCandidateWnd->_GetWindowExtent(&placement, &candRect, &candPt);
		_pCandidateWnd->_Move(candPt.x, candPt.y);
		_candLocation.x = candPt.x;
		_candLocation.y = candPt.y;
		debugPrint(L"move cand to x = %d, y = %d", candPt.x, candPt.y);
	}
	// Find the slot to use as the "anchor" for max-width calc and stack-vs-candidate
	// positioning. Use the first visible slot (index order) — typically slot 0
	// (CHN_ENG) when only mode-state is visible, otherwise the lowest hint slot.
	CNotifyWindow* anchorWnd = nullptr;
	UINT stackMaxWidth = 0;
	for (auto& w : _pNotifyWnds)
	{
		if (!w || !w->_IsWindowVisible()) continue;
		if (!anchorWnd) anchorWnd = w.get();
		if (w->_GetWidth() > stackMaxWidth) stackMaxWidth = w->_GetWidth();
	}
	if (anchorWnd && lpRect)
	{
		// Recreate font for fitting current monitor resolution and font size
		if (lpRect->bottom - lpRect->top > 1 || lpRect->right - lpRect->left > 1)   // confirm the extent rect is valid.
		{

			if (_pCandidateWnd && _pCandidateWnd->_IsWindowVisible())
			{
				debugPrint(L"notify max width = %d, candwidth = %d", stackMaxWidth, _pCandidateWnd->_GetWidth());
				// Per-slot x (right-edge aligned to candidate's left) is applied
				// inside _RestackVisibleSlots when the candidate is visible.
				// Here we just set the y anchor: snap to candidate's top edge,
				// or its bottom-minus-anchorHeight when candidate is above caret.
				if (candPt.y < lpRect->top)
					_notifyLocation.y = candPt.y + (candRect.bottom - candRect.top) - anchorWnd->_GetHeight();
				else
					_notifyLocation.y = candPt.y;
				debugPrint(L"_LayoutChangeNotification cand-visible: candPt.y=%d lpRect->top=%d _notifyLocation.y=%d", candPt.y, lpRect->top, _notifyLocation.y);
			}
			else
			{
				anchorWnd->_GetClientRect(&notifyRect);
				if (((compRect.right - compRect.left) > (notifyRect.right - notifyRect.left)) && caretPt.x < compRect.right && caretPt.x >= compRect.left)
					compRect.left = caretPt.x;

				anchorWnd->_GetWindowExtent(&compRect, &notifyRect, &notifyPt);
				_notifyLocation.x = notifyPt.x;
				_notifyLocation.y = notifyPt.y;
				debugPrint(L"_LayoutChangeNotification no-cand: notifyPt.x=%d notifyPt.y=%d compRect.top=%d compRect.bottom=%d", notifyPt.x, notifyPt.y, compRect.top, compRect.bottom);
			}
			// Translate the whole visible stack to the new anchor; keep slot order.
			// Mirror the flipped-candidate detection from ShowNotifyText: if the
			// candidate was above the composition (flipped) and is now gone, force
			// growUp and realign the bottom anchor so a layout event fired between
			// notify shows doesn't restack the slots downward into the composition line.
			{
				BOOL layoutGrowUp = _DecideStackGrowUp();
				if (!(_pCandidateWnd && _pCandidateWnd->_IsWindowVisible())
					&& compRect.bottom > compRect.top
					&& _candLocation.y < compRect.top)
				{
					_notifyLocation.y = compRect.top - SHADOW_SPREAD / 2;
					layoutGrowUp = TRUE;
				}
				_RestackVisibleSlots(layoutGrowUp);
			}
			debugPrint(L"move notify stack to x = %d, y = %d", _notifyLocation.x, _notifyLocation.y);
		}
	}
	_rectCompRange = compRect;
	CARET_LOG(L"candidate", _caretLogSource, &logUsed, &logSaved);
	CARET_LOG_SOURCE(L"tsf");
}

#ifdef DIME_CARET_LOG
// The final rectangles of the windows that this presenter has.
void CUIPresenter::_LogPlacement(_In_z_ const wchar_t* window, _In_z_ const wchar_t* source,
	_In_opt_ const RECT* used, _In_opt_ const RECT* saved)
{
	RECT candidate = {}, notify = {};
	const bool hasCandidate = _pCandidateWnd != nullptr;
	if (hasCandidate)
		_pCandidateWnd->_GetWindowRect(&candidate);
	bool hasNotify = false;
	for (auto& w : _pNotifyWnds)
	{
		if (w && w->_IsWindowVisible())
		{
			w->_GetWindowRect(&notify);
			hasNotify = true;
			break;
		}
	}
	CaretPositionLog::Placement(window, source, used, saved,
		hasCandidate ? &candidate : nullptr, hasNotify ? &notify : nullptr);
}
#endif

void CUIPresenter::GetCandLocation(_Out_ POINT *lpPoint) const
{
	if(lpPoint)
	{
		lpPoint->x = _candLocation.x;
		lpPoint->y = _candLocation.y;
	}
}

//+---------------------------------------------------------------------------
//
// _LayoutDestroyNotification
//
//----------------------------------------------------------------------------

VOID CUIPresenter::_LayoutDestroyNotification()
{
	debugPrint(L"CUIPresenter::_LayoutDestroyNotification()");
    _EndCandidateList();
}

//+---------------------------------------------------------------------------
//
// _NotifyChangeNotification
//
//----------------------------------------------------------------------------

HRESULT CUIPresenter::_NotifyChangeNotification(_In_ enum NOTIFY_WND action, _In_ WPARAM wParam, _In_ LPARAM lParam)
{

	debugPrint(L"CUIPresenter::_NotifyChangeNotification() action = %d, _inFocus =%d", action, _inFocus);
	switch(action)
	{
		case NOTIFY_WND::SWITCH_CHN_ENG:
			BOOL isEaten;
			Global::IsShiftKeyDownOnly = TRUE;
			if(_pTextService)
				_pTextService->OnPreservedKey(NULL, Global::DIMEGuidImeModePreserveKey, &isEaten);
			Global::IsShiftKeyDownOnly = FALSE;
			break;
		case NOTIFY_WND::SHOW_NOTIFY:
		{
			NOTIFY_TYPE nt = (NOTIFY_TYPE)lParam;
			BOOL isHintSlot = (nt == NOTIFY_TYPE::NOTIFY_REVERSE_LOOKUP
			                   || nt == NOTIFY_TYPE::NOTIFY_SPECIAL_CODE
			                   || nt == NOTIFY_TYPE::NOTIFY_BEEP);
			// Issue #127: probe should fire for compositional-hint slots too so
			// those popups track the caret even when the floating CHN/ENG notify
			// (which used to be the sole probe trigger) is disabled.
			BOOL needProbe = (nt == NOTIFY_TYPE::NOTIFY_CHN_ENG && _pTextService && !_pTextService->_IsComposing())
			                 || isHintSlot;
			if (needProbe && _pTextService && _GetContextDocument() == nullptr)  //layout is not started. we need to do probecomposition to start layout
			{
                Microsoft::WRL::ComPtr<ITfContext> pContext;
                ITfThreadMgr* pThreadMgr = nullptr;
                Microsoft::WRL::ComPtr<ITfDocumentMgr> pDocumentMgr;
				pThreadMgr = _pTextService->_GetThreadMgr();
				if (pThreadMgr)
				{
					if (SUCCEEDED(pThreadMgr->GetFocus(&pDocumentMgr)) && pDocumentMgr)
					{
						if(SUCCEEDED(pDocumentMgr->GetTop(&pContext)) && pContext)
						{
							ShowNotify(TRUE, 0, (UINT) wParam, nt);
							_pTextService->_ProbeComposition(pContext.Get());
						}

					}
				}
			}
			else if(isHintSlot || (_pCandidateWnd && !_pCandidateWnd->_IsWindowVisible()))
				ShowNotify(TRUE, 0, (UINT) wParam, nt);
			break;
		}
	}
	return S_OK;

}

//+---------------------------------------------------------------------------
//
// _CandidateChangeNotification
//
//----------------------------------------------------------------------------

HRESULT CUIPresenter::_CandidateChangeNotification(_In_ enum CANDWND_ACTION action)
{
    HRESULT hr = E_FAIL;
    if (_pTextService == nullptr) return hr;

    TfClientId tfClientId = _pTextService->_GetClientId();
    ITfThreadMgr* pThreadMgr = nullptr;
    ITfDocumentMgr* pDocumentMgr = nullptr;
    ITfContext* pContext = _GetContextDocument();
    BOOL needReleaseContext = FALSE;

    // Initialize KeyState to avoid uninitialized variable usage
    _KEYSTROKE_STATE KeyState = { KEYSTROKE_CATEGORY::CATEGORY_NONE, KEYSTROKE_FUNCTION::FUNCTION_NONE };

    KeyState.Category = KEYSTROKE_CATEGORY::CATEGORY_CANDIDATE;
    // Select from the UI. Send FUNCTION_FINALIZE_CANDIDATELIST or FUNCTION_CANCEL to the key handler
    KeyState.Function = (CANDWND_ACTION::CAND_CANCEL == action) ? KEYSTROKE_FUNCTION::FUNCTION_CANCEL : KEYSTROKE_FUNCTION::FUNCTION_FINALIZE_CANDIDATELIST;

    if (!(CANDWND_ACTION::CAND_ITEM_SELECT == action || CANDWND_ACTION::CAND_CANCEL == action))
    {
        goto Exit;
    }

    // Keep context alive during the entire operation
    if (pContext)
    {
        pContext->AddRef();
        needReleaseContext = TRUE;
    }
    else
    {
        pThreadMgr = _pTextService->_GetThreadMgr();
        if (nullptr == pThreadMgr)
        {
            goto Exit;
        }

        hr = pThreadMgr->GetFocus(&pDocumentMgr);
        if (FAILED(hr) || pDocumentMgr == nullptr)
        {
            goto Exit;
        }

        hr = pDocumentMgr->GetTop(&pContext);
        if (FAILED(hr) || pContext == nullptr)
        {
            if (pDocumentMgr)
                pDocumentMgr->Release();
            goto Exit;
        }
        needReleaseContext = TRUE;
        if (pDocumentMgr)
            pDocumentMgr->Release();
    }

    CKeyHandlerEditSession* pEditSession = new (std::nothrow) CKeyHandlerEditSession(_pTextService, pContext, 0, 0, KeyState);
    if (pEditSession && pContext)
    {
        HRESULT hrSession = S_OK;
        hr = pContext->RequestEditSession(tfClientId, pEditSession, TF_ES_SYNC | TF_ES_READWRITE, &hrSession);
        if (hrSession == TF_E_SYNCHRONOUS || hrSession == TS_E_READONLY)
        {
            hr = pContext->RequestEditSession(tfClientId, pEditSession, TF_ES_ASYNC | TF_ES_READWRITE, &hrSession);
        }
        pEditSession->Release();
    }

Exit:
    if (needReleaseContext && pContext)
    {
        pContext->Release();
    }
    return hr;
}

//+---------------------------------------------------------------------------
//
// _CandWndCallback
//
//----------------------------------------------------------------------------

// static
HRESULT CUIPresenter::_CandWndCallback(_In_ void *pv, _In_ enum CANDWND_ACTION action)
{
    CUIPresenter* fakeThis = (CUIPresenter*)pv;
	if(fakeThis == nullptr) return E_INVALIDARG;
    return fakeThis->_CandidateChangeNotification(action);
}

//+---------------------------------------------------------------------------
//
// _NotifyWndCallback
//
//----------------------------------------------------------------------------

// static
HRESULT CUIPresenter::_NotifyWndCallback(_In_ void *pv,_In_ enum NOTIFY_WND action, _In_ WPARAM wParam, _In_ LPARAM lParam)
{
	
    CUIPresenter* fakeThis = (CUIPresenter*)pv;
	if(fakeThis == nullptr) return E_INVALIDARG;
    return fakeThis->_NotifyChangeNotification(action, wParam, lParam);
}

//+---------------------------------------------------------------------------
//
// _UpdateUIElement
//
//----------------------------------------------------------------------------

HRESULT CUIPresenter::_UpdateUIElement()
{
	
    HRESULT hr = S_OK;
	if (!_pTextService || _uiElementId == static_cast<DWORD>(-1)) return hr;
    ITfThreadMgr* pThreadMgr = _pTextService->_GetThreadMgr();
    if (nullptr == pThreadMgr)
    {
        return hr;
    }

    ITfUIElementMgr* pUIElementMgr = nullptr;

    hr = pThreadMgr->QueryInterface(IID_ITfUIElementMgr, (void **)&pUIElementMgr);
    if (hr == S_OK && pUIElementMgr)
    {
        pUIElementMgr->UpdateUIElement(_uiElementId);
        pUIElementMgr->Release();
    }
	debugPrint(L"CUIPresenter::_UpdateUIElement(), hresult = %d", hr);
    return hr;
}

//+---------------------------------------------------------------------------
//
// OnSetThreadFocus
//
//----------------------------------------------------------------------------

HRESULT CUIPresenter::OnSetThreadFocus()
{
	debugPrint(L"CUIPresenter::OnSetThreadFocus()");
    if (_isShowMode)
    {
        // Excel creates the in-cell editor after the focus callback (#140).
        if (_HasCompositionRange() && _rectCompRange.bottom <= _rectCompRange.top)
            _RequestLayout(TF_ES_ASYNC);
        Show(TRUE);
    }
	_inFocus = TRUE;
    return S_OK;
}

void CUIPresenter::OnDocumentFocusLost()
{
    // Excel briefly detaches the grid document before the editor creates its caret.
    // A real thread focus loss still goes through OnKillThreadFocus.
    if (_worksheet.grid && IsRectEmpty(&_worksheet.editor) &&
        _pCandidateWnd && _pCandidateWnd->_IsWindowVisible() && _HasCompositionRange())
    {
        GUITHREADINFO info = {};
        info.cbSize = sizeof(info);
        if (GetGUIThreadInfo(0, &info) && !info.hwndCaret && info.hwndFocus &&
            info.hwndFocus != _worksheet.grid && info.hwndFocus == GetFocus() &&
            _worksheet.MatchesFocus())
        {
            _CancelLayoutRead();
            return;
        }
    }
    OnKillThreadFocus();
}

//+---------------------------------------------------------------------------
//
// OnKillThreadFocus
//
//----------------------------------------------------------------------------

HRESULT CUIPresenter::OnKillThreadFocus()
{
    CKeepAlive keepAlive(this);
    _worksheet = {};
    _CancelLayoutRead();
	debugPrint(L"CUIPresenter::OnKillThreadFocus()");

#ifdef CANCEL_CAND_ON_KILL_FOCUS
	if (_pCandidateWnd && _pCandidateWnd->_IsWindowVisible())
		_CandidateChangeNotification(CANDWND_ACTION::CAND_CANCEL);
#endif

	 ToHideUIWindows();
    _inFocus = FALSE;
    return S_OK;
}

void CUIPresenter::RemoveSpecificCandidateFromList(_In_ LCID Locale, _Inout_ CDIMEArray<CCandidateListItem> &candidateList, _In_ CStringRange &candidateString)
{
    for (UINT index = 0; index < candidateList.Count();)
    {
        CCandidateListItem* pLI = candidateList.GetAt(index);

        if (pLI && CStringRange::Compare(Locale, &candidateString, &pLI->_ItemString) == CSTR_EQUAL)
        {
            candidateList.RemoveAt(index);
            continue;
        }

        index++;
    }
}

void CUIPresenter::AdviseUIChangedByArrowKey(_In_ KEYSTROKE_FUNCTION arrowKey)
{
    const bool horizontal = isUILessMode() || (_pCandidateWnd && _pCandidateWnd->_IsHorizontal());
    switch (arrowKey)
    {
    case KEYSTROKE_FUNCTION::FUNCTION_MOVE_UP:
    case KEYSTROKE_FUNCTION::FUNCTION_MOVE_DOWN:
    case KEYSTROKE_FUNCTION::FUNCTION_MOVE_LEFT:
    case KEYSTROKE_FUNCTION::FUNCTION_MOVE_RIGHT:
        {
            const bool sideways = arrowKey == KEYSTROKE_FUNCTION::FUNCTION_MOVE_LEFT ||
                                  arrowKey == KEYSTROKE_FUNCTION::FUNCTION_MOVE_RIGHT;
            const int step = (arrowKey == KEYSTROKE_FUNCTION::FUNCTION_MOVE_LEFT ||
                              arrowKey == KEYSTROKE_FUNCTION::FUNCTION_MOVE_UP) ? MOVEUP_ONE : MOVEDOWN_ONE;
            if (!sideways && _isShowMode && _pCandidateWnd &&
                _pCandidateWnd->_HandleGridKey(step < 0 ? VK_UP : VK_DOWN)) break;
            if (sideways == horizontal) _MoveCandidateSelection(step);
            else if (CConfig::GetArrowKeySWPages()) _MoveCandidatePage(step);
            break;
        }
    case KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_UP:
        {
            _MoveCandidatePage(MOVEUP_ONE);
            break;
        }
    case KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_DOWN:
        {
            _MoveCandidatePage(MOVEDOWN_ONE);
            break;
        }
    case KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_TOP:
        {
            _SetCandidateSelection(MOVETO_TOP, TRUE, false, true);
            break;
        }
    case KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_BOTTOM:
        {
            _SetCandidateSelection(MOVETO_BOTTOM, TRUE, false, true);
            break;
        }
    default:
        break;
    }
}

HRESULT CUIPresenter::BeginUIElement()
{
	HRESULT hr = S_OK;

	if(_pTextService == nullptr) 
	{
		hr = E_FAIL;
		goto Exit; 
	}

    ITfThreadMgr* pThreadMgr = _pTextService->_GetThreadMgr();
    if (nullptr ==pThreadMgr)
    {
        hr = E_FAIL;
        goto Exit;
    }

    ITfUIElementMgr* pUIElementMgr = nullptr;
    hr = pThreadMgr->QueryInterface(IID_ITfUIElementMgr, (void **)&pUIElementMgr);
    if (hr == S_OK)
    {
        pUIElementMgr->BeginUIElement(this, &_isShowMode, &_uiElementId);
        pUIElementMgr->Release();
    }

Exit:
	debugPrint(L"CUIPresenter::BeginUIElement(), _isShowMode = %d, _uiElementId = %d, hresult = %d"
		, _isShowMode, _uiElementId, hr);
    return hr;
}

HRESULT CUIPresenter::EndUIElement()
{
	debugPrint(L"CUIPresenter::EndUIElement(), _uiElementId = %d ", _uiElementId);
    HRESULT hr = S_OK;

	if(_pTextService == nullptr) 
	{
		hr = E_FAIL;
		goto Exit; 
	}

    ITfThreadMgr* pThreadMgr = _pTextService->_GetThreadMgr();
    if ((nullptr == pThreadMgr) || (-1 == _uiElementId))
    {
        hr = E_FAIL;
        goto Exit;
    }

    ITfUIElementMgr* pUIElementMgr = nullptr;
    hr = pThreadMgr->QueryInterface(IID_ITfUIElementMgr, (void **)&pUIElementMgr);
    if (hr == S_OK && pUIElementMgr)
    {
        const auto id = _uiElementId;
        _uiElementId = static_cast<DWORD>(-1);
        pUIElementMgr->EndUIElement(id);
        pUIElementMgr->Release();
    }

Exit:
	debugPrint(L"CUIPresenter::EndUIElement(), hresult = %d ", hr);
    return hr;
}

HRESULT CUIPresenter::MakeNotifyWindow(_In_opt_ ITfContext *pContextDocument, _In_ CStringRange * notifyText, _In_ enum NOTIFY_TYPE notifyType)
{
	HRESULT hr = S_OK;
	size_t idx = (size_t)notifyType;
	if (idx >= _pNotifyWnds.size()) return S_FALSE;
	auto& slot = _pNotifyWnds[idx];

	if (nullptr == slot)
    {
		slot = std::make_unique<CNotifyWindow>(_NotifyWndCallback, this, notifyType);
	}

    if (nullptr == slot)	return S_FALSE;

	HWND parentWndHandle = nullptr;
    Microsoft::WRL::ComPtr<ITfContextView> pView;
    if (pContextDocument && SUCCEEDED(pContextDocument->GetActiveView(&pView)) && pView)
    {
        pView->GetWnd(&parentWndHandle);
    }

	if (slot->_GetUIWnd() == nullptr)
	{
		if( !slot->_Create(CConfig::GetFontSize(), parentWndHandle, notifyText))
		{
			hr = E_OUTOFMEMORY;
			return hr;
		}
	}

	return hr;

}


void CUIPresenter::SetNotifyText(_In_ CStringRange *pNotifyText, _In_opt_ NOTIFY_TYPE notifyType)
{
	debugPrint(L"CUIPresenter::SetNotifyText()");
	size_t idx = (size_t)notifyType;
	if (idx < _pNotifyWnds.size() && _pNotifyWnds[idx])
	{
		_pNotifyWnds[idx]->_SetString(pNotifyText);
	}
}
bool CUIPresenter::_MoveWorksheetIndicator(CNotifyWindow& window)
{
    if (window.GetNotifyType() != NOTIFY_TYPE::NOTIFY_CHN_ENG ||
        (_pCandidateWnd && _pCandidateWnd->_IsWindowVisible()))
        return false;

    // Excel can report the formula bar while the grid still owns the selection.
    // Read the current cell without changing the candidate or composition state.
    WorksheetAnchor selection;
    selection.Capture();
    if (!selection.grid)
        return false;

    RECT bounds = {};
    POINT position = {};
    if (!window._GetClientRect(&bounds) ||
        FAILED(window._GetWindowExtent(&selection.cell, &bounds, &position)))
        return false;

    window._Move(position.x, position.y);
    return true;
}

void CUIPresenter::ShowNotify(_In_ BOOL showMode,  _In_opt_ UINT delayShow, _In_opt_ UINT timeToHide, _In_opt_ NOTIFY_TYPE notifyType)
{
	debugPrint(L"CUIPresenter::ShowNotify(slot=%d)", (int)notifyType);
	size_t idx = (size_t)notifyType;
	if (idx < _pNotifyWnds.size() && _pNotifyWnds[idx])
	{
		if (showMode && delayShow == 0)
			_MoveWorksheetIndicator(*_pNotifyWnds[idx]);
		_pNotifyWnds[idx]->_Show(showMode, delayShow, timeToHide);
	}
}
void CUIPresenter::ClearAll()
{
	debugPrint(L"CUIPresenter::ClearAll()");
    CKeepAlive keepAlive(this);
	ClearNotify();
	if(_pCandidateWnd)
		_EndCandidateList();
}

void CUIPresenter::ClearNotify()
{
	debugPrint(L"CUIPresenter::ClearNotify()");
	BOOL anySlot = FALSE;
	for (auto& w : _pNotifyWnds)
	{
		if (w) { anySlot = TRUE; break; }
	}
	if (!anySlot) return;

	if (_GetContextDocument() && _pCandidateWnd == nullptr) //cand is not here. the layoutsink was start by notify, and we need to end here.
		_EndLayout();

	DisposeNotifyWindow();  // disposes all slots
}

BOOL CUIPresenter::_AnyHintSlotVisible() const
{
	auto& rl = _pNotifyWnds[(size_t)NOTIFY_TYPE::NOTIFY_REVERSE_LOOKUP];
	auto& sc = _pNotifyWnds[(size_t)NOTIFY_TYPE::NOTIFY_SPECIAL_CODE];
	// 遊戲降级模式的自繪組字列也是「組合性提示插槽」，須一併納入守衛判斷：
	// 否則切英數時 CHN_ENG 通知會蓋掉正在顯示的組字列（見 ShowNotifyText 的 CHN_ENG 守衛）。
	auto& gc = _pNotifyWnds[(size_t)NOTIFY_TYPE::NOTIFY_COMPOSING];
	return ((rl && rl->_IsWindowVisible()) || (sc && sc->_IsWindowVisible())
		|| (gc && gc->_IsWindowVisible())) ? TRUE : FALSE;
}

BOOL CUIPresenter::_DecideStackGrowUp() const
{
	if (_pCandidateWnd && _pCandidateWnd->_IsWindowVisible())
	{
		RECT cr = { 0,0,0,0 };
		_pCandidateWnd->_GetWindowRect(&cr);
		return (cr.top < _notifyLocation.y) ? TRUE : FALSE;
	}
	// No candidate: only flip up if downward stack would overflow screen bottom.
	int totalH = 0;
	for (auto& w : _pNotifyWnds)
	{
		if (w && w->_IsWindowVisible())
			totalH += w->_GetHeight() + SHADOW_SPREAD / 2;
	}
	int screenBottom = GetSystemMetrics(SM_CYSCREEN);
	return (_notifyLocation.y + totalH > screenBottom) ? TRUE : FALSE;
}

POINT CUIPresenter::_ComputeStackPosForNewSlot(_In_ NOTIFY_TYPE newSlot, _In_ BOOL growUp) const
{
	POINT p = _notifyLocation;
	int offset = 0;
	for (size_t i = 0; i < _pNotifyWnds.size(); ++i)
	{
		if (i == (size_t)newSlot) continue;
		auto& w = _pNotifyWnds[i];
		if (w && w->_IsWindowVisible())
			offset += (int)w->_GetHeight() + SHADOW_SPREAD / 2;
	}
	auto& self = _pNotifyWnds[(size_t)newSlot];
	int h = (self ? (int)self->_GetHeight() : 0);
	p.y = growUp ? (_notifyLocation.y - h - offset)
	             : (_notifyLocation.y + offset);
	return p;
}

void CUIPresenter::_RestackVisibleSlots(_In_ BOOL growUp)
{
	// X rule: candidate visible → each slot's RIGHT edge aligned to candidate's
	// left edge (per-slot x). No candidate → all share _notifyLocation.x.
	// Y rule (candidate visible):
	//   growUp=false → first slot's TOP at candidate's TOP, stack grows down.
	//   growUp=true  → first slot's BOTTOM at candidate's BOTTOM, stack grows up.
	// Y rule (no candidate): anchor y is _notifyLocation.y as set by caller.
	BOOL candVisible = (_pCandidateWnd && _pCandidateWnd->_IsWindowVisible());
	int candLeft = 0;
	int anchorY = _notifyLocation.y;
	if (candVisible)
	{
		RECT cr = { 0,0,0,0 };
		_pCandidateWnd->_GetWindowRect(&cr);
		candLeft = _candLocation.x - SHADOW_SPREAD / 2;
		anchorY = growUp ? cr.bottom : _candLocation.y;
	}

	// Always iterate slots in index order (0 → N). When growing down, slot 0
	// (CHN_ENG) lands at the top nearest the candidate/composition; when growing
	// up (flipped), slot 0 lands at the bottom nearest the composition — the
	// visual order reverses naturally, mirroring the candidate-flipped behaviour.
	int offset = 0;
	int n = (int)_pNotifyWnds.size();
	for (int i = 0; i < n; ++i)
	{
		auto& w = _pNotifyWnds[i];
		if (!w || !w->_IsWindowVisible()) continue;
		int h = (int)w->_GetHeight();
		int slotX = candVisible ? (candLeft - (int)w->_GetWidth())
		                        : _notifyLocation.x;
		int slotY = growUp ? (anchorY - h - offset)
		                   : (anchorY + offset);
		if (!_MoveWorksheetIndicator(*w))
			w->_Move(slotX, slotY);
		offset += h + SHADOW_SPREAD / 2;
	}
}
void CUIPresenter::ResetCompRange()
{
    _CancelLayoutRead();
	SetRect(&_rectCompRange, 0, 0, 0, 0);
	_notifyLocation = { UI::DEFAULT_WINDOW_X, UI::DEFAULT_WINDOW_Y };
	debugPrint(L"ResetCompRange: _notifyLocation reset to DEFAULT_WINDOW");
}
void CUIPresenter::ShowNotifyText(_In_ CStringRange* pNotifyText, _In_opt_ UINT delayShow, _In_opt_ UINT timeToHide, _In_opt_ NOTIFY_TYPE notifyType)
{
	//if(pNotifyText) debugPrint(L"CUIPresenter::ShowNotifyText(): text = %s, delayShow = %d, timeTimeHide = %d, notifyType= %d, _inFocus = %d, ", pNotifyText->Get(), delayShow, timeToHide, notifyType, _inFocus);
    CKeepAlive keepAlive(this);
    Microsoft::WRL::ComPtr<ITfContext> pContext(_GetContextDocument());
    ITfThreadMgr* pThreadMgr = nullptr;
    Microsoft::WRL::ComPtr<ITfDocumentMgr> pDocumentMgr;

	size_t idx = (size_t)notifyType;
	if (idx >= _pNotifyWnds.size()) return;

	// Issue #127 / multi-notify: CHN_ENG (and other mode-state slots) must not
	// clobber a visible compositional-hint slot. Generalised guard from the
	// historical CHN_ENG-vs-OTHERS rule.
	if (notifyType == NOTIFY_TYPE::NOTIFY_CHN_ENG && _AnyHintSlotVisible())
		return;

	// Replace-in-place for the SAME slot; leave OTHER slots untouched (was: ClearNotify all).
	DisposeNotifyWindow(notifyType);
    // The disposal can re-enter CDIME::Deactivate. Do not make a window for a presenter that is shut down.
    if (_shutdown) return;

	if(pContext == nullptr && _pTextService)
	{
		pThreadMgr = _pTextService->_GetThreadMgr();
		if (pThreadMgr)
		{
			if (SUCCEEDED(pThreadMgr->GetFocus(&pDocumentMgr)) && pDocumentMgr)
			{
				pDocumentMgr->GetTop(&pContext);
			}
		}
	}

	if(pContext != nullptr)
	{
		if(MakeNotifyWindow(pContext.Get(), pNotifyText, notifyType)== S_OK)
		{

			if (CConfig::GetEffectiveDarkMode())
			_SetNotifyTextColor(CConfig::GetDarkItemColor(), CConfig::GetDarkItemBGColor());
		else if (CConfig::GetColorMode() == IME_COLOR_MODE::IME_COLOR_MODE_CUSTOM)
			_SetNotifyTextColor(CConfig::GetItemColor(), CConfig::GetItemBGColor());
		else
			_SetNotifyTextColor(CConfig::GetLightItemColor(), CConfig::GetLightItemBGColor());

			HWND parentWndHandle = nullptr;
            Microsoft::WRL::ComPtr<ITfContextView> pView;

			if (SUCCEEDED(pContext->GetActiveView(&pView)) && pView)
			{
				pView->GetWnd(&parentWndHandle);
				debugPrint(L" parentWndHandle = %x , FocusHwnd = %x, ActiveHwnd =%x, ForeGroundHWnd = %x", parentWndHandle, GetFocus(), GetActiveWindow(), GetForegroundWindow());
                GUITHREADINFO info = {};
                info.cbSize = sizeof(info);
                const bool haveInfo = GetGUIThreadInfo(0, &info) != FALSE;
				// Issue #127: for transient slots (compositional hints + BEEP),
				// refresh _notifyLocation each show so a stale value from an earlier
				// show does not stick. The probe call below (also widened) will
				// overwrite with the precise caret rect when GetTextExt succeeds.
				// Pre-multi-notify this matched the old NOTIFY_OTHERS bucket; without
				// BEEP here the 錯誤組字 popup pinned to (0,0) in Firefox after the
				// first show seeded _notifyLocation to a non-negative stale value.
				BOOL refreshLocation = (notifyType == NOTIFY_TYPE::NOTIFY_REVERSE_LOOKUP
				                        || notifyType == NOTIFY_TYPE::NOTIFY_SPECIAL_CODE
				                        || notifyType == NOTIFY_TYPE::NOTIFY_BEEP);
				// Track whether a valid caret position was actually written to _notifyLocation
				// from GetGUIThreadInfo or GetCaretPos. When FALSE (e.g. Firefox always returns
				// zero rcCaret), the _candLocation fallback below must cover the refreshLocation
				// case too — not just the uninitialised case — to avoid reusing a stale
				// _notifyLocation from a previous typing session at a different screen position.
				BOOL caretUpdated = FALSE;
				const bool caretPlaces = refreshLocation || _notifyLocation.x < 0 || _notifyLocation.y < 0;
#ifdef DIME_CARET_LOG
				const wchar_t* logSource = L"previous-notify-location";
#endif
				if(haveInfo && parentWndHandle)
				{   //for ancient non TSF aware apps with a floating composition window.  The caret position we can get is always the caret in the floating composition window.
                    POINT pt = { info.rcCaret.left, info.rcCaret.bottom };
                    if ((info.rcCaret.left || info.rcCaret.top || info.rcCaret.right || info.rcCaret.bottom) &&
                        ClientToScreen(parentWndHandle, &pt))
                    {
                        if (caretPlaces) _notifyLocation = pt;
						if (caretPlaces) CARET_LOG_NOTIFY_SOURCE(L"system-caret");
						caretUpdated = TRUE;
					}
				}
				else if(parentWndHandle)
				{
					POINT caretPt;
					GetCaretPos(&caretPt);
					// Check raw client-coords before ClientToScreen for the same reason.
					BOOL validCaretPosAlt = (caretPt.x != 0 || caretPt.y != 0);
					ClientToScreen(parentWndHandle, &caretPt);
					debugPrint(L"current caret position from GetCaretPos, x = %d, y = %d", caretPt.x, caretPt.y);
					if (validCaretPosAlt) {
						if (caretPlaces) _notifyLocation = caretPt;
						if (caretPlaces) CARET_LOG_NOTIFY_SOURCE(L"getcaretpos");
						caretUpdated = TRUE;
					}
				}
				// Firefox fallback: when no valid caret was obtained from either path and
				// _notifyLocation is uninitialised (reset on focus change by ResetCompRange),
				// seed from the last known candidate position. Conditioned on _notifyLocation.x < 0
				// only — not refreshLocation — so a freshly-set _notifyLocation from
				// _LayoutChangeNotification during active composition is never overwritten by a
				// stale _candLocation from a previous text field (e.g. Gmail compose box Y
				// bleeding into the search bar).
				debugPrint(L"ShowNotifyText pre-fallback: type=%d caretUpdated=%d notifyLoc=(%d,%d) candLoc=(%d,%d) rectComp=(%d,%d,%d,%d)",
				           (int)notifyType, caretUpdated, _notifyLocation.x, _notifyLocation.y, _candLocation.x, _candLocation.y,
				           _rectCompRange.left, _rectCompRange.top, _rectCompRange.right, _rectCompRange.bottom);
				if (!caretUpdated && _notifyLocation.x < 0 && _candLocation.x >= 0)
				{
					CARET_LOG_NOTIFY_SOURCE(L"candidate-location");
					_notifyLocation.x = _candLocation.x;
					// If the candidate was flipped above the caret (candLocation.y < compRange.top),
					// _notifyLocation.y is used directly as slot TOP in the no-candidate restack path,
					// so place it below the composition text (not at candidate top or candidate bottom).
					if (_rectCompRange.bottom > _rectCompRange.top && _candLocation.y < _rectCompRange.top)
						_notifyLocation.y = _rectCompRange.bottom + SHADOW_SPREAD / 2;
					else
						_notifyLocation.y = _candLocation.y;
				}
				debugPrint(L"ShowNotifyText post-fallback: notifyLoc=(%d,%d)", _notifyLocation.x, _notifyLocation.y);


				ShowNotify(TRUE, delayShow, timeToHide, notifyType);

				auto& slot = _pNotifyWnds[idx];
				if(delayShow == 0 && slot)
				{
					{
					// Restack ALL visible slots from the same _notifyLocation anchor
					// so every slot — new or pre-existing — shares the same X edge.
					// Using _ComputeStackPosForNewSlot+_Move for only the new slot
					// caused X misalignment when _notifyLocation changed between the
					// first and second ShowNotifyText calls (e.g. probe fired in between).
					BOOL growUp = _DecideStackGrowUp();
					if (_pCandidateWnd && _pCandidateWnd->_IsWindowVisible())
					{
						// Set _notifyLocation.y above candidate top so _DecideStackGrowUp returns
						// TRUE when the candidate is flipped. _RestackVisibleSlots then uses
						// cr.bottom as the actual anchor (slots grow upward from candidate bottom).
						if (_rectCompRange.top > 0 && _candLocation.y < _rectCompRange.top)
						{
							RECT _candWndRect = {};
							_pCandidateWnd->_GetWindowRect(&_candWndRect);
							_notifyLocation.y = _candLocation.y + (_candWndRect.bottom - _candWndRect.top);
						}
						else
							_notifyLocation.y = _candLocation.y;
					}
					else if (!caretUpdated && _rectCompRange.bottom > _rectCompRange.top
					         && _candLocation.y < _rectCompRange.top)
					{
						// Candidate was flipped above caret. Anchor = candidate window bottom,
						// which _GetWindowExtent always places SHADOW_SPREAD/2 above comp top:
						//   candBottom = _rectCompRange.top - SHADOW_SPREAD/2
						// Using _rectCompRange.top directly lands the slot 7px too low.
						// Also realign X to candidate left edge.
						_notifyLocation.y = _rectCompRange.top - SHADOW_SPREAD / 2;
						growUp = TRUE;
						if (_candLocation.x >= 0)
							_notifyLocation.x = _candLocation.x;
					}
					debugPrint(L"ShowNotifyText restack: notifyLoc=(%d,%d) candVisible=%d rectComp.top=%d candLoc.y=%d",
					           _notifyLocation.x, _notifyLocation.y,
					           (_pCandidateWnd && _pCandidateWnd->_IsWindowVisible()) ? 1 : 0,
					           _rectCompRange.top, _candLocation.y);
					_RestackVisibleSlots(growUp);
				}
				}
#ifdef DIME_CARET_LOG
				const RECT logAnchor = { _notifyLocation.x, _notifyLocation.y, _notifyLocation.x, _notifyLocation.y };
				CARET_LOG(L"notify", logSource, &logAnchor, &_rectCompRange);
#endif
				//means TextLayoutSink is not working. We need to ProbeComposition to start layout.
				// Issue #127: also probe for compositional-hint slots and BEEP so they
				// track the caret when ShowNotifyDesktop pref is OFF.
				if(_pTextService && delayShow == 0 && _GetContextDocument() == nullptr
				   && (notifyType == NOTIFY_TYPE::NOTIFY_CHN_ENG
				       || notifyType == NOTIFY_TYPE::NOTIFY_REVERSE_LOOKUP
				       || notifyType == NOTIFY_TYPE::NOTIFY_SPECIAL_CODE
				       || notifyType == NOTIFY_TYPE::NOTIFY_BEEP) )
					_pTextService->_ProbeComposition(pContext.Get());

			}

		}


	}


}

BOOL CUIPresenter::IsNotifyShown()
{
	for (auto& w : _pNotifyWnds)
	{
		if (w && w->_IsWindowVisible()) return TRUE;
	}
	return FALSE;
}
BOOL CUIPresenter::IsCandShown()
{
	if(_pCandidateWnd && _pCandidateWnd->_IsWindowVisible())
		return TRUE;
	else
		return FALSE;
}



HRESULT CUIPresenter::MakeCandidateWindow(_In_ ITfContext *pContextDocument, _In_ UINT wndWidth)
{
    HRESULT hr = S_OK;

    if (_pCandidateWnd || !_pTextService)
        return E_FAIL;

    if (CConfig::GetHorizontalCandidate())
        _pCandidateWnd = std::make_unique<CHorizontalCandidateWindow>(_CandWndCallback, this, _pIndexRange, _pTextService->_IsStoreAppMode());
    else
        _pCandidateWnd = std::make_unique<CCandidateWindow>(_CandWndCallback, this, _pIndexRange, _pTextService->_IsStoreAppMode());
    if (!_pCandidateWnd)
        return E_OUTOFMEMORY;

    HWND parentWndHandle = nullptr;
    Microsoft::WRL::ComPtr<ITfContextView> pView;
    if (pContextDocument && SUCCEEDED(pContextDocument->GetActiveView(&pView)) && pView)
    {
        pView->GetWnd(&parentWndHandle);
    }

	if (_pCandidateWnd && !_pCandidateWnd->_Create(wndWidth, CConfig::GetFontSize(), parentWndHandle))
    {
        hr = E_OUTOFMEMORY;
        goto Exit;
    }
	
Exit:
    return hr;
}

void CUIPresenter::DisposeCandidateWindow()
{
    _candidateHiddenByLayout = false;
    // DestroyWindow can re-enter CDIME::Deactivate, which disposes the windows again.
    // Detach the window first. Then the nested call cannot delete the object that _Destroy() still uses.
    auto window = std::move(_pCandidateWnd);
    if (window)
        window->_Destroy();
}

void CUIPresenter::DisposeNotifyWindow(_In_opt_ NOTIFY_TYPE notifyType)
{
    // DestroyWindow can re-enter CDIME::Deactivate, which disposes the windows again.
    // Detach each window first. Then the nested call cannot delete the object that _Destroy() still uses.
    CKeepAlive keepAlive(this);
    if (notifyType == NOTIFY_TYPE::NOTIFY_COUNT)
    {
        // Sentinel: dispose every slot.
        for (auto& w : _pNotifyWnds)
        {
            auto window = std::move(w);
            if (window)
                window->_Destroy();
        }
        return;
    }
    size_t idx = (size_t)notifyType;
    if (idx >= _pNotifyWnds.size()) return;
    auto window = std::move(_pNotifyWnds[idx]);
    if (window)
        window->_Destroy();
}