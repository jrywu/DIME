# #238 A restart after an upgrade can delete a new DIME file

## Observed

An earlier installation told Windows to delete a DIME file at the next start. Upgrade DIME before that start. Windows can then delete the new file.

Expected: The new files stay.

## Cause

The installer removes such an old order before it copies the new files. It did not recognize orders that Windows writes with a number in front of the path. It could also remove an order that puts a new file in place.

## Correction

- The installer recognizes both forms.
- It removes only orders that delete a DIME file, and keeps orders that put a new file in place.

## Tests

- The custom action DLL and both MSI packages (x64 and Win32) build in Release.
- The upgrade with an old order runs in the virtual machine.

## Check in a virtual machine

The check in a virtual machine follows. This document gets the result.
