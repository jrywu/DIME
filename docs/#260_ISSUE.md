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
- The GitHub installer build passed. Each link step used the option. A DLL of a local test build holds only the name of its PDB file. Merged into `master` as 9a2fd445 ([#267](https://github.com/jrywu/DIME/pull/267)).
