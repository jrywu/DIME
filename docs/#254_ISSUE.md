# Issue #254: the installer cuts off its page headings

## Cause

The headings and texts of the installer pages used the full product name. In a nightly build, the name is long. The headings of the banner pages have one line, so the name ran into the logo. WiX also gives the status row of the progress page a height that is too small for the Chinese font.

## Correction

- The headings and texts of the pages show `DIME 輸入法`. The window titles and the Windows Apps list still show the full product name (`installer/wix/zh-TW.wxl`).
- `deploy-wix-installer.ps1` changes the height of `StatusLabel` and `ActionText` in both MSI files from 10 to 14 units. A direct `wix build` does not get this change.
- The nightly label is `(nightly build)`. The word `pre-release` is removed.

## Check

A test build of `DIME-64bit.msi` was checked in a VM on Windows 11 x64, at 100 % and 200 % scale, with the nightly and the normal product name. The pages for install, the cancel question, repair, removal, maintenance, and progress show complete text. No text touches the logo.

Not checked: `DIME-32bit.msi` on screen, the bundle `DIME-Universal.exe`, and the pages for a completed, cancelled, or failed installation. The installer closed without a completion page (#265). The placeholders such as `[1]` in the status row are #255.
