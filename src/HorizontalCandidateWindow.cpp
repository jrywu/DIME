#include "Globals.h"
#include "Config.h"
#include "HorizontalCandidateWindow.h"
#include "Emoji.h"

void CHorizontalCandidateWindow::_SetScrollInfo(int, int)
{
    _expanded = _moving = _placed = _pressed = false;
    _wheelDelta = 0;
    _lastWheelSelection = _dragOffset = -1;
    _topRow = 0;
    _ResizeWindow();
}

void CHorizontalCandidateWindow::_Move(int x, int y)
{
    // 使用者拖曳後，這份清單不再跟著插入點移動。
    if (!_placed) CCandidateWindow::_Move(x, y);
}

void CHorizontalCandidateWindow::_SetGridAnchor(const RECT& anchor)
{
    CCandidateWindow::_SetGridAnchor(anchor);
    // 列寬取決於螢幕寬度。文字在另一個螢幕時，重新排列。
    if (!_placed && MonitorFromPoint(TextPoint(anchor), MONITOR_DEFAULTTONEAREST) != _layoutMonitor)
        _ResizeWindow();
}

void CHorizontalCandidateWindow::SetExpanded(bool expanded)
{
    _expanded = expanded;
    _wheelDelta = 0;
    _lastWheelSelection = -1;
    _dragOffset = -1;
    _topRow = _page;
    _ResizeWindow();
    _InvalidateRect();
}

bool CHorizontalCandidateWindow::_HandleGridWheel(int delta)
{
    if (!_expanded) return false;
    UINT page = 0;
    if (!_candidateList.Count() || FAILED(_GetCurrentPage(&page))) return true;

    // 累計觸控板和高解析度滾輪的小幅捲動。
    _wheelDelta += delta;
    const int rows = -(_wheelDelta / WHEEL_DELTA);
    _wheelDelta %= WHEEL_DELTA;
    if (!rows) return true;

    const int target = max(0, min(static_cast<int>(_PageIndex.Count()) - 1, static_cast<int>(page) + rows));
    if (target == static_cast<int>(page)) return true;
    // 末列不足一整列時，記住原來的欄位，往回捲動時再回到該欄。
    if (_currentSelection < 0) _wheelColumn = 0;
    else if (_currentSelection != _lastWheelSelection)
        _wheelColumn = static_cast<UINT>(_currentSelection) - *_PageIndex.GetAt(page);
    const UINT first = *_PageIndex.GetAt(target);
    if (first >= _candidateList.Count()) return true;
    const int next = static_cast<int>(first + min(_wheelColumn, _candidateList.Count() - first - 1));
    if (_MoveSelection(next - _currentSelection, FALSE))
    {
        _lastWheelSelection = next;
        _topRow = max(0, min(static_cast<int>(_maxTop), static_cast<int>(_topRow) + target - static_cast<int>(page)));
        _ResizeWindow();
        _InvalidateRect();
    }
    return true;
}

bool CHorizontalCandidateWindow::_HandleGridKey(UINT key)
{
    if (key == VK_ESCAPE)
    {
        if (!_expanded || !_candidateList.Count()) return false;
        SetExpanded(false);
        return true;
    }
    if (_PageIndex.Count() < 2 || (key != VK_UP && key != VK_DOWN)) return false;
    if (!_expanded)
    {
        if (key == VK_UP) return false;
        SetExpanded(true);
        return true;
    }
    UINT page = 0;
    if (FAILED(_GetCurrentPage(&page))) return false;
    if ((key == VK_DOWN && page + 1 < _PageIndex.Count()) || (key == VK_UP && page > 0))
    {
        _MovePage(key == VK_DOWN ? 1 : -1, FALSE);
        _ResizeWindow();
        _InvalidateRect();
    }
    return true;
}

void CHorizontalCandidateWindow::_ResizeWindow()
{
    _cells.clear();
    _track = _thumb = _toggle = {};
    _maxTop = 0;
    if (!_pIndexRange || FAILED(_GetCurrentPage(&_page))) return;
    _activeFirst = *_PageIndex.GetAt(_page);
    if (_activeFirst >= _candidateList.Count() || !_pIndexRange->Count()) return;
    _first = _activeFirst;

    HWND hwnd = _GetWnd();
    HDC dc = GetDC(hwnd);
    if (!dc) return;
    HGDIOBJ old = SelectObject(dc, Global::defaultlFontHandle);
    _layoutDpi = CConfig::GetDpiForHwnd(hwnd);
    SIZE glyph = {};
    GetTextExtentPoint32W(dc, L"國", 1, &glyph);
    const int em = max(12, static_cast<int>(glyph.cy));
    const int margin = max(3, em / 5);
    _inset = max(4, em / 3);
    const int row = em + 2 * _inset;
    const int gap = max(2, em / 8);
    const UINT columns = static_cast<UINT>(_pIndexRange->Count());

    _numberWidth = 0;
    for (UINT i = 0; i < columns; ++i)
    {
        const WCHAR key = _pIndexRange->GetAt(i)->CandIndex;
        SIZE size = {};
        GetTextExtentPoint32W(dc, &key, 1, &size);
        _numberWidth = max(_numberWidth, static_cast<int>(size.cx));
    }
    _numberWidth += margin;

    MONITORINFO monitor = { sizeof(monitor) };
    const bool follow = _anchored && !_placed;
    _layoutMonitor = follow ? MonitorFromPoint(TextPoint(_anchor), MONITOR_DEFAULTTONEAREST) : MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    const bool located = GetMonitorInfoW(_layoutMonitor, &monitor) != FALSE;
    const int workWidth = located ? monitor.rcWork.right - monitor.rcWork.left : GetSystemMetrics(SM_CXSCREEN);
    const int controls = _PageIndex.Count() > 1 ? row : 0;
    const int limit = max(row, workWidth - 4 * margin - controls);
    // 每列對應一頁，沿用各輸入法的選字鍵。
    UINT rows = 1;
    if (_expanded && _PageIndex.Count() > 1)
    {
        int room = located ? monitor.rcWork.bottom - monitor.rcWork.top : GetSystemMetrics(SM_CYSCREEN);
        if (located && follow)
            room = max(_anchor.top - monitor.rcWork.top, monitor.rcWork.bottom - _anchor.bottom);
        rows = min(5, max(1, (room - 2 * margin - 16) / (row + gap)));
        const UINT pages = _PageIndex.Count();
        rows = min(rows, pages);
        _maxTop = pages - rows;
        _topRow = min(_topRow, min(_page, _maxTop));
        if (_page - _topRow >= rows) _topRow = _page - rows + 1;
        _first = *_PageIndex.GetAt(_topRow);
    }
    const UINT count = min(columns * rows, _candidateList.Count() - _first);
    Emoji::Font emojiFont(dc);
    const auto measure = [&](const CCandidateListItem& item) {
        SIZE size = {};
        emojiFont.Use(item._IsEmoji);
        const std::wstring text = CandidateDisplayText(item._ItemString);
        if (!text.empty())
            GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
        emojiFont.Use(false);
        return size;
    };
    int cellWidth = 0;
    if (_expanded)
    {
        for (UINT i = 0; i < count; ++i)
        {
            const SIZE size = measure(*_candidateList.GetAt(_first + i));
            cellWidth = max(cellWidth, 2 * _inset + _numberWidth + max(em, static_cast<int>(size.cx)));
        }
        cellWidth = min(cellWidth, max(1, (limit + gap) / static_cast<int>(columns) - gap));
    }
    int x = margin, y = margin, right = margin;
    for (UINT i = 0; i < count; ++i)
    {
        const SIZE size = measure(*_candidateList.GetAt(_first + i));
        const int width = _expanded ? cellWidth : min(limit, 2 * _inset + _numberWidth + max(em, static_cast<int>(size.cx)));
        // 長詞超過螢幕可用寬度時換行，保留原有選字鍵和頁碼。
        if (x > margin && (_expanded ? i % columns == 0 : x + width > margin + limit))
        {
            x = margin;
            y += row + gap;
        }
        _cells.push_back({ x, y, x + width, y + row });
        right = max(right, x + width);
        x += width + gap;
    }
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    _height = y + row + margin;
    _width = right + margin + controls;
    if (controls)
    {
        _toggle = { right, margin, right + row, margin + row };
        if (_maxTop && rows > 1)
        {
            _track = { right, _toggle.bottom + gap, right + row, _height - margin };
            const int length = _track.bottom - _track.top;
            const int thumb = min(length - 1, max(2 * _inset, MulDiv(length, rows, _PageIndex.Count())));
            const int top = _track.top + MulDiv(length - thumb, _topRow, _maxTop);
            _thumb = { _track.left, top, _track.right, top + thumb };
        }
    }
    int left = _x, top = _y;
    if (located && hwnd && IsWindowVisible(hwnd))
    {
        if (follow)
        {
            RECT bounds = { 0, 0, _width, _height };
            POINT pos = {};
            if (SUCCEEDED(_GetWindowExtent(&_anchor, &bounds, &pos)))
            {
                left = pos.x;
                top = pos.y;
            }
        }
        const RECT& work = monitor.rcWork;
        left = max(work.left, min(left, work.right - _width));
        top = max(work.top, min(top, work.bottom - _height));
    }
    RECT client = {};
    _GetClientRect(&client);
    if (client.right - client.left != _width || client.bottom - client.top != _height || left != _x || top != _y)
    {
        _x = left;
        _y = top;
        CBaseWindow::_Resize(left, top, _width, _height);
    }
}

void CHorizontalCandidateWindow::_OnPaint(HDC dc, PAINTSTRUCT* paint)
{
    if (!dc || !paint) return;
    if (_brshBkColor) FillRect(dc, &paint->rcPaint, _brshBkColor);
    UINT page = 0;
    if (!_pIndexRange || FAILED(_GetCurrentPage(&page))) return;
    if (_page != page || _activeFirst != *_PageIndex.GetAt(page) || _layoutDpi != CConfig::GetDpiForHwnd(_GetWnd()))
        _ResizeWindow();

    const int saved = SaveDC(dc);
    SelectObject(dc, Global::defaultlFontHandle);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, GetStockObject(NULL_PEN));
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, _crSelectedBkColor);
    const UINT flags = DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX;
    const UINT columns = static_cast<UINT>(_pIndexRange->Count());
    if (_expanded && columns)
    {
        const COLORREF separatorColor = RGB(
            (GetRValue(_crBkColor) * 7 + GetRValue(_crTextColor)) / 8,
            (GetGValue(_crBkColor) * 7 + GetGValue(_crTextColor)) / 8,
            (GetBValue(_crBkColor) * 7 + GetBValue(_crTextColor)) / 8);
        HBRUSH line = CreateSolidBrush(separatorColor);
        for (size_t i = columns; line && i < _cells.size(); i += columns)
        {
            int y = (_cells[i].top + _cells[i - 1].bottom) / 2;
            RECT separator = { _cells.front().left, y, _cells[columns - 1].right, y + 1 };
            FillRect(dc, &separator, line);
        }
        if (line) DeleteObject(line);
    }
    Emoji::Font emojiFont(dc);
    for (UINT i = 0; i < _cells.size() && columns &&
        _first + i < _candidateList.Count(); ++i)
    {
        RECT cell = _cells[i];
        const bool selected = _currentSelection == static_cast<INT>(_first + i);
        if (selected)
            RoundRect(dc, cell.left, cell.top, cell.right, cell.bottom, _inset * 2, _inset * 2);
        cell.left += _inset;
        cell.right -= _inset;
        RECT label = cell;
        label.right = label.left + _numberWidth;
        if (_first + i >= _activeFirst && _first + i - _activeFirst < columns)
        {
            const WCHAR key = _KeyLabel(_first + i - _activeFirst, _first + i);
            SetTextColor(dc, selected ? _crSelectedTextColor : _crNumberColor);
            DrawTextW(dc, &key, 1, &label, flags);
        }
        cell.left = label.right;
        const std::wstring text = CandidateDisplayText(_candidateList.GetAt(_first + i)->_ItemString);
        SetTextColor(dc, selected ? _crSelectedTextColor : _crTextColor);
        emojiFont.Use(_candidateList.GetAt(_first + i)->_IsEmoji);
        if (!text.empty())
            DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &cell, flags | DT_CENTER | DT_END_ELLIPSIS);
        emojiFont.Use(false);
    }
    if (_PageIndex.Count() > 1)
    {
        const int edge = _toggle.left;
        SetDCBrushColor(dc, RGB(
            (GetRValue(_crBkColor) * 7 + GetRValue(_crTextColor)) / 8,
            (GetGValue(_crBkColor) * 7 + GetGValue(_crTextColor)) / 8,
            (GetBValue(_crBkColor) * 7 + GetBValue(_crTextColor)) / 8));
        Rectangle(dc, edge - 1, _inset, edge + 1, _height - _inset);
        DrawControls(dc);
    }
    RestoreDC(dc, saved);
}

void CHorizontalCandidateWindow::DrawControls(HDC dc)
{
    const int middle = (_toggle.top + _toggle.bottom) / 2;
    if (!IsRectEmpty(&_track))
    {
        const int x = (_track.left + _track.right) / 2;
        const int half = max(2, _inset / 2);
        SetDCBrushColor(dc, RGB(
            (GetRValue(_crBkColor) * 7 + GetRValue(_crTextColor)) / 8,
            (GetGValue(_crBkColor) * 7 + GetGValue(_crTextColor)) / 8,
            (GetBValue(_crBkColor) * 7 + GetBValue(_crTextColor)) / 8));
        RoundRect(dc, x - half, _track.top, x + half, _track.bottom, half * 2, half * 2);
        SetDCBrushColor(dc, _crNumberColor);
        RoundRect(dc, x - half, _thumb.top, x + half, _thumb.bottom, half * 2, half * 2);
    }
    const int r = max(4, _inset * 3 / 4);
    HPEN pen = CreatePen(PS_SOLID, max(2, _inset / 3), _crTextColor);
    if (!pen) return;
    HGDIOBJ old = SelectObject(dc, pen);
    const int x = (_toggle.left + _toggle.right) / 2;
    const int dy = _expanded ? -r : r;
    POINT toggle[] = { {x - r, middle - dy / 2}, {x, middle + dy / 2}, {x + r, middle - dy / 2} };
    Polyline(dc, toggle, 3);
    SelectObject(dc, old);
    DeleteObject(pen);
}

int CHorizontalCandidateWindow::HitTest(POINT point) const
{
    if (PtInRect(&_toggle, point)) return Toggle;
    if (PtInRect(&_track, point)) return Track;
    for (size_t i = 0; i < _cells.size(); ++i)
        if (PtInRect(&_cells[i], point)) return static_cast<int>(i);
    return Outside;
}

void CHorizontalCandidateWindow::ScrollTo(int y)
{
    const int travel = (_track.bottom - _track.top) - (_thumb.bottom - _thumb.top);
    if (!_maxTop || travel <= 0 || _dragOffset < 0) return;
    const int offset = max(0, min(travel, y - _track.top - _dragOffset));
    const UINT target = MulDiv(offset, _maxTop, travel);
    if (target == _topRow) return;
    const int delta = static_cast<int>(target) - static_cast<int>(_topRow);
    if (_MovePage(delta, FALSE))
    {
        _topRow = target;
        _ResizeWindow();
        _InvalidateRect();
    }
}

void CHorizontalCandidateWindow::_OnMouseMove(POINT point)
{
    if (_pressed && (GetKeyState(VK_LBUTTON) & 0x8000))
    {
        if (!_moving && abs(point.x - _grab.x) < GetSystemMetrics(SM_CXDRAG) &&
            abs(point.y - _grab.y) < GetSystemMetrics(SM_CYDRAG)) return;
        _moving = true;
        POINT cursor = point;
        if (!ClientToScreen(_GetWnd(), &cursor)) return;
        MONITORINFO monitor = { sizeof(monitor) };
        if (!GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &monitor)) return;
        const RECT& work = monitor.rcWork;
        const int x = max(work.left, min(cursor.x - _grab.x, work.right - _width));
        const int y = max(work.top, min(cursor.y - _grab.y, work.bottom - _height));
        if (x != _x || y != _y)
        {
            _placed = true;
            CCandidateWindow::_Move(x, y);
        }
        SetCursor(LoadCursor(nullptr, IDC_SIZEALL));
        return;
    }
    _pressed = _moving = false;
    if (_dragOffset >= 0)
    {
        if (GetKeyState(VK_LBUTTON) & 0x8000) ScrollTo(point.y);
        else _dragOffset = -1;
    }
    const int hit = HitTest(point);
    SetCursor(LoadCursor(nullptr, hit == Outside ? IDC_ARROW : IDC_HAND));
}

void CHorizontalCandidateWindow::_OnLButtonDown(POINT point)
{
    UINT page = 0;
    if (FAILED(_GetCurrentPage(&page))) return;
    if (page != _page || _activeFirst != *_PageIndex.GetAt(page)) _ResizeWindow();
    const int hit = HitTest(point);
    _moving = _pressed = false;
    _dragOffset = -1;
    if (hit == Toggle)
    {
        SetExpanded(!_expanded);
        return;
    }
    if (hit == Track)
    {
        _dragOffset = point.y - _thumb.top;
        if (!PtInRect(&_thumb, point))
        {
            _dragOffset = (_thumb.bottom - _thumb.top) / 2;
            ScrollTo(point.y);
        }
        if (_GetWnd() && !_IsCapture()) SetCapture(_GetWnd());
        return;
    }
    if (point.x < 0 || point.y < 0 || point.x >= _width || point.y >= _height)
    {
        if (_pfnCallback) _pfnCallback(_pObj, CANDWND_ACTION::CAND_CANCEL);
        return;
    }
    _pressed = true;
    _grab = point;
    _pressedIndex = hit < 0 ? -1 : static_cast<int>(_first) + hit;
    if (_GetWnd() && !_IsCapture()) SetCapture(_GetWnd());
}

void CHorizontalCandidateWindow::_OnLButtonUp(POINT point)
{
    const bool click = _pressed && !_moving;
    if (_GetWnd() && GetCapture() == _GetWnd()) ReleaseCapture();
    _pressed = _moving = false;
    _dragOffset = -1;
    if (!click || !_pfnCallback || _pressedIndex < 0 ||
        abs(point.x - _grab.x) >= GetSystemMetrics(SM_CXDRAG) ||
        abs(point.y - _grab.y) >= GetSystemMetrics(SM_CYDRAG)) return;
    const int hit = HitTest(point);
    if (hit >= 0 && static_cast<int>(_first) + hit == _pressedIndex &&
        _MoveSelection(_pressedIndex - _currentSelection, FALSE))
        _pfnCallback(_pObj, CANDWND_ACTION::CAND_ITEM_SELECT);
}
