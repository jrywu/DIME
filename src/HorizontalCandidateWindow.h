#pragma once
#include "CandidateWindow.h"
#include <vector>

// 沿用候選字、選取狀態和分頁資料。繪製和滑鼠選字共用同一組座標。
class CHorizontalCandidateWindow final : public CCandidateWindow
{
public:
    using CCandidateWindow::CCandidateWindow;
    bool _IsHorizontal() const override { return true; }
    UINT _GetWidth() override { return _width; }
    void _ResizeWindow() override;
    void _SetScrollInfo(int, int) override;
    void _Move(int x, int y) override;
    bool _HandleGridKey(UINT key) override;
    bool _IsGridExpanded() const override { return _expanded; }
    bool _HandleGridWheel(int delta) override;
    void _SetGridAnchor(const RECT& anchor) override { _anchor = anchor; _anchored = true; }
    void _OnPaint(HDC dc, PAINTSTRUCT* paint) override;
    void _OnLButtonDown(POINT point) override;
    void _OnLButtonUp(POINT point) override;
    void _OnMouseMove(POINT point) override;

private:
    // 滾輪和預選只移動反白位置，保留每列的起始索引。
    BOOL _AdjustPageIndexForSelection() override { return TRUE; }
    BOOL _CreateVScrollWindow() override { return TRUE; }
    int HitTest(POINT point) const;
    void DrawControls(HDC dc);
    void ScrollTo(int y);
    UINT _topRow = 0, _maxTop = 0;
    int _dragOffset = -1;
    int _wheelDelta = 0, _lastWheelSelection = -1;
    UINT _wheelColumn = 0;
    std::vector<RECT> _cells;
    RECT _track = {}, _thumb = {}, _toggle = {}, _anchor = {};
    bool _expanded = false, _anchored = false;
    int _pressedIndex = -1;
    bool _pressed = false;
    POINT _grab = {};
    bool _moving = false, _placed = false;
    UINT _activeFirst = 0;
    void SetExpanded(bool expanded);
    UINT _page = 0;
    UINT _first = 0;
    int _width = 0, _height = 0;
    int _inset = 0, _numberWidth = 0;
    UINT _layoutDpi = 0;
    enum { Outside = -1, Track = -2, Toggle = -3 };
};
