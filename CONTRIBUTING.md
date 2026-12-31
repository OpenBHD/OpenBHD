# Contributing to OpenBHD

Branch from `master`. Keep each pull request focused on one change and use a short Conventional Commit title such as `fix: restore the map after loading a checkpoint`.

## Test locally

Use the [build instructions](README.md#build-on-windows). On Linux the following checks run without an installation of the game.

```sh
python3 -B .github/scripts/audit.py
sh native/test.sh
sh network/test.sh
python3 -B editor/test_mcp.py
```

For campaign changes, run `sh native/test.sh "$game"` with the path to your installation. On Windows run `py -3 native\check.py dist\native\BHD64.exe "C:\Games\Delta Force Black Hawk Down"`. Include your compiler, OS, mission ID, inputs and the first observable difference. Identify Wine and any changes to mission state. A forced trigger tests only that trigger.

## Review

Include a regression test when practical. For visual changes include a matched pair of screenshots at the same camera position and resolution. See [test notes](native/QA.md) for existing comparisons.

Only submit work you can license under the [MIT license](LICENSE). Keep game files, extracts, saves, private logs, credentials and compiled output out of Git. Run `python3 -B .github/scripts/audit.py --game "$game"` to check staged files against your local archives. Review text and images manually too.

Report vulnerabilities [privately](SECURITY.md).

## Releases

A maintainer can push a version tag such as `v0.1.0` on a tested commit from `master`. Check the commit before creating the tag. Tags cannot be moved or deleted. The release workflow builds both editor packages with the Windows client, generates SHA-256 checksums and publishes through GitHub Actions. The Linux package includes the native Linux executable and the Windows client for Wine. Corrections require a new version.

## Choosing a task

Start with one unchecked item in the [roadmap](TODO.md). A useful first comparison is a single objective in BH01. Record the installed version, mission, difficulty, roster, input sequence, first divergent event and expected outcome. Include a small synthetic regression test where possible. A successful map load counts only as an opening check.

Before submitting a workflow or reporting change, run `node .github/workflow-policy.mjs` and `sh .github/test-crash.sh native client` on Linux. Keep live crash submissions out of tests.
