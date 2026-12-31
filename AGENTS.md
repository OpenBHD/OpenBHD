# OpenBHD

Keep the x64 engine and editor build independent of other repositories.

- Read [TODO.md](TODO.md) and [native/QA.md](native/QA.md) before making parity changes. Record the reference build, mission ID, input and first difference.
- Use an owned installation for read-only archive checks. Run retail probes in disposable copies with separate settings and saves. Use a private display for automated play.
- Keep executables, archives, extracted game data, generated assets, raw captures and credentials out of Git. Use the two README images as examples of reviewed screenshots.
- Build with `sh native/build.sh`. Run `sh native/test.sh "$game"` with both campaigns installed. Compare event and WAC totals with the mission table after script changes.
- Test both Windows x64 and Linux x64 when changing simulation behavior. Identify Wine explicitly. Matching those two builds does not establish retail parity.
- Preserve unsupported dependencies until their behavior is demonstrated. Label tests that edit the mission, move actors, disable AI or force outcomes. Reserve completion claims for unmodified end-to-end runs.
- Keep interface text, screenshots and documentation free of emoji and decorative arrow characters. Use plain labels for actions and ordered lists for sequences.

## Reproducible contributions

Use the open items in TODO.md and the evidence in native/QA.md to choose one measurable difference. Record the first divergent tick and a replay command. Keep opening, scripted completion and retail verification counts separate. Preserve the user's installation and run muted in a private display. Use the offline probe in CRASHES.md for reporting changes. Never send test data to live projects without explicit approval.
