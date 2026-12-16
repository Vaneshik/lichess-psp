# Lichess PSP

**English** · [Русский](#русский)

An unofficial [Lichess][lichess] client for PSP. Play rapid or classical chess
over Wi-Fi, challenge the computer or share one PSP for an offline game.

| Home · Меню | Online game · Партия на Lichess |
| --- | --- |
| ![Lichess PSP](docs/screenshots/menu.png) | ![Board and clocks](docs/screenshots/game.png) |

## Install 1.0

You need custom firmware that supports PSP 6.60 homebrew.
Version 1.0 has been tested in PPSSPP. Hardware testing is still pending.

1. Sign in to GitHub, open the latest successful [build from `main`][builds]
   and download **Artifacts → lichess-psp**.
2. Open `lichess-psp-1.0.0.zip` inside the download. Merge the `PSP` folder
   into the root of your memory card without deleting the old folder.
   Check that `PSP/GAME/LICHESS/EBOOT.PBP` is in place.
3. Launch **Lichess PSP** from **Game**. English is the default.
   Press **SELECT** on the home screen to switch languages.

[Release 0.6.2][releases] supports online play with a token file only.

## Play

**Play → Two players** starts an untimed offline game. No account needed.
Leaving the game clears the position.

To **play online**, connect your PSP and phone to the same trusted Wi-Fi network.

1. Choose **Play → Sign in to Lichess** and scan the QR code within three minutes.
2. On **lichess.org**, check the PSP address and allow `board:play`.
3. Check your username on the PSP. Press **□** for this session only, or
   confirm to save the login token in plain text on the memory card.

Choose **Quick pairing** or **Play the computer**. Open **My games** to resume a game.
The clock keeps running if you open the menu or leave an online game.

## Controls

| Button | Action |
| --- | --- |
| D-pad | Switch tabs, select an item or move the cursor |
| ✕ / ○ | Confirm or go back, following your PSP settings |
| START / SELECT | Open the game menu / flip the board |
| L / R | Cycle through legal moves with hints on, or step through a finished game |

[Sign-in help, troubleshooting and build instructions](docs/guide.md) · [License](LICENSE) · [Third-party notices](NOTICE.md)

## Русский

Неофициальный клиент [Lichess][lichess] для PSP. По Wi-Fi доступны рапид,
классика и партии с компьютером. Без интернета можно играть вдвоём на одной PSP.

### Установка 1.0

Нужна кастомная прошивка с поддержкой homebrew для PSP 6.60.
Версию 1.0 проверили в PPSSPP. На реальной PSP её ещё не тестировали.

1. Войдите в GitHub, откройте последнюю успешную [сборку из `main`][builds]
   и скачайте **Artifacts → lichess-psp**.
2. Откройте вложенный архив `lichess-psp-1.0.0.zip`. Скопируйте папку `PSP`
   в корень карты памяти. При обновлении объедините папки, не удаляя старую.
   Убедитесь, что на карте есть файл `PSP/GAME/LICHESS/EBOOT.PBP`.
3. Запустите **Lichess PSP** из меню **Игра**. По умолчанию интерфейс
   на английском. Нажмите **SELECT** на главном экране, чтобы включить русский.

В [релизе 0.6.2][releases] доступна только сетевая игра со входом через файл.

### Как играть

Для игры без часов выберите **Игра → Вдвоём на PSP**. Аккаунт и Wi-Fi
не нужны. При выходе партия не сохраняется.

Чтобы **играть онлайн**, подключите PSP и телефон к одной домашней сети Wi-Fi.

1. Выберите **Игра → Войти в Lichess** и отсканируйте QR-код в течение трёх минут.
2. На **lichess.org** сверьте адрес PSP и разрешите играть от вашего имени (`board:play`).
3. Проверьте имя игрока на PSP. Нажмите **□**, чтобы войти только на этот раз,
   или подтвердите вход, чтобы сохранить токен на карте памяти в открытом виде.

Выберите **Найти соперника** или **С компьютером**. Продолжить начатую
партию можно в разделе **Мои партии**.
В онлайн-партии часы продолжают идти, даже если открыть меню или выйти из игры.

### Управление

| Кнопка | Действие |
| --- | --- |
| Крестовина | Переключать вкладки, выбирать пункты меню и двигать курсор |
| ✕ / ○ | Подтвердить или отменить. Порядок кнопок зависит от настроек PSP |
| START / SELECT | Открыть меню партии / перевернуть доску |
| L / R | Перебирать ходы при включённых подсказках или листать ходы после партии |

[Вход, решение проблем и сборка](docs/guide.md#русский) · [Лицензия](LICENSE) · [Сторонние компоненты](NOTICE.md) · [English](#lichess-psp)

[lichess]: https://lichess.org/
[releases]: https://github.com/Vaneshik/lichess-psp/releases/tag/v0.6.2
[builds]: https://github.com/Vaneshik/lichess-psp/actions/workflows/build.yml?query=branch%3Amain+is%3Asuccess
