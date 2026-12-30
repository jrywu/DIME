# #235 The installer can stop during an upgrade when another program uses DIME

## Observed

Upgrade DIME while another program has a DIME file open. The installer can stop before the upgrade is complete.

Expected: The upgrade completes.

## Cause

The installer started a background thread for 90 seconds to report progress. Windows Installer unloads the code of an action when the action ends. The thread could then run code and use an installation session that no longer exist.

## Correction

- The installer no longer starts this thread.

## Tests

- The custom action DLL and both MSI packages (x64 and Win32) build in Release.

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all twelve open DIME 1.3 changes, this one included.

- An upgrade from 1.3.644 with Notepad and DIME open: exit code 0, no restart request, one entry in the list of programs, and typing works in 大易, 行列, 注音 and 自建.

Not checked, or a known limit:

- The old DLL that Notepad uses stays under another name until the next installation.
- ARM64 and 32-bit Windows.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `b6d170e3c049e5eae2f437c264bdfe24c461d14e9f43371c1f860b4282b63bb2` |
| DIME-64bit.msi | `73d345e26fdacf028ec8a9ba33c406758944ab1be52306287b2dfa879b2dbb11` |
