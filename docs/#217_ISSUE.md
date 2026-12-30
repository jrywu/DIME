# Update the Traditional-to-Simplified table

The installation includes the new UTF-16LE conversion table in both MSI packages and NSIS. The program uses an edited profile copy first. If the profile copy matches a table that DIME supplied before, the program uses the installed table when it is available.

The conversion engine selects the table when it first loads. A thread keeps the profile check result while the path, file size, creation time, and last write time stay the same. The check does not write to the profile.

The file has 3,078 mappings, including 66 supplementary keys. The 1.3 conversion loop uses one UTF-16 code unit per lookup, so it cannot use those 66 keys.

The license and modification details are on the copyright page. The package includes the full license text.
