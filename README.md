# Lichess PSP

Play standard chess on a PSP. Share one console for an offline game, or connect
directly to [Lichess](https://lichess.org/) over Wi-Fi using the official
[Board API](https://lichess.org/api#tag/Board). Online games use verified HTTPS
and need no PC bridge.

[Download the latest PSP build](https://github.com/Vaneshik/lichess-psp/releases/latest)

| Home | Online game |
| --- | --- |
| ![First launch](docs/screenshots/menu.png) | ![Board and live clocks](docs/screenshots/game.png) |
| ![Quick pairing options](docs/screenshots/new-game.png) | ![Settings and blue board](docs/screenshots/settings.png) |
| ![Local checkmate](docs/screenshots/result.png) | ![Reviewing the move before checkmate](docs/screenshots/review.png) |

Captured from the running EBOOT in PPSSPP. Online examples use the loopback
test server and fictional players.

## Install or upgrade

1. Download the install ZIP for your version. The ZIP ending in `-source.zip`
   is for rebuilding the app.
2. Merge its `PSP` folder into the root of your memory card. Check that the
   executable is at `PSP/GAME/LICHESS/EBOOT.PBP`.
3. Launch **Lichess PSP** from the Game menu on a PSP with custom firmware
   supporting 6.60 homebrew. Choose **Two players** on the **Play** tab to start.

The app starts in **English** on every console unless you have saved a language
choice. Press **SELECT** on the home screen or open **Settings → Language** to
switch between English and Russian. Your choice is saved on the memory card.

Use Left/Right to switch tabs beside the board and Up/Down to select an item.
**Play** starts or resumes a game. **Network** has connection tests and account
options. **Settings** previews board colors. **Help** lists controls and the
project page.

The controls below use the Cross-to-confirm layout. If your PSP uses Circle to
confirm, the controls and button hints swap Cross and Circle automatically.

**Upgrading from 0.6.2** — Keep your existing `config.ini` and replace the
executable and `cacert.pem`. From 1.0.0, the archive ships only
`config.example.ini`, so extracting it over the old installation preserves your
token and preferences. Avoid deleting the old folder first.

## Play offline

**Two players** starts an untimed game on one PSP. It works without a
token or Wi-Fi, including on the PSP Street. **Game settings → Auto-flip** turns the
board toward the next player. Press **START** to restart or end the game.

Local games end automatically on checkmate, stalemate, insufficient material,
threefold repetition or 50 moves by each player without a pawn move or capture.
The position stays in memory until you restart, leave the game or exit the app.

## Sign in with your phone

Use a Wi-Fi-capable PSP-1000/2000/3000 or PSP Go with a compatible access point.

1. Connect the PSP and phone to the same trusted private network. Save a
   connection in the PSP's Network Settings, enable WLAN and check the clock.
2. Select **Sign in to Lichess** on the **Play** tab. Scan the QR code with
   your phone within three minutes. Sign in on **lichess.org** and check the
   PSP address and the single permission to play games (`board:play`) before
   approving.
3. Check your username on the PSP. Press **Cross** to remember it, **Square**
   to play for this session only, or **Circle** to cancel.

The phone must be able to reach the PSP. Guest Wi-Fi and client isolation can
block this. Lichess may warn that the return address uses HTTP. Only a
short-lived authorization code and state travel over the local connection.
The PSP uses OAuth with PKCE (S256) to exchange that code directly with
Lichess over verified HTTPS. Enter your password only on lichess.org.

Remembering an account stores its token in plain text in `login.token`
beside the EBOOT. Keep the memory card private. **Network → Sign out**
removes the saved login from the PSP. You can also revoke access in
[Lichess account security](https://lichess.org/account/security).

### Optional file sign-in

If you already use `config.ini`, select **Sign in to Lichess** as usual. For
manual setup, create a [personal token](https://lichess.org/account/oauth/token)
with `board:play`, copy `config.example.ini` to `config.ini` beside the EBOOT
and paste it after `token =`. Restart the app. A remembered phone login takes
precedence. Signing out leaves `config.ini` intact, so remove its token
yourself if you no longer want it loaded at startup.

## Play online

Select an ongoing game to resume it. **My games** previews the selected
position when available. Choose **Quick pairing** to find a person or
**Play the computer** for Lichess AI.

Use Up/Down to switch rows and Left/Right to choose a clock, mode or AI level
(1–8) and color. Press Cross to review, then Cross again to start.
Human games default to casual. Check the confirmation
screen before starting a rated game. The Board API supports rapid and classical
public seeks. If an existing compatible game is found, the client opens it
instead of requesting a second game.

During matchmaking, **Circle** cancels the search. If pairing and cancellation
coincide, the client checks for the new game. In a game, use **START** to offer a
draw, abort before both players have moved, or resign. **Triangle** opens an
incoming draw offer. If an opponent leaves, the server may provide a countdown
before you can claim a win or a draw. Claims always require your confirmation.

Lichess validates online moves and determines the result. Displayed clocks
are estimates between server updates. Opening the menu or exiting the app
does not pause an online game. The app includes no engine, evaluations,
opening book, chat or friend-challenge interface.

## Controls

| Button | Action |
| --- | --- |
| D-pad | Move the cursor. In menus, Left/Right selects a tab or option, and Up/Down selects a row. |
| Cross | Pick a piece, choose a destination or confirm an action. |
| Circle | Deselect, go back or cancel. From the Play tab, open the exit prompt. |
| START | Open or close the game menu. |
| SELECT | Switch language at home or flip the board in a game. |
| Square | Refresh current online games or decline a draw in the reply dialog. |
| Triangle | Respond to a draw offer or open an available result claim. |
| L / R | Cycle movable pieces or legal destinations with move markers on. In review, step through the finished game. |

Move the king two squares to castle. Use Up/Down and Cross to choose a promotion.
Dots mark legal destinations and shaded corners indicate captures. The checked
king is highlighted in red. Change the board theme, move markers, local auto-flip
or sound in **Settings → Game settings**. Leaving Game settings saves these choices in
`preferences.ini`. The Wi-Fi profile selector applies to the current session.
Set `wifi_profile` in `config.ini` to change the startup preference.

Exiting, signing out, restarting, aborting and resigning default to **No**.
Choose **Yes** with Left/Right and confirm to proceed.

Recent moves appear next to the board in standard algebraic notation. Review is
available from the result screen for games of up to 1,024 half-moves.
Up/Down goes to the first/last position. Circle returns to the result.
Press Cross on the result screen to play again or Circle to return home.

## Build and test

Install [PSPDEV](https://pspdev.github.io/), then run `make -j2` and
`python3 tools/package.py`. The build uses curl, mbedTLS, libpng and zlib from
PSPDEV. The [graphics and font](assets/) are embedded in the EBOOT.

To use the same toolchain as CI on Linux/macOS, run

```sh
docker run --rm -v "$PWD:/source" -w /source \
  pspdev/pspdev@sha256:ee385df3aa783189d5a033af5eb1d4a9cdd93718fb8bf652ec7bb48e54038a8b \
  make -j2
python3 tools/package.py
```

On Windows PowerShell use `--mount "type=bind,source=$PWD,target=/source"` instead
of `-v`. The packager writes install and source ZIPs to `dist/`, checks the
production build and XMB artwork, and prints both SHA-256 hashes.

Run `make test` with a C compiler on Linux or macOS. The host tests cover
server snapshots, special moves, local results, review, lobby events, request
forms and the RTC regression. Linux CI uses the same linker wrapping as the PSP.
See the [integration test instructions](tests/README.md) to exercise the EBOOT
in PPSSPP without a real account.

The 1.0.0 build was exercised in PPSSPP using the public HTTPS diagnostic and
a loopback fixture for phone sign-in and game flows. Physical hardware, a real
account sign-in and public pairing still need testing.

## Troubleshooting

**Network → Test connection** checks the public `/api/version` endpoint
without sending an account token. If QR sign-in times out, check that both
devices can communicate on the same Wi-Fi network. Press Square on the QR
screen for the file setup instructions.

The network test enables diagnostic logs for the session. Set `diagnostics = 1`
in your private config to start logging at launch. Logs contain stage codes,
timings, RTC/libc times and public certificate metadata. They omit request
headers, response bodies and tokens.

GETs can reuse an existing verified connection. POSTs start on a fresh socket
because PSPDEV's curl may replay a request on a reused connection if the response
is lost. TLS sessions remain cacheable. After an uncertain response, the app
checks server state before further play.

Connection establishment has a 30-second budget and a short request has 60 seconds
overall. The synchronous PSP DNS resolver may still block independently of curl's
timeout. `request-timing.log` records DNS, TCP, TLS, response wait, total/monotonic
time, result codes and new-connection counts. A count of zero indicates reuse.
It does not record tokens, headers, response bodies or game IDs.

The client replaces the SDK's wall-clock-based monotonic clock with
`sceKernelGetSystemTimeWide`, so curl deadlines are independent of calendar changes.
Circle cancels sign-in, refresh and network tests. Synchronous platform calls
can delay cancellation until they return.

The verbose line `timeout on name lookup is not supported` describes a resolver
limitation. Curl reports a timeout with result code 28. Use the stage timings
to identify where the time was spent.

- **No saved profile** — Create one in Network Settings. If your chosen profile
  ID is missing, the app looks for the first available saved profile.
- **TLS date error** — Check the console's calendar. The app uses RTC directly because
  the firmware libc clock can lose the calendar date on real hardware.
- **HTTP 401/403** — Check the token, `board:play`, and game compatibility.
- **HTTP 429** — Wait for the countdown. The client pauses requests for at
  least 61 seconds.

`cacert.pem` comes from [curl's Mozilla CA extract](https://curl.se/docs/caextract.html).
Replace it with an updated bundle when needed. CA, hostname and validity checks
are mandatory.

## License

Original code and artwork are under the [MIT license](LICENSE). See
[NOTICE.md](NOTICE.md), [JSMN-LICENSE](JSMN-LICENSE) and
`third-party-licenses/` for dependency terms.
This unofficial client is not affiliated with Lichess or Sony.
