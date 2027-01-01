# Issue #297: the DIME 2 nightly block of README.md

## Problem

The block did not give the source commits, the test status, or a link for each known issue.
The package links pointed to the branch.
The publish job committed with a bot account.

## Change

- `scripts/Update-DimeNightlyReadme.ps1` adds the source commits, the test status, and the known issues to the collapsed part of the block.
- The package links point to the commit that holds the package.
- The test status and the known issues come from `docs/DIME2_NIGHTLY_KNOWN_ISSUES.md`.
  The file names the source commit. The script stops when `manifest.json` gives another commit.
- The publish job commits the package first. Then it writes README.md with the hash of that commit.
- The job commits on both branches as `Jeremy Wu <limeimetw@gmail.com>`.

## Publish the same run again

After the merge, start the publish for the same run. Select `readme_on_master` to correct `master` too.

    gh workflow run build_dime2.yml --ref jrywu/dime-2.0 -f publish_run=53194436112 -f readme_on_master=true

The job builds nothing. It writes the block also when the package bytes do not change.
GitHub keeps the artifact of the run for 14 days.

## Open issues that the list leaves out

| Issue | Reason |
|---|---|
| #297 | This change corrects it |
| #256 | Step 5 of the VM check of this package passed |
| #258 | The package uses lime-core `a58623b2`, which contains the correction `dc70b34` |
| #188 | It changes only what developer tests do |
| #161 | It is a question |

## Test

`pwsh -File scripts/test_nightly_readme.ps1`: PASS.
The workflow did not run.
