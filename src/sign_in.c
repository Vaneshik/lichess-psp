#include "app.h"
#include <arpa/inet.h>
#include <ctype.h>
#include <mbedtls/base64.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/sha256.h>
#include <pspchnnlsv.h>
#include <pspnet_apctl.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>

#define CLIENT_ID "lichess-psp"
#ifdef PSP_LICHESS_TEST_API_ORIGIN
#define AUTHORIZE PSP_LICHESS_TEST_API_ORIGIN "/oauth"
#else
#define AUTHORIZE "https://lichess.org/oauth"
#endif

static unsigned int milliseconds(void) {
    return (unsigned int)(sceKernelGetSystemTimeWide() / 1000);
}
int valid_token(const char *token) {
    if (!token[0] || strlen(token) >= sizeof(access_token) ||
        !strcmp(token, "PASTE_YOUR_TOKEN_HERE"))
        return 0;
    for (const char *p = token; *p; ++p)
        if (!isalnum((unsigned char)*p) && *p != '_')
            return 0;
    return 1;
}
void load_login(void) {
    FILE *f = fopen(SAVED_LOGIN, "rb");
    if (!f)
        return;
    char token[sizeof(access_token) + 1];
    size_t n = fread(token, 1, sizeof(token) - 1, f);
    token[n] = 0;
    if (!ferror(f) && strlen(token) == n && valid_token(token)) {
        strcpy(access_token, token);
        app.saved_login = 1;
    }
    mbedtls_platform_zeroize(token, sizeof(token));
    fclose(f);
}

static int base64url(char out[45], const unsigned char *data, size_t size) {
    size_t written;
    if (mbedtls_base64_encode((unsigned char *)out, 45, &written, data, size) != 0)
        return 0;
    for (size_t i = 0; i < written; ++i) {
        if (out[i] == '+')
            out[i] = '-';
        else if (out[i] == '/')
            out[i] = '_';
        else if (out[i] == '=')
            out[i] = 0;
    }
    out[written] = 0;
    return 1;
}
/* PSPDEV's libc seeds getentropy from time(). Use fresh, firmware-generated
 * savedata IVs instead. The verifier never goes into the QR or the callback. */
static int make_challenge(char verifier[45], char challenge[45], char state[45]) {
    unsigned char iv[96] __attribute__((aligned(16))) = {0};
    unsigned char digest[32];
    int ok = 0;
    for (size_t i = 0; i < sizeof(iv); i += 16) {
        SceSdContext2 ctx;
        if (sceSdCreateList(&ctx, 1, 1, iv + i, NULL) < 0)
            goto done;
        sceSdCleanList(&ctx);
        if (i && !memcmp(iv + i, iv + i - 16, 16))
            goto done;
    }
    if (mbedtls_sha256_ret(iv, 64, digest, 0) || !base64url(verifier, digest, 32) ||
        mbedtls_sha256_ret((unsigned char *)verifier, strlen(verifier), digest, 0) ||
        !base64url(challenge, digest, 32) || mbedtls_sha256_ret(iv + 64, 32, digest, 0) ||
        !base64url(state, digest, 16))
        goto done;
    ok = 1;
done:
    mbedtls_platform_zeroize(digest, sizeof(digest));
    mbedtls_platform_zeroize(iv, sizeof(iv));
    return ok;
}

static int listen_on_wifi(char *address, size_t capacity, char *redirect, size_t redirect_size) {
    SceNetApctlInfo info;
#ifdef PSP_LICHESS_TEST_API_ORIGIN
    strcpy(info.ip, "127.0.0.1");
#else
    if (sceNetApctlGetInfo(PSP_NET_APCTL_INFO_IP, &info) < 0)
        return -1;
#endif
    struct sockaddr_in local = {0};
    local.sin_family = AF_INET;
    local.sin_len = sizeof(local);
    if (!inet_aton(info.ip, &local.sin_addr))
        return -1;
    uint32_t ip = ntohl(local.sin_addr.s_addr);
    if ((ip >> 24) != 10 && (ip >> 20) != 0xac1 && (ip >> 16) != 0xc0a8 && ip != 0x7f000001)
        return -1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    socklen_t len = sizeof(local);
    if (fd >= FD_SETSIZE || bind(fd, (struct sockaddr *)&local, len) < 0 || listen(fd, 2) < 0 ||
        getsockname(fd, (struct sockaddr *)&local, &len) < 0 || !local.sin_port) {
        close(fd);
        return -1;
    }
    snprintf(address, capacity, "%s:%u", info.ip, (unsigned)ntohs(local.sin_port));
    snprintf(redirect, redirect_size, "http%%3A%%2F%%2F%s%%3A%u%%2Fcb", info.ip,
             (unsigned)ntohs(local.sin_port));
    return fd;
}

static int readable(int fd) {
    fd_set input;
    FD_ZERO(&input);
    FD_SET(fd, &input);
    struct timeval wait = {0, 100000};
    return select(fd + 1, &input, NULL, NULL, &wait);
}

/* Lichess returns an unreserved ASCII code and echoes our base64url state.
 * Ignore browser probes and callbacks for another sign-in. */
static int callback(char *line, const char *state, char *code, size_t capacity) {
    if (strncmp(line, "GET /cb?", 8))
        return 0;
    char *end = strchr(line + 8, ' ');
    if (!end || strncmp(end, " HTTP/1.", 8))
        return 0;
    *end = 0;
    const char *received = NULL, *value = NULL, *error = NULL;
    char *save;
    for (char *p = strtok_r(line + 8, "&", &save); p; p = strtok_r(NULL, "&", &save)) {
        if (!strncmp(p, "state=", 6)) {
            if (received)
                return 0;
            received = p + 6;
        } else if (!strncmp(p, "code=", 5)) {
            if (value)
                return 0;
            value = p + 5;
        } else if (!strncmp(p, "error=", 6))
            error = p + 6;
    }
    if (!received || strcmp(received, state))
        return 0;
    if (error && !value)
        return -1;
    if (error || !value || strlen(value) >= capacity || !valid_token(value))
        return 0;
    strcpy(code, value);
    return 1;
}
static int read_callback(int client, unsigned int until, const char *state, char *code,
                         size_t capacity) {
    char line[2048];
    size_t used = 0;
    unsigned int start = milliseconds();
    int result = 0;
    while (!request_stopped() && (int)(until - milliseconds()) > 0 &&
           milliseconds() - start < 3000 && used < sizeof(line) - 1) {
        int ready = readable(client);
        if (ready < 0)
            break;
        if (!ready)
            continue;
        int n = recv(client, line + used, sizeof(line) - 1 - used, 0);
        if (n <= 0)
            break;
        used += n;
        line[used] = 0;
        if (strchr(line, '\n')) {
            result = callback(line, state, code, capacity);
            break;
        }
    }
    mbedtls_platform_zeroize(line, sizeof(line));
    const char *msg = result > 0   ? TR("Return to your PSP and check the account name.",
                                        "Вернитесь к PSP и проверьте имя аккаунта.")
                      : result < 0 ? TR("Sign-in cancelled.", "Вход отменён.")
                                   : TR("Scan the current QR code on your PSP.",
                                        "Отсканируйте актуальный QR-код на PSP.");
    char reply[960];
    int len =
        snprintf(reply, sizeof(reply),
                 "HTTP/1.1 %s\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\n"
                 "Content-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n"
                 "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
                 "<title>Lichess PSP</title><body "
                 "style='background:#161513;color:#eee;font:18px/1.5 system-ui;"
                 "margin:15vh auto;padding:24px;max-width:28em'><h2>Lichess PSP</h2><p>%s</p>",
                 result ? "200 OK" : "400 Bad Request", msg);
    if (len > 0 && (size_t)len < sizeof(reply))
        send(client, reply, len, 0);
    return result;
}

/* The local HTTP listener receives only a short-lived PKCE code. The calling
 * worker exchanges it with Lichess over its usual verified HTTPS connection. */
const char *sign_in_form(char *form, size_t capacity) {
    char verifier[45], challenge[45], state[45], code[1024] = {0};
    char redirect[80], url[360];
    LoginPrompt prompt = {0};
    uint8_t tmp[sizeof(prompt.qr)];
    int fd = listen_on_wifi(prompt.address, sizeof(prompt.address), redirect, sizeof(redirect));
    if (fd < 0)
        return TR(
            "Use a private Wi-Fi network or sign in with a file.",
            "Для входа с телефона подключитесь к домашней сети Wi-Fi. Можно войти и через файл.");
    const char *error =
        TR("Could not prepare sign-in. Try again or use a file.",
           "Не удалось подготовить вход. Повторите попытку или войдите через файл.");
    if (!make_challenge(verifier, challenge, state))
        goto done;
    int len = snprintf(url, sizeof(url),
                       AUTHORIZE "?response_type=code&client_id=" CLIENT_ID
                                 "&redirect_uri=%s&scope=board%%3Aplay&code_challenge_method=S256&"
                                 "code_challenge=%s&state=%s",
                       redirect, challenge, state);
    if (len < 0 || (size_t)len >= sizeof(url) ||
        !qrcodegen_encodeText(url, tmp, prompt.qr, qrcodegen_Ecc_MEDIUM, 1, QR_VERSION,
                              qrcodegen_Mask_AUTO, true))
        goto done;
    prompt.until = milliseconds() + 180000;
    state_lock();
    app.login = prompt;
    state_unlock();
    error =
        TR("The QR code expired. Check that the phone can reach this PSP over Wi-Fi and try again.",
           "Время вышло. Проверьте, что телефон и PSP видят друг друга в сети Wi-Fi, и попробуйте "
           "ещё раз.");
    while (!request_stopped() && (int)(prompt.until - milliseconds()) > 0) {
        int ready = readable(fd);
        if (ready < 0) {
            error = TR("Wi-Fi connection lost. Try again.", "Связь прервалась. Попробуйте снова.");
            break;
        }
        if (!ready)
            continue;
        int client = accept(fd, NULL, NULL);
        if (client < 0)
            continue;
        int result = client < FD_SETSIZE
                         ? read_callback(client, prompt.until, state, code, sizeof(code))
                         : 0;
        close(client);
        if (!result)
            continue;
        if (result < 0) {
            error = TR("Sign-in cancelled in the browser.", "Вход отменён в браузере.");
            break;
        }
        len = snprintf(form, capacity,
                       "grant_type=authorization_code&client_id=" CLIENT_ID
                       "&code=%s&code_verifier=%s&redirect_uri=%s",
                       code, verifier, redirect);
        if (len > 0 && (size_t)len < capacity)
            error = NULL;
        break;
    }
done:
    close(fd);
    state_lock();
    memset(&app.login, 0, sizeof(app.login));
    state_unlock();
    mbedtls_platform_zeroize(verifier, sizeof(verifier));
    mbedtls_platform_zeroize(code, sizeof(code));
    return error;
}
