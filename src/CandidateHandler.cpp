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

#include "DIME.h"
#include "BaseStructure.h"
#include "UIPresenter.h"
#include "CompositionProcessorEngine.h"
#include "SmartSelection.h"
#include "Emoji.h"


//+---------------------------------------------------------------------------
//
// _HandleCandidateFinalize
//
//----------------------------------------------------------------------------

// 僅更新目前的 TSF 組字範圍，不移動範圍起點，也不替換已上字的內容。
HRESULT CDIME::_RenderSmart(TfEditCookie ec, ITfContext* context, const CStringRange* reading)
{
    if (!_pComposition || !context || _smart.empty()) return S_FALSE;
    auto display = _smart.text();
    const size_t caret = _smart.caretOffset();
    const LONG trailing = _SmartCaretTrailingLength();
    if (reading && reading->Get()) display.insert(caret, reading->Get(), reading->GetLength());
    auto composition = _pComposition;
    ITfRange* range = nullptr;
    if (FAILED(composition->GetRange(&range)) || !range) return S_FALSE;
    if (_pComposition != composition || _smart.empty())
    {
        range->Release();
        return S_FALSE;
    }
    CStringRange replacement;
    replacement.Set(display.c_str(),display.size());
    bool accepted = false;
#ifdef DIME_RUST_SESSION
    const auto generation = _smart.generation;
#endif
    HRESULT hr = _SetInputString(ec,context,range,&replacement,TRUE,trailing,&accepted);
    range->Release();
#ifdef DIME_RUST_SESSION
    if (generation != _smart.generation) return E_ABORT;
#endif
    if (accepted && _pComposition == composition && !_smart.empty())
    {
        _smartDisplay = std::move(display);
        lastReadingString.Set(_smartDisplay.c_str(),_smartDisplay.size());
        if (!reading && SUCCEEDED(hr))
        {
            ITfRange* target = nullptr;
            ITfProperty* property = nullptr;
            size_t first = _smart.first(), last = _smart.last();
#ifdef DIME_TWO_CODE
            if (_smart.twoKey) first = last = _smart.target();
#endif
            LONG left = LONG(_smart.text(first).size());
            LONG right = LONG(_smart.text(last+1).size()) - LONG(_smartDisplay.size());
            LONG moved = 0;
            if (SUCCEEDED(_pComposition->GetRange(&target)) && target &&
                SUCCEEDED(target->ShiftStart(ec,left,&moved,nullptr)) && moved==left &&
                SUCCEEDED(target->ShiftEnd(ec,right,&moved,nullptr)) && moved==right &&
                SUCCEEDED(context->GetProperty(GUID_PROP_ATTRIBUTE,&property)) && property)
            {
                VARIANT value = {};
                value.vt = VT_I4;
                value.lVal = _gaDisplayAttributeConverted;
                property->SetValue(ec,target,&value);
            }
            if (property) property->Release();
            if (target) target->Release();
        }
    }
    return hr;
}

HRESULT CDIME::_RestoreSmart(TfEditCookie ec, ITfContext* context, bool reveal)
{
    if (!_pUIPresenter || _smart.empty()) return S_FALSE;
#ifdef DIME_TWO_CODE
    if (_smart.twoKey) return _ShowTwoKey(ec,context);
#endif
    _arrayInput = {};
    auto composition = _pComposition;
    _pCompositionProcessorEngine->PurgeVirtualKey();
    _pUIPresenter->Show(FALSE);
    if (!composition || composition != _pComposition || !_pUIPresenter || _smart.empty()) return S_FALSE;
    _pUIPresenter->SetInlinePreview(true);
    if (_CreateAndStartCandidate(_pCompositionProcessorEngine,ec,context) != S_OK)
    {
        if (_pUIPresenter) _pUIPresenter->SetInlinePreview(false);
        if (composition != _pComposition) return S_FALSE;
        return _HandleCancel(ec,context);
    }
    if (composition != _pComposition || !_pUIPresenter || _smart.empty()) return S_FALSE;
    _candidateMode = CANDIDATE_MODE::CANDIDATE_ORIGINAL;
    CDIMEArray<CCandidateListItem> list;
    _pUIPresenter->_ClearCandidateList();
    if (composition != _pComposition || _smart.empty()) return S_FALSE;
    _smart.menu.clear();
    if (reveal && !_IsSecureMode())
    {
        try
        {
            if (!_smart.current().punctuation)
            {
                if (!_smart.model || !*_smart.model) _smart.model = std::make_shared<Smart::Model>();
                auto& model = *_smart.model;
                if (Smart::beginRead(_smart,model))
                {
                    Smart::Model::Read transaction{model};
                    Smart::options(_smart,model);
                }
            }
        }
        catch (...) { _smart.menu.clear(); }
    }
    size_t count = _smart.menu.empty() ? _smart.current().words.size() : _smart.menu.size();
    for (size_t i=0; i<count; ++i)
    {
        const auto& word = _smart.menu.empty() ? _smart.current().words[i] : _smart.menu[i].word;
        auto item = list.Append();
        if (!item) return E_OUTOFMEMORY;
        item->_ItemString.Set(word.c_str(),word.size());
    }
    _pUIPresenter->_SetCandidateText(&list,_pCompositionProcessorEngine->GetCandidateListIndexRange(),
        FALSE,_pCompositionProcessorEngine->GetCandidateWindowWidth(),false,
        reveal ? _SmartEmoji(_smart.cursor) : std::vector<std::wstring>());
    if (composition != _pComposition || !_pUIPresenter || _smart.empty()) return S_FALSE;
    _pUIPresenter->_SetCandidateSelection(_smart.menuSelection(),FALSE);
    if (composition != _pComposition || !_pUIPresenter || _smart.empty()) return S_FALSE;
    if (reveal) _pUIPresenter->RevealCandidates();
    return _RenderSmart(ec,context);
}

HRESULT CDIME::_CancelSmartKey(TfEditCookie ec, ITfContext* context)
{
    if (_smart.marked())
    {
        Smart::PreviewEdit edit(_smart);
        _smart.unmark();
        return edit.finish(_RestoreSmart(ec,context));
    }
    if (!_smart.empty() && _pUIPresenter && !_pUIPresenter->InlinePreview())
        return _RestoreSmart(ec,context);
    return _HandleCancel(ec,context);
}

std::vector<std::wstring> CDIME::_EmojiFor(const std::wstring& word) const
{
#ifdef DIME_EMOJI
    if (CConfig::ShowsEmoji(Global::imeMode) && !_isGameMode && !_IsSecureMode())
    {
        try { return Emoji::Find(word); }
        catch (...) {}
    }
#endif
    word;
    return {};
}

std::vector<std::wstring> CDIME::_EmojiFor(CDIMEArray<CCandidateListItem>& words) const
{
    if (!words.Count()) return {};
    const auto& first = words.GetAt(0)->_ItemString;
    return first.Get() ? _EmojiFor(std::wstring(first.Get(), first.GetLength())) : std::vector<std::wstring>();
}

// 插入點所在的詞的表情符號。清單標示的詞就是文字中的詞。
std::vector<std::wstring> CDIME::_SmartEmoji(size_t target)
{
    _emojiStart = target;
    _emojiCount = 0;
    if (target >= _smart.units.size() || _smart.units[target].punctuation) return {};
    const auto selected = _smart.menuSelection();
    if (selected < _smart.menu.size())
    {
        const auto& option = _smart.menu[selected];
        _emojiStart = option.start;
        _emojiCount = option.indices.size();
        return _EmojiFor(option.word);
    }
    _emojiCount = 1;
    return _EmojiFor(_smart.units[target].value());
}

// 使用者選出表情符號時，用它取代這個詞。它不是字，所以不學習，後面的字也不使用它前面的文字。
bool CDIME::_ReplaceWithEmoji()
{
#ifdef DIME_EMOJI
    if (!_pUIPresenter || !_pUIPresenter->_IsEmojiSelected()) return false;
    const WCHAR* text = nullptr;
    const auto length = _pUIPresenter->_GetSelectedCandidateString(&text);
    if (!text || !length) return false;
    Smart::Unit unit;
    unit.words.emplace_back(text, length);
    unit.punctuation = unit.locked = unit.emoji = true;
    unit.span = 1;
    unit.twoKey = _smart.twoKey;
    _smart.replace(_emojiStart, _emojiCount, std::move(unit));
    return true;
#else
    return false;
#endif
}

std::vector<std::wstring> CDIME::_PickedEmoji(const Smart::Buffer& buffer)
{
    std::vector<std::wstring> result;
    for (const auto& unit : buffer.units)
        if (unit.emoji) result.push_back(unit.value());
    return result;
}

// 送出清單中選出的表情符號。它沒有聯想字詞，下一個字也不使用它選字。
HRESULT CDIME::_CommitEmoji(TfEditCookie ec, ITfContext* context)
{
    const WCHAR* text = nullptr;
    const auto length = _pUIPresenter->_GetSelectedCandidateString(&text);
    if (!text || !length || length >= MAX_COMMIT_LENGTH || !_pComposition) return S_FALSE;
    const std::wstring emoji(text, length);
    ITfRange* range = nullptr;
    bool allowed = false;
    if (SUCCEEDED(_pComposition->GetRange(&range)) && range)
    {
        allowed = _PreselectionAllowed(ec, context, range);
        range->Release();
    }
    CStringRange value;
    const HRESULT hr = _AddComposingAndChar(ec, context, &value.Set(emoji.c_str(), emoji.size()));
    if (hr != S_OK) return hr;
    _ClearAutoSpace();
    _ForgetPreviousCommit();
    _HandleComplete(ec, context);
    _DeleteCandidateList(TRUE, context);
#ifdef DIME_EMOJI
    if (allowed) Emoji::Count({ emoji });
#endif
    return S_OK;
}

// 把自訂詞庫中，可以接在最後一個字前面的詞寫入詞庫。
bool CDIME::_SyncSmartPhrases(ULONGLONG deadline)
{
    if (_smart.empty() || !_pCompositionProcessorEngine) return true;
    try
    {
        const auto head = Smart::tail(_smart.before + _smart.text(_smart.units.size() - 1), 1);
        if (!Smart::openModel(_smart.model, deadline)) return false;
        if (head.empty()) return true;
        CStringRange key;
        CDIMEArray<CCandidateListItem> phrases;
        _pCompositionProcessorEngine->GetCandidateStringInConverted(key.Set(head.c_str(), head.size()), &phrases, true);
        return Smart::syncPhrases(*_smart.model, head, phrases, _pCompositionProcessorEngine->HasCustomPhrases(), deadline);
    }
    catch (...) { return false; }
}

// 最後一個按鍵沒有讀到詞庫時，送出文字以前再讀一次。所有步驟共用一個期限，比一般按鍵的期限長。
// 傳回 true 表示文字已改變。
bool CDIME::_ReadAgain()
{
    if (!_smart.unread || _smart.empty() || _IsSecureMode()) return false;
    const auto text = _smart.text();
    const ULONGLONG deadline = GetTickCount64() + (Smart::lastPatience() ? Smart::longestLastRead : Smart::longestRead);
    const bool synced = _SyncSmartPhrases(deadline);
    // 期限已過時，仍會再讀一次。其他程式正在寫入時，可以讀取，但不能同步自訂詞庫。
    Smart::reconsider(_smart, deadline);
    if (_smart.unread) Smart::lastPatience() = false;
    if (!synced) _smart.unread = true;
    return _smart.text() != text;
}

// 使用者在 ↓ 清單單獨選出的字，提高它在倉頡碼表的次數。選出整個詞時，不改變單字的次數。
void CDIME::_AddCangjiePicks(const Smart::Buffer& buffer, Smart::Pairs& pairs)
{
    if (buffer.learningBlocked || !_pCompositionProcessorEngine || _pCompositionProcessorEngine->CangjieGeneration() < 0) return;
    for (const auto& unit : buffer.units)
        if (unit.locked && unit.span == 1 && unit.key.size() > 3 && unit.key.compare(0, 3, L"#c/") == 0)
            pairs.emplace_back(L"^" + unit.key, unit.value());
}

std::wstring CDIME::_PickedCangjieCode(TfEditCookie ec, ITfContext* context)
{
    UINT count = 0;
    if (Global::imeMode != IME_MODE::IME_MODE_CANGJIE || _isGameMode || !_pComposition || !_pUIPresenter ||
        _pUIPresenter->InlinePreview() || FAILED(_pUIPresenter->GetCount(&count)) || count < 2 ||
        (_candidateMode != CANDIDATE_MODE::CANDIDATE_ORIGINAL && _candidateMode != CANDIDATE_MODE::CANDIDATE_INCREMENTAL)) return {};
    // 即時清單只保留還沒有輸入的字碼。
    const WCHAR* rest = nullptr;
    const DWORD_PTR length = _pUIPresenter->_GetSelectedCandidateKeyCode(&rest);
    std::wstring code;
    if (_candidateMode == CANDIDATE_MODE::CANDIDATE_INCREMENTAL)
        for (DWORD_PTR i = 0; i < _pCompositionProcessorEngine->GetVirtualKeyLength(); ++i)
            code.push_back(_pCompositionProcessorEngine->GetVirtualKey(i));
    if (rest) code.append(rest, length);
    // 即時清單含有萬用字元時，不知道完整的字碼。
    if (code.empty() || code.find_first_of(L"*?") != std::wstring::npos) return {};
    for (auto& ch : code) ch = towlower(ch);
    ITfRange* range = nullptr;
    if (FAILED(_pComposition->GetRange(&range)) || !range) return {};
    const bool allowed = _PreselectionAllowed(ec, context, range);
    range->Release();
    return allowed ? L"^#c/" + code : std::wstring();
}

// keepInsertionPoint: the user continues to type, so the next character goes to the same place in the text.
HRESULT CDIME::_CommitSmart(TfEditCookie ec, ITfContext* context, WCHAR suffix, bool keepInsertionPoint)
{
    if (_smart.empty() || !_pComposition) return S_FALSE;
    _ReadAgain();
    const LONG trailing = keepInsertionPoint ? static_cast<LONG>(_smart.trailingLength()) : 0;
    auto text = _smart.text();
    if (suffix) text.push_back(suffix);
    if (text.size() >= MAX_COMMIT_LENGTH) return E_INVALIDARG;
    CStringRange original, converted;
    original.Set(text.c_str(),text.size());
    converted = original;
    if (CConfig::GetDoHanConvert()) _pCompositionProcessorEngine->GetSCFromTC(&original,&converted);
    if (!converted.Get() || converted.GetLength() >= MAX_COMMIT_LENGTH) return E_INVALIDARG;
    StringCchCopyN(_commitString,MAX_COMMIT_LENGTH,converted.Get(),converted.GetLength());
    const bool replace = _smartDisplay != Smart::Text(converted.Get(),converted.GetLength());
    if (replace || _smart.cursor + 1 < _smart.units.size())
    {
        ITfRange* range = nullptr;
        if (FAILED(_pComposition->GetRange(&range)) || !range) return S_FALSE;
        HRESULT hr = replace ? _SetInputString(ec,context,range,&converted,TRUE,trailing)
                             : _PlaceCompositionCaret(ec,context,range,trailing);
        range->Release();
        if (FAILED(hr)) return hr;
    }
    Smart::Words choices;
    Smart::Pairs pairs;
    std::vector<std::wstring> emoji;
    const int generation = _smart.dataGeneration;
    if (_SmartLearningAllowed(ec,context))
    {
        emoji = _PickedEmoji(_smart);
        choices = Smart::corrections(_smart);
        pairs = Smart::contextChoices(_smart);
        _AddCangjiePicks(_smart,pairs);
#ifdef DIME_TWO_CODE
        // 沒有讀到詞庫時，文字依碼表順序選字，不能當作使用者認可的結果。
        if (_smart.twoKey && _smart.sent && !_smart.unread)
            for (auto& pair : Smart::contextChoices(_smart,Smart::Learning::Sent)) pairs.push_back(std::move(pair));
#endif
    }
    _DeleteCandidateList(TRUE,context);
    HRESULT result = _HandleComplete(ec,context);
#ifdef DIME_EMOJI
    if (result == S_OK) Emoji::Count(std::move(emoji));
#endif
    if (result == S_OK && (!choices.empty() || !pairs.empty()))
    {
        try { Smart::remember(std::move(choices),std::move(pairs),generation); }
        catch (...) {}
    }
    return result;
}

// The buffer has the maximum length. With the insertion point in the text, one more character can go in before the commit.
bool CDIME::_SmartBufferFull() const
{
    return _smart.units.size() >= CConfig::SmartBufferMaximum + (_smart.cursor + 1 < _smart.units.size() ? 1 : 0);
}

// S_FALSE: the first phrase cannot go out alone. The caller keeps the text until _SmartBufferFull, and then commits all of it.
// E_ABORT stops work on a replaced composition.
HRESULT CDIME::_ShiftSmart(TfEditCookie ec, ITfContext* context)
{
    if (!_pComposition || CConfig::GetDoHanConvert() || _IsSecureMode()) return S_FALSE;
    // 這裡只能送出畫面上的文字。文字改變時不送出，下一次顯示時更新畫面。
    if (_ReadAgain()) return S_FALSE;
    // The insertion point is in the first phrase, so this phrase must stay. cursor is the character before the insertion point.
    // Only 二碼 has an insertion point before the first character. The other modes also keep the phrase when the point is at its end.
    if (_smart.cursor + (_smart.twoKey ? 1 : 0) < Smart::firstSegment(_smart)) return S_FALSE;
#ifdef DIME_RUST_SESSION
    Smart::PrefixEdit action(_smart,Smart::firstSegment(_smart));
    const size_t count = action.count;
#else
    size_t count = Smart::firstSegment(_smart);
#endif
    if (!count || count >= _smart.units.size()) return S_FALSE;
    auto composition = _pComposition;
#ifndef DIME_RUST_SESSION
    const size_t size = _smart.units.size();
#endif
    const bool learn = _SmartLearningAllowed(ec,context);
#ifdef DIME_RUST_SESSION
    if (composition != _pComposition || !action.current(_smart)) return E_ABORT;
#else
    if (composition != _pComposition || size != _smart.units.size()) return S_FALSE;
#endif
    Smart::Buffer prefix = _smart;
    prefix.units.resize(count);
    const auto released = prefix.text();
    ITfRange* rest = nullptr;
    if (FAILED(_pComposition->GetRange(&rest)) || !rest)
    {
#ifdef DIME_RUST_SESSION
        if (composition != _pComposition || !action.current(_smart)) return E_ABORT;
#endif
        return S_FALSE;
    }
    LONG moved = 0;
    ITfRange* done = nullptr;
    bool ok = SUCCEEDED(rest->Clone(&done)) && done &&
        SUCCEEDED(rest->ShiftStart(ec,LONG(released.size()),&moved,nullptr)) && moved==LONG(released.size()) &&
        SUCCEEDED(done->ShiftEndToRange(ec,rest,TF_ANCHOR_START)) && _pComposition == composition &&
#ifdef DIME_RUST_SESSION
        action.current(_smart) &&
#endif
        composition->ShiftStart(ec,rest)==S_OK;
#ifdef DIME_RUST_SESSION
    // Update the buffer before releasing COM objects or clearing attributes.
    const bool same = composition == _pComposition;
    const bool current = same && action.current(_smart);
    const bool applied = current ? action.finish(_smart,ok) : same && ok && action.release(_smart);
    if (applied)
    {
        _smartDisplay = _smart.text();
        lastReadingString.Set(_smartDisplay.c_str(),_smartDisplay.size());
    }
    const auto cleanup = current ? LimeStore::lime_session_begin() : 0;
    if (current) _smart.pending = cleanup;
#endif
    rest->Release();
    if (ok)
    {
        ITfProperty* attr = nullptr;
        if (SUCCEEDED(context->GetProperty(GUID_PROP_ATTRIBUTE,&attr)) && attr)
        {
            attr->Clear(ec,done);
            attr->Release();
        }
    }
    if (done) done->Release();
#ifdef DIME_RUST_SESSION
    if (!current || !LimeStore::lime_session_finish(&_smart.pending,cleanup,1) || composition != _pComposition)
        return E_ABORT;
    if (!applied) return S_FALSE;
#else
    if (!ok || composition != _pComposition || size != _smart.units.size()) return S_FALSE;
    _smart.menu.clear();
    _smart.unmark();
    _smart.before = Smart::tail(_smart.before+released);
    _smart.units.erase(_smart.units.begin(),_smart.units.begin()+count);
    _smart.cursor = _smart.cursor >= count ? _smart.cursor-count : 0;
    _smart.graph.reset();
    _smartDisplay = _smart.text();
    lastReadingString.Set(_smartDisplay.c_str(),_smartDisplay.size());
#endif
    if (learn && !_smart.learningBlocked && !_IsSecureMode())
    {
        try
        {
            auto pairs = Smart::contextChoices(prefix);
            auto words = Smart::corrections(prefix);
            _AddCangjiePicks(prefix,pairs);
#ifdef DIME_EMOJI
            Emoji::Count(_PickedEmoji(prefix));
#endif
            if (!pairs.empty() || !words.empty()) Smart::remember(std::move(words),std::move(pairs),prefix.dataGeneration);
        }
        catch (...) {}
    }
    return S_OK;
}

void CDIME::_SetSmartArrayInput(CDIMEArray<CCandidateListItem>& list, Smart::ArrayInput kind)
{
    _arrayInput = {};
    _arrayInput.arrayInput = kind;
    for (UINT i = 0; i < list.Count(); ++i)
    {
        const auto& value = list.GetAt(i)->_ItemString;
        _arrayInput.words.emplace_back(value.Get() ? value.Get() : L"", value.Get() ? value.GetLength() : 0);
    }
}

HRESULT CDIME::_SelectSmartArrayInput(TfEditCookie ec, ITfContext* context)
{
    if (!_pUIPresenter || !_pComposition || !_pCompositionProcessorEngine) return S_FALSE;
    auto composition = _pComposition;
    const int slot = _pUIPresenter->_GetCandidateSelection();
    if (slot < 0 || !_arrayInput.selectArraySlot(static_cast<unsigned>(slot)))
    {
        _ClearFailedCode(ec,context);
        DoBeep(BEEP_TYPE::BEEP_COMPOSITION_ERROR);
        return S_OK;
    }
    Smart::Unit choice = std::move(_arrayInput);
    _arrayInput = {};
    _SmartLearningAllowed(ec,context);
    if (composition != _pComposition || !_pUIPresenter) return S_FALSE;
    Smart::PreviewEdit edit(_smart);
    _smart.append(std::move(choice));
    if (!_IsSecureMode()) Smart::reconsider(_smart);
    return edit.finish(_RestoreSmart(ec,context));
}

HRESULT CDIME::_HandleCandidateFinalize(TfEditCookie ec, _In_ ITfContext *pContext, bool continuing)
{
    if (_arrayInput.arrayInput != Smart::ArrayInput::None)
        return _SelectSmartArrayInput(ec,pContext);
#ifdef DIME_TWO_CODE
    // 二碼模式的選字鍵由核心處理。這裡處理滑鼠點選。
    if (_smart.twoKey) return _SelectTwoKey(ec,pContext);
#endif
    if (!_smart.empty())
    {
        _smart.unmark();
        if (_pUIPresenter && !_pUIPresenter->InlinePreview())
        {
            if (!_ReplaceWithEmoji()) _smart.choose(UINT(_pUIPresenter->_GetCandidateSelection()));
            if (!_IsSecureMode()) Smart::reconsider(_smart);
        }
        if (!continuing || _smart.text().size() >= MAX_COMMIT_LENGTH/2)
            return _CommitSmart(ec,pContext,0,continuing);
        if (_smart.units.size() >= CConfig::SmartBufferLimit())
        {
            const HRESULT shifted = _ShiftSmart(ec,pContext);
            if (FAILED(shifted)) return S_FALSE;
            if (shifted == S_FALSE && _SmartBufferFull()) return _CommitSmart(ec,pContext,0,true);
        }
        _DeleteCandidateList(TRUE,pContext);
        return S_OK;
    }
    if (continuing) _ForgetPreviousCommit();
	debugPrint(L"CDIME::_HandleCandidateFinalize()");
	return _HandleCandidateWorker(ec, pContext, false, !continuing);
}

//+---------------------------------------------------------------------------
//
// _HandleCandidateConvert
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCandidateConvert(TfEditCookie ec, _In_ ITfContext *pContext)
{
    if (_arrayInput.arrayInput != Smart::ArrayInput::None)
        return _SelectSmartArrayInput(ec,pContext);
    if (!_smart.empty() && _pUIPresenter)
    {
        if (_pUIPresenter->InlinePreview() && _smart.marked())
        {
            if (_SmartLearningAllowed(ec,pContext) && _smart.model && _smart.model->addPhrase(_smart))
                return _RestoreSmart(ec,pContext);
            DoBeep(BEEP_TYPE::BEEP_WARNING);
            return S_OK;
        }
        if (_pUIPresenter->InlinePreview()) return _CommitSmart(ec,pContext);
        Smart::PreviewEdit edit(_smart);
        if (!_ReplaceWithEmoji()) _smart.choose(UINT(_pUIPresenter->_GetCandidateSelection()));
        if (!_IsSecureMode()) Smart::reconsider(_smart);
        return edit.finish(_RestoreSmart(ec,pContext));
    }
	debugPrint(L"CDIME::_HandleCandidateFinalize()");
    return _HandleCandidateWorker(ec, pContext);
	
}

//+---------------------------------------------------------------------------
//
// _HandleCandidateWorker
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCandidateWorker(TfEditCookie ec, _In_ ITfContext *pContext, bool automatic, bool picked)
{

	debugPrint(L"CDIME::_HandleCandidateWorker() _IsComposing()= %d", _IsComposing());
    HRESULT hr = S_OK;
	CStringRange commitString, convertedString;
	CDIMEArray<CCandidateListItem> candidatePhraseList;	
	CStringRange lastChar;
	CStringRange notify;
	
    if (nullptr == _pUIPresenter)
    {
        goto Exit; //should not happen
    }
	
	const WCHAR* pCandidateString = nullptr;
	DWORD_PTR candidateLen = 0;
	BOOL arrayUsingSPCode =FALSE;

	if (!_IsComposing())
		_StartComposition(pContext);

	if (_pUIPresenter->_IsEmojiSelected()) return _CommitEmoji(ec, pContext);

	candidateLen = _pUIPresenter->_GetSelectedCandidateString(&pCandidateString);

	if (Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY40_BIG5)
		// check if the _strokebuffer is array special code
	{
		
		if(_pCompositionProcessorEngine->CollectWordFromArraySpeicalCode(&pCandidateString)) 
			arrayUsingSPCode = TRUE;
	}
	
	if (candidateLen == 0)
    {
		//if(_candidateMode == CANDIDATE_WITH_NEXT_COMPOSITION || _candidateMode == CANDIDATE_PHRASE)
		if(_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE)
		{
			_HandleCancel(ec, pContext);
			goto Exit;
		}
		else
		{
			hr = S_FALSE;
			_HandleCancel(ec, pContext);
			DoBeep(BEEP_TYPE::BEEP_COMPOSITION_ERROR); //beep for no valid mapping found
			goto Exit;
		}
    }
	if (_pCompositionProcessorEngine->IsArrayShortCode() && candidateLen == 1 && *pCandidateString == 0x2394) // empty position in arry short code table.
	{
		hr = S_FALSE;
		if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
			DoBeep(BEEP_TYPE::BEEP_WARNING);
		else
		{
			_ClearFailedCode(ec, pContext);
			DoBeep(BEEP_TYPE::BEEP_COMPOSITION_ERROR); //beep for no valid mapping found
		}
		goto Exit;
	}
	
	
	if (candidateLen >= MAX_COMMIT_LENGTH)
	{
		hr = E_INVALIDARG;
		goto Exit;
	}
	StringCchCopy(_commitString, 1, L"\0");
	StringCchCatN(_commitString, MAX_COMMIT_LENGTH, pCandidateString, candidateLen);
	commitString.Set(_commitString, candidateLen);
	//_commitString = commitString;
	
	{
		const size_t units = candidateLen >= 2 && IS_SURROGATE_PAIR(_commitString[candidateLen-2], _commitString[candidateLen-1]) ? 2 : 1;
		lastChar.Set(_commitString + candidateLen - units, units);
	}
	//-----------------do reverse conversion notify. We should not show notify in UI-less mode, thus cancel reverse conversion notify in UILess Mode
	if (!_IsUILessMode())
	{
		// Defense in depth: also check CLSID/GUIDProfile, not just the cached pointer.
		// If reload flag was ever missed (e.g. legacy stale .ini state), the cached
		// provider could disagree with the user's actual selection. Aligning the
		// gate with _LoadConfig's lifecycle gate prevents stale notify popups.
		if (_pITfReverseConversion[(UINT)Global::imeMode]
		    && !IsEqualCLSID(CConfig::GetReverseConverstionCLSID(), CLSID_NULL)
		    && !IsEqualCLSID(CConfig::GetReverseConversionGUIDProfile(), CLSID_NULL))
		{
			_AsyncReverseConversion(pContext); //asynchronized the reverse conversion with editsession for better perfomance
		}
		//-----------------or complete real key code when input with wildcard
		else if (_isCandidateWithWildcard)
		{
			const WCHAR* pCandidateKeyCode = nullptr;
			DWORD_PTR keyCodeLen = _pUIPresenter->_GetSelectedCandidateKeyCode(&pCandidateKeyCode);
			StringCchCopy(_commitKeyCode, 1, L"\0");
			if(pCandidateKeyCode)
				StringCchCatN(_commitKeyCode, MAX_KEY_LENGTH, pCandidateKeyCode, keyCodeLen);
			CStringRange commitKeyCode, convertedKeyCode;
			_pCompositionProcessorEngine->GetReadingString(&convertedKeyCode, NULL, &commitKeyCode.Set(_commitKeyCode, wcslen(_commitKeyCode)));
			_pUIPresenter->ShowNotifyText(&convertedKeyCode, 0, 0, NOTIFY_TYPE::NOTIFY_REVERSE_LOOKUP);
		}

	}
	//-----------------do  array spcial code notify. We should not show notify in UI-less mode, thus cancel forceSP mode in UILess Mode---
	BOOL ArraySPFound = FALSE;            
	if(Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY40_BIG5 &&
		!_IsUILessMode()  && !arrayUsingSPCode && (CConfig::GetArrayForceSP() || CConfig::GetArrayNotifySP()))
	{
		CStringRange specialCode;
		CStringRange notifyText;
		ArraySPFound = _pCompositionProcessorEngine->GetArraySpeicalCodeFromConvertedText(&commitString, &specialCode); 
		if(specialCode.Get())
			_pUIPresenter->ShowNotifyText(&specialCode, 0, 0, NOTIFY_TYPE::NOTIFY_SPECIAL_CODE);
	}
	convertedString = commitString;
	//----------------- do TC to SC covert if required----------------------------------------------------------------------------------
	if(CConfig::GetDoHanConvert())
	{
		_pCompositionProcessorEngine->GetSCFromTC(&commitString, &convertedString);
	}
	//----------------- commit the selected string  ------------------------------------------------------------------------------------ 
	if(Global::imeMode == IME_MODE::IME_MODE_ARRAY && !_IsUILessMode()  && !arrayUsingSPCode && CConfig::GetArrayForceSP() &&  ArraySPFound )
	{
		_HandleCancel(ec, pContext);
		DoBeep(BEEP_TYPE::BEEP_WARNING);
		return hr;
	}
	else
	{
		std::wstring pickedCode;
		if (picked && !automatic) pickedCode = _PickedCangjieCode(ec, pContext);
		if (_isGameMode)
		{
			// 遊戲降级模式：沒有 text store 可寫，改用 _AddCharAndFinalize 的降级分支，
			// 把選好的字用 PostMessage(WM_CHAR) 直接送給遊戲視窗。
			hr = _AddCharAndFinalize(ec, pContext, &convertedString);
		}
		else
		{
			hr = _AddComposingAndChar(ec, pContext, &convertedString);
		}
		if (hr != S_OK) return hr;
		// Do not send _endcandidatelist (or handleComplete) here to avoid cand dissapear in win8 metro
        _RememberCandidate(ec, pContext, convertedString);
		_HandleComplete(ec,pContext);
		if (!pickedCode.empty() && _pCompositionProcessorEngine)
		{
			const int generation = _pCompositionProcessorEngine->CangjieGeneration();
			try { Smart::remember({}, {{pickedCode, std::wstring(_commitString, candidateLen)}}, generation); }
			catch (...) {}
		}
	}
	//-----------------do accociated phrase (make phrase)--------------------------------------------------------------------------------
	// Issue #27.  Turn off associated phrase to avoid cursor gone in command shell.
	if (CConfig::GetPreselectCandidate() != 2 && CConfig::GetMakePhrase() && !isCMDShell())
	{
		_pCompositionProcessorEngine->GetCandidateStringInConverted(lastChar, &candidatePhraseList);

		// We have a candidate list if candidatePhraseList.Cnt is not 0
		// If we are showing reverse conversion, use UIPresenter

		if (candidatePhraseList.Count())
		{

			_pUIPresenter->_ClearCandidateList();
			_pUIPresenter->_SetCandidateText(&candidatePhraseList, _pCompositionProcessorEngine->GetCandidateListIndexRange(),
				FALSE, _pCompositionProcessorEngine->GetCandidateWindowWidth(), true);
			_pUIPresenter->_SetCandidateSelection(-1, FALSE); // set selected index to -1 if showing phrase candidates
			_candidateMode = CANDIDATE_MODE::CANDIDATE_PHRASE;
			_isCandidateWithWildcard = FALSE;	
			
			// Show phrase candidate window using the last saved composition rect for positioning.
			// _StartLayout now updates the null range even for the same context,
			// so _GetTextExt fails cleanly and the fallback uses _rectCompRange.
			if (_pUIPresenter)
			{
				ITfDocumentMgr* pDocMgr = nullptr;
				if (SUCCEEDED(pContext->GetDocumentMgr(&pDocMgr)))
				{
					_pUIPresenter->_StartCandidateList(_tfClientId, pDocMgr, pContext, ec, nullptr, _pCompositionProcessorEngine->GetCandidateWindowWidth());
					pDocMgr->Release();
				}
			}
			
		}
		else
		{
            _DeleteCandidateList(TRUE, pContext);
		}


	}
	else
		_DeleteCandidateList(TRUE, pContext); // endCanddiateUI if not doing associated phrase.
		
    if (automatic && _WatchCommitMouse())
    {
        _autoSpacePosition = _CaretPosition(pContext, ec);
        _autoSpaceContext = pContext;
        _awaitingCommitEdit = true;
    }
Exit:
    return hr;
}

//+---------------------------------------------------------------------------
//
// _HandleCandidateArrowKey
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCandidateArrowKey(TfEditCookie ec, _In_ ITfContext *pContext, _In_ KEYSTROKE_FUNCTION keyFunction)
{
	debugPrint(L"CDIME::_HandleCandidateArrowKey()");
    ec;
    pContext;

    if (_pUIPresenter->InlinePreview())
    {
        if ((Global::ModifiersValue & (TF_MOD_LSHIFT | TF_MOD_RSHIFT | TF_MOD_SHIFT)) &&
            (keyFunction == KEYSTROKE_FUNCTION::FUNCTION_MOVE_LEFT ||
             keyFunction == KEYSTROKE_FUNCTION::FUNCTION_MOVE_RIGHT))
        {
            Smart::PreviewEdit edit(_smart);
            if (_smart.mark(keyFunction==KEYSTROKE_FUNCTION::FUNCTION_MOVE_RIGHT))
                return edit.finish(_RestoreSmart(ec,pContext));
            return S_OK;
        }
        if (_smart.marked())
        {
            Smart::PreviewEdit edit(_smart);
            _smart.unmark();
            return edit.finish(_RestoreSmart(ec,pContext));
        }
        if (keyFunction == KEYSTROKE_FUNCTION::FUNCTION_MOVE_DOWN)
        {
            if (!_smart.empty()) return _RestoreSmart(ec,pContext,true);
            _pUIPresenter->RevealCandidates();
        }
#ifdef DIME_RUST_SESSION
        else if (!_smart.empty())
        {
            unsigned direction;
            switch (keyFunction)
            {
            case KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_TOP: direction=0; break;
            case KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_BOTTOM: direction=1; break;
            case KEYSTROKE_FUNCTION::FUNCTION_MOVE_LEFT: direction=2; break;
            case KEYSTROKE_FUNCTION::FUNCTION_MOVE_RIGHT: direction=3; break;
            default: return S_OK;
            }
            Smart::PreviewEdit edit(_smart);
            if (_smart.moveCursor(direction)) return edit.finish(_RestoreSmart(ec,pContext));
        }
#else
        else if (!_smart.empty() && (keyFunction == KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_TOP ||
                 keyFunction == KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_BOTTOM))
        {
            _smart.cursor = keyFunction == KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_TOP ? 0 : _smart.units.size()-1;
            return _RestoreSmart(ec,pContext);
        }
        else if (!_smart.empty() && keyFunction == KEYSTROKE_FUNCTION::FUNCTION_MOVE_LEFT && _smart.cursor)
        {
            --_smart.cursor;
            return _RestoreSmart(ec,pContext);
        }
        else if (!_smart.empty() && keyFunction == KEYSTROKE_FUNCTION::FUNCTION_MOVE_RIGHT && _smart.cursor+1 < _smart.units.size())
        {
            ++_smart.cursor;
            return _RestoreSmart(ec,pContext);
        }
#endif
        return S_OK;
    }
    _pUIPresenter->AdviseUIChangedByArrowKey(keyFunction);

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _HandleCandidateSelectByNumber
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCandidateSelectByNumber(TfEditCookie ec, _In_ ITfContext *pContext, _In_ UINT uCode,_In_ WCHAR wch)
{
	debugPrint(L"CDIME::_HandleCandidateSelectByNumber() \n");

	int iSelectAsNumber = _pCompositionProcessorEngine->GetCandidateListIndexRange()->GetIndex(uCode, wch, Global::ModifiersValue, _candidateMode);
	debugPrint(L"CDIME::_HandleCandidateSelectByNumber() iSelectAsNumber = %d", iSelectAsNumber);

	if (iSelectAsNumber == -1)
    {
        return S_FALSE;
    }

    if (_pUIPresenter)
    {
        if (_pUIPresenter->_SetCandidateSelectionInPage(iSelectAsNumber))
        {
            return _HandleCandidateConvert(ec, pContext);
        }
    }

    return S_FALSE;
}

//+---------------------------------------------------------------------------
//
// _HandlePhraseFinalize
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandlePhraseFinalize(TfEditCookie ec, _In_ ITfContext *pContext)
{
	debugPrint(L"CDIME::_HandlePhraseFinalize() ");
    HRESULT hr = S_OK;

    DWORD phraseLen = 0;
    const WCHAR* pPhraseString = nullptr;

    phraseLen = (DWORD)_pUIPresenter->_GetSelectedCandidateString(&pPhraseString);

    CStringRange phraseString, clearString;
    phraseString.Set(pPhraseString, phraseLen);

    if (phraseLen)
    {

        // 遊戲降级模式：聯想詞同樣沒有 text store 可寫，改走降级提交分支送進遊戲。
        if ((hr = _isGameMode ? _AddCharAndFinalize(ec, pContext, &phraseString)
                              : _AddComposingAndChar(ec, pContext, &phraseString)) != S_OK)
        {
            return hr;
        }
    }

    _HandleComplete(ec, pContext);

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _HandlePhraseArrowKey
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandlePhraseArrowKey(TfEditCookie ec, _In_ ITfContext *pContext, _In_ KEYSTROKE_FUNCTION keyFunction)
{
	debugPrint(L"CDIME::_HandlePhraseArrowKey() ");
    ec;
    pContext;

    _pUIPresenter->AdviseUIChangedByArrowKey(keyFunction);

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _HandlePhraseSelectByNumber
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandlePhraseSelectByNumber(TfEditCookie ec, _In_ ITfContext *pContext, _In_ UINT uCode, _In_ WCHAR wch)
{
	debugPrint(L"CDIME::_HandlePhraseSelectByNumber() ");
	int iSelectAsNumber = _pCompositionProcessorEngine->GetCandidateListIndexRange()->GetIndex(uCode, wch, Global::ModifiersValue, _candidateMode);
    if (iSelectAsNumber == -1)
    {
        return S_FALSE;
    }

    if (_pUIPresenter)
    {
        if (_pUIPresenter->_SetCandidateSelectionInPage(iSelectAsNumber))
        {
            return _HandlePhraseFinalize(ec, pContext);
        }
    }

    return S_FALSE;
}

//+---------------------------------------------------------------------------
//
// _CreateAndStartCandidate
//
//----------------------------------------------------------------------------

HRESULT CDIME::_CreateAndStartCandidate(_In_ CCompositionProcessorEngine *pCompositionProcessorEngine, TfEditCookie ec, _In_ ITfContext *pContext)
{
	debugPrint(L"CDIME::_CreateAndStartCandidate(), _candidateMode = %d", _candidateMode);
    if (!_pUIPresenter || !pCompositionProcessorEngine || !pContext)
    {
        return E_UNEXPECTED;
    }
    if (_candidateMode != CANDIDATE_MODE::CANDIDATE_NONE)
    {
        return S_OK;
    }
    if (!_pComposition)
    {
        return E_UNEXPECTED;
    }

    ITfDocumentMgr* manager = nullptr;
    HRESULT hr = pContext->GetDocumentMgr(&manager);
    if (FAILED(hr) || !manager)
    {
        return FAILED(hr) ? hr : E_UNEXPECTED;
    }
    ITfRange* range = nullptr;
    hr = _pComposition->GetRange(&range);
    if (SUCCEEDED(hr) && range)
    {
        hr = _pUIPresenter->_StartCandidateList(_tfClientId, manager, pContext, ec,
            range, pCompositionProcessorEngine->GetCandidateWindowWidth());
        range->Release();
    }
    else if (SUCCEEDED(hr))
    {
        hr = E_UNEXPECTED;
    }
    manager->Release();
    return hr;
}


//+---------------------------------------------------------------------------
//
// _DeleteCandidateList
//
//----------------------------------------------------------------------------

VOID CDIME::_DeleteCandidateList(BOOL isForce, _In_opt_ ITfContext *pContext)
{
    _arrayInput = {};
	pContext;
	debugPrint(L"CDIME::_DeleteCandidateList()\n");
	if(_pCompositionProcessorEngine) 
	{
	    _pCompositionProcessorEngine->PurgeVirtualKey();
	}

     if (_pUIPresenter && isForce)
    {
		_pUIPresenter->_EndCandidateList();
    }
	_candidateMode = CANDIDATE_MODE::CANDIDATE_NONE;
    _isCandidateWithWildcard = FALSE;
}
