# Lichess PSP

A small, unofficial native Lichess client for PSP. The console connects directly
over Wi-Fi and verified HTTPS using the official [Board API](https://lichess.org/api#tag/Board).
No PC bridge is required while playing.

[Download the latest PSP build](https://github.com/Vaneshik/lichess-psp/releases/latest)

## Screenshots

| Game | New game | Main menu |
| --- | --- | --- |
| ![Chessboard with an ongoing game](docs/screenshots/game.png) | ![Opponent and clock settings](docs/screenshots/new-game.png) | ![Main menu](docs/screenshots/menu.png) |

Captured from the running app in PPSSPP using a local test account.

## Features

- Start a game against a random player, or Lichess AI at levels 1–8.
- Choose 10+5, 10+0, 15+10 or 30+0, a color, and casual/rated human games.
- Cancel matchmaking with Circle; a matched game opens automatically.
- Resume ongoing standard games, play moves, promote, castle, abort or resign.
- Native 480×272 interface, D-pad controls and a reversible board.
- Strict certificate verification and an RTC-based UTC clock for real hardware.

Standard chess only. There is no engine, analysis, chat, friend-challenge UI or
draw-offer UI. The client handles one current standard game at a time: if one
already exists, starting a new game resumes it instead.

## Install

Use a Wi-Fi-capable PSP-1000/2000/3000 or PSP Go with CFW supporting 6.60 homebrew.
PSP Street/E1000 has no Wi-Fi. The build stays within the PSP-1000 memory limit.

1. Extract the release so the app is at `PSP/GAME/LICHESS/EBOOT.PBP`.
2. Create a working infrastructure connection in the PSP's Network Settings and
   enable the WLAN switch. The access point must be compatible with the PSP.
3. Set the console's correct date, year, time and timezone.
4. Create a [personal Lichess token](https://lichess.org/account/oauth/token) with
   **Play games with the board API** (`board:play`).
5. Put the token in `PSP/GAME/LICHESS/config.ini`, using `config.example.ini` as a
   template. Use plain UTF-8 without a BOM. Do not put the token in source code.
6. Launch **Lichess PSP** and select **Connect to Lichess**.

`config.ini` stores the token on the memory card as plain text. Keep it private.
It is ignored by Git and is never read by the release packager. Public builds
contain an empty example configuration, not a personal token.

## Start a game

After connecting, press **START → New game**. Use Left/Right to select an opponent,
clock, color, and AI strength or rated mode. Choose **Start game**, review the
settings and confirm with Cross. Human matchmaking can take time; Circle cancels
the search. If pairing and cancellation happen together, the client checks for
the newly created game before returning to the menu.

These controls are rapid/classical, as supported by the Board API. No bullet or
public blitz queue is offered. The app does not assist with move selection.

## Controls

| Button | Action |
| --- | --- |
| D-pad | Move the cursor / select a menu item |
| Cross | Select a piece, destination or menu item; confirm |
| Circle | Cancel selection, go back, or cancel matchmaking |
| START | Open/close the menu |
| SELECT | Flip the board |
| Square | Refresh current games |
| Left/Right | Change options in New game / the preferred Wi-Fi profile |

For castling, move the king to its destination. Promotion opens a Q/R/B/N menu.
Lichess validates moves. Clocks between server events are estimates; the server
determines the result. Moves and game-creation requests are never blindly retried
after an uncertain POST result.

## Build

Install [PSPDEV](https://pspdev.github.io/), then run `make -j2`.
The build uses curl, mbedTLS and zlib from PSPDEV. An alternative on Linux/macOS:

```sh
docker run --rm -v "$PWD:/source" -w /source \
  pspdev/pspdev@sha256:ee385df3aa783189d5a033af5eb1d4a9cdd93718fb8bf652ec7bb48e54038a8b \
  make -j2
python3 tools/package.py
```

On Windows PowerShell use `--mount "type=bind,source=$PWD,target=/source"` instead
of `-v`. Packages are written to `dist/`. A normal package includes EBOOT, the
public CA bundle, an empty config template, documentation and dependency licenses.
The source archive contains only the maintained project files.

## Tests

On Linux with a C compiler and GNU ld:

```sh
make test
```

The tests cover game-state snapshots and special moves, lobby events and request
forms, and the real-hardware libc/RTC regression. CI runs these tests, compiles
the PSP binary and uploads install/source archives.

`tests/lobby_fixture.py` is an optional loopback HTTPS integration fixture for
PPSSPP. It accepts only `fixture_token` and a marked test build. It can simulate
matching, cancellation, AI creation, aborts and rate limits without using a real
account. See [the integration test instructions](tests/README.md).

Networking, rendering and the RTC workaround were tested on a physical PSP.
The Wi-Fi/HTTPS diagnostic in version 0.6.2 also passed on the physical console.
The new-game flows were exercised in the actual PSP EBOOT under PPSSPP against
the local HTTPS fixture; real public-queue pairing still needs broader testing.

## Troubleshooting

**Test Wi-Fi / HTTPS** runs an account-free connection test and enables technical
logs for that session. Alternatively set `diagnostics = 1` in the local config.
The logs contain stage codes, RTC/libc times and public certificate metadata;
request headers, response bodies and tokens are not logged.

Short API requests reuse a verified HTTPS connection and cached TLS sessions.
Connection establishment has a 30-second budget; a short request has 60 seconds
overall. The synchronous PSP DNS resolver may still block independently of curl's
timeout. `request-timing.log` records DNS, TCP, TLS, response wait, total/monotonic
time, result codes and new-connection counts. A count of zero indicates reuse.
It does not record tokens, headers, response bodies or game IDs.

The client replaces the SDK's wall-clock-based monotonic clock with
`sceKernelGetSystemTimeWide`, so curl deadlines are independent of calendar changes.
The network test fetches the small public `/api/version` response. During a short
request the footer shows its phase and elapsed seconds; Circle cancels the network
test. Synchronous platform calls can delay cancellation until they return.

The verbose line `timeout on name lookup is not supported` describes a resolver
limitation; it does not mean that particular request timed out. A real curl timeout
is result code 28. Use the stage timings to identify where the time was spent.

- No saved profile: create one in the PSP's Network Settings. Profile IDs may have
  gaps; the client falls back to the first existing profile.
- TLS date error: check the console's calendar. The app uses RTC directly because
  the firmware libc clock can lose the calendar date on real hardware.
- HTTP 401/403: check the token, `board:play`, and the game's compatibility.
- HTTP 429: the client waits at least 61 seconds before further API requests.

`cacert.pem` comes from [curl's Mozilla CA extract](https://curl.se/docs/caextract.html).
Replace it with an updated bundle when needed. CA, hostname and validity checks
are mandatory.

## License

Original application code: [MIT](LICENSE). Dependencies retain their licenses;
see [NOTICE.md](NOTICE.md), [JSMN-LICENSE](JSMN-LICENSE) and `third-party-licenses/`.
This project is not affiliated with Lichess or Sony.
