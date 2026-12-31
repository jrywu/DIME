#!/bin/bash
# Purpose: stop the workflow "New Release" before the build if this run must not sign files.
# Use: the job "plan" of .github/workflows/new_release.yml calls the script from the root of the repository.
#   The variables MODE, ORGANIZATION, PROJECT, POLICY and HAS_TOKEN give the settings. GitHub gives GITHUB_REPOSITORY and GITHUB_REF.
#   Each mode needs all settings. No mode makes a release with unsigned files. scripts/test_release_settings.py tests the rules.
set -u
stop() { echo "::error::$1"; exit 1; }

case "${MODE:-}" in
  release | test-signing | release-signing-test) ;;
  *) stop "The mode '${MODE:-}' is not known." ;;
esac
[ "${GITHUB_REPOSITORY:-}" = jrywu/DIME ] || stop 'Only jrywu/DIME can sign files.'
if [ "$MODE" = release ]; then
  [ "${GITHUB_REF:-}" = refs/heads/master ] || stop 'A release must run on the branch master.'
fi
[ -n "${ORGANIZATION:-}" ] || stop 'The variable SIGNPATH_ORGANIZATION_ID is not set. See docs/CODE_SIGNING_SIGNPATH.md.'
[ -n "${PROJECT:-}" ] || stop 'The variable SIGNPATH_PROJECT_SLUG is not set.'
[ -n "${POLICY:-}" ] || stop "The variable for the signing policy of the mode '$MODE' is not set."
[ "${HAS_TOKEN:-}" = true ] || stop 'The secret SIGNPATH_API_TOKEN is not set.'
if [ "$MODE" = release ]; then
  # The release text must agree with the signed files.
  if grep -q '安裝程式沒有數位簽章' docs/DRAFT_RELEASE.md; then
    stop 'docs/DRAFT_RELEASE.md says that the installer has no signature. Correct the text first.'
  fi
fi
if [ "$MODE" = release-signing-test ]; then
  case "${GITHUB_REF:-}" in
    refs/heads/master | refs/heads/jrywu/dime-2.0) ;;
    *) stop 'The mode release-signing-test must run on the branch master or jrywu/dime-2.0.' ;;
  esac
fi
echo 'The settings are complete. This run signs the files.'
