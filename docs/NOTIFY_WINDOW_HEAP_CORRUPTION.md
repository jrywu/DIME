# Heap corruption after focus loss (0xc0000374)

Status on 2026-12-22: the cause is confirmed. The fix is on branch `jrywu/fix-dime-heap-corruption`. Section 6 gives the verification results.

## 1. Symptom

- Windows 11 24H2 (build 26100.4349, `ntdll.dll` 10.0.26100.4202), Store Notepad 11.2402.22.0 and 11.2609.11.0.
- The user types with DIME in Notepad. Then a window of a different process gets the focus, for example a new Explorer window or the DIMESettings window.
- Notepad stops with exception 0xc0000374 (heap corruption) in `ntdll.dll`, fault offset 0x11dcc5. The stop occurs 1 to 10 seconds after the focus loss.
- The failure type is `heap_failure_segment_lfh_delay_free_corruption` (0x17). The stack of the failure has only heap timer functions and no DIME function.

## 2. Cause

DIME deletes a window object, and then a function that is still on the stack writes to that object.

1. Notepad loses the focus. TSF calls `CDIME::OnKillThreadFocus` (`src/ThreadFocusSink.cpp:91`).
2. `CUIPresenter::OnKillThreadFocus` calls `ToHideUIWindows`, `ClearNotify` and `DisposeNotifyWindow`.
3. `DisposeNotifyWindow` calls `w->_Destroy()` (`src/UIPresenter.cpp:1998` in `af2526b`). The array slot still owns the `CNotifyWindow` object at this time.
4. `CBaseWindow::_Destroy` calls `DestroyWindow` (`src/BaseWindow.cpp:235`).
5. In `DestroyWindow`, Windows calls the TSF hook (`user32!CtfHookProcWorker`, `msctf!TF_Notify`). TSF changes the input profile and calls `CDIME::Deactivate`.
6. `CDIME::Deactivate` calls `_DisconnectUI` (`src/DIME.cpp:613`). `_DisconnectUI` calls `CUIPresenter::Shutdown` and `Release` (`src/DIME.cpp:355` and `356`).
7. `Shutdown` calls `DisposeNotifyWindow` again. The slot still has the object. Thus the nested call deletes the `CNotifyWindow` object. The `Release` then deletes the `CUIPresenter` object.
8. `DestroyWindow` returns to the first `_Destroy` call. `_Destroy` writes `_wndHandle = nullptr` (`src/BaseWindow.cpp:236`). The object is free memory at this time. The write goes to offset +8 of the freed block.
9. The first `DisposeNotifyWindow`, `ToHideUIWindows` and `OnKillThreadFocus` continue with the deleted `CUIPresenter` object. They read the array of windows, and they write `_updatedFlags` and `_inFocus`.

On Windows 11 24H2, the low fragmentation heap keeps a freed block in a delayed free list. The heap stores a 32-bit checksum at offset +8 of the block. The write in step 8 replaces the checksum with zero. The heap timer finds the incorrect checksum some seconds later and stops the process. This explains the delay and the stack without DIME functions.

The writes in step 9 do not touch offsets +0 to +11 of the block. Thus the heap does not find them.

## 3. Evidence

| Evidence | Result |
| --- | --- |
| Dump `Notepad.exe.7696.dmp` (DIME 1.3.735 branch build, 行列) | The failing block is a freed `CNotifyWindow` (size class 0x100, callback `CUIPresenter::_NotifyWndCallback`, text 「中文」). The stored checksum at +8 is 0. The calculated checksum is 0xEEB52B2F. The same calculation gives the stored value for the adjacent freed block. |
| Same dump, `CUIPresenter` object at `_pObj` | The block has a correct delayed free checksum (0x8119B48D, calculated and stored). Thus the presenter was also free. |
| Dump `Notepad.exe.7396.dmp` (Application Verifier, page heap for `DIME.dll`) | Verifier stop 0xE: a freed block was modified. Block size 0xF8, modified bytes at +8, eight zero bytes. |
| Verifier free stack of the `CNotifyWindow` block | The stack in step 1 to step 7. See `txt/heap-corruption/verifier_free_stacks_7396.txt`. |
| Verifier free stack of the `CUIPresenter` block | `CUIPresenter::Release` from `_DisconnectUI`, inside the same `DestroyWindow` call. Same file. |
| Dump `Notepad-cpp-crash-2724.dmp` (注音 with 智慧選字, found by a different test) | Failure type 0x17. The failing block is a freed `CNotifyWindow` with zero at +8. The same defect. |
| Reproduction with and without a focus change | No focus change: 0 stops in 2 runs. New Explorer window: 2 stops in 2 runs (DIME 1.3.735 build). |

The dump files are large and are not in the repository. The cdb output is in `txt/TestResults/heap-corruption/dump/` of the worktree (ignored by Git).

Not verified: the reason why TSF changes the input profile in this VM when a different process gets the focus. The VM has `en-US` as the first language and two DIME profiles for `zh-Hant-TW`. The per-application input method setting is off.

## 4. Fix

All changes are in `src/UIPresenter.cpp` and `src/UIPresenter.h`.

1. `DisposeNotifyWindow` and `DisposeCandidateWindow` move the window out of its slot before they call `_Destroy()`. A nested call then finds an empty slot. The object stays valid until `_Destroy()` returns.
2. A small class `CUIPresenter::CKeepAlive` holds a reference to the presenter for the scope of a method. These methods use it, because they use the presenter after a call that can destroy a window: `ToHideUIWindows`, `_StartCandidateList`, `_EndCandidateList`, `OnKillThreadFocus`, `ClearAll`, `ShowNotifyText` and `DisposeNotifyWindow`.
3. `CKeepAlive` does nothing when `_shutdown` is set. `Shutdown()` and the destructor do not need a reference, and a reference from the destructor deletes the object twice.
4. `ShowNotifyText` returns after `DisposeNotifyWindow` if the presenter is shut down. It then does not make a window for a presenter that has no text service.

The fix does not change `CBaseWindow`, `CNotifyWindow`, `CCandidateWindow` or `CDIME`.

## 5. Scope

### Other window classes

- `_Destroy()` has three callers in the product code. All three are in `DisposeCandidateWindow` and `DisposeNotifyWindow`. The fix changes all three.
- `CCandidateWindow` had the same pattern in `DisposeCandidateWindow`. The `_endingCandidates` guard of commit `c9a2f75` stops the nested deletion of the window, but the presenter was not protected. The regression test covers this path. A stop with a freed `CCandidateWindow` was not reproduced.
- `CShadowWindow`, `CScrollBarWindow` and `CButtonWindow` are owned by the candidate window or the notify window. Their owners delete them with `reset()` and do not call `_Destroy()`. `~CBaseWindow` clears the window user data, so a later message does not reach the deleted object.
- The handlers that run during `DestroyWindow` (`WM_WINDOWPOSCHANGING`, `WM_WINDOWPOSCHANGED`, `WM_SHOWWINDOW`, `WM_DESTROY`) do not call the presenter.

### Since which version

- Tag `1.0` (2015-07-12) already has `_pNotifyWnd->_Destroy(); delete _pNotifyWnd;` in `DisposeNotifyWindow`, and `Deactivate` deletes the presenter, whose destructor calls `DisposeNotifyWindow`. Thus the defect is in all tagged releases.
- The notify window came with commits `03f07a8` and `af31c58` (2013-08). The candidate window pattern is from the first sample code (2013-07).
- The visible stop depends on the checksum of the delayed free list in the Windows 11 24H2 heap. Older Windows versions were not tested. This is an inference from the heap code, and it is not verified.

### Open issues

| Issue | Reported data | Result |
| --- | --- | --- |
| #139 | Copilot starts again after the user types with DIME 1.3.644. One comment reports that Settings, Microsoft Store and the new Notepad close "after a short time" on Windows 11 IoT Enterprise, only with DIME. | The comment about Notepad agrees with this defect (application, delay, only with DIME). No report has an exception code or a dump. A link is possible and not proven. |
| #148 | PowerPoint stops with 0xc0000005 in `DIME.dll` 1.3.644 at offset 0x51bd1 after four Dayi key strokes. | A different signature: an access violation in DIME during typing. The offset was not resolved, because the symbols of 1.3.644 were not available. No evidence of a link. |
| #141 | Oracle SQL Developer 19.21 (Java) stops. The report has a video only. | No exception code and no dump. No evidence of a link. |

## 6. Verification

All builds are x64 or Win32 Release builds from `af2526b`, made with the project files.

### Reproduction in VM `DIME-161-test`

Procedure: `scripts/Repro-NotifyWindowHeapCorruption.ps1 -Iterations 10`. Each iteration types `T`, Space and Enter in Notepad, waits 5.5 seconds, opens a new Explorer window, and looks for a Notepad stop and a new dump for 8 seconds.

| Build | Heap | Stops |
| --- | --- | --- |
| Without the fix | Normal | 10 of 10 (each 0xc0000374 in `ntdll.dll`, offset 0x11dcc5, 4.1 to 5.9 seconds after the focus loss) |
| With the fix | Normal | 0 of 12 (one Notepad process for all iterations) |
| With the fix | Application Verifier page heap for `DIME.dll` | 0 of 6, no verifier stop, no dump. Notepad then closed normally. |

The Store updated Notepad in the VM from 11.2402.22.0 to 11.2609.11.0 at 16:21 on 2026-12-22. The three runs in this table used 11.2609.11.0. The dumps in section 3 and the earlier manual runs used 11.2402.22.0. Thus the defect occurs with the two versions, and the fix was tested with 11.2609.11.0 only.

The run output is in `txt/heap-corruption/repro_unfixed_master_x64.txt` and `txt/heap-corruption/repro_fixed_master_x64.txt`.

### Automated tests

The new test `Lifetime_DisconnectInsideWindowDestroyKeepsObjectsAlive` (`src/tests/TSFCoreLogicIntegrationTest.cpp`) makes a notify window and a candidate window with real window handles. The test window calls `CDIME::_DisconnectUI` from `WM_NCDESTROY`, as the nested `Deactivate` does. The test fails if the window or the presenter is deleted inside `DestroyWindow`.

| Code | Result |
| --- | --- |
| Without the fix, x64 Release | The new test fails. The other 8 `Lifetime_` tests pass. |
| With the fix, x64 Release, full suite | 715 of 715 pass. |
| With the fix, Win32 Release, full suite | 715 of 715 pass. |

The two full runs used a temporary profile (`USERPROFILE`, `APPDATA`, `LOCALAPPDATA`, `TEMP` and `TMP` in a new folder below `%TEMP%`). The runner was `vstest.console.exe` of Visual Studio 18.

### Changes in the VM

- New snapshot "Before heap corruption investigation (task_a622dee3642f)". The snapshot "After #161 typing test - DIME 1.3.735 branch build installed" is not changed.
- WER LocalDumps for `Notepad.exe` now writes to `C:\dimeheap\dumps` with `DumpCount` 60. The first setting was `C:\dime161\dumps` with `DumpCount` 5. The first stop of this investigation went to `C:\dime161\dumps` and made WER remove the oldest dump there (`Notepad.exe.4684.dmp`). The two snapshots still have that file.
- `C:\Program Files\DIME\amd64\DIME.dll` is the 1.3.735 build again. The folder has renamed copies of the test builds (`DIME.dll.*used*`).
- The page heap settings for `Notepad.exe` are removed.
- `C:\dimeheap` has the script, the two test DLLs, the run output and 15 dumps.

## 7. Merge check

`git merge-tree --write-tree` of commit `1bc9fa8` with each branch below reports no conflict. The check was made on 2026-12-22.

| Branch | Commit | Changes to the files of the fix |
| --- | --- | --- |
| `jrywu/array-candidate-selection-modes` | `1183490` | `TSFCoreLogicIntegrationTest.cpp` only |
| `jrywu/fix-issue-139-xjackie` | `6178d8f` | `TSFCoreLogicIntegrationTest.cpp` only |
| `jrywu/rename-phrase-db-to` | `7873004` | `TSFCoreLogicIntegrationTest.cpp` only |
| `jrywu/split-lime-core-rust` | `5958ca7` | `TSFCoreLogicIntegrationTest.cpp` only |
| `jrywu/dime-2-integration` | `12f6782` | `TSFCoreLogicIntegrationTest.cpp` only |
| `jrywu/dime-2.0` | `4388893` | `TSFCoreLogicIntegrationTest.cpp` only |

No branch changes `src/UIPresenter.cpp` or `src/UIPresenter.h`. Git merges the test file automatically. The merged trees were not built.

## 8. Not verified

- Windows versions other than Windows 11 24H2 build 26100.4349.
- Applications other than Store Notepad.
- The fix with Notepad 11.2402.22.0 (section 6).
- A stop with a freed `CCandidateWindow`. Only the regression test covers the candidate window path.
- Other calls from `CDIME` that can continue after a nested `Deactivate`, for example `CDIME::OnSetFocus` after `OnDocumentFocusLost`. No stack shows such a case, and the fix does not change `CDIME`.
- The ARM64 and ARM64EC builds.
- The reason for the input profile change in the VM (section 3).
- A link to issues #139, #141 and #148.
- A build and a test run of the merge with the branches in section 7.
