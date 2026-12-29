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
#ifndef CCONFIG_H
#define CCONFIG_H
#pragma once

#include <Commdlg.h>
#include <memory>
#include <string>
namespace CustomTableSave { struct Pair; }

// Forward declare to avoid including CompositionProcessorEngine.h in this header
class CCompositionProcessorEngine;

// Lightweight dialog context passed to property pages via PROPSHEETPAGE.lParam
// Holds a pointer to the composition engine and whether the engine is owned
// by the dialog (and therefore should be deleted by the dialog proc).
struct DialogContext {
	IME_MODE imeMode;
	UINT maxCodes;                 // Max key length for this IME mode
	CCompositionProcessorEngine* pEngine;
	bool engineOwned;

	// Smart validation tracking
	int lastEditedLine;            // Track which line user is editing
	int lastLineCount;             // Track total line count to detect paste/delete
	bool customReadFailed = false;
	bool profileAvailable = true;
	bool commonChanged = false;
	bool reviewCommon = false;
	std::shared_ptr<CustomTableSave::Pair> originalTable;
	int keystrokesSinceValidation; // Validate every N keystrokes

	// Dark mode theme support
	bool isDarkTheme;              // true = Windows dark mode active
	HBRUSH hBrushBackground;       // Solid brush for dialog/static backgrounds
	HBRUSH hBrushEditControl;      // Solid brush for edit control backgrounds

	DialogContext() 
		: imeMode(IME_MODE::IME_MODE_NONE)
		, maxCodes(4)
		, pEngine(nullptr)
		, engineOwned(false)
		, lastEditedLine(-1)
		, lastLineCount(0)
		, keystrokesSinceValidation(0)
		, isDarkTheme(false)
		, hBrushBackground(nullptr)
		, hBrushEditControl(nullptr)
	{}
};

#ifdef DIME_UNIT_TESTING
// Forward declaration for unit testing
namespace DIMEUnitTests {
	class DictionaryTest;
	class CINParserTest; // UT-07 parseCINFile tests
	class ConfigTest; // UT-01 config management tests
	class CustomTableValidationUnitTest; // UT-CV custom table validation tests
}
namespace DIMEIntegratedTests {
	class SettingsDialogIntegrationTest; // IT-01 Settings Dialog tests
	class CustomTableValidationIntegrationTest; // IT-CV custom table validation integration tests
	class SettingsWindowTest; // IT-CV custom table validation integration tests
	class DayiTwoCodeTest;
}
#endif

struct ColorInfo
{
	int id;
	COLORREF color;
};

typedef HPROPSHEETPAGE (__stdcall *_T_CreatePropertySheetPage)( LPCPROPSHEETPAGE lppsp );
typedef INT_PTR (__stdcall * _T_PropertySheet)(LPCPROPSHEETHEADER lppsph );
typedef BOOL (__stdcall * _T_ChooseColor)(_Inout_  LPCHOOSECOLOR lpcc);
typedef BOOL (__stdcall * _T_ChooseFont)(_Inout_  LPCHOOSEFONT lpcf);
typedef BOOL (__stdcall * _T_GetOpenFileName)(_Inout_  LPOPENFILENAME  lpofn);
typedef BOOL(__stdcall * _T_GetSaveFileName)(_Inout_  LPOPENFILENAME  lpofn);

class CConfig
{
#ifdef DIME_UNIT_TESTING
	// Friend class for unit testing
	friend class DIMEUnitTests::DictionaryTest;
	friend class DIMEUnitTests::CINParserTest;
	friend class DIMEUnitTests::ConfigTest;
	friend class DIMEUnitTests::CustomTableValidationUnitTest;
	friend class DIMEIntegratedTests::SettingsDialogIntegrationTest;
	friend class DIMEIntegratedTests::CustomTableValidationIntegrationTest;
	friend class DIMEIntegratedTests::SettingsWindowTest;
	friend class DIMEIntegratedTests::DayiTwoCodeTest;
#endif

public:
	//The configuration settings maybe read/write from ITfFnConfigure::Show() by explorer and which is before OnActivateEX(), thus no objects are created at that time.
	//Thus all the settings should be static and can be accesses program wide.
	CConfig(){}
	~CConfig(){clearReverseConvervsionInfoList();}
	//  configuration set/get
	static void SetIMEMode(IME_MODE imeMode);// { _imeMode = imeMode; }
	static IME_MODE GetIMEMode() { return _imeMode; }
	static void SetArrayScope(ARRAY_SCOPE arrayScope) { _arrayScope = arrayScope; }
	static ARRAY_SCOPE GetArrayScope() { return _arrayScope; }
	static void SetAutoCompose(BOOL autoCompose) {_autoCompose = autoCompose;}
	static BOOL GetAutoCompose() {return _autoCompose;}
	static void SetFontSize(UINT fontSize) {_fontSize = fontSize;}
	static UINT GetFontSize() {return _fontSize;}
	static void SetFontWeight(UINT fontWeight) {_fontWeight = fontWeight;}
	static UINT GetFontWeight() {return _fontWeight;}
	static BOOL GetFontItalic() {return _fontItalic;}
	static void SetFontItalic(BOOL fontItalic) {_fontItalic = fontItalic;}
	static void SetIMEShiftMode(IME_SHIFT_MODE imeShiftMode) { _imeShiftMode = imeShiftMode ; }
	static IME_SHIFT_MODE GetIMEShiftMode() { return _imeShiftMode; }
	static void SetDoubleSingleByteMode(DOUBLE_SINGLE_BYTE_MODE doubleSingleMode) { _doubleSingleByteMode = doubleSingleMode; }
	static DOUBLE_SINGLE_BYTE_MODE GetDoubleSingleByteMode() { return _doubleSingleByteMode; }
	static void SetShiftEnglishDigitMode(IME_SHIFT_ENGLISH_DIGIT_MODE mode) { _shiftEnglishDigitMode = mode; }
	static void SetShiftEnglishPunctuationMode(IME_SHIFT_ENGLISH_PUNCTUATION_MODE mode) { _shiftEnglishPunctuationMode = mode; }
	static IME_SHIFT_ENGLISH_DIGIT_MODE GetShiftEnglishDigitMode() { return _shiftEnglishDigitMode; }
	static IME_SHIFT_ENGLISH_PUNCTUATION_MODE GetShiftEnglishPunctuationMode() { return _shiftEnglishPunctuationMode; }
	static bool UseShiftedPunctuation(bool capsLockOn)
	{
		switch (_shiftEnglishPunctuationMode)
		{
		case IME_SHIFT_ENGLISH_PUNCTUATION_MODE::ALWAYS_SHIFTED: return true;
		case IME_SHIFT_ENGLISH_PUNCTUATION_MODE::CAPS_OFF_SHIFTED: return !capsLockOn;
		default: return capsLockOn;
		}
	}
	static void SetMaxCodes(UINT maxCodes) { _maxCodes = maxCodes;}
	static UINT GetMaxCodes(){return _maxCodes;}
	// clear composing on beep when error 
	static void SetClearOnBeep(BOOL doBeep) { _clearOnBeep = doBeep; }
	static BOOL GetClearOnBeep() { return _clearOnBeep; }
	static void SetDoBeep(BOOL doBeep) { _doBeep = doBeep;}
	static BOOL GetDoBeep() {return _doBeep;}
	static void SetDoBeepNotify(BOOL doBeepNotify) { _doBeepNotify = doBeepNotify; }
	static BOOL GetDoBeepNotify() { return _doBeepNotify; }
	static void SetDoBeepOnCandi(BOOL doBeepOnCandi) { _doBeepOnCandi = doBeepOnCandi; }
	static BOOL GetDoBeepOnCandi() { return _doBeepOnCandi; }
	static void SetMakePhrase(BOOL makePhrase) { _makePhrase = makePhrase;}
	// 注音預設保留 16 字，其他輸入法預設保留 8 字。
	static int DefaultSmartBufferMode(IME_MODE imeMode) { return imeMode == IME_MODE::IME_MODE_PHONETIC ? 1 : 0; }
	static void SetSmartBufferMode(int value) { _smartBufferMode = value>=0 && value<=3 ? value : DefaultSmartBufferMode(_imeMode); }
    static int GetSmartBufferMode() { return _smartBufferMode; }
    static size_t SmartBufferLimit() { return size_t(8) << _smartBufferMode; }
    // 無法先送出最前面的詞時，組字區最多保留 64 字。
    static constexpr size_t SmartBufferMaximum = 64;
    static void SetPhoneticPunctuation(BOOL value) { _phoneticPunctuation = value; }
    static BOOL GetPhoneticPunctuation() { return _phoneticPunctuation; }
	static BOOL GetMakePhrase() {return _makePhrase;}
	static int GetPreselectCandidate() { return _preselectCandidate; }
	static void SetPreselectCandidate(int mode) { _preselectCandidate = mode >= 0 && mode <= 2 ? mode : 0; }
	static BOOL GetHorizontalCandidate() { return _horizontalCandidate; }
	static void SetHorizontalCandidate(BOOL enabled) { _horizontalCandidate = enabled; }
	static BOOL GetArrayAutoCommit() { return _arrayAutoCommit; }
	static void SetArrayAutoCommit(BOOL enabled) { _arrayAutoCommit = enabled; }
	static bool IsArrayBig5(ARRAY_SCOPE scope)
	{
		return scope == ARRAY_SCOPE::ARRAY30_BIG5 || scope == ARRAY_SCOPE::ARRAY40_BIG5;
	}
	static bool FourCodeMode(IME_MODE mode)
	{
		return mode == IME_MODE::IME_MODE_ARRAY && _arrayAutoCommit && IsArrayBig5(_arrayScope);
	}
	static BOOL GetFullCodeAutoCommit() { return _fullCodeAutoCommit; }
	static void SetFullCodeAutoCommit(BOOL enabled) { _fullCodeAutoCommit = enabled; }
	// 自建輸入法選用的詞庫碼表。空字串表示使用者的 Generic.cin。
	// 目前的設定屬於其他輸入法時，直接讀取自建輸入法的設定檔，供反查使用。
	static std::wstring GetGenericTable();
	static void SetGenericTable(LPCWSTR table) { StringCchCopy(_genericTable, _countof(_genericTable), table ? table : L""); }
	// 自建輸入法的滿碼自動上字。滿碼長度取自載入的碼表，行列的四碼模式另由 FourCodeMode 判斷。
	static bool FullCodeMode(IME_MODE mode)
	{
		return mode == IME_MODE::IME_MODE_GENERIC && _fullCodeAutoCommit;
	}
	static void SetShowNotifyDesktop(BOOL showNotifyDesktop) { _showNotifyDesktop = showNotifyDesktop;}
	static BOOL GetShowNotifyDesktop() {return _showNotifyDesktop ;}
	static void SetFontFaceName(WCHAR *pFontFaceName) {StringCchCopy(_pFontFaceName, LF_FACESIZE,pFontFaceName);}
	static WCHAR* GetFontFaceName(){ return _pFontFaceName;}
	static void SetLoadTableMode(BOOL loadTableMode) { _loadTableMode = loadTableMode; }
	static BOOL GetLoadTableMode() { return _loadTableMode; }
	//custom table priority 
	static void setCustomTablePriority(BOOL priority) { _customTablePriority = priority; }
	static BOOL getCustomTablePriority() { return _customTablePriority; }

	//colors (custom palette)
	static void SetItemColor(UINT itemColor) { _itemColor = itemColor;}
	static COLORREF GetItemColor(){return _itemColor;}
	static void SetPhraseColor(UINT phraseColor) { _phraseColor = phraseColor;}
	static COLORREF GetPhraseColor(){return _phraseColor;}
	static void SetNumberColor(UINT numberColor) { _numberColor = numberColor;}
	static COLORREF GetNumberColor(){return _numberColor;}
	static void SetItemBGColor(UINT itemBGColor) { _itemBGColor = itemBGColor;}
	static COLORREF GetItemBGColor(){return _itemBGColor;}
	static void SetSelectedColor(UINT selectedColor) { _selectedColor = selectedColor;}
	static COLORREF GetSelectedColor(){return _selectedColor;}
	static void SetSelectedBGColor(UINT selectedBGColor) { _selectedBGColor = selectedBGColor;}
	static COLORREF GetSelectedBGColor(){return _selectedBGColor;}

	//colors (light palette)
	static void SetLightItemColor(COLORREF c) { _lightItemColor = c; }
	static COLORREF GetLightItemColor() { return _lightItemColor; }
	static void SetLightPhraseColor(COLORREF c) { _lightPhraseColor = c; }
	static COLORREF GetLightPhraseColor() { return _lightPhraseColor; }
	static void SetLightNumberColor(COLORREF c) { _lightNumberColor = c; }
	static COLORREF GetLightNumberColor() { return _lightNumberColor; }
	static void SetLightItemBGColor(COLORREF c) { _lightItemBGColor = c; }
	static COLORREF GetLightItemBGColor() { return _lightItemBGColor; }
	static void SetLightSelectedColor(COLORREF c) { _lightSelectedColor = c; }
	static COLORREF GetLightSelectedColor() { return _lightSelectedColor; }
	static void SetLightSelectedBGColor(COLORREF c) { _lightSelectedBGColor = c; }
	static COLORREF GetLightSelectedBGColor() { return _lightSelectedBGColor; }

	//colors (dark palette)
	static void SetDarkItemColor(COLORREF c) { _darkItemColor = c; }
	static COLORREF GetDarkItemColor() { return _darkItemColor; }
	static void SetDarkPhraseColor(COLORREF c) { _darkPhraseColor = c; }
	static COLORREF GetDarkPhraseColor() { return _darkPhraseColor; }
	static void SetDarkNumberColor(COLORREF c) { _darkNumberColor = c; }
	static COLORREF GetDarkNumberColor() { return _darkNumberColor; }
	static void SetDarkItemBGColor(COLORREF c) { _darkItemBGColor = c; }
	static COLORREF GetDarkItemBGColor() { return _darkItemBGColor; }
	static void SetDarkSelectedColor(COLORREF c) { _darkSelectedColor = c; }
	static COLORREF GetDarkSelectedColor() { return _darkSelectedColor; }
	static void SetDarkSelectedBGColor(COLORREF c) { _darkSelectedBGColor = c; }
	static COLORREF GetDarkSelectedBGColor() { return _darkSelectedBGColor; }

	// color mode (candidate/notify window theming)
	static void SetColorMode(IME_COLOR_MODE mode) { _colorMode = mode; }
	static IME_COLOR_MODE GetColorMode() { return _colorMode; }
	static void SetColorModeKeyFound(bool found) { _colorModeKeyFound = found; }
	static bool GetColorModeKeyFound() { return _colorModeKeyFound; }
	// Returns true when the IME windows should render in dark style
	static bool GetEffectiveDarkMode();
	// Returns the active candidate window background color for the current color mode
	static COLORREF GetActiveItemBGColor();
	// Applies the correct color set to the UIPresenter before painting
	static void ApplyIMEColorSet(class CUIPresenter* pPresenter, bool isPhraseMode = false);

	static void SetSpaceAsPageDown(BOOL spaceAsPageDown) { _spaceAsPageDown = spaceAsPageDown;}
	static BOOL GetSpaceAsPageDown() {return _spaceAsPageDown;}
	static void SetSpaceAsFirstCaniSelkey(BOOL spaceAsFirstCaniSelkey) { _spaceAsFirstCandSelkey = spaceAsFirstCaniSelkey; }
	static BOOL GetSpaceAsFirstCaniSelkey() { return _spaceAsFirstCandSelkey; }

	static void SetArrowKeySWPages(BOOL arrowKeySWPages) { _arrowKeySWPages = arrowKeySWPages;}
	static BOOL GetArrowKeySWPages() {return _arrowKeySWPages;}
	static void SetActivatedKeyboardMode(BOOL activatedKeyboardMode) { _activatedKeyboardMode = activatedKeyboardMode;}
	static BOOL GetActivatedKeyboardMode() {return _activatedKeyboardMode;}
	
	static void SetAppPermissionSet(BOOL appPermissionSet) { _appPermissionSet = appPermissionSet;}
	static BOOL GetAppPermissionSet() {return _appPermissionSet;}
	static void SetReloadReverseConversion(BOOL reloadReverseConversion) { _reloadReverseConversion = reloadReverseConversion;}
	static BOOL GetReloadReverseConversion() {return _reloadReverseConversion;}
	//array special code
	static void SetArrayNotifySP(BOOL arrayNotifySP) { _arrayNotifySP = arrayNotifySP;}
	static BOOL GetArrayNotifySP() {return _arrayNotifySP;}
	static void SetArrayForceSP(BOOL arrayForceSP) { _arrayForceSP = arrayForceSP;}
	static BOOL GetArrayForceSP() {return _arrayForceSP;}
	//array customPhrase
	static BOOL GetArraySingleQuoteCustomPhrase() { return _arraySingleQuoteCustomPhrase; }
	static void SetArraySingleQuoteCustomPhrase(BOOL singleQuoteQueryCustomPhrase) { _arraySingleQuoteCustomPhrase = singleQuoteQueryCustomPhrase; }

	// 注音選單依序為 Big5 繁體中文、ExtA、ExtAB。設定檔依序存成 1、3、2。
	// 1.3 版的 1 是使用者選擇的繁體中文，因此仍為 Big5 繁體中文。1.3 版的 0 是當時的預設值，因此改用新的預設值。
	static constexpr int DEFAULT_PHONETIC_SCOPE = 0;
	static int GetCharsetScope() { return _charsetScope; }
	static void SetCharsetScope(int scope) { _charsetScope = (scope == 1 || scope == 2) ? scope : 0; }
	static int StoredCharsetScope(IME_MODE mode) {
		if (mode != IME_MODE::IME_MODE_PHONETIC) return _charsetScope;
		return _charsetScope == 0 ? 1 : _charsetScope == 1 ? 3 : 2;
	}
	static void LoadCharsetScope(IME_MODE mode, int value) {
		if (mode == IME_MODE::IME_MODE_PHONETIC)
			SetCharsetScope(value == 1 ? 0 : value == 3 ? 1 : value == 2 ? 2 : DEFAULT_PHONETIC_SCOPE);
		else
			SetBig5Filter(value == 1);
	}
	static BOOL GetBig5Filter() { return _charsetScope == 1; }
	static void SetBig5Filter(BOOL v) { _charsetScope = v ? 1 : 0; }

	//numeric pad 
	static NUMERIC_PAD GetNumericPad() { return _numericPad; }
	static void SetNumericPad(NUMERIC_PAD numericPad) { _numericPad = numericPad; }

	//dayi address/article mode
	static void setDayiArticleMode(BOOL dayiArticleMode) { _dayiArticleMode = dayiArticleMode; }
	static BOOL getDayiArticleMode() { return _dayiArticleMode; }
	// 大易二碼模式。設定值保留使用者的選擇，DayiTwoCodeMode 判斷這個組建是否可以使用。
	static void SetDayiTwoCode(BOOL enabled) { _dayiTwoCode = enabled; }
	static BOOL GetDayiTwoCode() { return _dayiTwoCode; }
	static void SetDayiTwoCodeLiveList(BOOL enabled) { _dayiTwoCodeLiveList = enabled; }
	static BOOL GetDayiTwoCodeLiveList() { return _dayiTwoCodeLiveList; }
	// 候選字清單的表情符號。設定值保留使用者的選擇，ShowsEmoji 判斷這個組建是否可以使用。
	static void SetEmojiCandidate(BOOL enabled) { _emojiCandidate = enabled; }
	static BOOL GetEmojiCandidate() { return _emojiCandidate; }
	static bool HasEmoji()
	{
#ifdef DIME_EMOJI
		return true;
#else
		return false; // The C++ core has no emoji.
#endif
	}
	static bool ShowsEmoji() { return HasEmoji() && _emojiCandidate; }
	static bool HasTwoCodeMode()
	{
#ifdef DIME_TWO_CODE
		return true;
#else
		return false; // C++ 核心沒有二碼模式。
#endif
	}
	static bool DayiTwoCodeMode(IME_MODE mode)
	{
		return HasTwoCodeMode() && mode == IME_MODE::IME_MODE_DAYI && _dayiTwoCode;
	}

	//convert output string to simplifed chinese
	static void SetDoHanConvert(BOOL doHanConvert) { _doHanConvert = doHanConvert;}
	static BOOL GetDoHanConvert() {return _doHanConvert;}

	static void LoadColorsForMode(IME_COLOR_MODE mode);
	static void SaveColorsForMode(IME_COLOR_MODE mode);

	//reversion conversion
	static void EnumerateReverseConversionProviders(LANGID langid = 1028);
	static void SetReverseConversionSelection(UINT sel);
	static void SetReverseConvervsionInfoList (CDIMEArray <LanguageProfileInfo> *reverseConvervsionInfoList);
	static CDIMEArray <LanguageProfileInfo> *GetReverseConvervsionInfoList() {return _reverseConvervsionInfoList;}
	static void SetReverseConverstionCLSID(CLSID reverseConverstionCLSID) { _reverseConverstionCLSID = reverseConverstionCLSID;}
	static CLSID GetReverseConverstionCLSID() {return _reverseConverstionCLSID;}
	static void SetReverseConversionGUIDProfile(GUID reverseConversionGUIDProfile) { _reverseConversionGUIDProfile = reverseConversionGUIDProfile;}
	static GUID GetReverseConversionGUIDProfile() {return _reverseConversionGUIDProfile;}
	static void SetReverseConversionDescription(WCHAR* reverseConversionDescription) { _reverseConversionDescription = reverseConversionDescription;}
	static WCHAR* GetReverseConversionDescription() {return _reverseConversionDescription;}

	static const ColorInfo* GetColors() { return colors; }

	//phonetic keyboard layout
	static void setPhoneticKeyboardLayout(PHONETIC_KEYBOARD_LAYOUT layout) { _phoneticKeyboardLayout = layout; }
	static PHONETIC_KEYBOARD_LAYOUT getPhoneticKeyboardLayout() { return _phoneticKeyboardLayout; }

	static bool ProfileAvailable();
	static BOOL WriteConfig(IME_MODE imeMode, BOOL confirmUpdated = FALSE, bool* reloaded = nullptr, bool* changedOnDisk = nullptr);
	static BOOL LoadConfig(IME_MODE imeMode, bool* loaded = nullptr, bool createMissing = true);
	static struct _stat GetInitTimeStamp() { return _initTimeStamp; }
	// The file has at least one code in its %chardef section. A table without codes would replace a good table.
	static BOOL TableHasCodes(_In_ LPCWSTR path);
	static BOOL parseCINFile(_In_ LPCWSTR pathToLoad, _In_ LPCWSTR pathToWrite, _In_ BOOL customTableMode = FALSE, _In_ BOOL suppressUI = FALSE);
	static void SetIMEModeDefaults(IME_MODE imeMode);
	static void ResetAllDefaults(IME_MODE imeMode);
	
	static void SetDefaultTextFont(HWND hWnd = nullptr);
	static BOOL ValidateCustomTableLines(HWND hDlg, IME_MODE imeMode, CCompositionProcessorEngine* pEngine, UINT maxCodes, bool showAlert = true);
	static bool IsSystemDarkTheme();
	static void ApplyDialogDarkTheme(HWND hDlg, bool isDark);
	static void DrawDarkButton(LPDRAWITEMSTRUCT pdis);
	static int CALLBACK PropSheetCallback(HWND hwndDlg, UINT uMsg, LPARAM lParam);

	//configuration propertysheet dialog
	static INT_PTR CALLBACK CommonPropertyPageWndProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam);
	static INT_PTR CALLBACK DictionaryPropertyPageWndProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam);
	friend void DrawColor(HWND hwnd, HDC hdc, COLORREF col);
	
	//DPI function pointers (loaded dynamically for backward compatibility)
	static void SetGetDpiForMonitor(_T_GetDpiForMonitor getDpiForMonitor) {	_GetDpiForMonitor = getDpiForMonitor; }
	static void SetGetSystemMetricsForDpi(_T_GetSystemMetricsForDpi fn) { _GetSystemMetricsForDpi = fn; }
	static void SetSetThreadDpiAwarenessContext(_T_SetThreadDpiAwarenessContext fn) { _SetThreadDpiAwarenessContext = fn; }
	static int GetSystemMetricsDpi(int nIndex, UINT dpi) { return _GetSystemMetricsForDpi ? _GetSystemMetricsForDpi(nIndex, dpi) : GetSystemMetrics(nIndex); }
	static _T_SetThreadDpiAwarenessContext GetSetThreadDpiAwarenessContext() { return _SetThreadDpiAwarenessContext; }
	static UINT GetDpiForHwnd(HWND hWnd);  // returns effective DPI for a window's monitor, or system DPI as fallback
	static BOOL GetAlwaysShowScrollbars();  // reads Win11 "Always show scrollbars" accessibility setting

private:
	//user setting variables
	static BOOL _loadTableMode;
	static IME_MODE _imeMode;
	static ARRAY_SCOPE _arrayScope;
	static NUMERIC_PAD _numericPad;
	static BOOL _autoCompose;
	static BOOL _customTablePriority;
	static BOOL _clearOnBeep;
	static BOOL _doBeep;
	static BOOL _doBeepNotify;
	static BOOL _doBeepOnCandi;
	static BOOL _appPermissionSet;
	static BOOL _reloadReverseConversion;
	static BOOL _activatedKeyboardMode;
	static BOOL _makePhrase;
	static int _smartBufferMode;
    static BOOL _phoneticPunctuation;
	static int _preselectCandidate;
	static BOOL _horizontalCandidate;
	static BOOL _arrayAutoCommit;
	static BOOL _fullCodeAutoCommit;
	static WCHAR _genericTable[64];
    static UINT _fontSize;
	static UINT _fontWeight;
	static BOOL _fontItalic;
	static BOOL _showNotifyDesktop;
	static UINT _maxCodes;
	static WCHAR _pFontFaceName[LF_FACESIZE];
	static WCHAR _pMlFontFaceName[LF_FACESIZE];
	static COLORREF _itemColor;
	static COLORREF _phraseColor;
	static COLORREF _numberColor;
	static COLORREF _itemBGColor;
	static COLORREF _selectedColor;
	static COLORREF _selectedBGColor;
	static COLORREF _lightItemColor;
	static COLORREF _lightPhraseColor;
	static COLORREF _lightNumberColor;
	static COLORREF _lightItemBGColor;
	static COLORREF _lightSelectedColor;
	static COLORREF _lightSelectedBGColor;
	static COLORREF _darkItemColor;
	static COLORREF _darkPhraseColor;
	static COLORREF _darkNumberColor;
	static COLORREF _darkItemBGColor;
	static COLORREF _darkSelectedColor;
	static COLORREF _darkSelectedBGColor;
	static IME_COLOR_MODE _colorMode;
	static bool _colorModeKeyFound;

	static BOOL _spaceAsPageDown;
	static BOOL _spaceAsFirstCandSelkey;
	static BOOL _arrowKeySWPages;

	static BOOL _arrayNotifySP;
	static BOOL _arrayForceSP;

	static BOOL _doHanConvert;

	static BOOL _dayiArticleMode;  // Article mode: input full-shaped symbols with address keys
	static BOOL _emojiCandidate;
	static BOOL _dayiTwoCode;
	static BOOL _dayiTwoCodeLiveList;

	static PHONETIC_KEYBOARD_LAYOUT _phoneticKeyboardLayout;

	static IME_SHIFT_MODE _imeShiftMode;

	static DOUBLE_SINGLE_BYTE_MODE _doubleSingleByteMode;

	static IME_SHIFT_ENGLISH_DIGIT_MODE _shiftEnglishDigitMode;
	static IME_SHIFT_ENGLISH_PUNCTUATION_MODE _shiftEnglishPunctuationMode;

	static BOOL _customTableChanged;
	
	static BOOL _arraySingleQuoteCustomPhrase;

	static int _charsetScope;

	static BOOL WriteConfigFile(IME_MODE imeMode, BOOL onlyNew);
	static struct _stat _initTimeStamp;

	static CDIMEArray <LanguageProfileInfo> *_reverseConvervsionInfoList;
	static CLSID _reverseConverstionCLSID;
	static GUID _reverseConversionGUIDProfile;
	static WCHAR* _reverseConversionDescription;

	static WCHAR _pwszINIFileName[MAX_PATH];
	static IME_MODE _configIMEMode;
	static WCHAR _pwzsDIMEProfile[MAX_PATH];

	static void clearReverseConvervsionInfoList();

	static ColorInfo colors[6];

	static UINT _dpiY;
	static _T_GetDpiForMonitor _GetDpiForMonitor;
	static _T_GetSystemMetricsForDpi _GetSystemMetricsForDpi;
	static _T_SetThreadDpiAwarenessContext _SetThreadDpiAwarenessContext;
	

	static IME_COLOR_MODE GetComboSelectedMode(HWND hCombo);

	static void ParseConfig(HWND hDlg, IME_MODE imeMode, BOOL initDiag = FALSE);

	static BOOL importCustomTableFile(_In_ HWND hDlg, _In_ LPCWSTR pathToLoad);
	static BOOL exportCustomTableFile(_In_ HWND hDlg, IME_MODE imeMode, _In_ LPCWSTR pathToWrite);
};


#endif