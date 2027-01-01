# Mission parser checks

Run `sh native/fuzz/run.sh` from the repository root on Linux with Clang and compiler-rt. The test uses synthetic BMS v17 missions. It needs no game files.

Each input selects a campaign or co-op start layout, waypoint count, areas, triggers and actions. The test checks the parsed counts and waypoint indices, then truncates the same mission and expects rejection. A fixed seed makes the run repeatable with the same compiler and build.

The CI job runs up to 10,000 iterations or 60 seconds with AddressSanitizer and UndefinedBehaviorSanitizer. The temporary corpus is removed on exit. This checks the document parser only. It does not execute mission scripts.
