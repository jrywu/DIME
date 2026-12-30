# Update the Traditional-to-Simplified table

The installation includes the new UTF-16LE conversion table in both MSI packages and NSIS. The program uses an edited profile copy first. If the profile copy matches a table that DIME supplied before, the program uses the installed table when it is available.

The conversion engine selects the table when it first loads. A thread keeps the profile check result while the path, file size, creation time, and last write time stay the same. The check does not write to the profile.

The file has 3,078 mappings, including 66 supplementary keys. The 1.3 conversion loop uses one UTF-16 code unit per lookup, so it cannot use those 66 keys.

The license and modification details are on the copyright page. The package includes the full license text.

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all fifteen open DIME 1.3 changes, this one included.

- Output in simplified characters is correct with a clean profile, with an unchanged table of 1.3.730 in the profile, and with an edited table in the profile.
- The table in the profile keeps its SHA-256 in each case. The edited table is used.
- Both MSI packages and the bundle contain the new table and the license of OpenCC.
- The complete test assembly passed, 747 of 747.

Not checked, or a known limit:

- ARM64 and 32-bit Windows.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `5c59f715cbd2177607ef785a914df0c57b35ca64e53c5a7050387a88338fe5ff` |
| DIME-64bit.msi | `a0171e664bc12c81bbb38cceee01994a1b34f7b6ab2f75b64f0ca6cd9c8a94f8` |
