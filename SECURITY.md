# Security

Report vulnerabilities in the current master branch through [GitHub private vulnerability reporting](https://github.com/OpenBHD/OpenBHD/security/advisories/new). Include the commit, platform, affected tool, reproduction steps and expected impact. Use synthetic inputs and remove credentials and personal paths.

Treat missions, models, mod packages and multiplayer traffic as untrusted. Keep the editor on localhost. Enable MCP only for a trusted local client. Use private LANs for multiplayer testing.

## Linux client

The native game requests no new privileges, a seccomp filter and Landlock restrictions before starting worker threads. The client reads installed files and limits writes to its state directory, caches, runtime files and device access. It does not isolate network traffic. Use a trusted local network.

Set `OPENBHD_SANDBOX=report` for startup diagnostics. The default uses available protections on older kernels. Set `OPENBHD_SANDBOX=required` to refuse startup if either filter cannot be enabled. Run `sh native/tools/client_sandbox_test.sh` to check the policy locally.
