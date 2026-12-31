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
| `.github/workflows/build_dime2.yml` | New workflow `Build DIME 2`. The only trigger is `workflow_dispatch`. It has the jobs `Package` and `Install and remove`. It has the permission `contents: read`. |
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

## The file must be on master

GitHub starts a manual workflow only when its file is on the default branch. So `build_dime2.yml` must also be on `master`. The run uses the file of the branch in `--ref`. So that branch must have the file too. Keep the two copies the same.

## Checks

| Check | Result |
|---|---|
| YAML of both workflow files | It parses. |
| Steps of the two moved jobs, compared with the old file | The same. The new refusal step is added to each job. |
| Triggers | `build_dime2.yml`: `workflow_dispatch`. `build_installer.yml`: `workflow_dispatch`, `push`, `pull_request`. |
| `needs` and `if` expressions | None names a removed job or input. |
| `actionlint` | Not run. It is not installed. |

## Open

- A GitHub run of `build_dime2.yml` with each form.
- The refusal of a DIME 1.3 commit in a GitHub run.
- The checks in a VM of [issue #251](%23251_ISSUE.md), with the nightly package of this workflow.
