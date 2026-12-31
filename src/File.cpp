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
#include "Globals.h"
#include "Private.h"
#include "File.h"
#include "PhoneticNewReadings.h"
#include <unordered_map>
#include "BaseStructure.h"
#include <algorithm>
#include <ShlObj.h>   // SHGetSpecialFolderPathW — used by CMemoryFile::BuildCachePath

//---------------------------------------------------------------------
//
// ctor
//
//---------------------------------------------------------------------

CFile::CFile(UINT codePage)
{
    _codePage = codePage;
    _fileHandle = nullptr;
    _pReadBuffer = nullptr;
    _fileSize = 0;
    _filePosPointer = 0;
    _pFileName = nullptr;
    memset(&_timeStamp, 0, sizeof(_timeStamp));

}

//---------------------------------------------------------------------
//
// dtor
//
//---------------------------------------------------------------------

CFile::~CFile()
{
    if (_pReadBuffer)
    {
        delete [] _pReadBuffer;
        _pReadBuffer = nullptr;
    }
    if (_fileHandle)
    {
        CloseHandle(_fileHandle);
        _fileHandle = nullptr;
    }
    if (_pFileName)
    {
        delete [] _pFileName;
        _pFileName = nullptr;
    }
}

//---------------------------------------------------------------------
//
// CreateFile
//
//---------------------------------------------------------------------

BOOL CFile::CreateFile(_In_ PCWSTR pFileName, DWORD desiredAccess,
DWORD creationDisposition,
DWORD sharedMode, _Inout_opt_ LPSECURITY_ATTRIBUTES lpSecurityAttributes, DWORD flagsAndAttributes, _Inout_opt_ HANDLE templateFileHandle)
{
	debugPrint(L" CFile::CreateFile() filename = %s", pFileName);
    size_t fullPathLen = wcslen(pFileName);
    if (!_pFileName)
    {
        _pFileName = new (std::nothrow) WCHAR[ fullPathLen + 1 ];
    }
    if (!_pFileName)
    {
        return FALSE;
    }

    StringCchCopyN(_pFileName, fullPathLen + 1, pFileName, fullPathLen);

	_fileHandle = ::CreateFile(_pFileName, desiredAccess, sharedMode,
        lpSecurityAttributes, creationDisposition, flagsAndAttributes, templateFileHandle);

    if (_fileHandle == INVALID_HANDLE_VALUE)
    {
        return FALSE;
    }

	_wstat(pFileName, & _timeStamp);
    DWORD fileSize = ::GetFileSize(_fileHandle, NULL);
    
    // MS-01: Validate GetFileSize return value
    if (fileSize == INVALID_FILE_SIZE)
    {
        CloseHandle(_fileHandle);
        _fileHandle = INVALID_HANDLE_VALUE;
        return FALSE;
    }
    
    // MS-02: Enforce maximum file size for .cin files
    if (fileSize > Global::MAX_CIN_FILE_SIZE)
    {
        CloseHandle(_fileHandle);
        _fileHandle = INVALID_HANDLE_VALUE;
        return FALSE;
    }
    
    _fileSize = fileSize;

    return TRUE;
}

//---------------------------------------------------------------------
//
// SetupReadBuffer
//
//---------------------------------------------------------------------

BOOL CFile::SetupReadBuffer()
{
	
	debugPrint(L" CFile::CreateFile()");
   
	BOOL ret = TRUE;
	WCHAR* pWideBuffer = nullptr;
	size_t wcharCount = 0;

	DWORD dwNumberOfByteRead = 0;
	if(_fileSize < sizeof(WCHAR) ) 
	{
		ret = FALSE;
		goto errorExit;
	}
	// Safe arithmetic: calculate buffer size safely
	wcharCount = (_fileSize - sizeof(WCHAR)) / sizeof(WCHAR);
	if (wcharCount == 0)
	{
		ret = FALSE;
		goto errorExit;
	}
	
	// Allocate buffer for unicode string (without BOM)
	// A file of odd size is not UTF-16. ReadFile still reads its last byte, so the buffer
	// needs one more WCHAR. IsTextUnicode then rejects the odd length.
	// One more WCHAR holds a zero after the text, so _wtoi and wcstoul stop at the end of the file.
	pWideBuffer = new (std::nothrow) WCHAR[wcharCount + _fileSize % sizeof(WCHAR) + 1];
	if (!pWideBuffer)
	{
		ret = FALSE;
		goto errorExit;
	}

	// Skip unicode byte-order signature and check result
	if (SetFilePointer(_fileHandle, sizeof(WCHAR), NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
	{
		delete [] pWideBuffer;
		ret = FALSE;
		goto errorExit;
	}

	if (!ReadFile(_fileHandle, (LPVOID)pWideBuffer, (DWORD)(_fileSize - sizeof(WCHAR)), &dwNumberOfByteRead, NULL) 
		|| !IsTextUnicode(pWideBuffer, dwNumberOfByteRead, NULL))
	{
		delete [] pWideBuffer;
		ret = FALSE;
		goto errorExit;
	}
	
	pWideBuffer[wcharCount] = L'\0';

	_fileSize -= sizeof(WCHAR);
	delete [] _pReadBuffer;
	_pReadBuffer = pWideBuffer;

errorExit:
	if (_fileHandle)
    {
        CloseHandle(_fileHandle);
        _fileHandle = nullptr;
    }

    return ret;
}

_Ret_maybenull_
const WCHAR* CFile::GetReadBufferPointer(_Inout_opt_ BOOL *fileReloaded)
{
	debugPrint(L" CFile::GetReadBufferPointer()");
	if(fileReloaded) *fileReloaded = FALSE;
	if (!_pReadBuffer)
	{
		if (!SetupReadBuffer())
		{
			return nullptr;
		}
	}
	else
	{
		struct _stat timeStamp;
		if (_wstat(_pFileName, &timeStamp) || //error for retrieving timestamp
			(long(timeStamp.st_mtime>>32) != long(_timeStamp.st_mtime>>32)) ||  // or the timestamp not match previous saved one.
			(long(timeStamp.st_mtime) != long(_timeStamp.st_mtime)) )			// then load the config. skip otherwise
		{
			debugPrint(L"the file is updated and need to reload");
			if (_fileHandle)
			{
				CloseHandle(_fileHandle);
				_fileHandle = nullptr;
			}
			if (CreateFile(_pFileName, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ))	
			{
				delete [] _pReadBuffer;
				_pReadBuffer = nullptr;
				if (!SetupReadBuffer())
				{
					return nullptr;
				}
				if(fileReloaded) *fileReloaded = TRUE;
			}
		}
	}
	return _pReadBuffer;
}

BOOL CFile::IsFileUpdated()
{
	debugPrint(L" CFile::IsFileUpdated()");
	struct _stat timeStamp;
	if (_wstat(_pFileName, &timeStamp) || //error for retrieving timestamp
		(long(timeStamp.st_mtime>>32) != long(_timeStamp.st_mtime>>32)) ||  // or the timestamp not match previous saved one.
		(long(timeStamp.st_mtime) != long(_timeStamp.st_mtime)) )			// then load the config. skip otherwise
		return TRUE;
	else
		return FALSE;
}

//---------------------------------------------------------------------
//
// CTableTextFile
//
//---------------------------------------------------------------------

void CTableTextFile::Release()
{
    delete[] _pReadBuffer;
    _pReadBuffer = nullptr;
    _fileSize = 0;
}

void CTableTextFile::ReleaseMappings()
{
    if (_omitMappings) return;
    _omitMappings = true;
    if (_pReadBuffer) Release();
}

_Ret_maybenull_
const WCHAR* CTableTextFile::GetReadBufferPointer(_Inout_opt_ BOOL* fileReloaded)
{
    if (_pReadBuffer || _fileHandle) return CFile::GetReadBufferPointer(fileReloaded);
    // 內容已釋放，重新開啟檔案。
    if (fileReloaded) *fileReloaded = FALSE;
    if (!GetFileName()) return nullptr;
    const __time64_t before = Modified();
    if (!CreateFile(GetFileName(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ))
    {
        _fileHandle = nullptr;
        _fileSize = 0;
        return nullptr;
    }
    if (!SetupReadBuffer())
    {
        _fileSize = 0;
        return nullptr;
    }
    if (fileReloaded) *fileReloaded = Modified() != before;
    return _pReadBuffer;
}

const WCHAR* CTableTextFile::FullText()
{
    if (_omitMappings)
    {
        _omitMappings = false;
        if (_pReadBuffer) Release();
    }
    return GetReadBufferPointer();
}

BOOL CTableTextFile::SetupReadBuffer()
{
    if (!CFile::SetupReadBuffer()) return FALSE;
    if (!_omitMappings || !_pReadBuffer) return TRUE;
    // 移除 [Text] 區段，保留順序和其他區段。
    const WCHAR* const end = _pReadBuffer + _fileSize / sizeof(WCHAR);
    const WCHAR* first = end;
    const WCHAR* last = end;
    for (const WCHAR* line = _pReadBuffer; line < end;)
    {
        if (*line == L'[')
        {
            if (first != end) { last = line; break; }
            if (end - line >= 6 && _wcsnicmp(line, L"[Text]", 6) == 0) first = line;
        }
        while (line < end && *line++ != L'\n') {}
    }
    const size_t head = first - _pReadBuffer, tail = end - last;
    if (first == end || head + tail == 0) return TRUE;
    if (auto* compact = new (std::nothrow) WCHAR[head + tail + 1])
    {
        wmemcpy(compact, _pReadBuffer, head);
        wmemcpy(compact + head, last, tail);
        compact[head + tail] = L'\0';
        delete[] _pReadBuffer;
        _pReadBuffer = compact;
        _fileSize = (head + tail) * sizeof(WCHAR);
    }
    return TRUE;
}

//---------------------------------------------------------------------
//
// 辨識舊版安裝程式複製的 phone.cin，保留使用者自行匯入的碼表。
bool CPhoneticFile::IsLegacyTable(PCWSTR path)
{
    CFile file;
    if (!file.CreateFile(path, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ) || file.GetFileSize() != 312462)
        return false;
    const auto* bytes = reinterpret_cast<const BYTE*>(file.GetReadBufferPointer());
    if (!bytes) return false;
    DWORD hash = 2166136261u;
    for (DWORD_PTR i = 0; i < file.GetFileSize(); ++i)
        hash = (hash ^ bytes[i]) * 16777619u;
    return hash == 0x71756687u;
}

namespace
{
    struct PhoneticBig5
    {
        bool contains[65536] = {};
        PhoneticBig5()
        {
            for (int code = 0xA440; code <= 0xF9DC; ++code)
            {
                const int low = code & 255;
                if ((code > 0xC67E && code < 0xC940) ||
                    low < 0x40 || (low > 0x7E && low < 0xA1) || low > 0xFE) continue;
                const char pair[] = { static_cast<char>(code >> 8), static_cast<char>(low) };
                WCHAR ch;
                if (MultiByteToWideChar(950, MB_ERR_INVALID_CHARS, pair, 2, &ch, 1) == 1)
                    contains[ch] = true;
            }
        }
    };

    bool KeepPhoneticValue(const WCHAR* line, const WCHAR* end, int scope)
    {
        while (line < end && (*line == L' ' || *line == L'\t')) ++line;
        if (line == end || *line == L'#' || *line == L'%') return true;
        if (*line == L'"') ++line;
        const WCHAR* const code = line;
        while (line < end && *line != L' ' && *line != L'\t') ++line;
        const size_t length = line - code - (line > code && line[-1] == L'"' ? 1 : 0);
        while (line < end && (*line == L' ' || *line == L'\t')) ++line;
        if (line < end && *line == L'"') ++line;
        return line < end && CPhoneticFile::KeepsRow(code, length, *line, scope);
    }

    struct NewReadings
    {
        std::unordered_map<std::wstring, std::wstring> words;
        NewReadings()
        {
            for (const WCHAR* p = NEW_PHONETIC_READINGS; *p; ++p)
            {
                const WCHAR* const tab = wcschr(p, L'\t');
                const WCHAR* const end = wcschr(tab, L'\n');
                words.emplace(std::wstring(p, tab), std::wstring(tab + 1, end));
                p = end;
            }
        }
    };
}

bool CPhoneticFile::KeepsRow(PCWSTR code, size_t codeLength, WCHAR ch, int scope)
{
    if (scope != FirstReadings) return Keeps(ch, scope);
    if (wcschr(OLD_PHONETIC_CHARACTERS, ch)) return ch != 0;
    if (!Keeps(ch, 0)) return false;
    static const NewReadings added;
    const auto found = added.words.find(std::wstring(code, codeLength));
    return found == added.words.end() || found->second.find(ch) == std::wstring::npos;
}

bool CPhoneticFile::Keeps(WCHAR ch, int scope)
{
    if (scope == 2) return true;
    if ((ch >= 0x3105 && ch <= 0x3129) || ch == L'ˇ' || ch == L'ˊ' || ch == L'ˋ' || ch == L'˙')
        return true;
    // ExtA 包含 Big5 繁體中文。CP950 的相容漢字 U+FA0C 和 U+FA0D 位於 CJK 區段之外。
    if (scope == 1 &&
        ((ch >= 0x3400 && ch <= 0x4DBF) || (ch >= 0x4E00 && ch <= 0x9FFF) || ch == L'〇'))
        return true;
    static const PhoneticBig5 big5;
    return big5.contains[ch];
}

void CReadingShares::Add(const std::wstring& code, PCWSTR value, size_t length)
{
    const size_t width = length && IS_HIGH_SURROGATE(*value) ? 2 : 1;
    if (length != width) return;
    if (code != _last) { _rank = 0; _last = code; }
    _items[std::wstring(value,width)].emplace_back(code,1.0 / ++_rank);
}

void CReadingShares::Finish()
{
    for (auto it = _items.begin(); it != _items.end();)
    {
        if (it->second.size() == 1) it = _items.erase(it);
        else ++it;
    }
}

double CReadingShares::Share(PCWSTR value, size_t length, PCWSTR key, size_t keyLength) const
{
    if (!value || !key || !keyLength || !length || length > 2) return 1;
    const auto found = _items.find(std::wstring(value,length));
    if (found == _items.end()) return 1;
    double sum = 0, weight = 0;
    for (const auto& item : found->second)
    {
        sum += item.second;
        if (item.first.size() == keyLength && !_wcsnicmp(item.first.c_str(),key,keyLength))
            weight += item.second;
    }
    return weight > 0 ? weight / sum : 1;
}

// 智慧選字載入碼表時建立索引。切換模式後也可以在首次查詢時補建。
double CPhoneticFile::ReadingShare(PCWSTR value, size_t length, PCWSTR key, size_t keyLength)
{
    if (!_pReadBuffer) return 1;
    if (!_ranked) BuildReadingIndex();
    return _readings.Share(value, length, key, keyLength);
}

void CPhoneticFile::BuildReadingIndex()
{
    try
    {
        CReadingShares readings;
        auto p = _pReadBuffer;
        const auto end = p + _fileSize / sizeof(WCHAR);
        bool mapping = false;
        while (p < end)
        {
            const auto line = p;
            while (p < end && *p != L'\n') ++p;
            const auto stop = p;
            if (p < end) ++p;
            if (stop-line >= 8 && !_wcsnicmp(line,L"%chardef",8))
            {
                auto arg = line+8;
                while (arg < stop && (*arg == L' ' || *arg == L'\t')) ++arg;
                mapping = stop-arg >= 5 && !_wcsnicmp(arg,L"begin",5);
                continue;
            }
            if (!mapping || stop-line < 7 || *line != L'"') continue;
            const auto split = std::find(line+1,stop,L'"');
            if (split == stop) continue;
            auto start = split+1;
            while (start < stop && (*start == L' ' || *start == L'\t')) ++start;
            if (stop-start < 3 || *start != L'"') continue;
            ++start;
            const size_t width = IS_HIGH_SURROGATE(*start) ? 2 : 1;
            if (size_t(stop-start) <= width || start[width] != L'"') continue;
            readings.Add(std::wstring(line+1,split),start,width);
        }
        readings.Finish();
        _readings = std::move(readings);
        _ranked = true;
    }
    catch (...) { _ranked = false; }
}

BOOL CPhoneticFile::SetupReadBuffer()
{
    _ranked = false;
    _readings.Clear();
    if (!CFile::SetupReadBuffer()) return FALSE;
    if (_scope == 2)
    {
        if (_eager) BuildReadingIndex();
        return TRUE;
    }
    // 原地篩選，再縮小緩衝區。保留檔頭、注音鍵名及索引指示。
    WCHAR* out = const_cast<WCHAR*>(_pReadBuffer);
    const WCHAR* p = _pReadBuffer;
    const WCHAR* end = p + _fileSize / sizeof(WCHAR);
    bool mapping = false;
    while (p < end)
    {
        const WCHAR* line = p;
        while (p < end && *p != L'\n') ++p;
        if (p < end) ++p;
        if (p - line >= 8 && !_wcsnicmp(line, L"%chardef", 8))
        {
            const WCHAR* arg = line + 8;
            while (arg < p && (*arg == L' ' || *arg == L'\t')) ++arg;
            mapping = p - arg >= 5 && !_wcsnicmp(arg, L"begin", 5);
        }
        if (!mapping || KeepPhoneticValue(line, p, _scope))
        {
            wmemmove(out, line, p - line);
            out += p - line;
        }
    }
    const size_t count = out - _pReadBuffer;
    _fileSize = count * sizeof(WCHAR);
    *out = L'\0';
    if (auto* compact = new (std::nothrow) WCHAR[count + 1])
    {
        wmemcpy(compact, _pReadBuffer, count + 1);
        delete[] _pReadBuffer;
        _pReadBuffer = compact;
    }
    if (_eager) BuildReadingIndex();
    return TRUE;
}

//---------------------------------------------------------------------

// CMemoryFile ctor
//
// Stores the source CFile* and immediately builds the filtered buffer by
// calling GetReadBufferPointer().  Eager initialisation ensures that any
// debug dumps (DebugDumpBuffer in _DEBUG builds) fire right at
// construction rather than being deferred until the first dictionary lookup.
//
CMemoryFile::CMemoryFile(CFile* pSrcFile, bool fourCodeArray, bool lazy)
    : CFile(), _fourCodeArray(fourCodeArray), _pSrcFile(pSrcFile)
{
    // Eagerly build the filtered buffer so that DebugDumpBuffer fires at
    // construction time rather than being delayed until the first dictionary
    // lookup.  Without this, the buffer (and the debug dump) only appear when
    // the user first presses a key in the IME — potentially minutes later.
    // lime.db answers the Dayi lookups, so that table builds the buffer on demand.
    if (!lazy) GetReadBufferPointer();
}

//---------------------------------------------------------------------
//
// CMemoryFile::GetReadBufferPointer
//
// Polls the source CFile* for changes.  If the source has reloaded
// (its on-disk file was modified), discards the own buffer and rebuilds
// via SetupReadBuffer(), then propagates fileReloaded = TRUE.
//
//---------------------------------------------------------------------

_Ret_maybenull_
const WCHAR* CMemoryFile::GetReadBufferPointer(BOOL* fileReloaded)
{
    if (fileReloaded) *fileReloaded = FALSE;

    BOOL srcReloaded = FALSE;
    _pSrcFile->GetReadBufferPointer(&srcReloaded);

    if (!_pReadBuffer || srcReloaded)
    {
        delete[] _pReadBuffer;
        _pReadBuffer = nullptr;
        _fileSize    = 0;
        if (!SetupReadBuffer()) return nullptr;
        if (fileReloaded && srcReloaded) *fileReloaded = TRUE;
    }
    return _pReadBuffer;
}

//---------------------------------------------------------------------
//
// CMemoryFile::SetupReadBuffer
//
// Single-pass selective copy.  Reads the source buffer line by line
// and applies FilterLine() only within the section that contains
// key→character mappings.  Lines OUTSIDE that section are REMOVED.
//
//   CIN files  → only lines between  %chardef begin  …  %chardef end
//               (case-insensitive).  All other directives, %keyname,
//               etc. are dropped.
//
//   TTS files  → only lines inside  [Text]  section.  [Phrase],
//               [Radical], [CodingLayout], etc. are dropped entirely.
//
// The purpose is to produce a buffer containing ONLY the filterable
// key→character mapping entries, so the Big5 engine built on top of
// this buffer sees exactly those entries.  Phrase lookup and radical
// maps are served by the separate, unfiltered main engine.
//
//---------------------------------------------------------------------

BOOL CMemoryFile::SetupReadBuffer()
{
    // Fast path: load from disk cache if available and valid
    if (TryLoadCache()) return TRUE;

    const WCHAR* src = _pSrcFile->FullText();
    if (!src) return FALSE;
    DWORD_PTR charLen = _pSrcFile->GetFileSize() / sizeof(WCHAR);
    if (charLen == 0) return FALSE;

    // Worst-case allocation (same as source); actual used length may be smaller.
    // The extra WCHAR holds the zero after the text.
    WCHAR* buf = new (std::nothrow) WCHAR[charLen + 1];
    if (!buf) return FALSE;

    // Single-pass selective copy: include only lines that are INSIDE the
    // section that contains key→character mappings AND pass FilterLine().
    // Everything outside the target section is dropped, with three exceptions
    // for CIN header directives that ParseConfig needs (see below).
    //
    //  CIN files  (%gen_inp format, '%-directive' headers)
    //      Kept region: between  %chardef begin  and  %chardef end.
    //      Also kept (outside chardef): %sorted, %selkey, %endkey directives.
    //        %sorted 1   → gates _sortedCIN and radicalIndexMap building (perf)
    //        %selkey     → configures candidate selection keys on Big5 engine
    //        %endkey     → configures end keys on Big5 engine
    //      All other header lines (%ename, %gen_inp, %keyname block, …) dropped.
    //
    //  TTS files  ([Section] / "key"="char" format)
    //      Kept region: inside  [Text]  section only.  The [Text] header IS
    //      kept; any other [Section] header drops the filter region and is itself
    //      dropped.  No extra header sections are needed (ParseConfig sets
    //      _searchMode=SEARCH_NONE for [Text] and ignores [Config]/[Radical]).
    //
    // File type is inferred lazily from the first non-empty line.
    const WCHAR* rp  = src;
    const WCHAR* end = src + charLen;
    WCHAR*       wp  = buf;

    enum class FileType { Unknown, CIN, TTS } fileType = FileType::Unknown;
    bool inFilterSection = false;

    while (rp < end)
    {
        const WCHAR* lineStart = rp;
        while (rp < end && *rp != L'\n') ++rp;
        DWORD_PTR lineLen = (DWORD_PTR)(rp - lineStart);
        if (lineLen > 0 && lineStart[lineLen - 1] == L'\r') --lineLen;  // strip CR from CRLF files
        bool hadNewline = (rp < end);
        if (hadNewline) ++rp;   // step past '\n'

        // ── First non-whitespace character of this line ───────────────────
        const WCHAR* p = lineStart;
        while (p < lineStart + lineLen && (*p == L' ' || *p == L'\t')) ++p;
        DWORD_PTR rem = (DWORD_PTR)((lineStart + lineLen) - p);

        // ── Infer file type on first recognisable line ────────────────────
        if (fileType == FileType::Unknown && rem > 0)
        {
            if      (*p == L'%') fileType = FileType::CIN;
            else if (*p == L'[') fileType = FileType::TTS;
        }

        // ── Update section-tracking state ─────────────────────────────────
        if (fileType == FileType::CIN && rem > 0 && *p == L'%')
        {
            // Look for  %chardef begin  /  %chardef end  (case-insensitive)
            const WCHAR* d  = p + 1;          // skip '%'
            DWORD_PTR    dr = rem - 1;
            if (dr >= 7 && _wcsnicmp(d, L"chardef", 7) == 0)
            {
                d  += 7; dr -= 7;
                while (dr > 0 && (*d == L' ' || *d == L'\t')) { ++d; --dr; }
                if      (dr >= 5 && _wcsnicmp(d, L"begin", 5) == 0) inFilterSection = true;
                else if (dr >= 3 && _wcsnicmp(d, L"end",   3) == 0) inFilterSection = false;
            }
        }
        else if (fileType == FileType::TTS && rem > 0 && *p == L'[')
        {
            // Any [Section] header: enter filter region for [Text] and [Symbol]
            const WCHAR* s  = p + 1;           // skip '['
            DWORD_PTR    sr = rem - 1;
            inFilterSection = (sr >= 5 && _wcsnicmp(s, L"Text]", 5) == 0)
                           || (sr >= 7 && _wcsnicmp(s, L"Symbol]", 7) == 0);
        }

        // ── Selective copy ────────────────────────────────────────────────
        // Keep lines that are inside the target section AND pass FilterLine.
        // Lines outside the section are dropped, EXCEPT for a small set of
        // CIN header directives that ParseConfig needs:
        //   %sorted  → gates _sortedCIN / radicalIndexMap building (performance)
        //   %selkey  → configures selection keys on the Big5 engine
        //   %endkey  → configures end keys on the Big5 engine
        // For TTS files no extra header lines are needed.
        bool isCriticalCINDirective = false;
        if (fileType == FileType::CIN && !inFilterSection && rem > 0 && *p == L'%')
        {
            const WCHAR* d  = p + 1;
            DWORD_PTR    dr = rem - 1;
            isCriticalCINDirective =
                (dr >= 6 && _wcsnicmp(d, L"sorted", 6) == 0) ||
                (dr >= 6 && _wcsnicmp(d, L"selkey", 6) == 0) ||
                (dr >= 6 && _wcsnicmp(d, L"endkey", 6) == 0);
        }
        bool keep = (inFilterSection || isCriticalCINDirective) && (FilterLine(lineStart, lineLen) != FALSE);

        if (keep)
        {
            wmemcpy(wp, lineStart, lineLen);
            wp += lineLen;
            if (hadNewline) *wp++ = L'\n';
        }
    }

    *wp = L'\0';
    _pReadBuffer = buf;
    _fileSize    = (DWORD_PTR)(wp - buf) * sizeof(WCHAR);
    WriteCacheToDisk();
    return TRUE;
}

bool CMemoryFile::IsOriginalBig5Han(WCHAR ch, bool levelOneOnly)
{
    BYTE bytes[4] = {};
    char* encoded = reinterpret_cast<char*>(bytes);
    if (WideCharToMultiByte(950, 0, &ch, 1, encoded, sizeof(bytes), nullptr, nullptr) != 2)
        return false;
    const UINT code = (bytes[0] << 8) | bytes[1];
    if (!((code >= 0xA440 && code <= 0xC67E) || (!levelOneOnly && code >= 0xC940 && code <= 0xF9D5)))
        return false;
    if (code == 0xC94A || code == 0xDDFC) return false;
    WCHAR decoded = 0;
    return MultiByteToWideChar(950, 0, encoded, 2, &decoded, 1) == 1 && decoded == ch;
}

//---------------------------------------------------------------------
//
// CMemoryFile::FilterLine
//
// Pure predicate - returns TRUE if the line should be included in the
// output buffer, FALSE if it should be excluded.
//
// Empty lines and header directives (%...) always pass through.
// Multi-char value tokens always pass through (incl. surrogate-pair emoji).
// Single-char value tokens that are Unicode symbols/emoji always pass through.
// Only single-char value tokens that are NOT CP950-encodable and NOT symbols are rejected.
//
//---------------------------------------------------------------------

BOOL CMemoryFile::FilterLine(const WCHAR* lineStart, DWORD_PTR lineLen)
{
    const WCHAR* end = lineStart + lineLen;

    // ── 1. Skip leading whitespace ────────────────────────────────────────
    const WCHAR* q = lineStart;
    while (q < end && (*q == L' ' || *q == L'\t')) ++q;

    // ── 2. Empty lines and directives always pass through ─────────────────
    if (q >= end || *q == L'%') return TRUE;

    const WCHAR* key = q + (*q == L'"' ? 1 : 0);
    // ── 3. Skip keycode token (optionally double-quoted) ──────────────────
    // Supported separators: space, tab, or '=' (TTS format uses "key"="char").
    // keycode and character may or may not be wrapped in double-quotes.
    if (*q == L'"')
    {
        ++q;                                              // skip opening quote
        while (q < end && *q != L'"') ++q;               // scan to closing quote
        if (q < end) ++q;                                // step past closing quote
    }
    else
    {
        while (q < end && *q != L' ' && *q != L'\t' && *q != L'=') ++q;
    }

    const WCHAR* keyEnd = q;
    if (keyEnd > key && keyEnd[-1] == L'"') --keyEnd;

    // ── 4. Skip separator (one or more spaces, tabs, or '=' signs) ────────
    while (q < end && (*q == L' ' || *q == L'\t' || *q == L'=')) ++q;

    // ── 5. Extract character value (optionally double-quoted) ─────────────
    const WCHAR* valStart;
    const WCHAR* valEnd;
    if (q < end && *q == L'"')
    {
        ++q;                                              // skip opening quote
        valStart = q;
        while (q < end && *q != L'"') ++q;               // scan to closing quote
        valEnd = q;
    }
    else
    {
        valStart = q;
        while (q < end && *q != L' ' && *q != L'\t') ++q;
        valEnd = q;
    }

    return KeepsRow(key, keyEnd - key, valStart, (DWORD_PTR)(valEnd - valStart), _fourCodeArray);
}

bool CMemoryFile::KeepsRow(const WCHAR* key, DWORD_PTR length, const WCHAR* valStart, DWORD_PTR valLen, bool fourCodeArray)
{
    const WCHAR* keyEnd = key + length;
    if (fourCodeArray && valLen)
    {
        // 行列的 w+數字和 hg+數字用來輸入符號。
        if ((length == 2 && towupper(key[0]) == L'W') ||
            (length == 3 && towupper(key[0]) == L'H' && towupper(key[1]) == L'G'))
        {
            if (keyEnd[-1] >= L'0' && keyEnd[-1] <= L'9') return TRUE;
        }
        // 保留行列 30 一般字根的六筆符號對應，不放寬其他字碼的篩選。
        if (valLen != 1) return FALSE;
        const WCHAR ch = *valStart;
        if (length == 1 && ((*key == L',' && ch == L'，') || (*key == L'.' && ch == L'。') ||
            (*key == L';' && (ch == L'：' || ch == L'；' || ch == L'〇')))) return TRUE;
        if (length == 2 && towupper(key[0]) == L'O' && towupper(key[1]) == L'U' && ch == L'〇') return TRUE;
        return length <= 4 && IsOriginalBig5Han(ch);
    }
    return KeepsValue(valStart, valLen);
}

bool CMemoryFile::KeepsValue(const WCHAR* valStart, DWORD_PTR valLen)
{
    if (valLen == 0) return TRUE;    // no character — pass through

    // ── 6. Classify and filter the extracted character ────────────────────

    // Surrogate pair: exactly 2 wchar_t = one supplementary-plane code point.
    // Never in CP950.  Compute the actual code point and use a plane check:
    //   SMP  U+10000–U+1FFFF  emoji, musical notation, enclosed alphanumerics → pass
    //   SIP  U+20000–U+2FFFF  CJK Extension B/C/D/E/F/I, Compat Ideographs Supp → filter
    //   TIP  U+30000+          CJK Extension G/H and above → filter
    // GetStringTypeW(CT_CTYPE3) is unreliable for supplementary code points across
    // Windows versions and must not be used here.
    if (valLen == 2 &&
        (valStart[0] & 0xFC00) == 0xD800 &&   // high surrogate: U+D800–U+DBFF (top 6 bits = 110110)
        (valStart[1] & 0xFC00) == 0xDC00)      // low  surrogate: U+DC00–U+DFFF (top 6 bits = 110111)
    {
        // Decode to a scalar code point using the Unicode surrogate formula:
        //   cp = 0x10000 + (H − 0xD800) × 0x400 + (L − 0xDC00)
        // Subtracting 0xD800 / 0xDC00 is equivalent to masking the low 10 bits
        // (the top 6 bits of each surrogate unit are fixed and carry no payload).
        // 0x03FF = 0000 0011 1111 1111  — extracts the 10-bit payload of each unit.
        UINT32 cp = 0x10000u
            + (((UINT32)(valStart[0] & 0x03FFu)) << 10)  // high 10 bits of offset (bits 10–19)
            |  ((UINT32)(valStart[1] & 0x03FFu));         // low  10 bits of offset (bits  0– 9)
        return cp < 0x20000u;  // SMP (U+10000–U+1FFFF) passes; SIP+ (CJK supplements) filtered
    }

    // Multi-char compound value: always pass
    if (valLen != 1) return TRUE;

    WCHAR ch = valStart[0];

    // BMP symbols and emoji (C3_SYMBOL): always pass regardless of CP950
    WORD ct3 = 0;
    GetStringTypeW(CT_CTYPE3, &ch, 1, &ct3);
    if (ct3 & C3_SYMBOL) return TRUE;

    // CP950 round-trip check.
    // WC_NO_BEST_FIT_CHARS is unreliable for DBCS code pages; Windows may silently
    // best-fit-map non-CP950 chars and leave usedDefault=FALSE.  The round-trip is
    // definitive: a character that cannot be encoded in CP950 and recovered losslessly
    // is not a Big5/CP950 character — but it may still be a symbol (see below).
    char  mb[4] = {};
    int   r  = WideCharToMultiByte(950, 0, &ch, 1, mb, sizeof(mb), nullptr, nullptr);
    if (r > 0)
    {
        WCHAR rt = 0;
        int   r2 = MultiByteToWideChar(950, 0, mb, r, &rt, 1);
        if (r2 == 1 && rt == ch) return TRUE;
    }

    // CP950 encoding failed or was lossy.  Filter characters that Windows marks
    // as ideographic (C3_IDEOGRAPH) or alphabetic (C3_ALPHA):
    //   C3_IDEOGRAPH — all non-CP950 CJK: Unified Ideographs, Extension A,
    //     Compatibility Ideographs, CJK Radicals Supplement (U+2E80–U+2EFF),
    //     Kangxi Radicals (U+2F00–U+2FD5), etc.
    //   C3_ALPHA     — all non-CP950 alphabetic scripts: Cyrillic, Georgian,
    //     Hebrew, Arabic, etc. (letters that are not symbols).
    // Everything else (non-CP950 symbols, superscripts, vulgar fractions, small
    // Roman numerals, circled/enclosed numbers, Yijing hexagrams, APL symbols, …)
    // has neither flag and passes through unconditionally.
    // ct3 was already fetched above — no extra Windows API call needed.
    return !(ct3 & (C3_IDEOGRAPH | C3_ALPHA));
}

//---------------------------------------------------------------------
//
// CMemoryFile::BuildCachePath
//
// Derives the cache file path from the source filename by inserting
// "-Big5" before the extension.  e.g. Dayi.cin → Dayi-Big5.cin
// Returns FALSE (and does not write to outPath) if the source file
// is not inside %APPDATA%\DIME\ (skips test temp files).
//
//---------------------------------------------------------------------

BOOL CMemoryFile::BuildCachePath(WCHAR* outPath, size_t maxLen) const
{
    const WCHAR* srcPath = _pSrcFile ? _pSrcFile->GetFileName() : nullptr;
    if (!srcPath) return FALSE;

    // Guard: only cache files whose source is inside %APPDATA%\DIME\.
    // Unit-test temp files live elsewhere and must not produce cache files
    // in the user's DIME data folder.
    WCHAR appData[MAX_PATH] = {};
    if (!SHGetSpecialFolderPathW(nullptr, appData, CSIDL_APPDATA, FALSE))
        return FALSE;

    WCHAR dimeDir[MAX_PATH];
    if (FAILED(StringCchPrintfW(dimeDir, MAX_PATH, L"%s\\DIME\\", appData)))
        return FALSE;
    size_t dimeDirLen = wcslen(dimeDir);

#ifndef DIME_UNIT_TESTING
    if (_wcsnicmp(srcPath, dimeDir, dimeDirLen) != 0)
        return FALSE;   // not inside %APPDATA%\DIME\ — skip
#endif

    // Find directory separator and extension dot in the source path
    const WCHAR* lastSep = wcsrchr(srcPath, L'\\');
    const WCHAR* baseName = lastSep ? lastSep + 1 : srcPath;
    const WCHAR* dot = wcsrchr(baseName, L'.');

    // Build: <dir><name>-Big5.<ext>  or  <dir><name>-Big5  (no extension)
    if (dot)
    {
        // Prefix length up to (not including) the dot
        size_t prefixLen = (size_t)(dot - srcPath);
        WCHAR prefix[MAX_PATH] = {};
        if (prefixLen >= MAX_PATH) return FALSE;
        wcsncpy_s(prefix, MAX_PATH, srcPath, prefixLen);
        if (FAILED(StringCchPrintfW(outPath, maxLen, _fourCodeArray ? L"%s-Big5-4Key-v2%s" : L"%s-Big5%s", prefix, dot)))
            return FALSE;
    }
    else
    {
        if (FAILED(StringCchPrintfW(outPath, maxLen, _fourCodeArray ? L"%s-Big5-4Key-v2" : L"%s-Big5", srcPath)))
            return FALSE;
    }
    return TRUE;
}

//---------------------------------------------------------------------
//
// CMemoryFile::IsCacheValid
//
// Opens the cache file and reads the first line which must be
// "%src_mtime <decimal64>".  Compares the stored value with the
// current source file's st_mtime.  Returns TRUE only if both parse
// correctly and the values match.
//
//---------------------------------------------------------------------

BOOL CMemoryFile::IsCacheValid() const
{
    WCHAR cachePath[MAX_PATH];
    if (!BuildCachePath(cachePath, MAX_PATH)) return FALSE;

    // Get current source mtime
    const WCHAR* srcPath = _pSrcFile->GetFileName();
    if (!srcPath) return FALSE;
    struct _stat srcStat;
    if (_wstat(srcPath, &srcStat)) return FALSE;

    // Open cache file for reading
    HANDLE hFile = ::CreateFileW(cachePath, GENERIC_READ, FILE_SHARE_READ, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return FALSE;

    DWORD fileSize = ::GetFileSize(hFile, NULL);
    if (fileSize == INVALID_FILE_SIZE || fileSize < sizeof(WCHAR))
    {
        CloseHandle(hFile);
        return FALSE;
    }

    // Read enough to get the header line (BOM + first line).
    // %src_mtime + space + up to 20 digits + newline ≈ 34 WCHARs max.
    // Read 128 WCHARs to be safe (256 bytes + 2 BOM = 258 bytes).
    const DWORD headerReadSize = min(fileSize, (DWORD)(128 * sizeof(WCHAR) + sizeof(WCHAR)));
    BYTE* headerBuf = new (std::nothrow) BYTE[headerReadSize];
    if (!headerBuf) { CloseHandle(hFile); return FALSE; }

    DWORD bytesRead = 0;
    BOOL readOk = ReadFile(hFile, headerBuf, headerReadSize, &bytesRead, NULL);
    CloseHandle(hFile);

    if (!readOk || bytesRead < 2 * sizeof(WCHAR))
    {
        delete[] headerBuf;
        return FALSE;
    }

    // Skip BOM (first 2 bytes)
    const WCHAR* wBuf = (const WCHAR*)(headerBuf + sizeof(WCHAR));
    DWORD_PTR wLen = (bytesRead - sizeof(WCHAR)) / sizeof(WCHAR);

    // Parse first line: expect "%src_mtime <decimal64>"
    const WCHAR prefix[] = L"%src_mtime ";
    size_t prefixLen = wcslen(prefix);
    if (wLen < prefixLen || wcsncmp(wBuf, prefix, prefixLen) != 0)
    {
        delete[] headerBuf;
        return FALSE;
    }

    // Extract the decimal64 value (up to end of line)
    const WCHAR* numStart = wBuf + prefixLen;
    const WCHAR* numEnd = numStart;
    while (numEnd < wBuf + wLen && *numEnd != L'\n' && *numEnd != L'\r') ++numEnd;

    WCHAR numStr[32] = {};
    size_t numLen = (size_t)(numEnd - numStart);
    if (numLen == 0 || numLen >= _countof(numStr))
    {
        delete[] headerBuf;
        return FALSE;
    }
    wcsncpy_s(numStr, _countof(numStr), numStart, numLen);

    WCHAR* endPtr = nullptr;
    __time64_t storedMtime = _wcstoi64(numStr, &endPtr, 10);
    delete[] headerBuf;

    if (endPtr == numStr) return FALSE;  // parse failed

    return (storedMtime == srcStat.st_mtime) ? TRUE : FALSE;
}

//---------------------------------------------------------------------
//
// CMemoryFile::TryLoadCache
//
// If a valid cache file exists (IsCacheValid), reads it into
// _pReadBuffer, skipping the BOM and %src_mtime header line.
// Returns TRUE on success (buffer is ready), FALSE on any failure
// (caller falls through to line-by-line filtering).
//
//---------------------------------------------------------------------

BOOL CMemoryFile::TryLoadCache()
{
    WCHAR cachePath[MAX_PATH];
    if (!BuildCachePath(cachePath, MAX_PATH)) return FALSE;
    if (!IsCacheValid()) return FALSE;

    // Open cache file
    HANDLE hFile = ::CreateFileW(cachePath, GENERIC_READ, FILE_SHARE_READ, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return FALSE;

    DWORD fileSize = ::GetFileSize(hFile, NULL);
    if (fileSize == INVALID_FILE_SIZE || fileSize < sizeof(WCHAR))
    {
        CloseHandle(hFile);
        return FALSE;
    }

    // Read entire file
    BYTE* rawBuf = new (std::nothrow) BYTE[fileSize];
    if (!rawBuf) { CloseHandle(hFile); return FALSE; }

    DWORD bytesRead = 0;
    if (!ReadFile(hFile, rawBuf, fileSize, &bytesRead, NULL) || bytesRead != fileSize)
    {
        delete[] rawBuf;
        CloseHandle(hFile);
        return FALSE;
    }
    CloseHandle(hFile);

    // Skip BOM (2 bytes)
    const WCHAR* wBuf = (const WCHAR*)(rawBuf + sizeof(WCHAR));
    DWORD_PTR wLen = (bytesRead - sizeof(WCHAR)) / sizeof(WCHAR);

    // Skip the first line (%src_mtime ...\n)
    const WCHAR* dataStart = wBuf;
    while (dataStart < wBuf + wLen && *dataStart != L'\n') ++dataStart;
    if (dataStart < wBuf + wLen) ++dataStart;  // step past '\n'

    DWORD_PTR dataLen = (DWORD_PTR)((wBuf + wLen) - dataStart);
    if (dataLen == 0)
    {
        delete[] rawBuf;
        return FALSE;
    }

    // Copy data portion into _pReadBuffer
    WCHAR* buf = new (std::nothrow) WCHAR[dataLen + 1];
    if (!buf) { delete[] rawBuf; return FALSE; }

    wmemcpy(buf, dataStart, dataLen);
    buf[dataLen] = L'\0';
    delete[] rawBuf;

    _pReadBuffer = buf;
    _fileSize = dataLen * sizeof(WCHAR);
    return TRUE;
}

//---------------------------------------------------------------------
//
// CMemoryFile::WriteCacheToDisk
//
// Writes the filtered buffer to a .tmp file alongside the source,
// prepended with a %src_mtime header line, then atomically renames
// to the final cache path.  If the rename fails (cache locked by
// another process), the temp file is deleted silently.
//
//---------------------------------------------------------------------

void CMemoryFile::WriteCacheToDisk()
{
    if (!_pReadBuffer || _fileSize == 0) return;

    WCHAR cachePath[MAX_PATH];
    if (!BuildCachePath(cachePath, MAX_PATH)) return;

    // Get source mtime
    const WCHAR* srcPath = _pSrcFile ? _pSrcFile->GetFileName() : nullptr;
    if (!srcPath) return;
    struct _stat srcStat;
    if (_wstat(srcPath, &srcStat)) return;

    // Build temp path
    WCHAR tmpPath[MAX_PATH];
    if (FAILED(StringCchPrintfW(tmpPath, MAX_PATH, L"%s.tmp", cachePath)))
        return;

    // Open temp file for writing (exclusive — no sharing)
    HANDLE hFile = ::CreateFileW(tmpPath, GENERIC_WRITE, 0, nullptr,
                                 CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return;

    DWORD written;

    // UTF-16LE BOM
    BYTE bom[2] = { 0xFF, 0xFE };
    WriteFile(hFile, bom, sizeof(bom), &written, nullptr);

    // Header line: %src_mtime <decimal64>\n
    WCHAR header[64];
    StringCchPrintfW(header, _countof(header), L"%%src_mtime %lld\n", (__int64)srcStat.st_mtime);
    DWORD headerBytes = (DWORD)(wcslen(header) * sizeof(WCHAR));
    WriteFile(hFile, header, headerBytes, &written, nullptr);

    // Filtered buffer data
    WriteFile(hFile, _pReadBuffer, static_cast<DWORD>(_fileSize), &written, nullptr);

    CloseHandle(hFile);

    // Atomic rename; if it fails (file locked), delete temp and continue
    if (!MoveFileExW(tmpPath, cachePath, MOVEFILE_REPLACE_EXISTING))
        DeleteFileW(tmpPath);
}
