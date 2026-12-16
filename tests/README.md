# Optional HTTPS integration fixture

This exercises the real PSP EBOOT without creating real Lichess games. Do not use
a personal token, and do not distribute a fixture build.

1. In a separate working copy, create a short-lived localhost certificate:

   ```sh
   openssl req -x509 -newkey rsa:2048 -sha256 -days 2 -nodes \
     -keyout fixture.key -out cacert.pem -subj /CN=localhost \
     -addext 'subjectAltName=DNS:localhost,IP:127.0.0.1'
   ```

2. Put `token = fixture_token` in a local `config.ini`. Build with:

   ```sh
   make clean
   make -j2 EXTRA_CPPFLAGS='-include tests/fixture_origin.h'
   python3 tests/lobby_fixture.py --cert cacert.pem --key fixture.key
   ```

3. Run the EBOOT in PPSSPP with networking enabled. Sign in, open **Quick pairing**
   on the home screen and start a human search. The fixture pairs it and serves
   the game stream. Use **START** to abort or resign. The dialog initially
   selects **No**. Confirm that a second Cross press leaves the game in
   progress, then choose **Yes** and confirm.
4. Control the fixture at `https://localhost:19443/__control?scenario=hold`
   to keep a seek open, `scenario=rate_limit` to return HTTP 429, or
   `scenario=match` for automatic matching. `/__state` lists requests and forms.
   `scenario=slow` delays current-game responses by 28 seconds to test the request
   budget and timing logs. With `diagnostics = 1`, check that GETs and moves can
   use `connects=0`. Game creation, seeks and other board actions use fresh connections.
   Restart and check that the previous session remains in `request-timing.old.log`.
   A trusted local CA must be used when accessing these URLs.
5. Verify that the event stream precedes the seek, a match opens with the correct
   color and Circle closes the seek and reconciles current games. Check the AI
   level, clock and color, and that HTTP 429 pauses requests for 61 seconds.

## Game and recovery checks

Set each scenario with `/__control?scenario=NAME` before connecting. The control
route clears the recorded requests. Inspect `/__state` after the action.

| Scenario | Check in the running EBOOT |
| --- | --- |
| `resume` | Open the existing game. Play d2d4 and verify the opponent's clock starts. |
| `midgame`, `low_time` | Preview a game on move 14, open it and verify captures, recent notation and the clocks. The second scenario starts below ten seconds. |
| `draw` | Press Triangle, then Cross to accept or Square to decline. Verify the resulting score or the return to play. |
| `gone`, `returns` | Wait for the countdown. Triangle opens the claim dialog. A returning opponent closes it without a POST. |
| `promotion` | Play a7a8 and select Knight. The move ends in `n`. |
| `reconnect` | The first stream closes. The board reconnects and becomes playable again. |
| `lost_move` | Play d2d4. The server applies the move and drops the reply. Verify **one** move POST followed by a fresh game stream with d2d4 on the board. |
| `applied_400` | Play d2d4. The server applies it but returns HTTP 400. Check for one POST and a fresh stream showing d4, with no rejection message. |
| `rejected_move` | Play d2d4. The server returns HTTP 400 without applying it. Check for one POST, a fresh stream and a rejection message. Play d2d4 again manually and verify that it succeeds on a fresh connection. |
| `lost_creation` | Start an AI game. Verify **one** creation POST followed by a current-games lookup and the new game. |
| `list_error` | A failed refresh displays HTTP 503 and keeps the previous screen available. |
| `slow_test` | Run the account-free network test, then cancel with Circle. The fixture requires an absent Authorization header on this endpoint. |

For an offline check, start **Two players** and play f2f3, e7e5, g2g4, d8h4.
Verify Black wins by checkmate. Press L once and verify the move list highlights
g4, then R to show Qh4#. Use Circle to return to the result and Cross to start
again.

## PSP menus and language

- With a new memory stick and the PSP language set to Russian, check that the
  app opens in English. Repeat with an old `preferences.ini` that has no
  `russian` entry. The board and sound preferences should remain intact.
- On the home screen, switch to Russian with SELECT. Restart and check that
  Russian persists. Use **Settings → Language** to restore English.
- Switch the emulator's confirmation button to Circle. Check that Circle starts
  local play, selects a piece and confirms a move. Cross should deselect it.
  The home screen, help and confirmations should all show the swapped buttons.
- From Play, use Left for Settings, Right for Network and Right twice for Help.
  Back should return to Play. Check that the whole board stays visible across
  tabs, including after a theme change. Check both clock formats and confirm
  that the exit and language hints fit in both languages.

## Phone sign-in

Use the isolated fixture build above with an empty token and no saved login.
The test QR points to localhost and the callback listens only on 127.0.0.1.
Decode the QR from a PPSSPP screenshot on the same computer and open its
link using the local test CA. The fixture automatically approves the dummy
account, checks the redirect, scope, client ID and PKCE challenge, then
issues a single-use code. It omits the exchange form from `/__state`.

- Check the name **MapleKnight** on the PSP. Choose Cross, restart and sign in
  again. The second sign-in should reach the account without showing a QR.
  **Network → Sign out → Yes** should remove `login.token` and preserve `config.ini`.
- With a new QR, select Square after the username appears. The game should
  connect without creating a token file. Circle should discard the sign-in.
- Set `scenario=deny` or `scenario=reject_code` to test a browser cancellation
  and a rejected exchange. Neither should create a file or load an account.
- Let a code expire after three minutes. Retrying should generate a different
  code. A callback with unrelated state must leave the current QR on screen.

The fixture binds only to loopback. Account and game routes reject normal builds or personal tokens.
The release packager rejects the test-build marker. Restore the Mozilla CA bundle
and run `make clean && make -j2` before making a normal release.
