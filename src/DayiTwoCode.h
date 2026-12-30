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
#pragma once
#include "BaseStructure.h"
#include "File.h"
#include <memory>
#include <string>
#include <vector>

namespace Smart { class Model; }
namespace LimeStore { struct DayiTwoKeyTable; }
class CTableDictionaryEngine;

// 大易二碼模式的碼表。字碼來自 lime.db 的 code3r。
// AppContainer 和 lime.db 無法使用時，改用記憶體內的對應。兩種來源的結果相同。
// 使用者的 Dayi.cin 不影響這個模式。
class CDayiTwoCode
{
public:
    CDayiTwoCode();
    ~CDayiTwoCode();
    CDayiTwoCode(const CDayiTwoCode&) = delete;
    CDayiTwoCode& operator=(const CDayiTwoCode&) = delete;

    // installed 是 Windows 提供的碼表，copy 是個人目錄的副本。
    void SetSource(const WCHAR* installed, const WCHAR* copy, LCID locale);
    void Release();
    // 列出字碼的候選字，每個字一次。標點排在最前面。字碼使用小寫。
    // = 和第二個按鍵使用 Windows 碼表的符號。
    std::vector<std::wstring> Find(const std::wstring& code);
    // 第 1 到 10 個候選字的選字鍵。
    CCandidateRange* SelectionKeys() { return &_keys; }
    // 測試用來確認來源：1 是 lime.db，2 是記憶體，0 是尚未查詢。
    int Source() const { return _table ? 2 : _model ? 1 : 0; }

private:
    CTableDictionaryEngine* File();
    bool FindRows(const std::wstring& code, std::vector<std::wstring>& words);
    void FindSymbols(const std::wstring& code, std::vector<std::wstring>& words);

    std::wstring _installed, _copy;
    LCID _locale = 0;
    std::unique_ptr<CTableTextFile> _file;
    std::unique_ptr<CTableDictionaryEngine> _engine;
    std::shared_ptr<Smart::Model> _model;
    LimeStore::DayiTwoKeyTable* _table = nullptr;
    bool _failed = false; // 沒有可用的來源。Release 之前不再嘗試。
    bool _waiting = false; // 個人詞庫尚未就緒。下次查詢時再試。
    CCandidateRange _keys;
};
