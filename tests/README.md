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

3. Run the EBOOT in PPSSPP with networking enabled. Connect, open New game and
   start a human search. The fixture pairs it and serves the game stream.
4. Control the fixture at `https://localhost:19443/__control?scenario=hold`
   to keep a seek open, `scenario=rate_limit` to return HTTP 429, or
   `scenario=match` for automatic matching. `/__state` lists requests and forms.
   `scenario=slow` delays current-game responses by 28 seconds to test the request
   budget and timing logs. With `diagnostics = 1`, verify that later short requests
   use `connects=0` and that GET/POST methods are reset correctly between requests.
   A trusted local CA must be used when accessing these URLs.
5. Verify: event stream precedes seek; a match opens automatically with the correct
   color; Circle closes the seek and reconciles current games; AI receives the
   chosen level/clock/color; Abort closes a new game; rate limits stop new requests.

The fixture binds only to loopback and rejects normal builds or personal tokens.
The release packager rejects the test-build marker. Restore the Mozilla CA bundle
and run `make clean && make -j2` before making a normal release.
