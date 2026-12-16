# Lichess PSP guide

[English README](../README.md) · [Русский](#русский)

## Connection and sign-in

- Save a Wi-Fi profile in the PSP’s network settings, enable WLAN and check
  the date and time. **Network → Test connection** checks access to Lichess
  without sending an account token. The PSP Street supports offline play only.
- If the QR code times out, make sure your phone can reach the PSP. Guest
  networks often block this. Enter your password only on **lichess.org**.
  A short-lived code returns over local HTTP. The PSP exchanges it directly
  with Lichess over HTTPS using PKCE.
- **Network → Sign out** removes the saved `login.token` from the PSP.
  To revoke access, open [Lichess account security][security].

### Sign in with a file

Press **□** on the QR screen for instructions. Create a [personal token][token]
with only `board:play`. In `PSP/GAME/LICHESS`, copy `config.example.ini` to
`config.ini`, paste the token after `token =` and restart the app.

Keep `config.ini` and `login.token` private. A saved phone login takes priority.
Signing out leaves `config.ini` untouched. Remove its token manually
to stop using it.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| TLS error | Check the PSP clock and the [CA bundle][ca] in `cacert.pem`. |
| HTTP 401 or 403 | Check the token, `board:play` permission and game compatibility. |
| HTTP 429 | Wait for the countdown before trying again. |

The connection test enables logs for the current session. Set `diagnostics = 1`
in `config.ini` to log from startup. Check `request-timing.log` for delays and
`tls-verify.log` for certificate errors. The previous session’s network,
timing and certificate logs are kept as `*.old.log`.

## Build and test

Install [PSPDEV][pspdev] to build from the source ZIP. Run these commands
from the project root on Linux or macOS with a C compiler and Python 3.

```sh
make test
make -j2
python3 tools/package.py
```

The install and source ZIPs appear in `dist/`. The [build workflow][ci] pins
the PSPDEV Docker image. See the [PPSSPP test guide][tests] to try online
features with a local server.

## Русский

[К описанию](../README.md#русский) · [English](#lichess-psp-guide)

### Подключение и вход

- Сохраните подключение в сетевых настройках PSP, включите WLAN и проверьте
  дату и время. Для проверки доступа к Lichess без отправки токена выберите
  **Сеть → Проверить сеть**. На PSP Street можно играть только без интернета.
- Если время действия QR-кода истекло, проверьте, что телефон видит PSP
  в сети. В гостевых сетях устройства часто изолированы. Вводите пароль
  только на **lichess.org**. Телефон передаёт одноразовый код на PSP по HTTP
  внутри вашей сети. Затем PSP получает токен от Lichess по HTTPS с помощью PKCE.
- **Сеть → Выйти из аккаунта** удаляет с PSP файл `login.token`.
  Отозвать доступ можно в [настройках безопасности Lichess][security].

### Вход через файл

Нажмите **□** на экране с QR-кодом, чтобы открыть инструкцию. Создайте
[личный токен][token] только с правом `board:play`. В папке `PSP/GAME/LICHESS`
скопируйте `config.example.ini` в `config.ini`, вставьте токен после
`token =` и перезапустите игру.

Не передавайте другим `config.ini` и `login.token`. PSP сначала использует токен,
сохранённый при входе с телефона. Выход из аккаунта не меняет `config.ini`.
Чтобы отключить вход через файл, удалите из него токен вручную.

### Если что-то пошло не так

| Ошибка | Что сделать |
| --- | --- |
| TLS | Проверьте часы PSP и [набор сертификатов][ca] в `cacert.pem`. |
| HTTP 401 или 403 | Проверьте токен, право `board:play` и совместимость партии. |
| HTTP 429 | Дождитесь окончания отсчёта и повторите попытку. |

Проверка сети включает запись журналов до выхода из игры. Чтобы вести запись
с запуска, укажите `diagnostics = 1` в `config.ini`. В `request-timing.log`
видны задержки, а в `tls-verify.log` — ошибки проверки сертификатов.
Журналы сети, задержек и сертификатов за прошлый сеанс хранятся в `*.old.log`.

### Сборка и тесты

Установите [PSPDEV][pspdev] и распакуйте архив с исходниками. На Linux или macOS
с компилятором C и Python 3 выполните в корне проекта следующие команды.

```sh
make test
make -j2
python3 tools/package.py
```

В `dist/` появятся архивы для установки и сборки. Версия Docker-образа PSPDEV
закреплена в [настройках сборки][ci]. В [инструкции для PPSSPP][tests] описано,
как проверить сетевую игру на локальном сервере.

[security]: https://lichess.org/account/security
[token]: https://lichess.org/account/oauth/token
[ca]: https://curl.se/docs/caextract.html
[pspdev]: https://pspdev.github.io/
[ci]: https://github.com/Vaneshik/lichess-psp/blob/main/.github/workflows/build.yml
[tests]: https://github.com/Vaneshik/lichess-psp/blob/main/tests/README.md
