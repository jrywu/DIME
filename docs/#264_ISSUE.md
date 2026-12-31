# Issue #264 - DIME 2 has no build workflow of its own

- **Repository** [jrywu/DIME](https://github.com/jrywu/DIME/issues/264)
- **Area** GitHub Actions
- **Request** DIME 2 has its own build workflow. Only a person starts it.
- **Status** Changed in source. No GitHub run of the new workflow is made yet.

## Problem

`build_installer.yml` built DIME 2 and also committed installers. A pull request to `jrywu/dime-2.0` started a build without a request. A manual run without `nightly` committed installer files to the branch.

## Cause

One workflow file had two tasks: the build that commits to `master`, and the DIME 2 build that commits nothing. The input `nightly` and the event name selected the task.

## Change

| File | Change |
|---|---|
| `.github/workflows/build_dime2.yml` | New workflow `Build DIME 2`. The only trigger is `workflow_dispatch`. It has the jobs `Package` and `Install and remove`. Its jobs have the permission `contents: read`, except the job that commits the nightly package. |
| `.github/workflows/build_installer.yml` | The file is the same as on `master` again. It is the DIME 1.3 build. It starts for a push or a pull request to `master`, and by hand. Do not start it by hand on `jrywu/dime-2.0`. |

- The input `nightly` is `true` by default. `false` builds the normal form. One run builds one form.
- The artifact names do not change: `DIME-nightly` or `DIME-normal`, `build-log-<form>`, and `installer-test-logs`.
- The first step after the checkout stops a commit without the `src/rust` submodule. Such a commit is DIME 1.3.
- When DIME 2 moves to `master`, `build_installer.yml` must get the lime-core submodule and `.github/actions/installer-tools`.

## Start a build

```powershell
gh workflow run build_dime2.yml -R jrywu/DIME --ref <branch> -f nightly=true
```

Use `-f nightly=false` for the normal form.

## The nightly package stays in the repository

A nightly run publishes nothing. A separate tester first checks the artifact `DIME-nightly` of that run. After a pass, start the workflow again:

```powershell
gh workflow run build_dime2.yml -R jrywu/DIME --ref jrywu/dime-2.0 -f publish_run=<run number>
```

Then only the job `Commit the nightly package` runs. It stops if `Package` or `Install and remove` of the named run did not pass, or if the commit is not on `jrywu/dime-2.0`. Only this job has `contents: write`. There is no GitHub release and no tag.

1. It gets the artifact `DIME-nightly`. It checks each file against `SHA256SUMS`. It builds nothing.
2. It commits the ZIP file, both MSI files, and `README.md` on `jrywu/dime-2.0`.
3. With `-f readme_on_master=true`, it commits `README.md` on `master`. The commit changes no other file. The default is `false`.

- `scripts/Update-DimeNightlyReadme.ps1` writes the section between `DIME2_NIGHTLY_START` and `DIME2_NIGHTLY_END`. Test it with `scripts/test_nightly_readme.ps1`.
- The section says that the build is unsigned. The date is the date in Taipei.
- The section on `jrywu/dime-2.0` also has the `DOWNLOAD` and `CHECKSUM` markers. `deploy-wix-installer.ps1` (normal form) and `new_release.yml` need them after DIME 2 moves to `master`. The section on `master` does not have them, because the DIME 1.3 development section uses them.
- A README-only commit does not start `build_installer.yml`. Its `paths` list on `master` has no `README.md`. A push with `GITHUB_TOKEN` also starts no workflow.
- If a branch changes during the run, the job rebases. If the rebase or the push fails, the job stops. It never force-pushes. The commit on `jrywu/dime-2.0` can then be there without the commit on `master`.
- Each nightly adds about 82 MB to the Git history (the files of 2.0.1127: ZIP 40.6 MB, 64-bit MSI 23.2 MB, 32-bit MSI 18.8 MB). Git cannot compress these files against older ones.

## The nightly run also runs the unit tests

- The job `Unit tests` runs only with `nightly`. It calls `DIME_tests.yml`, so it runs the same jobs as a manual start of that file. `DIME_tests.yml` has the trigger `workflow_call` for this.
- A failed unit test does not stop the nightly package. The run then shows a failure.
- Open a public issue for each failure. Name it in the nightly report.
- [Run 53019142322](https://github.com/jrywu/DIME/actions/runs/53019142322) built commit 53f42b2d as 2.0.1138.26365. All unit test jobs passed.

## When DIME 2 moves to master

- The links in the script and in `README.md` name `jrywu/dime-2.0`. Change them to `master`.
- Remove the `DIME2_NIGHTLY` marker lines, or change the job. The DIME 2 section and the DIME 1.3 section must not both have `DOWNLOAD` and `CHECKSUM` markers.
- Change the branch names in the job `Commit the nightly package`.

## The file must be on master

GitHub starts a manual workflow only when its file is on the default branch. So `build_dime2.yml` must also be on `master`. The run uses the file of the branch in `--ref`. So that branch must have the file too. Keep the two copies the same.

## Checks

| Check | Result |
|---|---|
| YAML of both workflow files | It parses. |
| Steps of the two moved jobs, compared with the old file | The same. The new refusal step is added to each job. |
| `scripts/test_nightly_readme.ps1` | All tests pass. |
| Triggers | `build_dime2.yml`: `workflow_dispatch`. `build_installer.yml`: `workflow_dispatch`, `push`, `pull_request`. |
| `needs` and `if` expressions | None names a removed job or input. |
| `actionlint` | Not run. It is not installed. |

## First nightly run

[Run 52979613717](https://github.com/jrywu/DIME/actions/runs/52979613717) built commit 2b8e7c2b as 2.0.1131.26365. All three jobs passed. The job committed the package on `jrywu/dime-2.0` (1b181d0b) and only `README.md` on `master` (72443b4d). The public files match the published SHA-256 values. No DIME 1.3 build started.

The exact installer passed a separate check in a Windows 11 VM on 31 December 2026: install, version label, one typed word, and uninstall. No step asked for a restart. The check used the silent installation, so it does not cover the installer window ([#265](https://github.com/jrywu/DIME/issues/265)).

## Open

- The refusal of a DIME 1.3 commit in a GitHub run.
- `Install and remove` does not install the uploaded nightly files. It builds its own packages.
