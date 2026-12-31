# Two-client discovery check

This Linux harness launches two installed retail clients under Wine. The native executable only queries the player count. A successful run verifies discovery during a retail join, disconnect and rejoin. It does not test a native player.

Use a verified Campaign Co-op installation with the combined 1.4.0.20 game. Close other tests on displays 273 and 274. Allow about 3 GB in `/var/tmp`. You need user and network namespaces, util-linux, iproute2, GNU coreutils, TigerVNC Xvnc, xauth, xdpyinfo, Wine with 32-bit support, and a VNC viewer that supports local Unix sockets. The optional control script needs xdotool and ImageMagick.

```sh
sh network/build.sh
sh network/qa/pair.sh "/path/to/CampaignCoop/LAN" dist/bhd-lan
```

The script prints a private directory. Leave it running and set `run` in another terminal to that directory. Two separate Wine prefixes get disposable copies of the game and BH01 files. Only the host gets the WAC. The network namespace has only loopback. A local broadcast route lets the in-game Search button work there. Neither display accepts TCP connections.

1. Open the two local viewer sockets at `$run/host/view` and `$run/guest/view`. Complete video setup at 1024 by 768. On both clients choose Multiplayer and LAN IP. Review any license prompt yourself.
2. Run `tail -f "$run/listings.txt"` in another terminal. Wait for an empty result.
3. On the host choose Host Game, Cooperative, Serve and Play, four slots and BH01 Marka Breakdown. Start Hosting. The count should reach one.
4. On the guest choose Search. Once Campaign Co-op appears, stop searching, select that row and choose Join Game. Expect two. Check the guest has actually spawned before continuing. The count can change during loading.
5. Press Escape then Y on the guest. Wait for one. Repeat step 4 and leave once again. Wait for one before stopping the host with Escape then Y.
6. Wait for an empty result and run the commands below.

```sh
touch "$run/stop"
python3 -B network/qa/check.py "$run/listings.txt" --rejoin
```

Omit `--rejoin` for one guest visit. The check expects exactly the requested sequence. If it fails, inspect the displays and listing timestamps before diagnosing a protocol issue. Keep the directory private and remove it after the harness exits. It contains copied game data and the two profiles.

## Fixed menu controls

At the LAN menu, the following commands reproduce the clicks on an English 1024 by 768 client. Use each separately when the corresponding screen is visible. The screenshot action writes a private image under that client's directory.

```sh
sh network/qa/control.sh "$run" host host
sh network/qa/control.sh "$run" guest join
sh network/qa/control.sh "$run" guest screenshot
sh network/qa/control.sh "$run" guest leave
sh network/qa/control.sh "$run" host leave
```

## Observed run

On the combined 1.4.0.20 installation under Wine, the x64 Linux tool saw the following transitions. Times are UTC from the private test log. Both players were 32-bit retail clients running Campaign Co-op. They used the normal three-minute countdown.

| Time | Players | Observation |
| --- | --- | --- |
| 14:04:23 | No server | Both clients at setup |
| 14:04:58 | 1 | Host started BH01 |
| 14:05:24 | 2 | Guest was still loading. Both later showed 2:01 remaining |
| 14:06:04 | 1 | Guest quit to the LAN menu |
| 14:06:19 | 2 | Guest rejoined. Both later showed 1:03 remaining |
| 14:08:16 | 1 | Guest quit during play |
| 14:08:19 | No server | Host quit |

After the countdown the host was on the vehicle gun. Holding W on the guest for two seconds moved the guest ahead of the host. This run ended near spawn. It did not test mission completion, three or four clients, or a physical LAN.
