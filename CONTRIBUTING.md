# Contributing to OpenBHD

## Pick an issue

Check [open issues](https://github.com/OpenBHD/OpenBHD/issues) and [pull requests](https://github.com/OpenBHD/OpenBHD/pulls) for related work. Comment on the issue before starting so others can coordinate. If nothing matches, [open a report](https://github.com/OpenBHD/OpenBHD/issues/new/choose). Report security problems privately through [security advisories](https://github.com/OpenBHD/OpenBHD/security/advisories/new).

## Submit a change

1. Create a branch from the latest `master` in your fork. Include the issue number in the branch name.
2. Keep the change focused. Record the mission ID, build, platform and first divergent tick where relevant.
3. Open a pull request against `master`. Include the checks you ran and anything you could not verify. Use `Closes #123` for a complete fix or `Refs #123` for partial progress. Replace 123 with the issue number.

## Project checks

Use a short Conventional Commit title such as `fix: restore the map after loading a checkpoint`.

## Test locally

Use the [build instructions](README.md#build-on-windows). On Linux the following checks run without an installation of the game.

```sh
python3 -B .github/scripts/audit.py
sh native/test.sh
sh network/test.sh
sh native/fuzz/run.sh
```

For campaign changes, run `sh native/test.sh "$game"` with the path to your installation. On Windows run `py -3 native\check.py dist\native\BHD64.exe "C:\Games\Delta Force Black Hawk Down"`. Include your compiler, OS, mission ID, inputs and the first observable difference. Identify Wine and any changes to mission state. A forced trigger tests only that trigger.

## Review

Include a regression test when practical. For visual changes include a matched pair of screenshots at the same camera position and resolution. See [test notes](native/QA.md) for existing comparisons.

Only submit work you can license under the [MIT license](LICENSE). Keep game files, extracts, saves, private logs, credentials and compiled output out of Git. Run `python3 -B .github/scripts/audit.py --game "$game"` to check staged files against your local archives. Review text and images manually too.

Report vulnerabilities [privately](SECURITY.md).

## Releases

A maintainer can push a version tag such as `v0.1.0` on a tested commit from `master`. Check the commit before creating the tag. Tags cannot be moved or deleted. The release workflow builds separate Linux and Windows clients, generates SHA-256 checksums and publishes through GitHub Actions. Corrections require a new version.

## Choosing a task

Start with one unchecked item in the [roadmap](TODO.md). A useful first comparison is a single objective in BH01. Record the installed version, mission, difficulty, roster, input sequence, first divergent event and expected outcome. Include a small synthetic regression test where possible. A successful map load counts only as an opening check.

Before submitting a workflow or reporting change, run `node .github/workflow-policy.mjs` and `sh .github/test-crash.sh native client` on Linux. Keep live crash submissions out of tests.

## Workflow dependencies

Check `renovate.json` with `renovate-config-validator --strict renovate.json`. Run `renovate --platform=local --dry-run=lookup` for a local check. GitHub lookups may require a read-only token. Keep actions pinned to full commit hashes and review upstream changes before merging. Renovate is limited to GitHub Actions with automatic merging disabled.
