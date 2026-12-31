# #141 Candidate window position when the text position cannot be read

## Reproduction

The report is about Oracle SQL Developer. It describes a crash with DIME 1.3.644 and, later, a candidate window that does not appear or appears in the bottom-right corner.

For this correction:

1. Type in an application that does not return the position of the text when the candidate list opens.

The candidate window stays where DIME created it, away from the cursor.

## Cause

`_StartCandidateList` moved the window only when the text position could be read.

## Correction

When the position cannot be read, DIME now moves the window to the last position that it saved.

When DIME had no saved position, it used an empty position. The window then moved to the top left of the screen. See the second fault below.

## What this does not correct

This change does not explain the reported crash. It only selects a window position. The reporter wrote that a newer development version, without this change, did not crash.

It is not confirmed that this change corrects the candidate window in Oracle SQL Developer 4.2.

## Tests

x64 Release. `Issue141_StartCandidateUsesSavedExtentWhenCurrentExtentFails` opens no window. It failed without the correction and passed with it. The Win32 Release Settings project built.

## Checks in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master `af2526b` and eighteen corrections, this one included.

- In a Java 21 Swing window, the candidate window appears near the cursor at the first use.
- The position in Notepad does not change.

Not checked, or a known limit:

- Oracle SQL Developer and an office application. The reporter gets a development build for the check in SQL Developer.

| Tested file | SHA-256 |
| --- | --- |
| DIME.dll x64 | `ac171f65e8e2f69d5ba9bccc45a0da5733db8e6bd62eff0451258d2f9fa81476` |

# Second fault: the window is at the top left of the screen

## Report

The pictures of 31 Dec 2026 show DIME 1.3.841.

| Program | Java | Candidate window |
| --- | --- | --- |
| SQL Developer 4.2, maximized or small | 1.8.0_311 | Top left of the screen |
| JBuilder 2006 | 1.5.0_23 | Near the top left of the program, away from the text |
| SQL Developer 19.2 and 21.4.3 | 1.8.0_311 | Below the text, at a distance that changes |

## Cause

`_StartCandidateList` rejects a text rectangle that has no height. It then gave the saved rectangle to a second function. That function had this check:

`bottom - top >= 0 || right - left >= 0`

After a change of document, the saved rectangle is `0,0,0,0`. That rectangle passed the check. DIME moved the window to 0,0. The branch that used the caret position never ran.

The code and the new tests prove this path. Java 8 editors show the same position in a virtual machine. No log from the reporter shows that SQL Developer 4.2 uses the path.

## Measurement with Java 8 programs

31 Dec 2026, Windows 11 x64, 1920 x 1080 at 200%, DIME Array. The programs ran on Eclipse Temurin 1.8.0_312 x64. This is not the same binary as Oracle 1.8.0_311.

| Downloaded file | Published hash that matched |
| --- | --- |
| Temurin 8u312+07 x64 JDK | SHA-256 `d957ada22f53d201d78f0ad3844e9e55da0b279e67c1e6c9366276cb5d8a981a` |
| jEdit 5.5.0 | MD5 `f72383fb8467d7e25151d0f28d2ed4b7` |
| RSyntaxTextArea 2.6.1 | SHA-1 `f12ae07aafc7fdc6939203b19b0bed8b1de32671` |

### What Windows returns

A build of 1.3.841 with the diagnostic log recorded these results of `GetTextExt` in an editor that composes inline:

1. At the first key, the call succeeds. It returns `1919,983,1920,983`. This rectangle has no height, and it is at the bottom right of the work area. Java has not set an IMM position.
2. After Java sets the IMM position, the call returns a rectangle with no height at the text, for example `343,296,343,296`.
3. In the second composition, the call returns a rectangle with a height at the text, `343,296,360,316`. A later key can give no height again.

Java sets the IMM candidate position and the IMM composition position with the style `CFS_POINT`. The point is at the bottom of the text.

Version 1.3.841 rejected results 1 and 2 and moved to its own `0,0,0,0`. The window was at 0,7 during the whole first composition. Version 1.3.644 moved to each rectangle. With result 2, its window was beside the text. Without an IMM position, only result 1 remained, and the window was at the bottom right of the screen.

### Position of the candidate window in the first composition

"Text" means beside the text. "Top left" means 0,7 on the screen.

| Program | 1.3.644 | 1.3.841 | Corrected |
| --- | --- | --- | --- |
| `JTextField` | Text | Top left | Text |
| Text pane with its own caret, or with its own view | Text | Top left | Text |
| Own editor component with `InputMethodRequests` | Text | Top left | Text |
| Same component, rectangle with no size at the caret | Text | Top left | Text |
| Same component, position only after the first text event | Text | Top left | Text |
| Editor in a split pane and a tab, focus change before the key | Text | Top left | Text |
| RSyntaxTextArea 2.6.1 | Text | Top left | Text |
| jEdit 5.5.0 | Not measured | Top left | Text |
| Own component, `getTextLocation` returns `null` | Bottom right of the screen | Top left | Bottom left of the Java window |
| Own component, returns 0,0 | 0,25 on the screen | Top left | Bottom left of the Java window. Maximized: 0,25. |
| No `InputMethodRequests`, or requests only after the first composition | 36,52 | 36,52 | 36,52 |

The programs in the table are test programs, except RSyntaxTextArea and jEdit. Small and maximized frames gave the same result, except where the table says other.

In the last row, Java opens its own composition window at the top left of the screen. The DIME window is beside that window.

The reporter's pattern is bottom right with 1.3.644 and top left with 1.3.841. A `JTextField` and jEdit give top left with 1.3.841. With 1.3.644 they give a position beside the text, so only the 1.3.841 half of the pattern matches. The component that returns `null` gives the whole pattern. It is a test component.

If SQL Developer 4.2 behaves like that component, no source has the position of the text. The corrected build then shows the window at the bottom left of the program window. The caret position log from the reporter shows which case applies.

In the second composition, 1.3.841 and the corrected build show the window beside the text. The component that returns `null` stays at the top left in 1.3.841. The component that returns 0,0 shows 17,45.

Notepad shows the same position in 1.3.644, 1.3.841 and the corrected build. A text field in Edge shows the same position in 1.3.841 and the corrected build.

Microsoft Bopomofo opens its candidate list under the composition in the `JTextField` and in jEdit. Its list opens after the third key and the Down key. Java has set the IMM position at that time.

## How Java passes the position

These facts come from the OpenJDK 8 files `awt_Component.cpp` and `WInputMethod.java`.

- Java uses IMM32. It does not create a system caret.
- Java does not answer `WM_IME_REQUEST`. It passes the message to the default procedure.
- For a component with `InputMethodRequests`, Java calls `getTextLocation` only after some `WM_IME_NOTIFY` messages. These are `IMN_OPENCANDIDATE`, `IMN_CHANGECANDIDATE`, `IMN_OPENSTATUSWINDOW` and `IMN_SETCANDIDATEPOS`.
- Java then calls `ImmSetCandidateWindow` and `ImmSetCompositionWindow` with the bottom of the text.

Windows gives this position to TSF through its IMM compatibility layer. The source of that layer is not public.

The sources do not show why 4.2 fails and 19.2 works with the same Java. The runtime code is the same. The difference is probably in the program. This is an assumption.

OpenJDK has no source for Java 5. The JBuilder position is not explained. It is not the position that `0,0,0,0` gives.

## Distance in SQL Developer 19.2 and 21.4.3

The pictures show a distance of 2 to 212 pixels to the right of the composition. The distance below the text is 22 to 28 pixels. DIME normally puts the window 7 pixels below the rectangle that it gets. The horizontal distance is not a fixed offset. The cause is not known. This change does not alter a position that has a height.

## Correction

A rectangle is a position only when its height is more than zero and its right edge is not left of its left edge. Its width can be zero.

When TSF gives no position, DIME uses the first of these sources:

1. The last position that TSF gave in this document.
2. The system caret.
3. The IMM candidate position, then the IMM composition position. The point must be inside the program window. Java sets the candidate position with `CFS_POINT`, so DIME accepts this style.
4. The bottom left of the focused window, inside the window. Without a window, DIME uses the work area of the screen.

The first source is the same as in 1.3.841. Programs that give TSF a position do not move.

Until TSF gives a position in the document, DIME reads these sources again at each layout result without a height. The IMM position of Java arrives after the first key, and it then replaces the estimate. In the log sample, 32 ms passed between the estimate and the IMM position.

DIME does not save a position from sources 2 to 4.

An empty layout result hides the window only after TSF has given a position. This keeps the #158 behavior.

A position from TSF with a height is used as before. This includes 0,0 and negative coordinates.

In the degraded game mode, a list without a position now appears at the bottom left of the game window. Before, it appeared at the top left of the screen.

## What this does not correct

It is not confirmed that this change corrects SQL Developer 4.2. Only the reporter can confirm that.

- When no source has a position, the window is near the bottom left of the program window. It is then not beside the cursor.
- When the program gives 0,0 as its position and its window is at 0,0, DIME accepts that position.
- A component without `InputMethodRequests` keeps the composition window of Java at the top left of the screen.
- The saved position comes before the system caret and the IMM position. A later result without a height does not move the window, also when IMM has a newer position. Version 1.3.841 does the same.
- `CBaseWindow::CalcFitPointAroundTextExtent` sets x to 0 when the window crosses the left edge of a work area. On a screen with another origin, that is the wrong screen. This change does not alter that function.

## Caret position log

The test build for the reporter records the values that Windows returns. It does not change the placement.

### Build

- The define `DIME_CARET_LOG` contains the log. MSBuild sets it for `DiagnosticLogging=true` and for `CaretPositionLog=true`.
- A normal build does not contain the log.
- `installer/build-logging-installer.ps1 -CaretPositionLogOnly` builds the test package. It sets `CaretPositionLog=true` only, so the package does not write the debug log.

### File

DIME writes `%APPDATA%\DIME\caret-position.txt`. It sends nothing. When the file is larger than 1 MB, DIME deletes it and starts again.

Each line has these values:

- Time, program file name without a path, process ID, thread ID, DIME version, 32-bit or 64-bit.
- The window (candidate or notify), the source that DIME used, the rectangle that DIME used, and the final window rectangles.
- The class name of the focused window, its client rectangle on the screen, DPI and monitor rectangle.
- The last `GetTextExt` result, the saved rectangle, the system caret, and the IMM candidate and composition positions.

The file has no typed keys, compositions, candidates, committed text, document text, window titles, user names or full paths.

To read the file:

- Repeated layout notifications give repeated lines.
- The candidate window can have no size at its first placement.
- A notify rectangle near -32768 is a window that DIME has not placed yet.

### Check

In the virtual machine, test words were typed with Array and with English in a `JTextField` and in Notepad. The log had 172 lines. A search found no typed word, document text, window title, account name or path. The file had ASCII characters only.

## Tests
The position tests are in `UIPresenterIntegrationTest.cpp`. Their names start with `Issue141_`. They use a test candidate window and test position sources. They open no window.

- Before the correction, 7 of 13 position tests failed. The other 6 protect positions that must not change.
- After the correction, all 16 position tests pass. Three tests were added after the first run.
- Release x64 and Release Win32 build without errors, with and without the caret position log.
- 488 tests that open no window pass on x64 and on Win32. Run one platform at a time, because some tests use fixed names in `%TEMP%`.

## Open checks

- SQL Developer 4.2 by the reporter, first key and later keys, maximized and small.
- The position does not change in Word, Chrome, Firefox, Excel (first key, #140), Copilot and SQL Developer 19.2.
- The hint window of #225.
- The degraded game mode.
- Two screens, one with negative coordinates.
- A 32-bit program with the corrected build.
- The tests that open windows or use TSF.
