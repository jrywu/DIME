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
#ifndef FILE_H
#define FILE_H
#pragma once

#include <sys/types.h> 
#include <wchar.h>
#include <string>
#include <unordered_map>
#include "ProfileFiles.h"
#include <vector>

class CFile
{
public:
    CFile(UINT codePage = CP_ACP);
    virtual ~CFile();
    virtual double ReadingShare(PCWSTR, size_t, PCWSTR, size_t) { return 1; }

    BOOL CreateFile(_In_ PCWSTR pFileName, DWORD desiredAccess, DWORD creationDisposition,
        DWORD sharedMode = 0, _Inout_opt_ LPSECURITY_ATTRIBUTES lpSecurityAttributes = nullptr, DWORD flagsAndAttributes = 0, _Inout_opt_ HANDLE templateFileHandle = nullptr);

	_Ret_maybenull_
	virtual const WCHAR *GetReadBufferPointer(_Inout_opt_ BOOL *fileReloaded = nullptr);
	DWORD_PTR GetFileSize() { return _fileSize;}
    // 回傳已載入的內容，不檢查檔案是否更新。候選字指向這個緩衝區時使用。
    const WCHAR* LoadedText() const { return _pReadBuffer; }

	LPCWSTR GetFileName() { return _pFileName;}
	BOOL IsFileUpdated();
    ProfileFiles::Mark LoadedVersion() const { return _mark; }
    __time64_t Modified() const { return _timeStamp.st_mtime; }

    // 讀取完整內容。TTS 碼表可能只保留 [Text] 以外的區段。
    virtual const WCHAR* FullText() { return GetReadBufferPointer(); }
    // 資料庫已有 [Text] 的對應。之後只在需要時載入其他區段。
    virtual void ReleaseMappings() {}

#ifdef DIME_UNIT_TESTING
	// Test interface to expose protected methods for unit testing
	virtual BOOL TestHook_SetupReadBuffer() { return SetupReadBuffer(); }
#endif

protected:
	virtual BOOL SetupReadBuffer();


protected:
    const WCHAR* _pReadBuffer;   // read buffer memory.
    DWORD_PTR _fileSize;         // in byte.
    HANDLE _fileHandle;          // file handle for CreateFile

private:
    DWORD_PTR GetBufferInWCharLength()
    {
        if (_filePosPointer == 0 && _fileSize > 0)
        {
            // skip Unicode byte order mark
            GetReadBufferPointer();
        }
        return(_fileSize - _filePosPointer) / sizeof(WCHAR);    // in char count as a returned length.
    }

    const WCHAR *GetBufferInWChar()
    {
        const WCHAR *pwch = GetReadBufferPointer();
        return(const WCHAR*)((BYTE*)pwch + _filePosPointer);
    }

private:
    UINT _codePage;             // used for MultiByteToWideChar
    DWORD_PTR _filePosPointer;  // in byte. Always point start of line.
    LPWSTR _pFileName;

	struct _stat _timeStamp;
	ProfileFiles::Mark _mark;    // Two changes in one second have the same _timeStamp.
};

// Windows TTS 碼表。lime.db 提供 [Text] 的對應時，不在記憶體保留這個區段。
class CTableTextFile final : public CFile
{
public:
    _Ret_maybenull_
    const WCHAR* GetReadBufferPointer(_Inout_opt_ BOOL* fileReloaded = nullptr) override;
    const WCHAR* FullText() override;
    void ReleaseMappings() override;
protected:
    BOOL SetupReadBuffer() override;
private:
    void Release();
    bool _omitMappings = false;
};

// 字頻包含同一個字的各種讀音。以各讀音在碼表的候選名次倒數估計比例。
class CReadingShares
{
public:
    // 依碼表順序加入每一筆對應。只計算單字。
    void Add(const std::wstring& code, PCWSTR value, size_t length);
    // 只有一種讀音的字不需要保留。
    void Finish();
    double Share(PCWSTR value, size_t length, PCWSTR key, size_t keyLength) const;
    void Clear() { _items.clear(); _last.clear(); _rank = 0; }
private:
    std::unordered_map<std::wstring,std::vector<std::pair<std::wstring,double>>> _items;
    std::wstring _last;
    unsigned _rank = 0;
};

// 注音主碼表只保留所選字集的資料。
class CPhoneticFile final : public CFile
{
public:
    explicit CPhoneticFile(int scope, bool eager = false) : _scope(scope), _eager(eager) {}
    static bool IsLegacyTable(PCWSTR path);
    // 字集篩選規則。ch 是候選字的第一個字元。篩選檔案和 lime.db 的查詢結果使用同一個規則。
    static bool Keeps(WCHAR ch, int scope);
    // Big5 繁體中文，但不含 1.3 版沒有的讀音。見 PhoneticNewReadings.h。
    static constexpr int FirstReadings = 3;
    static bool KeepsRow(PCWSTR code, size_t codeLength, WCHAR ch, int scope);
    double ReadingShare(PCWSTR value, size_t length, PCWSTR key, size_t keyLength) override;
protected:
    BOOL SetupReadBuffer() override;
private:
    void BuildReadingIndex();
    const int _scope;
    const bool _eager;
    bool _ranked = false;
    CReadingShares _readings;
};

// CMemoryFile: CFile subclass that builds its buffer by filtering lines from a
// source CFile* through a CP950 (Big5) encodability predicate.  The caller
// keeps the source CFile alive for the lifetime of CMemoryFile.
// Change detection is delegated to the source: whenever the source reports that
// its underlying disk file has been reloaded, CMemoryFile discards its own
// buffer and rebuilds from the updated source.
class CMemoryFile : public CFile
{
public:
    // Constructs from a source CFile*. Does not own pSrcFile - caller must
    // keep it alive.  Buffer is built lazily on first GetReadBufferPointer()
    // call and rebuilt automatically whenever the source reports a reload.
    // Pass lazy = true to skip the build in the constructor.
    CMemoryFile(CFile* pSrcFile, bool fourCodeArray = false, bool lazy = false);
    // Big5 篩選規則。FilterLine 和 lime.db 的查詢結果使用同一個規則。
    static bool KeepsValue(const WCHAR* value, DWORD_PTR length);
    static bool IsOriginalBig5Han(WCHAR ch, bool levelOneOnly = false);
    // 行列的四碼模式也依字碼篩選。
    static bool KeepsRow(const WCHAR* key, DWORD_PTR keyLength, const WCHAR* value, DWORD_PTR length, bool fourCodeArray);

    _Ret_maybenull_
    const WCHAR* GetReadBufferPointer(BOOL* fileReloaded = nullptr) override;

protected:
    BOOL SetupReadBuffer() override;

private:
    const bool _fourCodeArray;
    BOOL FilterLine(const WCHAR* lineStart, DWORD_PTR lineLen);  // CP950 predicate

    // Disk cache: avoids re-filtering in every process that loads DIME.dll.
    // Cache file is named <basename>-Big5.<ext> alongside the source in %APPDATA%\DIME\.
    // First line of cache is %src_mtime <decimal64> storing the source file's st_mtime.
    BOOL BuildCachePath(WCHAR* outPath, size_t maxLen) const;
    BOOL IsCacheValid() const;
    BOOL TryLoadCache();
    void WriteCacheToDisk();

    CFile* _pSrcFile;  // non-owning pointer to source CFile
};

#endif