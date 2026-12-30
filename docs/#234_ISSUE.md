# Replace the supplied character frequency table

The new TCFreq.cin contains 8,790 characters. The language model gives scores for 6,681 characters. Traditional and Simplified equivalents give scores for 2,109 more characters. The file orders the scores from highest to lowest and uses Unicode order for equal scores.

DIME 1.3 has no caller of GetTCFreq, so no active function uses this table. The patch changes the supplied file and its copyright-page entry. The package includes the license and source details in Phrase-LICENSE.txt.

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all fifteen open DIME 1.3 changes, this one included.

- Both MSI packages and the bundle contain the table with the expected SHA-256.
- An upgrade installs it, and removal deletes it.
- The complete test assembly passed, 747 of 747.

Not checked, or a known limit:

- ARM64 and 32-bit Windows.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `5c59f715cbd2177607ef785a914df0c57b35ca64e53c5a7050387a88338fe5ff` |
| DIME-64bit.msi | `a0171e664bc12c81bbb38cceee01994a1b34f7b6ab2f75b64f0ca6cd9c8a94f8` |
