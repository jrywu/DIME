# Excel first-key candidate placement and Microsoft Bopomofo

Research for [DIME issue 140](https://github.com/jrywu/DIME/issues/140) on 18 December 2026. The issue describes Excel 2024 with DIME 1.3.657. These tests used a blank workbook in Microsoft 365 Excel 16.0.20625.20232 on Windows 11 ARM64 build 26300.10253. The installed DIME version was 1.3.681. Source references use [8206660](https://github.com/jrywu/DIME/tree/8206660d55d06eeb2e6cfa8dd8a991c1621f6b5f).

**Finding.** In two failing runs, DIME tried to read the text position with an invalid edit cookie after a focus change. The candidate presenter then received an empty rectangle. Windows obtained a valid cell position on a later read. The most useful next test is a fresh Text Services Framework (TSF) read during that transition.

## What Microsoft Bopomofo did

I selected a blank cell once and pressed S with [Microsoft Bopomofo](https://support.microsoft.com/en-us/windows/hardware/input-devices/microsoft-traditional-chinese-ime) in Chinese mode. Excel displayed ㄋ in the cell. No candidate list opened on that key. In K7, I pressed U, 3 and Down. Excel showed 你 and the list appeared below the cell. In G9, Down immediately after ㄋ did not open a list. This matters because DIME Array displays candidates on the first key.

I used [CDB](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/debugging-a-user-mode-process-using-cdb) and Microsoft symbols in the test Excel process. I observed the following stacks. The arrows run from caller to callee. These are separate observations across an asynchronous operation.

1. TextInputClient::StartLayoutChangeTracking or TextInputClient::EditControlLayoutChanged → UpdateLayoutInfo → CTextInputClientOwnerAsync::GetLayoutBoundsAsync.
2. CInputContextAdapter::DoEditSession → CTSF3LayoutQuery::Execute → CInputContextAdapter::GetLayoutBounds → CContextView::GetTextExt → CACPWrap::GetTextExt → CTextStoreImpl::GetTextExt → CInputContextOwner::GetTextExt.
3. CIMEUIWindowHandler::ImeUIOnLayoutChange → CInputContext::OnLayoutChange. Further layout reads followed the change.

The table gives screen pixels in left, top, right, bottom order at 2880 × 1806. I read the return values at CInputContextOwner::GetTextExt. I waited after S. The later readings occurred before the next key.

| First key | Early successful reads | Later successful reads |
| --- | --- | --- |
| K7 | (457, 375, 2818, 413) × 4 | (1364, 681, 1458, 719) × 2 |
| G9 | (457, 375, 2818, 413) × 3 | (852, 754, 946, 790) × 2 |

The initial rectangle matches the formula bar. It has positive height and width. The later rectangles follow the selected cell. A check for an empty rectangle alone cannot distinguish these cases.

The stacks show how the Windows text input framework in Excel obtained geometry while 新注音 was active. Windows loaded IMTCCORE.dll in ctfmon.exe. I did not attach to that shared process. The internal method names do not establish a private caret API that a third-party input method can use. The trace also cannot establish which individual read the renderer selected.

## The failure in DIME

I repeated the test with breakpoints at CContextView::GetTextExt and CUIPresenter::_LayoutChangeNotification. I also recorded the caller and compared the view and edit cookie across calls. An edit cookie identifies a TSF edit session. A separate run without a debugger reproduced the screen-corner symptom.

| Test | Read during first key | Read after focus changed | Visible result |
| --- | --- | --- | --- |
| DIME Array, single click K7 | Formula bar | Same cookie, 0x80040201. Presenter received (0, 0, 0, 0). | List at the screen corner |
| DIME Array, single click G9 | Formula bar | Same cookie, 0x80040201. Presenter received (0, 0, 0, 0). | List at the screen corner |
| DIME Array, double click E14 | (567, 934, 690, 970) | No failed focus read in this sample | List beside E14 |
| Microsoft Bopomofo, single click G9 | Formula bar | Same view, different cookie after layout change. Read (852, 753, 946, 791). | Inline ㄋ, then list below G9 after U, 3 and Down |

Microsoft defines [0x80040201 as TF_E_NOLOCK](https://learn.microsoft.com/en-us/windows/win32/tsf/manager-return-values). For [ITfContextView::GetTextExt](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfcontextview-gettextext) this means that the edit cookie is invalid. TSF can also return TS_E_NOLAYOUT or a successful empty rectangle. The two failed focus reads returned TF_E_NOLOCK. I recorded the zero rectangle separately at the presenter. I did not use the output buffer from a failed TSF call.

1. [DIME starts layout tracking](https://github.com/jrywu/DIME/blob/8206660d55d06eeb2e6cfa8dd8a991c1621f6b5f/src/TfTextLayoutSink.cpp#L152-L180) and saves the edit cookie. The first reads in the key handler succeed, but describe the formula bar.
2. [CDIME::OnSetFocus](https://github.com/jrywu/DIME/blob/8206660d55d06eeb2e6cfa8dd8a991c1621f6b5f/src/ThreadMgrEventSink.cpp#L169-L187) calls [CUIPresenter::OnSetThreadFocus](https://github.com/jrywu/DIME/blob/8206660d55d06eeb2e6cfa8dd8a991c1621f6b5f/src/UIPresenter.cpp#L1286-L1296). The trace continues through Show, ToShowUIWindows, _MoveUIWindowsToTextExt and [CTfTextLayoutSink::_GetTextExt](https://github.com/jrywu/DIME/blob/8206660d55d06eeb2e6cfa8dd8a991c1621f6b5f/src/TfTextLayoutSink.cpp#L252-L285). That last call uses the saved cookie. TSF rejects it.
3. [The fallback](../src/UIPresenter.cpp#L905-L920) passes the saved composition rectangle to the presenter. The observed input was all zeros. The [dimension check](../src/UIPresenter.cpp#L965-L998) accepts it and the [window offset](../src/BaseWindow.cpp#L493-L509) accounts for the observed (0, 7). [OnSetFocus](../src/ThreadMgrEventSink.cpp#L87-L90) calls [ResetCompRange](../src/UIPresenter.cpp#L1602-L1609) when the document manager changes. That call clears the fallback rectangle.
4. On the same view, the Windows layout query later obtained (1358, 682, 1458, 718) for K7 and (846, 754, 946, 790) for G9. I saw no matching DIME presenter correction in these failures. In a separate K7 run, DIME's CGetTextExtentEditSession ran and the list did correct itself. In one failed K7 run, U triggered another read with the original cookie and failed again.

The trace isolates two problems. Excel can return a valid rectangle for the wrong part of the window during the transition. DIME also reuses a cookie after it has lost access. The second problem explains the failed read. The later successful Windows query shows that Excel eventually provides cell geometry. I did not establish why DIME misses the later update in some runs.

## When a caret becomes available

I used a [WinEvent listener](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwineventhook) limited to the test Excel process without a debugger. I checked [GetGUIThreadInfo](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getguithreadinfo) and converted the caret rectangle to screen pixels. In each run the cell-sized EXCEL7 selection caret disappeared. EXCEL6 received focus before its text caret existed.

| DIME test | EXCEL6 focus | First EXCEL6 caret creation and location events | Screen rectangle |
| --- | --- | --- | --- |
| K7 | 0 ms | +31 ms | (1358, 684, 1359, 718) |
| G9 | 0 ms | +31 ms | (846, 756, 847, 790) |

These are two event timestamp differences. They do not specify a delay to use in code. The new caret's left edge matches the later Windows query. A callback that runs once at focus can miss that information.

With 新注音 active, a [simulated double tap](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-injecttouchinput) in J8 created a caret at (1207, 720, 1208, 754). The Windows layout query returned (1207, 718, 1330, 754). Both locate the cell. Windows reported zero touch points and no digitizer. [Windows 11 controls tablet mode automatically](https://support.microsoft.com/en-us/windows/hardware/input-devices/turn-tablet-mode-on-or-off-in-windows). I could not verify the appearance, position or timeout of the floating 中／英 switch on tablet hardware.

## Why the existing notification probe matters

DIME has separate code for the floating 中／英 switch and the candidate list. The [selection probe](https://github.com/jrywu/DIME/blob/8206660d55d06eeb2e6cfa8dd8a991c1621f6b5f/src/Composition.cpp#L693-L777) already requests a session that TSF can defer. It reads the selection and rejects zero height. It also checks the caret window. The candidate path measures the composition range. Keep the two paths separate when testing a fix.

The [earlier Excel investigation](CARET_TRACKING_PROBE.md#L158-L189) found that the selection probe could obtain the selected cell rectangle. A distance threshold could accept the formula bar. Restoring an old position could pin the switch to the first cell. Keep those cases in the test plan. A correct cell selection before typing does not establish that the new editor has laid out its composition.

| Change | Relevance |
| --- | --- |
| [40a225b](https://github.com/jrywu/DIME/commit/40a225b), [125731c](https://github.com/jrywu/DIME/commit/125731c), [cabe651](https://github.com/jrywu/DIME/commit/cabe651) | DIME added a focus probe, tracked the composition range for notifications and corrected Office tracking. |
| [4881491](https://github.com/jrywu/DIME/commit/4881491), [abb1222](https://github.com/jrywu/DIME/commit/abb1222) | Floating composition windows and Firefox required separate corrections. |
| [7693a1b](https://github.com/jrywu/DIME/commit/7693a1b), [ea4c572](https://github.com/jrywu/DIME/commit/ea4c572), [0d79166](https://github.com/jrywu/DIME/commit/0d79166) | DIME moved to a selection probe that leaves the text unchanged and added UI Automation support for WPF. |
| [8dbe28c](https://github.com/jrywu/DIME/commit/8dbe28c), [ea9feea](https://github.com/jrywu/DIME/commit/ea9feea), [c10cf13](https://github.com/jrywu/DIME/commit/c10cf13) | Firefox and hint window fixes cover zero coordinates, stale horizontal positions and appearance above the line. |

## Other input methods

- **Windows Chewing.** Its [focus handler](https://codeberg.org/chewing/windows-chewing-tsf/src/commit/9c9e36aeeb3f49291f8d7adac22950f63351702b/tip/src/text_service/mod.rs#L289-L317) describes a TSF document change on the first key in Excel. Its [key handler](https://codeberg.org/chewing/windows-chewing-tsf/src/commit/9c9e36aeeb3f49291f8d7adac22950f63351702b/tip/src/text_service/mod.rs#L408-L433) and [change log](https://github.com/chewing/windows-chewing-tsf/blob/7a1367a7c5bbaea43c7cae3a228017250ddc6b81/CHANGELOG.md#L138-L139) concern premature commits. That observation supports checking context identity. It does not establish a placement fix.
- **Rime Weasel.** [Composition.cpp](https://github.com/rime/weasel/blob/fc26b97b35d44a3bc425119378e4297b37a280ed/WeaselTSF/Composition.cpp#L159-L245) uses the composition start or selection. It can defer the read. Its [edit session](https://github.com/rime/weasel/blob/fc26b97b35d44a3bc425119378e4297b37a280ed/WeaselTSF/EditSession.cpp#L57-L67) updates position before it flushes pending UI. Its [layout handler](https://github.com/rime/weasel/blob/fc26b97b35d44a3bc425119378e4297b37a280ed/WeaselTSF/TextEditSink.cpp#L59-L70) checks the active composition context. Rejecting every top-left origin could suppress a valid line at (0, 0).
- **Google Mozc.** It [skips a visible update when layout is unavailable](https://github.com/google/mozc/blob/ab464869f9730206a0d79a38490f25a7bc4d727f/src/win32/tip/tip_ui_handler_conventional.cc#L452-L461). It [requests an update on layout change](https://github.com/google/mozc/blob/ab464869f9730206a0d79a38490f25a7bc4d727f/src/win32/tip/tip_text_service.cc#L769-L775). The [renderer](https://github.com/google/mozc/blob/ab464869f9730206a0d79a38490f25a7bc4d727f/src/renderer/win32/win32_renderer_util.cc#L126-L142) requires a positive line height for horizontal text. This permits a zero-width caret.
- **PIME.** [Issue 235](https://github.com/EasyIME/PIME/issues/235) describes a first-key position at the Excel formula bar that corrects on the next key. The site differs from DIME's screen corner. [PIME updates the position during composition](https://github.com/EasyIME/PIME/blob/409fcbeef8c72821233dc4955e5a94e50e1f605d/PIMETextService/PIMEClient.cpp#L177-L207). Its [libIME2 helper](https://github.com/EasyIME/libIME2/blob/70d41ec0a901df1b4f470683d801ff84e50a8016/src/TextService.cpp#L932-L948) accepts a successful read without checking for an empty rectangle.

## Initial experiment plan

Keep the change local to candidate placement. Leave the 中／英 probe and the other notification windows unchanged for this experiment.

1. Use the [current edit session's cookie](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfeditsession-doeditsession) when updating the candidate list. When focus returns outside the session, request a fresh read for the active composition. Record both the request result and the session result. The [existing layout sink](https://github.com/jrywu/DIME/blob/8206660d55d06eeb2e6cfa8dd8a991c1621f6b5f/src/TfTextLayoutSink.cpp#L118-L143) requests synchronous access and ignores both results. A refusal is possible. The trace did not prove a refusal.
2. If the first read fails or the transition leaves no usable geometry, keep placement pending. Use a [layout notification](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itftextlayoutsink-onlayoutchange) or a [read that TSF can defer](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfcontext-requesteditsession). A deferrable request can run immediately. Check whether the window and current composition still match before applying any delayed result. Limit outstanding requests. Discard a late result after cancellation or a focus change.
3. Review ownership before allowing deferred execution. [CGetTextExtentEditSession](https://github.com/jrywu/DIME/blob/8206660d55d06eeb2e6cfa8dd8a991c1621f6b5f/src/GetTextExtentEditSession.cpp) stores pointers to the view, range and layout sink. Keep the required objects alive and check that the presenter is still valid. Changing only the synchronous flag can introduce a lifetime bug.
4. First test whether the TSF path recovers the cell. If it misses the transition, measure a narrowly scoped caret location event as a trigger to read again. Avoid a system-wide listener, a fixed delay, a distance threshold or an Excel executable check.

### Regression cases

- Simulate a successful formula-bar read followed by TF_E_NOLOCK on focus. Supply the cell rectangle only with a fresh cookie. Require the first key to recover without another key or a jump to the screen corner.
- Test a successful zero rectangle, TS_E_NOLAYOUT, a denied synchronous request and an immediate deferrable request. Check cancellation and an out-of-order callback from the previous cell.
- Preserve valid zero-width carets, negative monitor coordinates and a positive-height line at the screen origin. Check candidate windows above the caret and phrase lists without an active composition.
- In Excel, compare single click, double click, F2 and deliberate formula-bar editing. Exercise consecutive cells and verify the first and second keys separately. Repeat the relevant checks in [DIME's existing application matrix](CARET_TRACKING.md) before changing shared placement code.

## Local trial on 18 December 2026

This section describes the first patch. The [subsequent Excel cell tracking tests](EXCEL_CELL_TRACKING.md) cover the second patch, the worksheet-to-editor transition and a fresh Notepad process.

Build 1.3.684.61218 contains the uncommitted change. I installed the local WiX bundle in the Windows 11 VM. The ARM64EC DLL that Excel loaded matched the local build by SHA-256. The original trace above describes build 1.3.681.

The trial removes the saved edit cookie. It uses the initial cookie only during the initial edit session. Later updates request read access. After focus returns with an empty cache, DIME requests an asynchronous read. While one read is pending, further requests share it. The callback gets the active view and uses its own cookie. DIME disconnects a pending request when focus changes, when a range changes or when the presenter closes. The 中／英 notification probe remains unchanged.

### Excel results

I sampled the visible candidate window and the caret without a debugger. All six single-click trials moved to the cell on the first S. No sample showed a candidate window at (0, 7). The first visible position still used the formula-bar height. The table gives the elapsed time between the first sample there and the first sample beside the cell. These readings include sampling error.

| Cell | First sample (x, y) | Corrected position (x, y) | Observed interval |
| --- | --- | --- | --- |
| K7 | (1331, 420) | (1458, 725) | 115 ms, 49 ms |
| G9 | (819, 420) | (946, 797) | 17 ms, 30 ms |
| J8 | (1203, 420) | (1330, 761) | 31 ms |
| H10 | (947, 420) | (1074, 833) | 64 ms |

Double-clicking E14 and pressing F2 in M11 both placed the list beside the cell. Direct editing in the formula bar placed it below the formula bar. In a blank Word document, the caret ended at y = 629 and the list began at y = 636. These checks do not cover the full application matrix. The brief first position near the formula bar remains a visible risk.

### Automated checks

The three new [UI presenter tests](../src/tests/UIPresenterIntegrationTest.cpp) failed before the patch and passed afterward. They cover the focus change, cancellation and repeated requests, empty geometry and a zero-width caret. VSTest reported 641 passes per configuration for ARM64 Release and for Win32 and x64 Debug and Release.

Twenty existing settings tests can return before their assertions when the dialog resource is unavailable. A separate Win32 run exercised those dialogs. It required temporary setup for resources, a parent window, Windows version flags, Array mode, combo item data, and settings reload. I also corrected one expectation for that run. The [color controls](../src/ConfigDialog.cpp#L2241-L2248) are enabled in Light mode. All 20 passed under those conditions. I restored the original settings test source and verified its hash. These temporary changes are outside the patch.

### Checks in other applications

I tested DIME Array in Chinese mode on Windows 11 ARM64. The fresh test processes below loaded the same DIME.dll (1.3.684.61218, SHA-256 `35F15F1EF2FD0EBCB947CD74DB0113A1889A081498D17A8B2603C189DF6D13F1`). I checked the list against the visible text and sampled window positions during composition. Coordinates are screen pixels from individual runs. The VM resolution changed between runs.

| Application | Result |
| --- | --- |
| Firefox | The list followed the caret in the address bar, a single-line input, a text area and an editable HTML block. It opened above the lower field and tracked the scrolled page. In the address bar, I clicked 望 above the autocomplete popup and confirmed 希望. |
| Chrome and Edge | The list followed the text in the same three page controls and in the address bar. After scrolling, I entered 希 in the lower field. The associated phrases appeared above the text. |
| PowerPoint | The list followed the title and subtitle. In the notes pane it opened above the caret. The list ended at y = 1402 and the caret started at y = 1414. |
| Visual Studio Code | The list followed the input on line 1 and on an indented line 7. I clicked 望 and confirmed 希望. |
| Windows Forms | The list followed input in an Edit control and a RichEdit control. It moved above the text on a lower line. |

In Firefox, the address bar list appeared at (642, 158). The first sample with a Windows caret came 19 ms later at x = 642 with its bottom at y = 151. In Chrome and Edge, GetGUIThreadInfo reported no caret during the sampled page input. The list shifted horizontally as the composition appeared. I saw no jump to a different field in these checks.

In Firefox and Chrome, I started composition in one field and clicked a second field while the list was open. The first click dismissed the list and left focus in the first field. This matches the existing [mouse capture](../src/CandidateWindow.cpp#L330-L337) and [outside-click cancellation](../src/CandidateWindow.cpp#L765-L829). The patch leaves those handlers unchanged. I did not compare this behavior against the previous build.

Notepad reused a process that started before installation. I excluded it because I could not verify the loaded build without restarting a session with an unsaved document. These checks cover one VM and one input profile.

### Window order during the first key

[Issue 135](https://github.com/jrywu/DIME/issues/135#issuecomment-4473331789) concerned Firefox autocomplete covering associated phrases. [Commit fc574d1](https://github.com/jrywu/DIME/commit/fc574d1) added a 30 ms timer. [Commit a595243](https://github.com/jrywu/DIME/commit/a595243) excluded DIME's own windows from the check. The [timer callback](../src/CandidateWindow.cpp#L339-L408) raises the candidate with SWP_NOMOVE, SWP_NOSIZE and SWP_NOACTIVATE.

I repeated the single-click test in K7, G9, J8 and H10. I sampled the first 20 windows above the candidate and excluded hidden windows, DIME windows and windows at most 8 pixels wide or high. No sample showed a competitor. In each trial the same candidate window moved from y = 420 to the cell as the in-cell caret appeared. The observed intervals were 116, 33, 37 and 32 ms, respectively. These samples support a layout change as the cause of the jump. They cannot rule out a window that appeared and disappeared between samples.
