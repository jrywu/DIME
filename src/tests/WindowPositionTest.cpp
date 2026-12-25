// WindowPositionTest.cpp
// Tests for the position of the candidate list and the notifications (issue #162).
// The tests only calculate. They do not make a window, and they do not read the monitors of the computer.

#include "pch.h"
#include "../Globals.h"
#include "../BaseWindow.h"
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace DIMEUnitTests
{
    namespace
    {
        const LONG gap = SHADOW_SPREAD / 2;

        RECT Fit(const RECT& text, const RECT& work, SIZE size)
        {
            const RECT window = { 0, 0, size.cx, size.cy };
            POINT place = { -99999, -99999 };
            CBaseWindow::CalcFitPointAroundTextExtent(&text, &work, &window, &place);
            return { place.x, place.y, place.x + size.cx, place.y + size.cy };
        }

        bool Inside(const RECT& work, const RECT& window)
        {
            return window.left >= work.left && window.top >= work.top && window.right <= work.right && window.bottom <= work.bottom;
        }

        bool OnLine(const RECT& text, const RECT& window)
        {
            return window.top < text.bottom && window.bottom > text.top;
        }

        std::wstring Describe(const wchar_t* problem, const RECT& text, const RECT& work, const RECT& window)
        {
            wchar_t line[256];
            swprintf_s(line, L"%s: text (%ld,%ld,%ld,%ld), work area (%ld,%ld,%ld,%ld), window (%ld,%ld,%ld,%ld)", problem,
                text.left, text.top, text.right, text.bottom, work.left, work.top, work.right, work.bottom,
                window.left, window.top, window.right, window.bottom);
            return line;
        }

        struct Screen { RECT work; int dpi; };

        // Primary, left with negative coordinates, right, above, and a tall monitor below. Each has the taskbar at each side.
        std::vector<Screen> Screens()
        {
            const RECT monitors[] = { { 0, 0, 1920, 1080 }, { -2560, -200, 0, 1240 }, { 1920, 0, 5760, 2160 },
                                      { 300, -1080, 2220, 0 }, { 0, 1080, 1080, 3000 } };
            std::vector<Screen> screens;
            for (const RECT& monitor : monitors)
                for (const int dpi : { 96, 120, 144, 168, 192 })
                    for (int side = 0; side < 4; ++side)
                    {
                        RECT work = monitor;
                        const LONG taskbar = MulDiv(48, dpi, 96);
                        if (side == 0) work.left += taskbar;
                        if (side == 1) work.top += taskbar;
                        if (side == 2) work.right -= taskbar;
                        if (side == 3) work.bottom -= taskbar;
                        screens.push_back({ work, dpi });
                    }
            return screens;
        }

        // A caret, and a composition, at 13 x 13 places from edge to edge.
        std::vector<RECT> Texts(const Screen& screen)
        {
            const LONG height = MulDiv(20, screen.dpi, 96);
            const LONG width = MulDiv(60, screen.dpi, 96);
            const RECT& work = screen.work;
            std::vector<RECT> texts;
            for (int column = 0; column <= 12; ++column)
                for (int row = 0; row <= 12; ++row)
                {
                    const LONG x = work.left + (work.right - work.left - 1) * column / 12;
                    const LONG y = work.top + (work.bottom - work.top - height) * row / 12;
                    texts.push_back({ x, y, x, y + height });
                    texts.push_back({ max(work.left, x - width), y, x, y + height });
                }
            return texts;
        }

        SIZE Scale(SIZE size, int dpi)
        {
            return { MulDiv(size.cx, dpi, 96), MulDiv(size.cy, dpi, 96) };
        }

        // One row, five rows, the vertical list, a row with long phrases, and a row that is wider than most monitors.
        const SIZE lists[] = { { 480, 46 }, { 520, 226 }, { 150, 330 }, { 1500, 46 }, { 2600, 46 } };
    }

    TEST_CLASS(WindowPositionTests)
    {
    public:
        // The picture of issue #162: 1920 pixels, the text directly above the taskbar, and a list of 1400 pixels.
        // The old code put the list at x = -987, and the candidates 1 to 8 were out of the screen.
        TEST_METHOD(Issue162_WideListNearTheBottomLeftCorner)
        {
            const RECT work = { 0, 0, 1920, 1032 };
            const RECT text = { 413, 990, 543, 1020 };
            const RECT list = Fit(text, work, { 1400, 106 });
            Assert::AreEqual(520L, list.left, L"The list moves left only as much as necessary");
            Assert::AreEqual(text.top - gap, list.bottom, L"The list is above the text line");
        }

        TEST_METHOD(Issue162_ListWithRoomStaysAtTheCaret)
        {
            const RECT work = { 0, 0, 1920, 1032 };
            const RECT text = { 413, 300, 543, 330 };
            const RECT below = Fit(text, work, { 600, 106 });
            Assert::AreEqual(543L, below.left);
            Assert::AreEqual(330 + gap, below.top);
            const RECT area = { 100, 300, 900, 330 }; // Wider than the list: the complete line of the program.
            Assert::AreEqual(100L, Fit(area, work, { 600, 106 }).left);
        }

        TEST_METHOD(Issue162_ListWiderThanTheScreenShowsTheFirstCandidate)
        {
            const RECT work = { -1080, 48, 0, 1920 };
            for (const LONG x : { -1080L, -500L, -1L })
            {
                const RECT text = { x, 1880, x, 1910 };
                const RECT list = Fit(text, work, { 1400, 106 });
                Assert::AreEqual(work.left, list.left);
                Assert::AreEqual(text.top - gap, list.bottom);
            }
        }

        // A list that is too high for the two sides of the line goes beside the text.
        TEST_METHOD(Issue162_HighListGoesBesideTheText)
        {
            const RECT work = { 0, 0, 1366, 728 };
            const RECT left = { 100, 350, 160, 390 };
            RECT list = Fit(left, work, { 300, 660 });
            Assert::AreEqual(160L, list.left);
            Assert::IsTrue(Inside(work, list));
            const RECT right = { 1200, 350, 1260, 390 };
            list = Fit(right, work, { 300, 660 });
            Assert::AreEqual(1200L, list.right);
            Assert::IsTrue(Inside(work, list));
        }

        // Text that a program moved out of the screen.
        TEST_METHOD(Issue162_TextOutsideTheWorkArea)
        {
            const RECT work = { -1920, -100, 0, 940 };
            for (const RECT& text : { RECT{ -1000, -400, -940, -380 }, RECT{ -1000, 1200, -940, 1220 },
                                      RECT{ -2300, 100, -2240, 120 }, RECT{ 300, 100, 360, 120 } })
            {
                const RECT list = Fit(text, work, { 700, 60 });
                Assert::IsTrue(Inside(work, list), Describe(L"Outside the work area", text, work, list).c_str());
            }
        }

        TEST_METHOD(Issue162_AllScreensAndLists)
        {
            for (const Screen& screen : Screens())
                for (const RECT& text : Texts(screen))
                    for (const SIZE& size : lists)
                    {
                        const RECT& work = screen.work;
                        const SIZE scaled = Scale(size, screen.dpi);
                        const RECT list = Fit(text, work, scaled);
                        const bool fits = scaled.cx <= work.right - work.left;
                        if (fits ? !Inside(work, list) : list.left != work.left || list.top < work.top || list.bottom > work.bottom)
                            Assert::Fail(Describe(L"Outside the work area", text, work, list).c_str());
                        const bool below = text.bottom + gap + scaled.cy <= work.bottom;
                        const bool above = text.top - gap - scaled.cy >= work.top;
                        if (!below && !above) continue;
                        if (OnLine(text, list))
                            Assert::Fail(Describe(L"The list covers the text line", text, work, list).c_str());
                        if ((list.top >= text.bottom) != below)
                            Assert::Fail(Describe(L"The list is on the wrong side of the line", text, work, list).c_str());
                        if (fits && list.left != min(text.right, work.right - scaled.cx))
                            Assert::Fail(Describe(L"The list moved more than necessary", text, work, list).c_str());
                    }
        }

        // The notifications stay at the left of the list if there is room. The old code put them out of the screen
        // when the list was at the left edge.
        TEST_METHOD(Issue162_NotificationNextToTheList)
        {
            const RECT work = { 0, 0, 1920, 1032 };
            const RECT text = { 413, 990, 543, 1020 };
            const RECT list = { 520, 877, 1920, 983 };
            RECT stack = { 393, 923, 513, 983 };
            Assert::IsFalse(CBaseWindow::FitStackAroundText(text, work, &list, &stack));
            Assert::AreEqual(393L, stack.left);

            const RECT wide = { 0, 877, 1900, 983 };
            stack = { -127, 923, -7, 983 };
            Assert::IsTrue(CBaseWindow::FitStackAroundText(text, work, &wide, &stack));
            Assert::AreEqual(0L, stack.left);
            Assert::AreEqual(877 - gap, stack.bottom);
        }

        TEST_METHOD(Issue162_AllScreensAndNotifications)
        {
            const SIZE stacks[] = { { 60, 30 }, { 110, 67 }, { 400, 30 } }; // The mode, two hints, and a long text.
            for (const Screen& screen : Screens())
                for (const RECT& text : Texts(screen))
                    for (const SIZE& size : lists)
                    {
                        const RECT& work = screen.work;
                        const RECT list = Fit(text, work, Scale(size, screen.dpi));
                        if (!Inside(work, list)) continue;
                        for (const SIZE& unscaled : stacks)
                        {
                            const SIZE stackSize = Scale(unscaled, screen.dpi);
                            // Next to the list.
                            const LONG x = list.left - gap - stackSize.cx;
                            const LONG y = list.top < text.top ? list.bottom - stackSize.cy : list.top;
                            RECT stack = { x, y, x + stackSize.cx, y + stackSize.cy };
                            CBaseWindow::FitStackAroundText(text, work, &list, &stack);
                            RECT common;
                            if (!Inside(work, stack) || OnLine(text, stack) && stack.left <= text.right && stack.right >= text.left)
                                Assert::Fail(Describe(L"The notification has a wrong place", text, work, stack).c_str());
                            if (IntersectRect(&common, &stack, &list))
                                Assert::Fail(Describe(L"The notification covers the list", text, work, stack).c_str());
                            // Without a list. The first notification has room below, but the complete stack can be higher.
                            const RECT first = Fit(text, work, { stackSize.cx, MulDiv(30, screen.dpi, 96) });
                            stack = { first.left, first.top, first.left + stackSize.cx, first.top + stackSize.cy };
                            CBaseWindow::FitStackAroundText(text, work, nullptr, &stack);
                            if (!Inside(work, stack) || OnLine(text, stack))
                                Assert::Fail(Describe(L"The notification has a wrong place without a list", text, work, stack).c_str());
                        }
                    }
        }

        // The right and bottom edges of a RECT belong to the next monitor.
        TEST_METHOD(Issue162_TextAtTheEdgeSelectsItsOwnMonitor)
        {
            const POINT atEdge = CBaseWindow::TextPoint({ -60, 1000, 0, 1080 });
            Assert::AreEqual(-1L, atEdge.x);
            Assert::AreEqual(1079L, atEdge.y);
            const POINT caret = CBaseWindow::TextPoint({ 0, 0, 0, 20 });
            Assert::AreEqual(0L, caret.x);
            Assert::AreEqual(19L, caret.y);
        }
    };
}
