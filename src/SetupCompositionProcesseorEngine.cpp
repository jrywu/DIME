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
#include <Shlobj.h>
#include <Shlwapi.h>
#include "DIME.h"
#include "CompositionProcessorEngine.h"
#include "BaseStructure.h"
#include "Globals.h"
#include "KeyHandlerEditSession.h"
#include <memory>
#ifdef DIME_RUST_STORE
#include "rust/include/lime_text.h"
#endif
#include <bcrypt.h>
#include "DIMESettings/SuppliedTables.h"
#include "TableDatabase.h"
#include "CustomTableSave.h"
#include <map>
#include <set>

static std::wstring InstalledTable(LPCWSTR name);


//+---------------------------------------------------------------------------
//
// SetupConfiguration
//
//----------------------------------------------------------------------------

void CCompositionProcessorEngine::SetupConfiguration(IME_MODE imeMode)
{
	debugPrint(L"CCompositionProcessorEngine::SetupConfiguration() \n");
	_isKeystrokeSort = FALSE;
	_isWildCardWordFreqSort = TRUE;

	//Override options for specific IME.
	if (imeMode == IME_MODE::IME_MODE_DAYI)
	{
		CConfig::SetSpaceAsFirstCaniSelkey(TRUE);
	}
	else if (imeMode == IME_MODE::IME_MODE_ARRAY)
	{
		CConfig::SetMaxCodes(5);
		CConfig::SetSpaceAsFirstCaniSelkey(FALSE);
		if (CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY40_BIG5)
			CConfig::SetAutoCompose(TRUE);
	}
	else if (imeMode == IME_MODE::IME_MODE_PHONETIC)
	{
		CConfig::SetSpaceAsFirstCaniSelkey(FALSE);
	}
	else if (imeMode == IME_MODE::IME_MODE_CANGJIE)
	{
		// 空白鍵結束字碼，數字鍵選字。
		CConfig::SetSpaceAsFirstCaniSelkey(FALSE);
	}
	if (_pTableDictionaryEngine[(UINT)imeMode])
		_pEndkey = _pTableDictionaryEngine[(UINT)imeMode]->GetEndkey();

	return;
}


//+---------------------------------------------------------------------------
//
// SetupBig5Engine
//
// Creates (or recreates) a Big5-filtered CMemoryFile + CTableDictionaryEngine
// for the given imeMode slot, wrapping the already-loaded main dictionary
// file/engine for that slot.  Any previous Big5 engine/file is deleted first.
//
//----------------------------------------------------------------------------

void CCompositionProcessorEngine::SetupBig5Engine(IME_MODE imeMode, LCID locale)
{
	UINT slot = (UINT)imeMode;

	// Big5 engines are only needed for the currently active IME mode.
	// SetupDictionaryFile is also called for secondary modes by the reverse-conversion
	// provider; those loads must not trigger a Big5 engine build or debug dump.
	if (imeMode != Global::imeMode) return;

	if (_pBig5TableDictionaryEngine[slot])
	{
		delete _pBig5TableDictionaryEngine[slot];
		_pBig5TableDictionaryEngine[slot] = nullptr;
	}
	if (_pBig5TableDictionaryFile[slot])
	{
		delete _pBig5TableDictionaryFile[slot];
		_pBig5TableDictionaryFile[slot] = nullptr;
	}

	// Skip building when Big5 filtering is not active for this mode
	bool needsBig5 = (imeMode == IME_MODE::IME_MODE_ARRAY)
		? (CConfig::GetArrayScope() == ARRAY_SCOPE::ARRAY30_BIG5)
		: imeMode != IME_MODE::IME_MODE_PHONETIC && CConfig::GetBig5Filter();
	if (!needsBig5) return;

	if (_pTableDictionaryEngine[slot] && _pTableDictionaryEngine[slot]->Supplied())
	{
		SuppliedTable source = *_pTableDictionaryEngine[slot]->Supplied();
		source.filter = CConfig::FourCodeMode(imeMode) ? SuppliedTable::Filter::FourCodes : SuppliedTable::Filter::Big5;
		_pBig5TableDictionaryEngine[slot] = CreateSuppliedEngine(_pBig5TableDictionaryFile[slot], std::move(source), locale);
		return;
	}

	// lime.db 提供大易或倉頡的對應時，不建立篩選後的內容。符號查詢需要時才建立。
	const bool database = _pTableDictionaryEngine[slot] &&
		(_pTableDictionaryEngine[slot]->HasDayiTable() || _pTableDictionaryEngine[slot]->IsCangjieTable());
	if (!_pTableDictionaryEngine[slot] || !_pTableDictionaryFile[slot] ||
		(!database && !_pTableDictionaryFile[slot]->GetReadBufferPointer())) return;

	_pBig5TableDictionaryFile[slot] = new (std::nothrow) CMemoryFile(_pTableDictionaryFile[slot], CConfig::FourCodeMode(imeMode), database);
	if (!_pBig5TableDictionaryFile[slot]) return;

	_pBig5TableDictionaryEngine[slot] = new (std::nothrow) CTableDictionaryEngine(
		locale, _pBig5TableDictionaryFile[slot], _pTableDictionaryEngine[slot]->GetDictionaryType());
	if (_pBig5TableDictionaryEngine[slot])
	{
		// 篩選後的 TTS 內容沒有設定區段。
		if (!database) _pBig5TableDictionaryEngine[slot]->ParseConfig(imeMode);
		_pBig5TableDictionaryEngine[slot]->ShareDayiTable(*_pTableDictionaryEngine[slot]);
	}
}

//+---------------------------------------------------------------------------
//
// SetupDictionaryFile
//
//----------------------------------------------------------------------------

// 使用者的檔案存在，但無法讀取。同一個程序中，每個檔案在恢復讀取以前只通知一次。
struct UnreadTables
{
	SRWLOCK guard = SRWLOCK_INIT;
	std::set<std::wstring> paths;
	std::wstring text;
	static UnreadTables& Get() { static UnreadTables tables; return tables; }
};

// text 是空字串時，表示已經恢復讀取。
static void NoteText(const std::wstring& path, const std::wstring& text)
{
	auto& tables = UnreadTables::Get();
	AcquireSRWLockExclusive(&tables.guard);
	try
	{
		if (text.empty()) tables.paths.erase(path);
		else if (tables.paths.insert(path).second) tables.text = text;
	}
	catch (...) {}
	ReleaseSRWLockExclusive(&tables.guard);
}

// supplied 表示 DIME 暫時改用內建的資料。
static void NoteTable(const std::wstring& path, bool readable, bool supplied = true)
{
	try
	{
		NoteText(path, readable ? std::wstring() : L"無法讀取您的 " + path.substr(path.rfind(L'\\') + 1) +
			(supplied ? L"，暫時使用內建的資料" : L"，暫時無法使用"));
	}
	catch (...) {}
}

#ifndef DIMESettings
std::wstring CCompositionProcessorEngine::TakeTableNotice()
{
	auto& tables = UnreadTables::Get();
	std::wstring text;
	AcquireSRWLockExclusive(&tables.guard);
	text.swap(tables.text);
	ReleaseSRWLockExclusive(&tables.guard);
	return text;
}
#endif

BOOL CCompositionProcessorEngine::SetupDictionaryFile(IME_MODE imeMode, LCID locale)
{
	debugPrint(L"CCompositionProcessorEngine::SetupDictionaryFile() \n");
	BOOL bRet = FALSE;

	WCHAR pwszProgramFiles[MAX_PATH] = { 0 }; // Initialize the array to zero.;
	WCHAR pwszAppData[MAX_PATH] = { 0 }; // Initialize the array to zero.;
	bool big5EngineRebuilt = false;


	if (GetEnvironmentVariable(L"ProgramW6432", pwszProgramFiles, MAX_PATH) == 0)
	{//on 64-bit vista only 32bit app has this environment variable.  Which means the call failed when the apps running in 64-bit.
		//on 32-bit windows, this will definitely failed.  Get ProgramFiles environment variable now will retrieve the correct program files path.
		GetEnvironmentVariable(L"ProgramFiles", pwszProgramFiles, MAX_PATH);
	}

	//CSIDL_APPDATA  personal roaming application data.
	if (pwszAppData)
		SHGetSpecialFolderPath(NULL, pwszAppData, CSIDL_APPDATA, TRUE);

	WCHAR* pwszTTSFileName = new (std::nothrow) WCHAR[MAX_PATH];
	WCHAR* pwszCINFileName = new (std::nothrow) WCHAR[MAX_PATH];
	WCHAR* pwszCINFileNameProgramFiles = new (std::nothrow) WCHAR[MAX_PATH];

	struct _stat appDataTimeStamp = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

	if (!pwszTTSFileName)  goto ErrorExit;
	if (!pwszCINFileName)  goto ErrorExit;
	if (!pwszCINFileNameProgramFiles)  goto ErrorExit;

	*pwszTTSFileName = L'\0';
	*pwszCINFileName = L'\0';
	*pwszCINFileNameProgramFiles = L'\0';

	//tableTextService (TTS) dictionary file 
	if (imeMode != IME_MODE::IME_MODE_ARRAY)
		StringCchPrintf(pwszTTSFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME\\TableTextServiceDaYi.txt");
	else
		StringCchPrintf(pwszTTSFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME\\TableTextServiceArray.txt");

	StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME");

	if (!PathFileExists(pwszCINFileName))
	{
		//DIME roaming profile is not exist. Create one.
		CreateDirectory(pwszCINFileName, NULL);
	}
	if (!_tables) _tables = std::make_shared<CTableDatabase>();
	// load main table file now
	if (imeMode == IME_MODE::IME_MODE_DAYI) //dayi.cin in personal roaming profile
	{
		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME\\Dayi.cin");
		if (PathFileExists(pwszCINFileName) && _pTableDictionaryFile[(UINT)imeMode]  &&
			CompareString(locale, NORM_IGNORECASE, pwszCINFileName, -1, _pTableDictionaryFile[(UINT)imeMode]->GetFileName(), -1) != CSTR_EQUAL)
		{ // cin filename is different. force reload the cin file
			auto& main = _pTableDictionaryEngine[(UINT)imeMode];
			if (_pPhraseTableDictionaryEngine == main) _pPhraseTableDictionaryEngine = nullptr;
			delete main;
			main = nullptr;
			delete _pTableDictionaryFile[(UINT)imeMode];
			_pTableDictionaryFile[(UINT)imeMode] = nullptr;
		}
	}
	else if (imeMode == IME_MODE::IME_MODE_ARRAY) //array.cin in personal roaming profile
	{
		const bool array40 = CConfig::GetArrayScope() == ARRAY_SCOPE::ARRAY40_BIG5;
		bool updated = false;
		SetupTable(_pTableDictionaryFile[(UINT)imeMode], _pTableDictionaryEngine[(UINT)imeMode], array40 ? L"array40" : L"array",
			array40 ? L"Array40.cin" : L"Array.cin", imeMode, locale, &updated);
		if (updated)
		{
			SetupBig5Engine(imeMode, locale);
			big5EngineRebuilt = true;
			// Reload Keystroke and CandidateListRage when table is updated
			SetupKeystroke(Global::imeMode);
			CConfig::LoadConfig(Global::imeMode);
			SetupConfiguration(Global::imeMode);
#ifndef DIMESettings
			SetupCandidateListRange(Global::imeMode);
#endif
		}
		*pwszCINFileName = L'\0'; // The table is ready.
	}
	else if (imeMode == IME_MODE::IME_MODE_PHONETIC)
	{
		if (CConfig::GetPhoneticPunctuation() && !_punctuation)
        {
            _punctuation = new (std::nothrow) PhoneticPunctuation(InstalledTable(L"bpmf-punctuations.cin"), locale, _tables.get());
        }
        if (!CConfig::GetPhoneticPunctuation())
        {
            delete _punctuation;
            _punctuation = nullptr;
        }
        // 智慧選字需要全部讀音。反查輸入字根時，注音不是目前的輸入法。
        const int scope = CConfig::GetCharsetScope() == 0 && CConfig::GetPreselectCandidate() != 2 && imeMode == Global::imeMode ?
            CPhoneticFile::FirstReadings : CConfig::GetCharsetScope();
		const UINT slot = (UINT)imeMode;
		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s\\DIME\\Phone.cin", pwszAppData);
		// 使用者的 Phone.cin 優先，並列出其中的全部候選字。字集查詢範圍只用於內建的碼表。
		const auto modified = _wstat(pwszCINFileName, &appDataTimeStamp) == 0 ? appDataTimeStamp.st_mtime : -1;
		if (modified != _phoneModified)
		{
			_phoneModified = modified;
			_useImportedPhone = modified != -1 && !CPhoneticFile::IsLegacyTable(pwszCINFileName);
		}
		const bool imported = _useImportedPhone;
		const auto* supplied = _pTableDictionaryEngine[slot] ? _pTableDictionaryEngine[slot]->Supplied() : nullptr;
		if (_pTableDictionaryFile[slot] && (imported ? supplied != nullptr : !supplied || supplied->charset != scope))
		{
			delete _pTableDictionaryEngine[slot];
			_pTableDictionaryEngine[slot] = nullptr;
			delete _pTableDictionaryFile[slot];
			_pTableDictionaryFile[slot] = nullptr;
		}
		if (!imported)
		{
			if (!_pTableDictionaryEngine[slot])
				_pTableDictionaryEngine[slot] = CreateSuppliedEngine(_pTableDictionaryFile[slot], { _tables, L"phonetic",
					InstalledTable(L"bpmf-ext.cin"), imeMode, SuppliedTable::Filter::Phonetic, scope }, locale);
			*pwszCINFileName = L'\0'; // The table is ready.
			// 智慧選字需要讀音的比例。先準備，避免第一次按鍵等待。
			if (_pTableDictionaryEngine[slot] && imeMode == Global::imeMode && CConfig::GetPreselectCandidate() == 2)
				_pTableDictionaryEngine[slot]->ReadingShare(L"\x4E00", 1, L"u", 1);
		}
	}
	else if (imeMode == IME_MODE::IME_MODE_GENERIC) //phone.cin in personal roaming profile
	{
		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME\\Generic.cin");
		// we don't provide preload Generic.cin in program files
		if (SetupGenericTable(PathFileExists(pwszCINFileName) != FALSE, locale)) *pwszCINFileName = L'\0'; // The table is ready.
	}
	else if (imeMode == IME_MODE::IME_MODE_CANGJIE)
	{
		const UINT slot = (UINT)imeMode;
		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s\\DIME\\Cangjie.cin", pwszAppData);
		// 使用者的 Cangjie.cin 優先。加入或移除這個檔案後，改用另一個碼表。內建碼表沒有檔案名稱。
		const bool custom = PathFileExists(pwszCINFileName) != FALSE;
		if (_pTableDictionaryFile[slot] && custom == (_pTableDictionaryFile[slot]->GetFileName() == nullptr))
		{
			delete _pBig5TableDictionaryEngine[slot];
			_pBig5TableDictionaryEngine[slot] = nullptr;
			delete _pBig5TableDictionaryFile[slot];
			_pBig5TableDictionaryFile[slot] = nullptr;
			delete _pTableDictionaryEngine[slot];
			_pTableDictionaryEngine[slot] = nullptr;
			delete _pTableDictionaryFile[slot];
			_pTableDictionaryFile[slot] = nullptr;
		}
		if (!custom && !_pTableDictionaryFile[slot])
		{
			_pTableDictionaryFile[slot] = CTableDictionaryEngine::CreateCangjieFile();
			if (_pTableDictionaryFile[slot])
				_pTableDictionaryEngine[slot] = new (std::nothrow) CTableDictionaryEngine(locale, _pTableDictionaryFile[slot], DICTIONARY_TYPE::CIN_DICTIONARY);
			if (_pTableDictionaryEngine[slot]) _pTableDictionaryEngine[slot]->ParseConfig(imeMode);
		}
		if (!custom && _pTableDictionaryEngine[slot])
			_pTableDictionaryEngine[slot]->PrepareCangjieTable(imeMode == Global::imeMode);
	}

	// Tracks whether SetupBig5Engine was called inside one of the loading branches
	// below.  If not (config-only change, dictionary already loaded), it is called
	// unconditionally after both blocks so that toggling Big5Filter takes effect.

	if (PathFileExists(pwszCINFileName))  //create cin CFile object
	{
		if (_pTableDictionaryFile[(UINT)imeMode] == nullptr)
		{
			//create CFile object
			_pTableDictionaryFile[(UINT)imeMode] = new (std::nothrow) CFile();
			if ((_pTableDictionaryFile[(UINT)imeMode]) && 
				(_pTableDictionaryFile[(UINT)imeMode])->CreateFile(pwszCINFileName, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ))
			{
				if (_pTableDictionaryEngine[(UINT)imeMode])
					delete _pTableDictionaryEngine[(UINT)imeMode];
				_pTableDictionaryEngine[(UINT)imeMode] = //cin files use tab as delimiter
					new (std::nothrow) CTableDictionaryEngine(locale, _pTableDictionaryFile[(UINT)imeMode], DICTIONARY_TYPE::CIN_DICTIONARY);
				_pTableDictionaryEngine[(UINT)imeMode]->ParseConfig(imeMode); //parse config first.
			NoteTable(pwszCINFileName, true);
			SetupBig5Engine(imeMode, locale);
			big5EngineRebuilt = true;

			}
			else
			{ // error on create file. do cleanup
				NoteTable(pwszCINFileName, false, false);
				delete _pTableDictionaryFile[(UINT)imeMode];
				_pTableDictionaryFile[(UINT)imeMode] = nullptr;
				goto ErrorExit;
			}
		}
		else if (_pTableDictionaryEngine[(UINT)imeMode] && _pTableDictionaryFile[(UINT)imeMode]->IsFileUpdated())
		{
			_pTableDictionaryEngine[(UINT)imeMode]->ParseConfig(imeMode); //parse config to reload updated dictionary
			SetupBig5Engine(imeMode, locale);
			big5EngineRebuilt = true;
			// Reload Keystroke and CandidateListRage when table is updated
			SetupKeystroke(Global::imeMode);
			CConfig::LoadConfig(Global::imeMode);
			SetupConfiguration(Global::imeMode);
#ifndef DIMESettings
			SetupCandidateListRange(Global::imeMode);
#endif
		}

	}
	if (_pTableDictionaryEngine[(UINT)imeMode] == nullptr && (imeMode == IME_MODE::IME_MODE_DAYI || imeMode == IME_MODE::IME_MODE_ARRAY))		//failed back to load windows preload tabletextservice table.
	{
		if (_pTableDictionaryEngine[(UINT)imeMode] == nullptr)
		{
			_pTableDictionaryFile[(UINT)imeMode] = new (std::nothrow) CTableTextFile();
			if (_pTableDictionaryFile[(UINT)imeMode] == nullptr)  goto ErrorExit;

			if (!PathFileExists(pwszTTSFileName))
			{
				if (imeMode != IME_MODE::IME_MODE_ARRAY)
					StringCchPrintf(pwszCINFileNameProgramFiles, MAX_PATH, L"%s%s", pwszProgramFiles, L"\\Windows NT\\TableTextService\\TableTextServiceDaYi.txt");
				else
					StringCchPrintf(pwszCINFileNameProgramFiles, MAX_PATH, L"%s%s", pwszProgramFiles, L"\\Windows NT\\TableTextService\\TableTextServiceArray.txt");
				CopyFile(pwszCINFileNameProgramFiles, pwszTTSFileName, TRUE);

			}


			if (!(_pTableDictionaryFile[(UINT)imeMode])->CreateFile(pwszTTSFileName, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ))
			{
				goto ErrorExit;
			}
			else
			{
				_pTableDictionaryEngine[(UINT)imeMode] = //TTS file use '=' as delimiter
					new (std::nothrow) CTableDictionaryEngine(locale, _pTableDictionaryFile[(UINT)imeMode], DICTIONARY_TYPE::TTS_DICTIONARY);
				if (_pTableDictionaryEngine[(UINT)imeMode] == nullptr)  goto ErrorExit;

				_pTableDictionaryEngine[(UINT)imeMode]->ParseConfig(imeMode); //parse config first.
				// SetupBig5Engine runs below, after the Dayi table in lime.db is ready.

			}
		}
	}

#ifdef DIME_RUST_SESSION
	if (imeMode == IME_MODE::IME_MODE_DAYI)
	{
		StringCchPrintf(pwszCINFileNameProgramFiles, MAX_PATH, L"%s%s", pwszProgramFiles, L"\\Windows NT\\TableTextService\\TableTextServiceDaYi.txt");
		_twoCode.SetSource(pwszCINFileNameProgramFiles, pwszTTSFileName, locale);
	}
#endif
	// 只有使用中的大易輸入法匯入碼表。反查只使用現有的碼表。
	if (imeMode == IME_MODE::IME_MODE_DAYI && _pTableDictionaryEngine[(UINT)imeMode])
		_pTableDictionaryEngine[(UINT)imeMode]->PrepareDayiTable(imeMode == Global::imeMode);
	if (imeMode == IME_MODE::IME_MODE_DAYI && imeMode == Global::imeMode && !_dayiTableChecked && _pTableDictionaryEngine[(UINT)imeMode] &&
		_pTableDictionaryEngine[(UINT)imeMode]->GetDictionaryType() == DICTIONARY_TYPE::CIN_DICTIONARY)
	{
		_dayiTableChecked = true;
		StringCchPrintf(pwszCINFileNameProgramFiles, MAX_PATH, L"%s%s", pwszProgramFiles, L"\\Windows NT\\TableTextService\\TableTextServiceDaYi.txt");
		CTableDictionaryEngine::BuildDayiTable(pwszCINFileNameProgramFiles, pwszTTSFileName, locale);
	}

	// Config-change path: if neither of the loading branches above called
	// SetupBig5Engine (dictionary file was already loaded and unchanged on disk,
	// only the Big5Filter setting was toggled), rebuild the Big5 engine now so
	// the new setting takes effect immediately.  Works for both CIN and TTS modes.
	if (!big5EngineRebuilt && _pTableDictionaryEngine[(UINT)imeMode])
		SetupBig5Engine(imeMode, locale);

	// now load phrase table
	*pwszCINFileName = L'\0';
	StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME\\Phrase.cin");

	if (PathFileExists(pwszCINFileName))
	{
		if (_pPhraseDictionaryFile == nullptr ||
			(_pPhraseTableDictionaryEngine && _pPhraseTableDictionaryEngine->GetDictionaryType() == DICTIONARY_TYPE::TTS_DICTIONARY))
		{
			std::unique_ptr<CFile> file(new (std::nothrow) CFile());
			if (file && file->CreateFile(pwszCINFileName, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ))
			{
				std::unique_ptr<CTableDictionaryEngine> phrase(new (std::nothrow)
					CTableDictionaryEngine(locale, file.get(), DICTIONARY_TYPE::CIN_DICTIONARY));
				if (!phrase) goto ErrorExit;
				phrase->ParseConfig(imeMode);
				// 沒有獨立檔案時，聯想字借用主碼表引擎。
				if (_pPhraseDictionaryFile) delete _pPhraseTableDictionaryEngine;
				delete _pPhraseDictionaryFile;
				_pPhraseDictionaryFile = file.release();
				_pPhraseTableDictionaryEngine = phrase.release();
				NoteTable(pwszCINFileName, true);
			}
			else NoteTable(pwszCINFileName, false);
		}
		else if (_pPhraseDictionaryFile->IsFileUpdated())
		{
			_pPhraseTableDictionaryEngine->ParseConfig(imeMode); //parse config to reload updated dictionary
		}
	}
	else if (_pPhraseTableDictionaryEngine == nullptr &&
		(imeMode == IME_MODE::IME_MODE_DAYI || imeMode == IME_MODE::IME_MODE_ARRAY) && _pTableDictionaryFile[(UINT)imeMode] &&
		_pTableDictionaryEngine[(UINT)imeMode]->GetDictionaryType() == DICTIONARY_TYPE::TTS_DICTIONARY)
	{
		_pPhraseTableDictionaryEngine = _pTableDictionaryEngine[(UINT)imeMode];
	}
	else if (_pPhraseTableDictionaryEngine == nullptr)
	{
		std::unique_ptr<CFile> file(new (std::nothrow) CFile());
		if (!file)  goto ErrorExit;

		if (!PathFileExists(pwszTTSFileName))
		{
			if (imeMode != IME_MODE::IME_MODE_ARRAY)
				StringCchPrintf(pwszCINFileNameProgramFiles, MAX_PATH, L"%s%s", pwszProgramFiles, L"\\Windows NT\\TableTextService\\TableTextServiceDaYi.txt");
			else
				StringCchPrintf(pwszCINFileNameProgramFiles, MAX_PATH, L"%s%s", pwszProgramFiles, L"\\Windows NT\\TableTextService\\TableTextServiceArray.txt");
			CopyFile(pwszCINFileNameProgramFiles, pwszTTSFileName, TRUE);

		}

		if (!file->CreateFile(pwszTTSFileName, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ))
		{
			goto ErrorExit;
		}
		else  // no user provided phrase table present and we are not in ARRAY or DAYI, thus we load TTS DAYI table to provide phrase table
		{
			_pPhraseTableDictionaryEngine =
				new (std::nothrow) CTableDictionaryEngine(locale, file.get(), DICTIONARY_TYPE::TTS_DICTIONARY);
			if (!_pPhraseTableDictionaryEngine) goto ErrorExit;
			_pPhraseDictionaryFile = file.release();
			_pPhraseTableDictionaryEngine->ParseConfig(imeMode);
		}
	}


	// now load Array unicode ext-b, ext-cd, ext-e , phrase, special code and short-code table
	if (imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY40_BIG5)
	{
		SetupTable(_pArrayExtBDictionaryFile, _pArrayExtBTableDictionaryEngine, L"array_ext_b", L"Array-Ext-B.cin", imeMode, locale);
		SetupTable(_pArrayExtCDDictionaryFile, _pArrayExtCDTableDictionaryEngine, L"array_ext_cd", L"Array-Ext-CD.cin", imeMode, locale);
		SetupTable(_pArrayExtEDictionaryFile, _pArrayExtETableDictionaryEngine, L"array_ext_ej", L"Array-Ext-EF.cin", imeMode, locale);
		SetupTable(_pArrayPhraseDictionaryFile, _pArrayPhraseTableDictionaryEngine, L"array_phrase", L"Array-Phrase.cin", imeMode, locale);
		SetupTable(_pArraySpecialCodeDictionaryFile, _pArraySpecialCodeTableDictionaryEngine, L"array_special", L"Array-special.cin", imeMode, locale);
		SetupTable(_pArrayShortCodeDictionaryFile, _pArrayShortCodeTableDictionaryEngine, L"array_shortcode", L"Array-shortcode.cin", imeMode, locale);
	}

	// now load Dayi custom table
	if (imeMode == IME_MODE::IME_MODE_DAYI)
		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME\\DAYI-CUSTOM.cin");
	else if (imeMode == IME_MODE::IME_MODE_CANGJIE)
		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME\\CANGJIE-CUSTOM.cin");
	else if (Global::imeMode == IME_MODE::IME_MODE_ARRAY)
		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME\\ARRAY-CUSTOM.cin");
	else if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME\\PHONETIC-CUSTOM.cin");
	else
		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", pwszAppData, L"\\DIME\\GENERIC-CUSTOM.cin");
	CustomTableSave::RecoverPair(pwszCINFileName); // 完成上次中斷的儲存。
	if (PathFileExists(pwszCINFileName))
	{
		if (_pCustomTableDictionaryEngine[(UINT)imeMode] == nullptr)
		{
			_pCustomTableDictionaryFile[(UINT)imeMode] = new (std::nothrow) CFile();
			if (_pCustomTableDictionaryFile[(UINT)imeMode] && 
				_pCustomTableDictionaryFile[(UINT)imeMode]->CreateFile(pwszCINFileName, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ | FILE_SHARE_WRITE))
			{
				if (_pCustomTableDictionaryEngine[(UINT)imeMode])
					delete _pCustomTableDictionaryEngine[(UINT)imeMode];
				_pCustomTableDictionaryEngine[(UINT)imeMode] =
					new (std::nothrow) CTableDictionaryEngine(locale, _pCustomTableDictionaryFile[(UINT)imeMode], DICTIONARY_TYPE::CIN_DICTIONARY); //cin files use tab as delimiter
				if (_pCustomTableDictionaryEngine[(UINT)imeMode])
					_pCustomTableDictionaryEngine[(UINT)imeMode]->ParseConfig(imeMode);// to release the file handle
				NoteTable(pwszCINFileName, true);
			}
			else NoteTable(pwszCINFileName, false, false);
		}
		else if (_pCustomTableDictionaryEngine && _pCustomTableDictionaryFile[(UINT)imeMode]->IsFileUpdated())
		{
			_pCustomTableDictionaryEngine[(UINT)imeMode]->ParseConfig(imeMode);
		}
	}


	bRet = TRUE;
ErrorExit:
	if (pwszTTSFileName)  delete[]pwszTTSFileName;
	if (pwszCINFileName)  delete[]pwszCINFileName;
	if (pwszCINFileNameProgramFiles) delete[]pwszCINFileNameProgramFiles;
	return bRet;
}

void CCompositionProcessorEngine::ReleaseDictionaryFiles()  
{
    delete _punctuation;
    _punctuation = nullptr;
#ifdef DIME_RUST_SESSION
    _twoCode.Release();
#endif
    if (_pPhraseDictionaryFile) delete _pPhraseTableDictionaryEngine;
    _pPhraseTableDictionaryEngine = nullptr;
    delete _pPhraseDictionaryFile;
    _pPhraseDictionaryFile = nullptr;
    for (UINT i = 0; i < IM_SLOTS; i++)  
    {  
        if (_pTableDictionaryFile[i])  
        {  
            delete _pTableDictionaryFile[i];  
            _pTableDictionaryFile[i] = nullptr;  
        }  
        if (_pCustomTableDictionaryFile[i])  
        {  
            delete _pCustomTableDictionaryFile[i];  
            _pCustomTableDictionaryFile[i] = nullptr;  
        }  
        // 詞語引擎可能沿用這個引擎，所以這裡只關閉資料庫。
        if (_pTableDictionaryEngine[i]) _pTableDictionaryEngine[i]->ReleaseDayiTable();
        _pTableDictionaryEngine[i] = nullptr;
        _pCustomTableDictionaryEngine[i] = nullptr;
        if (_pBig5TableDictionaryEngine[i])
        {
            delete _pBig5TableDictionaryEngine[i];
            _pBig5TableDictionaryEngine[i] = nullptr;
        }
        if (_pBig5TableDictionaryFile[i])
        {
            delete _pBig5TableDictionaryFile[i];
            _pBig5TableDictionaryFile[i] = nullptr;
        }
    }

    if (_pArrayShortCodeDictionaryFile)  
    {  
        delete _pArrayShortCodeDictionaryFile;  
        _pArrayShortCodeDictionaryFile = nullptr;  
    }  
    if (_pArrayShortCodeTableDictionaryEngine)
    {
        delete _pArrayShortCodeTableDictionaryEngine;
        _pArrayShortCodeTableDictionaryEngine = nullptr;
    }
    if (_pArraySpecialCodeDictionaryFile)  
    {  
        delete _pArraySpecialCodeDictionaryFile;  
        _pArraySpecialCodeDictionaryFile = nullptr;  
    }  
    if (_pArraySpecialCodeTableDictionaryEngine)  
    {  
        delete _pArraySpecialCodeTableDictionaryEngine;  
        _pArraySpecialCodeTableDictionaryEngine = nullptr;  
    }  
    if (_pArrayExtBDictionaryFile)  
    {  
        delete _pArrayExtBDictionaryFile;  
        _pArrayExtBDictionaryFile = nullptr;  
    }  
    if (_pArrayExtBTableDictionaryEngine)  
    {  
        delete _pArrayExtBTableDictionaryEngine;  
        _pArrayExtBTableDictionaryEngine = nullptr;  
    }  
    if (_pArrayExtCDDictionaryFile)  
    {  
        delete _pArrayExtCDDictionaryFile;  
        _pArrayExtCDDictionaryFile = nullptr;  
    }  
    if (_pArrayExtETableDictionaryEngine)  
    {  
        delete _pArrayExtETableDictionaryEngine;  
        _pArrayExtETableDictionaryEngine = nullptr;  
    }  
    if (_pTCSCTableDictionaryEngine)  
    {  
        delete _pTCSCTableDictionaryEngine;  
        _pTCSCTableDictionaryEngine = nullptr;  
    }  
    if (_pTCSCTableDictionaryFile)  
    {  
        delete _pTCSCTableDictionaryFile;  
        _pTCSCTableDictionaryFile = nullptr;  
    }  
    if (_pTCFreqTableDictionaryEngine)  
    {  
        delete _pTCFreqTableDictionaryEngine;  
        _pTCFreqTableDictionaryEngine = nullptr;  
    }  
    if (_pTCFreqTableDictionaryFile)  
    {  
        delete _pTCFreqTableDictionaryFile;  
        _pTCFreqTableDictionaryFile = nullptr;  
    }  
}

//+---------------------------------------------------------------------------
//
// SetupKeystroke
//
//----------------------------------------------------------------------------

void CCompositionProcessorEngine::SetupKeystroke(IME_MODE imeMode)
{
	debugPrint(L"SetupKeystroke for imeMode %d", imeMode);
    // The end keys are in the table engine. A reload can have deleted the engine that the old pointer uses.
    _pEndkey = _pTableDictionaryEngine[(UINT)imeMode] ? _pTableDictionaryEngine[(UINT)imeMode]->GetEndkey() : nullptr;
    if (!IsDictionaryAvailable(imeMode))
    {
        return;
    }
    if (_pTableDictionaryEngine[(UINT)imeMode] == nullptr || 
        _pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap() == nullptr ||
        _pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap()->size() == 0 ||
        _pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap()->size() > MAX_RADICAL) 
    {
        return;
    }

    _KeystrokeComposition.Clear();

    for (int i = 0; i < MAX_RADICAL + 1; i++)
    {
        _KEYSTROKE* pKS = nullptr;
        pKS = _KeystrokeComposition.Append();
        if (pKS) // Ensure pKS is not null before accessing it
        {
            pKS->Function = KEYSTROKE_FUNCTION::FUNCTION_NONE;
            pKS->Modifiers = 0;
            pKS->Index = i;
            pKS->Printable = 0;
            pKS->VirtualKey = 0;
        }
    }

    if (imeMode == IME_MODE::IME_MODE_DAYI && _pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap() &&
        (_pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap()->find('=') == _pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap()->end()))
    { 
        // Dayi symbol prompt
        WCHAR* pwchEqual = new (std::nothrow) WCHAR[2];
        if (pwchEqual)
        {
            pwchEqual[0] = L'=';
            pwchEqual[1] = L'\0';
            (*_pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap())['='] = pwchEqual;
        }
    }

    if (imeMode == IME_MODE::IME_MODE_PHONETIC && _punctuation)
        _punctuation->merge(*_pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap());
    auto radicals = GetRadicalMap(imeMode);
    for (auto item = radicals->begin(); item != radicals->end(); ++item)
    {
        _KEYSTROKE* pKS = nullptr;

        WCHAR c = towupper(item->first);
        if (c < 32 || c > MAX_RADICAL + 32) 
        {
            continue;
        }
        pKS = _KeystrokeComposition.GetAt(static_cast<size_t>(c) - 32);
        if (pKS == nullptr)
        {
            break;
        }

        pKS->Function = imeMode == IME_MODE::IME_MODE_PHONETIC && _punctuation && _punctuation->contains(c)
            ? KEYSTROKE_FUNCTION::FUNCTION_INPUT_AND_CONVERT : KEYSTROKE_FUNCTION::FUNCTION_INPUT;
        UINT vKey = 0, modifier = 0;
        WCHAR key = item->first;
        pKS->Printable = key;
        GetVKeyFromPrintable(key, &vKey, &modifier);
        pKS->VirtualKey = vKey;
        pKS->Modifiers = modifier;
    }

    // End composing key
    if (_pEndkey)
    {
        for (UINT i = 0; i < wcslen(_pEndkey); i++)
        {
            _KEYSTROKE* pKS = nullptr;
            WCHAR c = *(_pEndkey + i);
            if (c < 32 || c > MAX_RADICAL + 32) 
            {
                continue;
            }
            pKS = _KeystrokeComposition.GetAt(static_cast<size_t>(c) - 32);
            if (pKS == nullptr) 
            {
                break;
            }
            if (pKS->Function == KEYSTROKE_FUNCTION::FUNCTION_INPUT)
            {
                pKS->Function = KEYSTROKE_FUNCTION::FUNCTION_INPUT_AND_CONVERT;
            }
            else
            {
                pKS->Function = KEYSTROKE_FUNCTION::FUNCTION_CONVERT;
            }
        }
    }
    return;
}

void CCompositionProcessorEngine::GetVKeyFromPrintable(WCHAR printable, UINT* vKey, UINT* modifier)
{
	/*
	#define VK_OEM_1          0xBA   // ';:' for US
	#define VK_OEM_PLUS       0xBB   // '+' any country
	#define VK_OEM_COMMA      0xBC   // ',' any country
	#define VK_OEM_MINUS      0xBD   // '-' any country
	#define VK_OEM_PERIOD     0xBE   // '.' any country
	#define VK_OEM_2          0xBF   // '/?' for US
	#define VK_OEM_3          0xC0   // '`/~' for US
	#define VK_OEM_PLUS       0xBB   // '+' any country
	#define VK_OEM_4          0xDB  //  '[{' for US
	#define VK_OEM_5          0xDC  //  '\|' for US
	#define VK_OEM_6          0xDD  //  ']}' for US
	#define VK_OEM_7          0xDE  //  ''"' for US
	*/
	* modifier = 0;

	if ((printable >= '0' && printable <= '9') || (printable >= 'A' && printable <= 'Z'))
	{
		*vKey = printable;
	}
	else if (printable == '!')
	{
		*vKey = '1';
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '@')
	{
		*vKey = '2';
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '#')
	{
		*vKey = '3';
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '$')
	{
		*vKey = '4';
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '%')
	{
		*vKey = '5';
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '^')
	{
		*vKey = '6';
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '&')
	{
		*vKey = '7';
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '*')
	{
		*vKey = '8';
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '(')
	{
		*vKey = '9';
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == ')')
	{
		*vKey = '0';
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == ',')
		*vKey = VK_OEM_COMMA;
	else if (printable == '<')
	{
		*vKey = VK_OEM_COMMA;
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '.')
		*vKey = VK_OEM_PERIOD;
	else if (printable == '>')
	{
		*vKey = VK_OEM_PERIOD;
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == ';')
		*vKey = VK_OEM_1;
	else if (printable == ':')
	{
		*vKey = VK_OEM_1;
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '/')
		*vKey = VK_OEM_2;
	else if (printable == '?')
	{
		*vKey = VK_OEM_2;
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '`')
		*vKey = VK_OEM_3;
	else if (printable == '~')
	{
		*vKey = VK_OEM_3;
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '[')
		*vKey = VK_OEM_4;
	else if (printable == '{')
	{
		*vKey = VK_OEM_4;
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '\\')
		*vKey = VK_OEM_5;
	else if (printable == '|')
	{
		*vKey = VK_OEM_5;
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == ']')
		*vKey = VK_OEM_6;
	else if (printable == '}')
	{
		*vKey = VK_OEM_6;
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '\'')
		*vKey = VK_OEM_7;
	else if (printable == '"')
	{
		*vKey = VK_OEM_7;
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '-')
		*vKey = VK_OEM_MINUS;
	else if (printable == '_')
	{
		*vKey = VK_OEM_MINUS;
		*modifier = TF_MOD_SHIFT;
	}
	else if (printable == '=')
		*vKey = VK_OEM_PLUS;
	else if (printable == '+')
	{
		*vKey = VK_OEM_PLUS;
		*modifier = TF_MOD_SHIFT;
	}
	else
	{
		*vKey = printable;
	}

}

#ifndef DIMESettings
//+---------------------------------------------------------------------------
//
// SetupPreserved
//
//----------------------------------------------------------------------------

void CCompositionProcessorEngine::SetupPreserved(_In_ ITfThreadMgr* pThreadMgr, TfClientId tfClientId)
{
    TF_PRESERVEDKEY preservedKeyImeMode = { 0 }; // Initialize the structure to zero
    preservedKeyImeMode.uVKey = VK_SHIFT;
    preservedKeyImeMode.uModifiers = _TF_MOD_ON_KEYUP_SHIFT_ONLY;
    SetPreservedKey(Global::DIMEGuidImeModePreserveKey, preservedKeyImeMode, Global::ImeModeDescription, &_PreservedKey_IMEMode);

	TF_PRESERVEDKEY preservedKeyDoubleSingleByte = { 0 }; // Initialize the structure to zero
	preservedKeyDoubleSingleByte.uVKey = VK_SPACE;
	preservedKeyDoubleSingleByte.uModifiers = TF_MOD_SHIFT;
	SetPreservedKey(Global::DIMEGuidDoubleSingleBytePreserveKey, preservedKeyDoubleSingleByte, Global::DoubleSingleByteDescription, &_PreservedKey_DoubleSingleByte);

	TF_PRESERVEDKEY preservedKeyConfig = { 0 }; // Initialize the structure to zero
	preservedKeyConfig.uVKey = VK_OEM_5; // '\\'
	preservedKeyConfig.uModifiers = TF_MOD_CONTROL;
	SetPreservedKey(Global::DIMEGuidConfigPreserveKey, preservedKeyConfig, L"Show Config Pages", &_PreservedKey_Config);


	TF_PRESERVEDKEY preservedKeyHanConvert = { 0 };
	preservedKeyHanConvert.uVKey = VK_OEM_5;  // backslash '\' key
	preservedKeyHanConvert.uModifiers = TF_MOD_CONTROL | TF_MOD_SHIFT;
	SetPreservedKey(Global::DIMEGuidHanConvertPreserveKey, preservedKeyHanConvert, L"Toggle Simplified/Traditional", &_PreservedKey_HanConvert);

	InitPreservedKey(&_PreservedKey_IMEMode, pThreadMgr, tfClientId);
	InitPreservedKey(&_PreservedKey_DoubleSingleByte, pThreadMgr, tfClientId);
	InitPreservedKey(&_PreservedKey_Config, pThreadMgr, tfClientId);
	InitPreservedKey(&_PreservedKey_HanConvert, pThreadMgr, tfClientId);

	return;
}

//+---------------------------------------------------------------------------
//
// SetKeystrokeTable
//
//----------------------------------------------------------------------------

void CCompositionProcessorEngine::SetPreservedKey(const CLSID clsid, TF_PRESERVEDKEY& tfPreservedKey, _In_z_ LPCWSTR pwszDescription, _Out_ XPreservedKey* pXPreservedKey)
{
	if (pXPreservedKey == nullptr) return;
	pXPreservedKey->Guid = clsid;

	TF_PRESERVEDKEY* ptfPskey1 = pXPreservedKey->TSFPreservedKeyTable.Append();
	if (!ptfPskey1)
	{
		return;
	}
	*ptfPskey1 = tfPreservedKey;

	size_t srgKeystrokeBufLen = 0;
	if (StringCchLength(pwszDescription, STRSAFE_MAX_CCH, &srgKeystrokeBufLen) != S_OK)
	{
		return;
	}
	pXPreservedKey->Description = new (std::nothrow) WCHAR[srgKeystrokeBufLen + 1];
	if (!pXPreservedKey->Description)
	{
		return;
	}

	StringCchCopy((LPWSTR)pXPreservedKey->Description, srgKeystrokeBufLen + 1, pwszDescription);

	return;
}
//+---------------------------------------------------------------------------
//
// InitPreservedKey
//
// Register a hot key.
//
//----------------------------------------------------------------------------

BOOL CCompositionProcessorEngine::InitPreservedKey(_In_ XPreservedKey* pXPreservedKey, _In_ ITfThreadMgr* pThreadMgr, TfClientId tfClientId)
{
	if (pThreadMgr == nullptr || pXPreservedKey == nullptr) return FALSE;
	ITfKeystrokeMgr* pKeystrokeMgr = nullptr;

	if (IsEqualGUID(pXPreservedKey->Guid, GUID_NULL))
	{
		return FALSE;
	}

	if (pThreadMgr->QueryInterface(IID_ITfKeystrokeMgr, (void**)&pKeystrokeMgr) != S_OK || pKeystrokeMgr == nullptr)
	{
		return FALSE;
	}

	for (UINT i = 0; i < pXPreservedKey->TSFPreservedKeyTable.Count(); i++)
	{
		TF_PRESERVEDKEY preservedKey = *pXPreservedKey->TSFPreservedKeyTable.GetAt(i);
		preservedKey.uModifiers &= 0xffff;

		size_t lenOfDesc = 0;
		if (StringCchLength(pXPreservedKey->Description, STRSAFE_MAX_CCH, &lenOfDesc) != S_OK)
		{
			pKeystrokeMgr->Release();
			return FALSE;
		}
		pKeystrokeMgr->PreserveKey(tfClientId, pXPreservedKey->Guid, &preservedKey, pXPreservedKey->Description, static_cast<ULONG>(lenOfDesc));
	}

	pKeystrokeMgr->Release();

	return TRUE;
}

//+---------------------------------------------------------------------------
//
// CheckShiftKeyOnly
//
//----------------------------------------------------------------------------

BOOL CCompositionProcessorEngine::CheckShiftKeyOnly(_In_ CDIMEArray<TF_PRESERVEDKEY>* pTSFPreservedKeyTable)
{
	if (pTSFPreservedKeyTable == nullptr) return FALSE;
	for (UINT i = 0; i < pTSFPreservedKeyTable->Count(); i++)
	{
		TF_PRESERVEDKEY* ptfPskey = pTSFPreservedKeyTable->GetAt(i);

		if (((ptfPskey->uModifiers & (_TF_MOD_ON_KEYUP_SHIFT_ONLY & 0xffff0000)) && !Global::IsShiftKeyDownOnly) ||
			((ptfPskey->uModifiers & (_TF_MOD_ON_KEYUP_CONTROL_ONLY & 0xffff0000)) && !Global::IsControlKeyDownOnly) ||
			((ptfPskey->uModifiers & (_TF_MOD_ON_KEYUP_ALT_ONLY & 0xffff0000)) && !Global::IsAltKeyDownOnly))
		{
			return FALSE;
		}
	}

	return TRUE;
}

//+---------------------------------------------------------------------------
//
// OnPreservedKey
//
//----------------------------------------------------------------------------

void CCompositionProcessorEngine::OnPreservedKey(REFGUID rguid, _Out_ BOOL* pIsEaten, _In_ ITfThreadMgr* pThreadMgr, TfClientId tfClientId)
{
	debugPrint(L"CCompositionProcessorEngine::OnPreservedKey() \n");
	if (IsEqualGUID(rguid, _PreservedKey_IMEMode.Guid))
	{
		IME_SHIFT_MODE imeShiftMode = CConfig::GetIMEShiftMode();

		if (imeShiftMode == IME_SHIFT_MODE::IME_NO_SHIFT ||
			!CheckShiftKeyOnly(&_PreservedKey_IMEMode.TSFPreservedKeyTable) ||
			(imeShiftMode == IME_SHIFT_MODE::IME_RIGHT_SHIFT_ONLY && (Global::ModifiersValue & (TF_MOD_LSHIFT))) ||
			(imeShiftMode == IME_SHIFT_MODE::IME_LEFT_SHIFT_ONLY && (Global::ModifiersValue & (TF_MOD_RSHIFT)))
			)
		{
			*pIsEaten = FALSE;
			return;
		}
		BOOL isOpen = FALSE;


		if (Global::isWindows8) {
			isOpen = FALSE;
			CCompartment CompartmentKeyboardOpen(pThreadMgr, tfClientId, GUID_COMPARTMENT_KEYBOARD_OPENCLOSE);
			CompartmentKeyboardOpen._GetCompartmentBOOL(isOpen);
			CompartmentKeyboardOpen._SetCompartmentBOOL(isOpen ? FALSE : TRUE);
		}
		else
		{
			CCompartment CompartmentIMEMode(pThreadMgr, tfClientId, Global::DIMEGuidCompartmentIMEMode);
			CompartmentIMEMode._GetCompartmentBOOL(isOpen);
			CompartmentIMEMode._SetCompartmentBOOL(isOpen ? FALSE : TRUE);
		}

		debugPrint(L"CCompositionProcessorEngine::OnPreservedKey() isOpen=%d", isOpen);
		//show notify
		if (_pTextService) _pTextService->showChnEngNotify(isOpen ? FALSE : TRUE);

		*pIsEaten = TRUE;
	}
	else if (IsEqualGUID(rguid, _PreservedKey_DoubleSingleByte.Guid))
	{
		const bool game = _pTextService && _pTextService->_isGameMode;
		// The blank can be a part of a password. The application gets the key.
		if (_pTextService && _pTextService->_IsFocusInPasswordField(pThreadMgr))
		{
			*pIsEaten = FALSE;
			return;
		}
		if (CConfig::GetDoubleSingleByteMode() != DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_SHIFT_SPACE)
		{
			// When not in Shift-Space switching mode, inject a space character instead
			BOOL handled = !game;
			ITfDocumentMgr* pDocMgrFocus = nullptr;
			ITfContext* pContext = nullptr;
			
			if (SUCCEEDED(pThreadMgr->GetFocus(&pDocMgrFocus)) && pDocMgrFocus)
			{
				if (SUCCEEDED(pDocMgrFocus->GetTop(&pContext)) && pContext)
				{
					// Inject space character via shift English input handler
					_KEYSTROKE_STATE keyState;
					keyState.Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
					keyState.Function = KEYSTROKE_FUNCTION::FUNCTION_SHIFT_ENGLISH_INPUT;
					
					if (game)
						handled = _pTextService->_InvokeGameKey(pContext, VK_SPACE, L' ', keyState) == S_OK;
					else if (_pTextService)
					{
						// Create an edit session to inject the space character
						CKeyHandlerEditSession* pEditSession = new (std::nothrow) CKeyHandlerEditSession(_pTextService, pContext, VK_SPACE, L' ', keyState);
						if (pEditSession)
						{
							HRESULT hrSession = S_OK;
							pContext->RequestEditSession(_pTextService->_GetClientId(), pEditSession, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, &hrSession);
							pEditSession->Release();
						}
					}
					
					pContext->Release();
				}
				pDocMgrFocus->Release();
			}
			
			*pIsEaten = handled;
			return;
		}
		BOOL isDouble = FALSE;
		CCompartment CompartmentDoubleSingleByte(pThreadMgr, tfClientId, Global::DIMEGuidCompartmentDoubleSingleByte);
		CompartmentDoubleSingleByte._GetCompartmentBOOL(isDouble);
		CompartmentDoubleSingleByte._SetCompartmentBOOL(isDouble ? FALSE : TRUE);
		//show notify
		if (_pTextService) _pTextService->showFullHalfShapeNotify(isDouble ? FALSE : TRUE);
		*pIsEaten = TRUE;
	}
	else if (IsEqualGUID(rguid, _PreservedKey_Config.Guid) && _pTextService)
	{
		// call config dialog
		_pTextService->Show(GetForegroundWindow(), 0, GUID_NULL);
	}
	else if (IsEqualGUID(rguid, _PreservedKey_HanConvert.Guid))
	{
		// Bypass when in English mode — let the app handle the key
		BOOL isOpen = FALSE;
		if (Global::isWindows8) {
			CCompartment CompartmentKeyboardOpen(pThreadMgr, tfClientId, GUID_COMPARTMENT_KEYBOARD_OPENCLOSE);
			CompartmentKeyboardOpen._GetCompartmentBOOL(isOpen);
		}
		else {
			CCompartment CompartmentIMEMode(pThreadMgr, tfClientId, Global::DIMEGuidCompartmentIMEMode);
			CompartmentIMEMode._GetCompartmentBOOL(isOpen);
		}
		if (!isOpen)
		{
			*pIsEaten = FALSE;
			return;
		}

		BOOL currentState = CConfig::GetDoHanConvert();
		CConfig::SetDoHanConvert(currentState ? FALSE : TRUE);
		CConfig::WriteConfig(Global::imeMode);

#ifndef DIME_RUST_STORE
		// Lazy-load TCSC table if enabling for the first time
		if (!currentState)
			SetupHanCovertTable();
#endif

		// Show notification: 繁 or 簡
		if (_pTextService)
			_pTextService->showHanConvertNotify(currentState ? FALSE : TRUE);

		*pIsEaten = TRUE;
	}

	else
	{
		*pIsEaten = FALSE;
	}
	*pIsEaten = TRUE;
}


#endif // DIMESettings 也會載入行列碼表，因此需要下列函式。
static bool ReadSmallFile(LPCWSTR path, std::string& content)
{
	content.clear();
	HANDLE file = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
	if (file == INVALID_HANDLE_VALUE) return false;
	char part[4096];
	DWORD read = 0;
	BOOL good = FALSE;
	while ((good = ReadFile(file, part, sizeof(part), &read, nullptr)) && read) content.append(part, read);
	CloseHandle(file);
	return good != FALSE;
}

// 內容是否與某一版 DIME 隨附的碼表相同。無法計算時傳回 false，呼叫端會將檔案視為使用者的檔案。
static bool IsSuppliedTable(const std::string& content)
{
	// Windows 10 才有 BCryptHash。轉換文字時才載入，避免每個程式都載入 bcrypt.dll。
	HMODULE library = LoadLibraryEx(L"bcrypt.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	if (!library) return false;
	const auto hash = reinterpret_cast<decltype(&BCryptHash)>(GetProcAddress(library, "BCryptHash"));
	UCHAR value[32] = {};
	const bool good = hash && hash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
		reinterpret_cast<PUCHAR>(const_cast<char*>(content.data())), static_cast<ULONG>(content.size()), value, sizeof(value)) >= 0;
	FreeLibrary(library);
	if (!good) return false;
	WCHAR text[2 * sizeof(value) + 1] = {};
	for (size_t i = 0; i < sizeof(value); ++i) StringCchPrintf(text + 2 * i, 3, L"%02x", value[i]);
	for (const auto* supplied : SUPPLIED_TABLES) if (wcscmp(text, supplied) == 0) return true;
	return false;
}

// 隨附的 .cin 檔案只在無法使用 lime.db 時讀取，DIME 不會複製到使用者資料夾。行列的檔案放在 Tables 資料夾，
// 所以升級時仍在執行的舊版 DIME 找不到較新的檔案，不會覆寫使用者的檔案。
static std::wstring InstalledTable(LPCWSTR name)
{
	WCHAR programs[MAX_PATH] = {};
	if (!GetEnvironmentVariable(L"ProgramW6432", programs, MAX_PATH)) GetEnvironmentVariable(L"ProgramFiles", programs, MAX_PATH);
	const std::wstring folder = std::wstring(programs) + L"\\DIME\\", path = folder + L"Tables\\" + name;
	return PathFileExists(path.c_str()) ? path : folder + name;
}

// 使用者資料夾中有使用者自己的碼表。以前的 DIME 複製到這裡的隨附碼表不算。usable 可以另外檢查檔案的內容。
static bool IsOwnTable(const std::wstring& path, bool (*usable)(const std::wstring&) = nullptr)
{
	WIN32_FILE_ATTRIBUTE_DATA data = {};
	if (!GetFileAttributesEx(path.c_str(), GetFileExInfoStandard, &data) || (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
	struct Known { FILETIME time; DWORD size; bool own; };
	static std::map<std::wstring, Known> files; // 檔案沒有改變時，不再計算雜湊值。
	static SRWLOCK guard = SRWLOCK_INIT;
	AcquireSRWLockExclusive(&guard);
	bool own = false;
	try
	{
		const auto found = files.find(path);
		if (found != files.end() && found->second.size == data.nFileSizeLow && CompareFileTime(&found->second.time, &data.ftLastWriteTime) == 0)
			own = found->second.own;
		else
		{
			std::string content;
			if (ReadSmallFile(path.c_str(), content)) // 無法讀取時使用隨附的碼表，下次再檢查。
			{
				const bool changed = !IsSuppliedTable(content);
				own = changed && (!usable || usable(path));
				NoteTable(path, own || !changed || content.empty());
				files[path] = { data.ftLastWriteTime, data.nFileSizeLow, own };
			}
			else NoteTable(path, false);
		}
	}
	catch (...) {}
	ReleaseSRWLockExclusive(&guard);
	return own;
}

CTableDictionaryEngine* CCompositionProcessorEngine::CreateSuppliedEngine(CFile*& file, SuppliedTable source, LCID locale)
{
	const IME_MODE imeMode = source.mode;
	file = CTableDictionaryEngine::CreateSuppliedFile(source);
	auto* engine = file ? new (std::nothrow) CTableDictionaryEngine(locale, file, DICTIONARY_TYPE::CIN_DICTIONARY) : nullptr;
	if (!engine)
	{
		delete file;
		file = nullptr;
		return nullptr;
	}
	engine->ParseConfig(imeMode);
	engine->UseSuppliedTable(std::move(source));
	return engine;
}

std::wstring CCompositionProcessorEngine::FindChosenTableCode(const std::wstring& pattern, const CStringRange& word)
{
	auto* engine = _pTableDictionaryEngine[(UINT)IME_MODE::IME_MODE_GENERIC];
	if (!engine || !engine->Supplied()) return {};
	CStringRange search;
	CDIMEArray<CCandidateListItem> items;
	engine->CollectWordForWildcard(&search.Set(pattern.c_str(), pattern.size()), &items);
	for (UINT i = 0; i < items.Count(); ++i)
	{
		const auto& item = *items.GetAt(i);
		if (item._ItemString.GetLength() == word.GetLength() && wmemcmp(item._ItemString.Get(), word.Get(), word.GetLength()) == 0)
			return std::wstring(item._FindKeyCode.Get(), item._FindKeyCode.GetLength());
	}
	return {};
}

bool CCompositionProcessorEngine::SetupGenericTable(bool ownFile, LCID locale)
{
	const UINT slot = (UINT)IME_MODE::IME_MODE_GENERIC;
	auto& engine = _pTableDictionaryEngine[slot];
	const bool active = Global::imeMode == IME_MODE::IME_MODE_GENERIC;
	std::wstring table;
	try
	{
		table = CConfig::GetGenericTable();
		const std::wstring note = L"lime.db|" + table;
		const SuppliedTable* current = engine ? engine->Supplied() : nullptr;
		const bool same = current && current->table == table;
		CTableDatabase::Choice choice;
		if (same) choice.mark = current->mark;
		const int state = table.empty() ? 0 : _tables->Choose(table, choice);
		// 詞庫忙碌時保留目前的碼表。下次組字時再讀取。
		if (same && (state < 0 || (state == 1 && choice.mark == current->mark)))
		{
			if (active) NoteText(note, state == 1 ? L"" : L"無法讀取自建輸入法選用的碼表");
			return true;
		}
		if (current || state == 1)
		{
			delete _pBig5TableDictionaryEngine[slot];
			_pBig5TableDictionaryEngine[slot] = nullptr;
			delete _pBig5TableDictionaryFile[slot];
			_pBig5TableDictionaryFile[slot] = nullptr;
			delete engine;
			engine = nullptr;
			delete _pTableDictionaryFile[slot];
			_pTableDictionaryFile[slot] = nullptr;
			// 呼叫端會重新設定按鍵。沒有其他碼表時，不沿用舊的字根和結束鍵。
			if (active)
			{
				_pEndkey = nullptr;
				_KeystrokeComposition.Clear();
			}
		}
		if (state == 1)
		{
			SuppliedTable source;
			source.database = _tables;
			source.table = table;
			source.mode = IME_MODE::IME_MODE_GENERIC;
			source.own = true;
			source.header = std::move(choice.header);
			source.mark = std::move(choice.mark);
			source.code = std::move(choice.code);
			source.longest = choice.longest;
			source.longestBig5 = choice.longestBig5;
			engine = CreateSuppliedEngine(_pTableDictionaryFile[slot], std::move(source), locale);
			if (engine)
			{
				if (active) NoteText(note, L"");
				return true;
			}
		}
		if (active && !table.empty())
		{
			std::wstring text = state ? L"無法讀取自建輸入法選用的碼表" : L"找不到自建輸入法選用的碼表";
			if (CTableDatabase::PersonalForbidden()) text = L"這個應用程式無法讀取自建輸入法選用的碼表";
			NoteText(note, text + (ownFile ? L"，暫時使用您的 Generic.cin" : L"，也沒有您的 Generic.cin"));
		}
	}
	catch (...) {}
	return false;
}

bool CCompositionProcessorEngine::SetupTable(CFile*& file, CTableDictionaryEngine*& engine, LPCWSTR table, LPCWSTR name,
	IME_MODE imeMode, LCID locale, bool* updated)
{
	WCHAR folder[MAX_PATH] = {};
	SHGetSpecialFolderPath(NULL, folder, CSIDL_APPDATA, TRUE);
	const std::wstring path = std::wstring(folder) + L"\\DIME\\" + name;
	bool own = IsOwnTable(path);
	if (file && engine && (own ? file->GetFileName() && _wcsicmp(file->GetFileName(), path.c_str()) == 0 :
		engine->Supplied() && engine->Supplied()->table == table))
	{
		if (own && file->IsFileUpdated())
		{
			engine->ParseConfig(imeMode); //parse config to reload updated dictionary
			if (updated) *updated = true;
		}
		return true;
	}
	if (engine && engine == _pPhraseTableDictionaryEngine) _pPhraseTableDictionaryEngine = nullptr;
	delete engine;
	engine = nullptr;
	delete file;
	file = nullptr;
	if (own)
	{
		file = new (std::nothrow) CFile();
		if (file && file->CreateFile(path.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ))
			engine = new (std::nothrow) CTableDictionaryEngine(locale, file, DICTIONARY_TYPE::CIN_DICTIONARY); //cin files use tab as delimiter
		NoteTable(path, engine != nullptr);
		if (!engine)
		{
			delete file;
			file = nullptr;
			own = false; // 下次載入時再試使用者的檔案。
		}
	}
	if (!own)
	{
		engine = CreateSuppliedEngine(file, { _tables, table, InstalledTable(name), imeMode }, locale);
		return engine != nullptr;
	}
	engine->ParseConfig(imeMode);
	return true;
}

// 更新使用者資料夾中的副本。先將舊的副本改名，例如 TCSC.cin 改為 TCSC.old.cin。這個名稱已有檔案時，依序使用 TCSC.old.2.cin、
// TCSC.old.3.cin 等名稱。改名後，其他程式無法覆寫舊的內容。DIME 提供過的碼表和已另存的內容不需要保留，複製成功後才刪除。
// DIME 不讀取另存的檔案。
bool CopySuppliedTable(LPCWSTR installed, LPCWSTR copy)
{
	// 檔案不存在時，不覆寫其他程式同時建立的檔案。
	if (!PathFileExists(copy)) return CopyFile(installed, copy, TRUE) != FALSE;
	// 保留唯讀的檔案，以及沒有權限寫入的檔案。
	const HANDLE file = CreateFile(copy, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
	if (file == INVALID_HANDLE_VALUE) return false;
	CloseHandle(file);
	const std::wstring base(copy, wcslen(copy) - wcslen(L".cin"));
	const auto name = [&](int number) { return base + (number == 1 ? L".old" : L".old." + std::to_wstring(number)) + L".cin"; };
	int number = 1;
	while (!MoveFile(copy, name(number).c_str()))
		if (GetLastError() != ERROR_ALREADY_EXISTS || ++number == 100) return false;
	const std::wstring moved = name(number);
	std::string own, saved;
	bool keep = !ReadSmallFile(moved.c_str(), own) || !((ReadSmallFile(installed, saved) && saved == own) || IsSuppliedTable(own));
	for (int other = 1; keep && !own.empty() && other < number; ++other)
		keep = !ReadSmallFile(name(other).c_str(), saved) || saved != own;
	if (!CopyFile(installed, copy, TRUE) && !PathFileExists(copy))
	{
		MoveFile(moved.c_str(), copy);
		return false;
	}
	if (!keep) DeleteFile(moved.c_str());
	return true;
}

#ifndef DIMESettings
#ifndef DIME_RUST_STORE
// 安裝的碼表較新時，更新使用者資料夾中的副本。
// 傳回 false 表示使用者資料夾沒有可用的副本，或無法更新。呼叫端應改用安裝目錄中的檔案。
static bool UpdateUserTable(LPCWSTR installed, LPCWSTR copy)
{
	struct _stat installedTime = {}, copyTime = {};
	const bool hasCopy = _wstat(copy, &copyTime) == 0;
	if (_wstat(installed, &installedTime) != 0) return hasCopy;
	if (hasCopy && difftime(installedTime.st_mtime, copyTime.st_mtime) <= 0) return true;
	return CopySuppliedTable(installed, copy);
}

BOOL CCompositionProcessorEngine::SetupHanCovertTable()
{
	debugPrint(L"CCompositionProcessorEngine::SetupHanCovertTable() \n");

	BOOL bRet = FALSE;

	if (CConfig::GetDoHanConvert() && _pTCSCTableDictionaryEngine == nullptr)
	{
		WCHAR wszProgramFiles[MAX_PATH];
		WCHAR wszAppData[MAX_PATH];

		if (GetEnvironmentVariable(L"ProgramW6432", wszProgramFiles, MAX_PATH) == 0)
		{//on 64-bit vista only 32bit app has this environment variable.  Which means the call failed when the apps running is 64-bit.
			//on 32-bit windows, this will definitely failed.  Get ProgramFiles environment variable now will retrieve the correct program files path.
			GetEnvironmentVariable(L"ProgramFiles", wszProgramFiles, MAX_PATH);
		}

		//CSIDL_APPDATA  personal roaming application data.
		SHGetSpecialFolderPath(NULL, wszAppData, CSIDL_APPDATA, TRUE);

		debugPrint(L"CCompositionProcessorEngine::SetupDictionaryFile() :wszProgramFiles = %s", wszProgramFiles);

		WCHAR* pwszCINFileName = new (std::nothrow) WCHAR[MAX_PATH];
		WCHAR* pwszCINFileNameProgramFiles = new (std::nothrow) WCHAR[MAX_PATH];

		if (pwszCINFileName == NULL || pwszCINFileNameProgramFiles == NULL)  goto ErrorExit;
		*pwszCINFileName = L'\0';
		*pwszCINFileNameProgramFiles = L'\0';

		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", wszAppData, L"\\DIME\\TCSC.cin");
		StringCchPrintf(pwszCINFileNameProgramFiles, MAX_PATH, L"%s%s", wszProgramFiles, L"\\DIME\\TCSC.cin");
		if (!UpdateUserTable(pwszCINFileNameProgramFiles, pwszCINFileName)) //failed back to try program files
			StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", wszProgramFiles, L"\\DIME\\TCSC.cin");

		if (_pTCSCTableDictionaryFile == nullptr)
		{
			_pTCSCTableDictionaryFile = new (std::nothrow) CFile();
			if (_pTCSCTableDictionaryFile && _pTextService &&
				(_pTCSCTableDictionaryFile)->CreateFile(pwszCINFileName, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ))
			{
				_pTCSCTableDictionaryEngine =
					new (std::nothrow) CTableDictionaryEngine(_pTextService->GetLocale(), _pTCSCTableDictionaryFile, DICTIONARY_TYPE::CIN_DICTIONARY); //cin files use tab as delimiter
			}
		}
		bRet = TRUE;
	ErrorExit:
		if (pwszCINFileName)  delete[]pwszCINFileName;
		if (pwszCINFileNameProgramFiles) delete[]pwszCINFileNameProgramFiles;

	}
	return bRet;
}

#else
static const LCID FallbackLocale = MAKELCID(MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_TRADITIONAL), SORT_DEFAULT);

// 使用者自己的檔案可以是 UTF-16 LE 或 UTF-8。
class CFallbackFile final : public CFile
{
protected:
	BOOL SetupReadBuffer() override
	{
		BYTE start[3] = {};
		DWORD read = 0;
		std::string bytes;
		if (_fileHandle && _fileHandle != INVALID_HANDLE_VALUE && ReadFile(_fileHandle, start, sizeof(start), &read, nullptr) &&
			!(start[0] == 0xFF && start[1] == 0xFE))
		{
			const bool mark = start[0] == 0xEF && start[1] == 0xBB && start[2] == 0xBF;
			const LONG skip = mark ? 3 : 0;
			bytes.resize(_fileSize > static_cast<DWORD_PTR>(skip) ? _fileSize - skip : 0);
			if (bytes.empty() || SetFilePointer(_fileHandle, skip, nullptr, FILE_BEGIN) == INVALID_SET_FILE_POINTER ||
				!ReadFile(_fileHandle, &bytes[0], static_cast<DWORD>(bytes.size()), &read, nullptr) || read != bytes.size() ||
				bytes.find('\0') != std::string::npos) bytes.clear(); // 沒有標記的 UTF-16。
		}
		const int size = bytes.empty() ? 0 : MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
		WCHAR* text = size ? new (std::nothrow) WCHAR[size] : nullptr;
		if (!text) return CFile::SetupReadBuffer();
		MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), text, size);
		delete[] _pReadBuffer;
		_pReadBuffer = text;
		_fileSize = size * sizeof(WCHAR);
		if (_fileHandle) CloseHandle(_fileHandle);
		_fileHandle = nullptr;
		return TRUE;
	}
};

// 檔案至少有一列 DIME 可以讀取的資料。空白的檔案和其他編碼的檔案沒有。
static bool HasRows(const std::wstring& path)
{
	CFallbackFile file;
	if (!file.CreateFile(path.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ)) return false;
	return !CTableDictionaryEngine(FallbackLocale, &file, DICTIONARY_TYPE::CIN_DICTIONARY).ReadFrequencies().empty();
}

// 開啟 lime.db 或 lime-core 無法使用時的檔案。使用者資料夾有使用者自己的檔案時，讀取這個檔案，否則讀取安裝資料夾的檔案。
// DIME 不複製也不更改這些檔案。
static BOOL OpenFallbackTable(LPCWSTR name, LCID locale, CFile*& file, CTableDictionaryEngine*& engine)
{
	WCHAR folder[MAX_PATH] = {};
	SHGetSpecialFolderPath(NULL, folder, CSIDL_APPDATA, TRUE);
	std::wstring path = std::wstring(folder) + L"\\DIME\\" + name;
	const bool own = IsOwnTable(path, HasRows);
	if (!own) path = InstalledTable(name);
	if (engine && file && file->GetFileName() && _wcsicmp(file->GetFileName(), path.c_str()) == 0 && !file->IsFileUpdated()) return TRUE;
	delete engine;
	engine = nullptr;
	delete file;
	file = new (std::nothrow) CFallbackFile();
	bool opened = file && file->CreateFile(path.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ);
	if (own)
	{
		NoteTable(path, opened);
		if (!opened)
		{
			delete file;
			file = new (std::nothrow) CFallbackFile();
			opened = file && file->CreateFile(InstalledTable(name).c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ);
		}
	}
	if (opened) engine = new (std::nothrow) CTableDictionaryEngine(locale, file, DICTIONARY_TYPE::CIN_DICTIONARY); //cin files use tab as delimiter
	return engine != nullptr;
}

BOOL CCompositionProcessorEngine::SetupHanCovertTable()
{
	return OpenFallbackTable(L"TCSC.cin", FallbackLocale, _pTCSCTableDictionaryFile, _pTCSCTableDictionaryEngine);
}

BOOL CCompositionProcessorEngine::SetupTCFreqTable()
{
	return OpenFallbackTable(L"TCFreq.cin", FallbackLocale, _pTCFreqTableDictionaryFile, _pTCFreqTableDictionaryEngine);
}

// 使用者資料夾有使用者修改過、而且 DIME 可以讀取的字頻表。以前的 DIME 複製到這裡的字頻表不算。
bool CCompositionProcessorEngine::HasOwnFrequencyTable()
{
	WCHAR folder[MAX_PATH] = {};
	SHGetSpecialFolderPath(NULL, folder, CSIDL_APPDATA, TRUE);
	return IsOwnTable(std::wstring(folder) + L"\\DIME\\TCFreq.cin", HasRows);
}

// 使用者資料夾有使用者修改過、而且 DIME 可以讀取的繁簡轉換表。以前的 DIME 複製到這裡的轉換表不算。
bool CCompositionProcessorEngine::HasOwnConversionTable()
{
	WCHAR folder[MAX_PATH] = {};
	SHGetSpecialFolderPath(NULL, folder, CSIDL_APPDATA, TRUE);
	return IsOwnTable(std::wstring(folder) + L"\\DIME\\TCSC.cin", HasRows);
}
#endif

#ifndef DIME_RUST_STORE
BOOL CCompositionProcessorEngine::SetupTCFreqTable()
{
	debugPrint(L"CCompositionProcessorEngine::SetupTCFreqTable() \n");

	BOOL bRet = FALSE;

	WCHAR wszProgramFiles[MAX_PATH];
	WCHAR wszAppData[MAX_PATH];

	if (GetEnvironmentVariable(L"ProgramW6432", wszProgramFiles, MAX_PATH) == 0)
	{//on 64-bit vista only 32bit app has this environment variable.  Which means the call failed when the apps running is 64-bit.
		//on 32-bit windows, this will definitely failed.  Get ProgramFiles environment variable now will retrieve the correct program files path.
		GetEnvironmentVariable(L"ProgramFiles", wszProgramFiles, MAX_PATH);
	}

	//CSIDL_APPDATA  personal roaming application data.
	SHGetSpecialFolderPath(NULL, wszAppData, CSIDL_APPDATA, TRUE);

	debugPrint(L"CCompositionProcessorEngine::SetupTCFreqTable() :wszProgramFiles = %s", wszProgramFiles);

	WCHAR* pwszCINFileName = new (std::nothrow) WCHAR[MAX_PATH];
	WCHAR* pwszCINFileNameProgramFiles = new (std::nothrow) WCHAR[MAX_PATH];
	if (pwszCINFileName == NULL || pwszCINFileNameProgramFiles == NULL)  goto ErrorExit;
	*pwszCINFileName = L'\0';
	*pwszCINFileNameProgramFiles = L'\0';

	StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", wszAppData, L"\\DIME\\TCFreq.cin");
	StringCchPrintf(pwszCINFileNameProgramFiles, MAX_PATH, L"%s%s", wszProgramFiles, L"\\DIME\\TCFreq.cin");
	if (PathFileExists(pwszCINFileNameProgramFiles) && !PathFileExists(pwszCINFileName))
		CopyFile(pwszCINFileNameProgramFiles, pwszCINFileName, TRUE);
	if (!PathFileExists(pwszCINFileName)) //failed back to try program files
		StringCchPrintf(pwszCINFileName, MAX_PATH, L"%s%s", wszProgramFiles, L"\\DIME\\TCFreq.cin");

	if (_pTCFreqTableDictionaryFile == nullptr)
	{
		_pTCFreqTableDictionaryFile = new (std::nothrow) CFile();
		if (_pTCFreqTableDictionaryFile && _pTextService &&
			(_pTCFreqTableDictionaryFile)->CreateFile(pwszCINFileName, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ))
		{
			_pTCFreqTableDictionaryEngine =
				new (std::nothrow) CTableDictionaryEngine(_pTextService->GetLocale(), _pTCFreqTableDictionaryFile, DICTIONARY_TYPE::CIN_DICTIONARY); //cin files use tab as delimiter
		}
	}

	bRet = TRUE;
ErrorExit:
	if (pwszCINFileName)  delete[]pwszCINFileName;
	if (pwszCINFileNameProgramFiles) delete[]pwszCINFileNameProgramFiles;
	return bRet;
}
#endif

BOOL CCompositionProcessorEngine::GetTCFromSC(CStringRange* stringToConvert, CStringRange* convertedString)
{
	stringToConvert; convertedString;
	//not yet implemented
	return FALSE;
}

#ifdef DIME_RUST_STORE
// 使用 lime-core 的繁簡轉換表。無法轉換時回傳 nullptr，例如原文有不成對的 surrogate。
static std::unique_ptr<WCHAR[]> ConvertWithCore(const WCHAR* text, size_t length, size_t& size)
{
	const auto* const units = reinterpret_cast<const uint16_t*>(text);
	size = 0;
	lime_han_convert_utf16(LIME_HAN_TO_SIMPLIFIED, units, length, nullptr, 0, &size);
	std::unique_ptr<WCHAR[]> result(size ? new (std::nothrow) WCHAR[size + 1] : nullptr);
	if (result && lime_han_convert_utf16(LIME_HAN_TO_SIMPLIFIED, units, length, reinterpret_cast<uint16_t*>(result.get()), size, &size).code != LIME_OK)
		result.reset();
	return result;
}
#endif

BOOL CCompositionProcessorEngine::GetSCFromTC(CStringRange* stringToConvert, CStringRange* convertedString)
{
	debugPrint(L"CCompositionProcessorEngine::GetSCFromTC()");
	if (!CConfig::GetDoHanConvert() || stringToConvert == nullptr || convertedString == nullptr) return FALSE;

	// 傳回 FALSE 時不改變 convertedString，呼叫端會送出原文。結果的長度可能與原文不同。
	const size_t length = stringToConvert->GetLength();
	const WCHAR* const text = stringToConvert->Get();
	if (text == nullptr || length == 0) return FALSE;
	size_t size = 0;
	std::unique_ptr<WCHAR[]> result;
#ifdef DIME_RUST_STORE
	// 使用者修改過的 TCSC.cin 優先，並單獨決定結果，和 1.3 相同。沒有這個檔案時，使用 lime-core 的轉換表。
	if (!HasOwnConversionTable() || !SetupHanCovertTable())
	{
		result = ConvertWithCore(text, length, size);
		if (!result) SetupHanCovertTable(); // 改用隨附的 TCSC.cin。
	}
#else
	if (_pTCSCTableDictionaryEngine == nullptr) SetupHanCovertTable();
#endif
	if (!result)
	{
		if (_pTCSCTableDictionaryEngine == nullptr) return FALSE;
		std::wstring converted;
		for (size_t i = 0, width; i < length; i += width)
		{
			width = i + 1 < length && IS_SURROGATE_PAIR(text[i], text[i + 1]) ? 2 : 1;
			CStringRange character, found;
			character.Set(text + i, width);
			if (!_pTCSCTableDictionaryEngine->FindCharacter(character, found)) found = character;
			converted.append(found.Get(), found.GetLength());
		}
		size = converted.size();
		result.reset(new (std::nothrow) WCHAR[size + 1]);
		if (!result) return FALSE;
		wmemcpy(result.get(), converted.data(), size);
	}
	result[size] = L'\0';
	convertedString->Set(result.release(), size);
	return TRUE;
}



//////////////////////////////////////////////////////////////////////
//
// XPreservedKey implementation.
//
//////////////////////////////////////////////////////////////////////+---------------------------------------------------------------------------
//
// UninitPreservedKey
//
//----------------------------------------------------------------------------

BOOL CCompositionProcessorEngine::XPreservedKey::UninitPreservedKey(_In_ ITfThreadMgr* pThreadMgr)
{
	ITfKeystrokeMgr* pKeystrokeMgr = nullptr;

	if (IsEqualGUID(Guid, GUID_NULL))
	{
		return FALSE;
	}

	if (pThreadMgr && FAILED(pThreadMgr->QueryInterface(IID_ITfKeystrokeMgr, (void**)&pKeystrokeMgr)))
	{
		return FALSE;
	}

	if (pKeystrokeMgr == nullptr)
	{
		return FALSE;
	}

	for (UINT i = 0; i < TSFPreservedKeyTable.Count(); i++)
	{
		TF_PRESERVEDKEY pPreservedKey = *TSFPreservedKeyTable.GetAt(i);
		pPreservedKey.uModifiers &= 0xffff;

		pKeystrokeMgr->UnpreserveKey(Guid, &pPreservedKey);
	}

	pKeystrokeMgr->Release();

	return TRUE;
}

CCompositionProcessorEngine::XPreservedKey::XPreservedKey()
{
	Guid = GUID_NULL;
	Description = nullptr;
}

CCompositionProcessorEngine::XPreservedKey::~XPreservedKey()
{
	ITfThreadMgr* pThreadMgr = nullptr;

	HRESULT hr = CoCreateInstance(CLSID_TF_ThreadMgr, NULL, CLSCTX_INPROC_SERVER, IID_ITfThreadMgr, (void**)&pThreadMgr);
	if (SUCCEEDED(hr) && pThreadMgr)
	{
		UninitPreservedKey(pThreadMgr);
		pThreadMgr->Release();
		pThreadMgr = nullptr;
	}

	if (Description)
	{
		delete[] Description;
	}
}

void CCompositionProcessorEngine::SetupCandidateListRange(IME_MODE imeMode)
{
	debugPrint(L"CCompositionProcessorEngine::SetupCandidateListRange() ");

	_candidateListIndexRange.Clear();
	_phraseCandidateListIndexRange.Clear();

	PWCH pSelkey = nullptr;
	if (_pTableDictionaryEngine[(UINT)imeMode])
		pSelkey = _pTableDictionaryEngine[(UINT)imeMode]->GetSelkey();
	WCHAR localSelKey[MAX_CAND_SELKEY];
	WCHAR phraseSelKey[MAX_CAND_SELKEY];

	if (pSelkey == nullptr || wcslen(pSelkey) == 0)
	{
		StringCchCopy(localSelKey, MAX_CAND_SELKEY, (imeMode == IME_MODE::IME_MODE_DAYI) ? L"'[]-\\\"{}_" : L"1234567890");
		pSelkey = localSelKey;
		_candidatePageSize = (imeMode == IME_MODE::IME_MODE_PHONETIC) ? 9 : 10;
	}
	else
	{
		_candidatePageSize = (UINT)wcslen(pSelkey);
		if (CConfig::GetSpaceAsFirstCaniSelkey())
			if (_candidatePageSize + 1 > 10) _candidatePageSize = 10;
		else if (_candidatePageSize > 10) _candidatePageSize = 10;
	}
	for (DWORD i = 0; i < _candidatePageSize; i++)
	{
		_KEYSTROKE* pNewIndexRange = nullptr;
		_KEYSTROKE* pNewPhraseIndexRange = nullptr;

		pNewIndexRange = _candidateListIndexRange.Append();
		pNewPhraseIndexRange = _phraseCandidateListIndexRange.Append();
		if (pNewIndexRange != nullptr)
		{
			if (CConfig::GetSpaceAsFirstCaniSelkey())
			{
				if (i == 0)
				{
					pNewIndexRange->Printable = ' ';
					pNewIndexRange->CandIndex = ' ';
					pNewIndexRange->VirtualKey = VK_SPACE;
				}
				else
				{
					pNewIndexRange->Printable = pSelkey[i - 1];
					pNewIndexRange->CandIndex = pSelkey[i - 1];
					UINT vKey, modifier;
					GetVKeyFromPrintable(pSelkey[i - 1], &vKey, &modifier);
					pNewIndexRange->VirtualKey = vKey;
					pNewIndexRange->Modifiers = modifier;
				}
				pNewIndexRange->Index = i;
			}
			else
			{
				pNewIndexRange->Printable = pSelkey[i];
				if(Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope()== ARRAY_SCOPE::ARRAY40_BIG5)
					pNewIndexRange->CandIndex = WCHAR(i + 1 + 0x30);  //ASCII 0x3x = x 
				else
					pNewIndexRange->CandIndex = pSelkey[i];
				UINT vKey, modifier;
				GetVKeyFromPrintable(pSelkey[i], &vKey, &modifier);
				pNewIndexRange->VirtualKey = vKey;
				pNewIndexRange->Modifiers = modifier;
				if (i != 9)
				{
					pNewIndexRange->Index = i + 1;
				}
				else
				{
					pNewIndexRange->Index = 0;
				}
			}
		}
		if (pNewPhraseIndexRange != nullptr)
		{
			StringCchCopy(phraseSelKey, MAX_CAND_SELKEY, L"!@#$%^&*()");
			pNewPhraseIndexRange->Printable = phraseSelKey[i];
			
			UINT vKey, modifier;
			GetVKeyFromPrintable(phraseSelKey[i], &vKey, &modifier);
			pNewPhraseIndexRange->VirtualKey = vKey;
			pNewPhraseIndexRange->Modifiers = modifier;
			if (i != 9)
			{
				pNewPhraseIndexRange->Index = i + 1;
				pNewPhraseIndexRange->CandIndex = WCHAR(i + 1 +0x30);  //ASCII 0x3x = x 
				pNewPhraseIndexRange->Modifiers = TF_MOD_SHIFT;
			}
			else
			{
				pNewPhraseIndexRange->CandIndex = L'0';
				pNewPhraseIndexRange->Index = 0;
				pNewPhraseIndexRange->Modifiers = TF_MOD_SHIFT;

			}

		}
	}
	
}

#endif
