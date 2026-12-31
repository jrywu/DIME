# #260 Release files contain the full path of the PDB files

## Observed

The DLL and EXE files of a local build contain the full path of their PDB files.

Expected: The files contain only the name of the PDB file.

## Cause

By default, the linker writes the full path of the PDB file into each DLL and EXE file.

## Correction

- The Release builds of DIME, DIMESettings and DIMEInstallerCA use the linker option `/PDBALTPATH:%_PDB%`.

## Tests

- The three project files parse as XML.
- GitHub build and tests: open
