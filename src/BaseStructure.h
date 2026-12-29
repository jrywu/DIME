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
#ifndef DIMEBASESTRUCTURE_H
#define DIMEBASESTRUCTURE_H

#pragma once
#include <string>
#include <vector>
#include <map>
#include <iostream>
#include <shellscalingapi.h>
#include "stdafx.h"
#include "assert.h"

using std::cout;
using std::endl;
using std::map;

typedef  map <WCHAR, PWCH> _T_RadicalMap;
typedef  map <WCHAR, DWORD_PTR> _T_RadicalIndexMap;
typedef  HRESULT(__stdcall * _T_GetDpiForMonitor)(HMONITOR hmonitor, MONITOR_DPI_TYPE dpiType, UINT *dpiX, UINT *dpiY);
typedef  int (WINAPI * _T_GetSystemMetricsForDpi)(int nIndex, UINT dpi);
typedef  DPI_AWARENESS_CONTEXT (WINAPI * _T_SetThreadDpiAwarenessContext)(DPI_AWARENESS_CONTEXT dpiContext);

//---------------------------------------------------------------------
// DPI scaling helper — scales a 96-DPI baseline value to the given DPI.
// Pure math, no Windows API dependency. Safe on all Windows versions.
//---------------------------------------------------------------------
inline int ScaleForDpi(int baseValue, UINT dpi)
{
    return MulDiv(baseValue, dpi, USER_DEFAULT_SCREEN_DPI);
}


//---------------------------------------------------------------------
// defined keyword
//---------------------------------------------------------------------
template<class VALUE>
struct _DEFINED_KEYWORD
{
    LPCWSTR _pwszKeyword;
    VALUE _value;
};


struct _DAYI_ADDRESS_DIRECT_INPUT
{
    WCHAR _Code;
    WCHAR _AddressChar;
};

//---------------------------------------------------------------------
// enum
//---------------------------------------------------------------------

enum class DICTIONARY_TYPE
{
	TTS_DICTIONARY,
	INI_DICTIONARY,
	CIN_DICTIONARY,
	LIME_DICTIONARY
};

enum class KEYSTROKE_CATEGORY
{
    CATEGORY_NONE = 0,
    CATEGORY_COMPOSING,
    CATEGORY_CANDIDATE,
    CATEGORY_PHRASE,
    CATEGORY_PHRASEFROMKEYSTROKE,
    CATEGORY_INVOKE_COMPOSITION_EDIT_SESSION
};

enum class PHONETIC_KEYBOARD_LAYOUT
{
	PHONETIC_STANDARD_KEYBOARD_LAYOUT = 0,
	PHONETIC_ETEN_KEYBOARD_LAYOUT = 1
};

enum class IME_SHIFT_MODE
{
	IME_BOTH_SHIFT = 0,
	IME_RIGHT_SHIFT_ONLY,
	IME_LEFT_SHIFT_ONLY,
	IME_NO_SHIFT
};

enum class DOUBLE_SINGLE_BYTE_MODE
{
	DOUBLE_SINGLE_BYTE_SHIFT_SPACE = 0,
	DOUBLE_SINGLE_BYTE_ALWAYS_SINGLE,
	DOUBLE_SINGLE_BYTE_ALWAYS_DOUBLE
};

enum class IME_SHIFT_ENGLISH_DIGIT_MODE
{
	SHIFT_ENGLISH_DIGIT_CAPS_OFF_SYMBOL = 0,  // CapsLock OFF → symbol (!), ON → digit (1) — default
	SHIFT_ENGLISH_DIGIT_CAPS_OFF_DIGIT,        // CapsLock OFF → digit (1), ON → symbol (!)
	SHIFT_ENGLISH_DIGIT_ALWAYS_SYMBOL          // always symbol regardless of CapsLock
};

enum class IME_SHIFT_ENGLISH_PUNCTUATION_MODE
{
	CAPS_OFF_BASE = 0,
	CAPS_OFF_SHIFTED,
	ALWAYS_SHIFTED
};

enum class BEEP_TYPE
{
	BEEP_COMPOSITION_ERROR = 0,
	BEEP_WARNING,
	BEEP_ON_CANDI
};
enum class KEYSTROKE_FUNCTION
{
    FUNCTION_NONE = 0,
    FUNCTION_INPUT,
    FUNCTION_INPUT_AND_CONVERT,
    FUNCTION_INPUT_AND_CONVERT_WILDCARD,

    FUNCTION_CANCEL,
    FUNCTION_FINALIZE_TEXTSTORE,
    FUNCTION_FINALIZE_TEXTSTORE_AND_INPUT,
    FUNCTION_FINALIZE_CANDIDATELIST,
    FUNCTION_FINALIZE_CANDIDATELIST_AND_INPUT,
    FUNCTION_CONVERT,
    FUNCTION_CONVERT_WILDCARD,
    FUNCTION_CONVERT_ARRAY_PHRASE,
    FUNCTION_CONVERT_ARRAY_PHRASE_WILDCARD,
    FUNCTION_SELECT_BY_NUMBER,
    FUNCTION_BACKSPACE,
    FUNCTION_MOVE_LEFT,
    FUNCTION_MOVE_RIGHT,
    FUNCTION_MOVE_UP,
    FUNCTION_MOVE_DOWN,
    FUNCTION_MOVE_PAGE_UP,
    FUNCTION_MOVE_PAGE_DOWN,
    FUNCTION_MOVE_PAGE_TOP,
    FUNCTION_MOVE_PAGE_BOTTOM,

    // Function Double/Single byte
    FUNCTION_DOUBLE_SINGLE_BYTE,

    // Function Punctuation
    FUNCTION_ADDRESS_DIRECT_INPUT,

    // Function Shift+letter for English input (inverted case)
    FUNCTION_SHIFT_ENGLISH_INPUT,

    // 大易二碼模式的按鍵。核心決定每個按鍵的動作。
    FUNCTION_DAYI_TWO_KEY
};

//---------------------------------------------------------------------
// candidate list
//---------------------------------------------------------------------
enum class CANDIDATE_MODE
{
    CANDIDATE_NONE = 0,
    CANDIDATE_ORIGINAL,
    CANDIDATE_PHRASE,
    CANDIDATE_INCREMENTAL,
    //CANDIDATE_WITH_NEXT_COMPOSITION
};

//---------------------------------------------------------------------
// IME MODE
//---------------------------------------------------------------------
enum class IME_MODE
{
    IME_MODE_DAYI = 0,
	IME_MODE_ARRAY,
	IME_MODE_PHONETIC,
	IME_MODE_GENERIC,
	IME_MODE_CANGJIE,
	IME_MODE_NONE
};

//---------------------------------------------------------------------
// ARRAY SCOPE
//---------------------------------------------------------------------
enum class ARRAY_SCOPE
{
	ARRAY30_UNICODE_EXT_A = 0,
	ARRAY30_UNICODE_EXT_AB,
	ARRAY30_UNICODE_EXT_ABCD,
	ARRAY30_UNICODE_EXT_A_TO_J,
	ARRAY40_BIG5,
	ARRAY30_BIG5 = 5,   // Big5-only filter for Array 30
};


//---------------------------------------------------------------------
// SEARCH SECTION
//---------------------------------------------------------------------
enum class SEARCH_SECTION
{
    SEARCH_SECTION_TEXT = 0,
	SEARCH_SECTION_SYMBOL,
	SEARCH_SECTION_PHRASE,
	SEARCH_SECTION_PRHASE_FROM_KEYSTROKE
};

//---------------------------------------------------------------------
// NOTIFY_TYPE
//---------------------------------------------------------------------
// Each value is also a slot index into CUIPresenter::_pNotifyWnds.
// Co-existing slots (today: only NOTIFY_REVERSE_LOOKUP + NOTIFY_SPECIAL_CODE) stack
// at the caret anchor. Order is layout order (slot 0 closest to anchor).
enum class NOTIFY_TYPE
{
	NOTIFY_CHN_ENG = 0,        // 中文/英數, 全形/半形, 簡/繁 — mutually exclusive in slot 0
	NOTIFY_SINGLEDOUBLEBYTE,
	NOTIFY_BEEP,               // sound only — slot reserved but no window instantiated
	NOTIFY_REVERSE_LOOKUP,     // 反查根 / wildcard key code
	NOTIFY_SPECIAL_CODE,       // Array 特別碼
	NOTIFY_COMPOSING,          // 遊戲降级模式的自繪組字列（host 無 text store 時，字根改顯示在此通知插槽）
	NOTIFY_COUNT               // sentinel — array size, not a real type
};

enum class NUMERIC_PAD
{
    NUMERIC_PAD_NUMERIC = 0,
    NUMERIC_PAD_NUMERIC_COMPOSITION,
    NUMERIC_PAD_NUMERIC_COMPOSITION_ONLY,

};

enum class PROCESS_INTEGRITY_LEVEL
{
	PROCESS_INTEGRITY_LEVEL_HIGH,
	PROCESS_INTEGRITY_LEVEL_LOW,
	PROCESS_INTEGRITY_LEVEL_MEDIUM,
	PROCESS_INTEGRITY_LEVEL_UNKNOWN,
	PROCESS_INTEGRITY_LEVEL_SYSTEM
};

//---------------------------------------------------------------------
// structure
//---------------------------------------------------------------------
struct _KEYSTROKE_STATE
{
    KEYSTROKE_CATEGORY Category;
    KEYSTROKE_FUNCTION Function;
};


BOOL CLSIDToString(REFGUID refGUID, _Out_writes_ (39) WCHAR *pCLSIDString);

HRESULT SkipWhiteSpace(LCID locale, _In_ LPCWSTR pwszBuffer, DWORD_PTR dwBufLen, _Out_ DWORD_PTR *pdwIndex);
HRESULT FindChar(WCHAR wch, _In_ LPCWSTR pwszBuffer, DWORD_PTR dwBufLen, _Out_ DWORD_PTR *pdwIndex);

BOOL IsSpace(LCID locale, WCHAR wch);

template<class T>
class CDIMEArray

{
    typedef typename std::vector<T> CDIMEInnerArray;
    typedef typename std::vector<T>::iterator CDIMEInnerIter;

public:
    CDIMEArray(): _innerVect()
    {
    }

    explicit CDIMEArray(size_t count): _innerVect(count)
    {
    }

    virtual ~CDIMEArray()
    {
    }

    inline T* GetAt(size_t index)
    {
        assert(index >= 0);
        assert(index < _innerVect.size());

        T& curT = _innerVect.at(index);

        return &(curT);
    }

    inline const T* GetAt(size_t index) const
    {
        assert(index >= 0);
        assert(index < _innerVect.size());

        return &_innerVect.at(index);
    }

    void RemoveAt(size_t index)
    {
        assert(index >= 0);
        assert(index < _innerVect.size());

        CDIMEInnerIter iter = _innerVect.begin();
        _innerVect.erase(iter + index);
    }

    UINT Count() const 
    { 
        return static_cast<UINT>(_innerVect.size());
    }

    T* Append()
    {
        T newT = T(); // Initialize newT with a default constructor or value.
        _innerVect.push_back(newT);
        T& backT = _innerVect.back();

        return &(backT);
    }

    void reserve(size_t Count)
    {
        _innerVect.reserve(Count);
    }

    void Clear()
    {
        _innerVect.clear();
    }

private:
    CDIMEInnerArray _innerVect;
};


struct _KEYSTROKE
{
    UINT Index;
    WCHAR Printable;
    WCHAR CandIndex;
    UINT VirtualKey;
    UINT Modifiers;
    KEYSTROKE_FUNCTION Function;

    _KEYSTROKE()
    {
        Index = 0;
        Printable = '\0';
        CandIndex = '\0';
        VirtualKey = 0;
        Modifiers = 0;
        Function = KEYSTROKE_FUNCTION::FUNCTION_NONE;
    }
};

class CCandidateRange
{
public:
    CCandidateRange(void);
    ~CCandidateRange(void);

    BOOL IsRange(UINT vKey, WCHAR Printable, UINT Modifiers, CANDIDATE_MODE candidateMode);
    int GetIndex(UINT vKey, WCHAR Printable, UINT Modifiers, CANDIDATE_MODE candidateMode);

    inline int Count() const 
    { 
        return _CandidateListIndexRange.Count(); 
    }
    inline _KEYSTROKE *GetAt(int index)
    { 
        return _CandidateListIndexRange.GetAt(index); 
    }
    inline _KEYSTROKE *Append()
    { 
        return _CandidateListIndexRange.Append(); 
    }
	inline void *Clear() 
    { 
		_CandidateListIndexRange.Clear(); 
		return nullptr;
    }
private:
    CDIMEArray<_KEYSTROKE> _CandidateListIndexRange;
};

class CStringRange
{
public:
    CStringRange();
    ~CStringRange();

    const WCHAR *Get() const;
    const DWORD_PTR GetLength() const;
    void Clear();
    CStringRange& Set(const WCHAR *pwch, DWORD_PTR dwLength);
    CStringRange& Set(CStringRange &sr);
    CStringRange& operator=(const CStringRange& sr);
    void CharNext(_Inout_ CStringRange* pCharNext);
    static int Compare(LCID locale, _In_ CStringRange* pString1, _In_ CStringRange* pString2);
    static BOOL WildcardCompare(LCID locale, _In_ CStringRange* stringWithWildcard, _In_ CStringRange* targetString);

protected:
    DWORD_PTR _stringBufLen;         // Length is in character count.
    const WCHAR *_pStringBuf;    // Buffer which is not add zero terminate.
};

//---------------------------------------------------------------------
// CCandidateListItem
//	_ItemString - candidate string
//	_FindKeyCode - tailing string
//---------------------------------------------------------------------
struct CCandidateListItem
{
    CStringRange _ItemString;
    CStringRange _FindKeyCode;
	int _WordFrequency = 0;
	bool _IsEmoji = false; // The windows draw this item with the emoji font. DIME learns no word from it.

	CCandidateListItem& operator =( const CCandidateListItem& rhs)
	{
		_ItemString = rhs._ItemString;
		_FindKeyCode = rhs._FindKeyCode;
		_WordFrequency = rhs._WordFrequency;
		_IsEmoji = rhs._IsEmoji;
		return *this;
	}
};

// 清單中顯示的文字。換行顯示為 ⏎，送出的仍是原文。
// GDI 一次最多測量 8192 個單位，而且清單放不下這麼長的文字，因此只取開頭。
inline std::wstring CandidateDisplayText(const CStringRange& item, size_t most = 1024)
{
	std::wstring text;
	const WCHAR* const source = item.Get();
	const size_t length = source ? item.GetLength() : 0;
	for (size_t i = 0; i < length && text.size() < most; ++i)
	{
		const WCHAR unit = source[i];
		if (unit == L'\n' && i && source[i - 1] == L'\r') continue;
		text.push_back((unit >= L'\n' && unit <= L'\r') || unit == 0x85 || unit == 0x2028 || unit == 0x2029 ? L'\x23CE' : unit);
	}
	return text;
}

struct LanguageProfileInfo
{
	CLSID	clsid;
	GUID	guidProfile;
	PWCH	description;
};
#endif
