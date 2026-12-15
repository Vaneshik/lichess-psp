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

3. Run the EBOOT in PPSSPP with networking enabled. Connect, open **New game**
   on the home screen and start a human search. The fixture pairs it and serves
   the game stream. Use **START** to abort or resign.
4. Control the fixture at `https://localhost:19443/__control?scenario=hold`
   to keep a seek open, `scenario=rate_limit` to return HTTP 429, or
   `scenario=match` for automatic matching. `/__state` lists requests and forms.
   `scenario=slow` delays current-game responses by 28 seconds to test the request
   budget and timing logs. With `diagnostics = 1`, check that repeated GETs can
   use `connects=0` and POSTs use a fresh connection.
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
| `draw` | Press Triangle, then Cross to accept or Square to decline. Verify the resulting score or the return to play. |
| `gone`, `returns` | Wait for the countdown. Triangle opens the claim dialog. A returning opponent closes it without a POST. |
| `promotion` | Play a7a8 and select Knight. The move ends in `n`. |
| `reconnect` | The first stream closes. The board reconnects and becomes playable again. |
| `lost_move` | Play d2d4. The server applies the move and drops the reply. Verify **one** move POST followed by a fresh game stream with d2d4 on the board. |
| `lost_creation` | Start an AI game. Verify **one** creation POST followed by a current-games lookup and the new game. |
| `list_error` | A failed refresh displays HTTP 503 and keeps the previous screen available. |
| `slow_test` | Run the account-free network test, then cancel with Circle. The fixture requires an absent Authorization header on this endpoint. |

For an offline check, start **Pass & play** and play f2f3, e7e5, g2g4, d8h4.
Verify Black wins by checkmate. Use L/R to inspect the last move, Circle to
return to the result and Cross to start again.

The fixture binds only to loopback and rejects normal builds or personal tokens.
The release packager rejects the test-build marker. Restore the Mozilla CA bundle
and run `make clean && make -j2` before making a normal release.
