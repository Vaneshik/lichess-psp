# Third-party notices

| Component | Source | License included |
| --- | --- | --- |
| PSPSDK | https://github.com/pspdev/pspsdk | `third-party-licenses/pspsdk/` |
| newlib | https://github.com/pspdev/newlib | `third-party-licenses/newlib/` |
| pthread-embedded | PSPDEV distribution | `third-party-licenses/pthread-embedded/` |
| curl | https://github.com/pspdev/psp-packages/tree/master/curl | `third-party-licenses/curl/` |
| mbedTLS | https://github.com/pspdev/psp-packages/tree/master/mbedtls | `third-party-licenses/mbedtls/` |
| zlib | https://zlib.net/ | `third-party-licenses/zlib/` |
| jsmn | https://github.com/zserge/jsmn | `JSMN-LICENSE` |

The library licenses were copied from the pinned PSPDEV build image used by CI.
The same image and application sources allow rebuilding and relinking the binary.
No engine, opening book, tablebase, third-party piece artwork or proprietary SDK
is included. Piece shapes are drawn by the application code.

`cacert.pem` is public trust-anchor data extracted from Mozilla's CA store by
https://curl.se/ca/cacert.pem (retrieved 2026-11-15). Its source and extraction
metadata are retained in the file header.
