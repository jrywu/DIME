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
- The upgrade with an open DIME file runs in the virtual machine.

## Check in a virtual machine

The check in a virtual machine follows. This document gets the result.
