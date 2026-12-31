// Caret position log (issue #141).
//
// Built only with /p:DiagnosticLogging=true or /p:CaretPositionLog=true. A normal build has no log.
// Each line has window positions and system values only. It never has keys, compositions,
// candidates, committed or document text, window titles, user names or full paths.
// The file is %APPDATA%\DIME\caret-position.txt and it stays on the computer.
#pragma once

#ifdef DIME_CARET_LOG

#include <windows.h>

namespace CaretPositionLog
{
    // Keeps the last ITfContextView::GetTextExt result of this thread. from: "layout" or "probe".
    void TextExt(_In_z_ const wchar_t* from, HRESULT hr, const RECT& rect, BOOL clipped);

    // Writes one line for one placement.
    // window: "candidate" or "notify". source: the position that DIME used.
    // used and saved are screen rectangles. candidate and notify are the final window rectangles.
    void Placement(_In_z_ const wchar_t* window, _In_z_ const wchar_t* source,
        _In_opt_ const RECT* used, _In_opt_ const RECT* saved,
        _In_opt_ const RECT* candidate, _In_opt_ const RECT* notify);
}

#define CARET_LOG_TEXTEXT(from, hr, rect, clipped) CaretPositionLog::TextExt(from, hr, rect, clipped)

#else

#define CARET_LOG_TEXTEXT(from, hr, rect, clipped) ((void)0)

#endif
