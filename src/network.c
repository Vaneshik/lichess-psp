#include "app.h"
#include "version.h"
#include <ctype.h>
#include <curl/curl.h>
#include <errno.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <pspnet.h>
#include <pspnet_apctl.h>
#include <pspnet_inet.h>
#include <pspnet_resolver.h>
#include <psprtc.h>
#include <pspsdk.h>
#include <psputility.h>
#include <psputility_netparam.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

AppState app;
volatile int running = 1;
char access_token[1024];
int wifi_profile = 1;
int diagnostics;
static SceUID mutex;
static Command queued;
static struct curl_slist *headers;
static unsigned int cooldown, retry_at, pending_at;
static int network_initialized, move_ply, retry_delay = 2;
/* A move got HTTP 400. The next gameFull decides whether it was applied. */
static int pending_rejected;
static int common_loaded, inet_loaded;
static CURL *stream;
static CURL *request_session;
static CURL *active_request;
static volatile int cancelled;
static int deadline_reached;
static unsigned int request_started_at;
static CURLM *multi;
static int want_stream;
static char game_id[16];
static char stream_line[32768];
static size_t stream_used;
static long stream_http;
static unsigned int game_activity;
static unsigned int game_started;
static uint32_t last_verify_flags;
extern time_t __real_time(time_t *out); /* Diagnostic-only access to the unwrapped libc clock. */

static unsigned int now(void) {
    return (unsigned int)(sceKernelGetSystemTimeWide() / 1000);
}
/* Millisecond deadlines keep working across the 32-bit wrap. */
static int due(unsigned int deadline) {
    return !deadline || (int)(now() - deadline) >= 0;
}
void state_lock(void) {
    sceKernelWaitSema(mutex, 1, NULL);
}
void state_unlock(void) {
    sceKernelSignalSema(mutex, 1);
}
static void message(const char *s) {
    state_lock();
    snprintf(app.message, sizeof(app.message), "%s", s);
    state_unlock();
}
static void network_failed(const char *s) {
    state_lock();
    app.network_failed = 1;
    app.busy = 0;
    app.request_cancelable = 0;
    snprintf(app.message, sizeof(app.message), "%s", s);
    state_unlock();
}
static void request_phase(const char *phase) {
    if (cancelled)
        return;
    state_lock();
    if (app.request_active)
        snprintf(app.request_phase, sizeof(app.request_phase), "%s", phase);
    state_unlock();
}
void cancel_request(void) {
    state_lock();
    if (app.request_cancelable) {
        cancelled = 1;
        snprintf(app.request_phase, sizeof(app.request_phase), "%s", TR("Stopping", "Отмена"));
    }
    state_unlock();
}
int request_stopped(void) {
    return !running || cancelled;
}
static void net_log(const char *stage, int code) {
    if (!diagnostics)
        return;
    FILE *file = fopen("net-init.log", "ab");
    if (!file)
        return;
    fprintf(file, "%10u %-24s 0x%08X free=%lu max=%lu\n", now(), stage, (unsigned int)code,
            (unsigned long)sceKernelTotalFreeMemSize(), (unsigned long)sceKernelMaxFreeMemSize());
    fclose(file);
}
static int net_check(const char *stage, int code) {
    net_log(stage, code);
    if (code >= 0)
        return 1;
    char error[96];
    snprintf(error, sizeof(error), "%s: 0x%08X / free %lu KB. See net-init.log", stage,
             (unsigned int)code, (unsigned long)sceKernelTotalFreeMemSize() / 1024);
    message(error);
    return 0;
}
static int initialize_network(void) {
    if (network_initialized)
        return 1;
    if (!common_loaded) {
        int r = sceUtilityLoadModule(PSP_MODULE_NET_COMMON);
        if ((unsigned int)r != (unsigned int)SCE_ERROR_MODULE_ALREADY_LOADED &&
            !net_check("module NET_COMMON", r))
            return 0;
        common_loaded = 1;
    }
    if (!inet_loaded) {
        int r = sceUtilityLoadModule(PSP_MODULE_NET_INET);
        if ((unsigned int)r != (unsigned int)SCE_ERROR_MODULE_ALREADY_LOADED &&
            !net_check("module NET_INET", r))
            return 0;
        inet_loaded = 1;
    }
    if (!net_check("sceNetInit", sceNetInit(256 * 1024, 0x20, 4096, 0x20, 4096)))
        return 0;
    if (!net_check("sceNetInetInit", sceNetInetInit())) {
        sceNetTerm();
        return 0;
    }
    if (!net_check("sceNetResolverInit", sceNetResolverInit())) {
        sceNetInetTerm();
        sceNetTerm();
        return 0;
    }
    if (!net_check("sceNetApctlInit", sceNetApctlInit(8192, 0x42))) {
        sceNetResolverTerm();
        sceNetInetTerm();
        sceNetTerm();
        return 0;
    }
    network_initialized = 1;
    return 1;
}
static int select_wifi_profile(void) {
    int requested = wifi_profile;
    char stage[32];
    snprintf(stage, sizeof(stage), "check Wi-Fi profile %d", requested);
    int result = sceUtilityCheckNetParam(requested);
    net_log(stage, result);
    if (result == 0)
        return 1;
    /* Saved profile IDs can contain holes after users delete connections. */
    for (int id = 1; id <= 100 && running; ++id) {
        if (id == requested)
            continue;
        result = sceUtilityCheckNetParam(id);
        if (result == 0) {
            wifi_profile = id;
            snprintf(stage, sizeof(stage), "using Wi-Fi profile %d", id);
            net_log(stage, 0);
            return 1;
        }
    }
    net_log("no saved Wi-Fi profiles", (int)PSP_NETPARAM_ERROR_BAD_NETCONF);
    message(TR("No saved Wi-Fi profile. Create one in PSP Network Settings first.",
               "Создайте подключение Wi-Fi в сетевых настройках PSP."));
    return 0;
}
int submit(int type, int index, const char *move) {
    int ok = 0;
    state_lock();
    if (!app.network_failed && !app.busy && !app.pending && queued.type == CMD_NONE &&
        app.searching == (type == CMD_CANCEL_SEARCH)) {
        queued.type = type;
        queued.index = index;
        queued.move[0] = 0;
        if (move)
            snprintf(queued.move, sizeof(queued.move), "%s", move);
        app.busy = 1;
        app.request_cancelable = type == CMD_CONNECT || type == CMD_LIST || type == CMD_DIAGNOSTIC;
        ok = 1;
        if (type == CMD_LIST || type == CMD_CONNECT)
            app.listed = 0;
    }
    state_unlock();
    return ok;
}
int submit_game(const GameOptions *options) {
    char form[192];
    if (!game_form(options, form, sizeof(form)))
        return 0;
    int ok = 0;
    state_lock();
    if (!app.network_failed && !app.busy && !app.pending && !app.searching &&
        queued.type == CMD_NONE) {
        memset(&queued, 0, sizeof(queued));
        queued.type = CMD_NEW_GAME;
        queued.options = *options;
        app.busy = 1;
        ok = 1;
    }
    state_unlock();
    return ok;
}

typedef struct {
    char text[32768];
    size_t used;
} Response;
static size_t receive(char *ptr, size_t size, size_t nmemb, void *opaque) {
    Response *r = opaque;
    size_t n = size * nmemb;
    if (n && active_request)
        request_phase(TR("Receiving", "Получение данных"));
    if (n >= sizeof(r->text) - r->used)
        return 0;
    memcpy(r->text + r->used, ptr, n);
    r->used += n;
    r->text[r->used] = 0;
    return n;
}
static int progress(void *opaque, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d) {
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    if (opaque == active_request && active_request) {
        if (cancelled)
            return 1;
        if (now() - request_started_at >= 61000) {
            deadline_reached = 1;
            return 1;
        }
        double connected = 0;
        curl_easy_getinfo((CURL *)opaque, CURLINFO_APPCONNECT_TIME, &connected);
        if (connected > 0) {
            state_lock();
            int awaiting = strcmp(app.request_phase, TR("Receiving", "Получение данных")) != 0;
            state_unlock();
            if (awaiting)
                request_phase(TR("Waiting for response", "Ожидание ответа"));
        }
    }
    return !running;
}
static int debug_text(CURL *curl, curl_infotype type, char *data, size_t size, void *opaque) {
    if (type == CURLINFO_TEXT && curl == active_request) {
        char line[192];
        size_t n = size < sizeof(line) - 1 ? size : sizeof(line) - 1;
        memcpy(line, data, n);
        line[n] = 0;
        if (strstr(line, "Trying "))
            request_phase(TR("TCP connect", "Подключение TCP"));
        else if (strstr(line, "Connected to "))
            request_phase(TR("TLS handshake", "Подключение TLS"));
        else if (strstr(line, "SSL connected") || strstr(line, "Re-using existing"))
            request_phase(TR("Waiting for response", "Ожидание ответа"));
    }
    /* Never record headers (Authorization), request bodies, or response bodies. */
    if (type == CURLINFO_TEXT && opaque) {
        fwrite(data, 1, size, (FILE *)opaque);
        fflush((FILE *)opaque);
    }
    return 0;
}
static int verify_trace(void *opaque, mbedtls_x509_crt *cert, int depth, uint32_t *flags) {
    if (opaque && opaque == active_request)
        request_phase(TR("Certificates", "Сертификаты"));
    last_verify_flags |= *flags;
    FILE *log = diagnostics ? fopen("tls-verify.log", "ab") : NULL;
    if (log) {
        char subject[256], issuer[256], reason[768];
        mbedtls_x509_dn_gets(subject, sizeof(subject), &cert->subject);
        mbedtls_x509_dn_gets(issuer, sizeof(issuer), &cert->issuer);
        fprintf(log, "certificate depth=%d flags=0x%08lX\nsubject: %s\nissuer: %s\n", depth,
                (unsigned long)*flags, subject, issuer);
        fprintf(log,
                "valid UTC: %04d-%02d-%02d %02d:%02d:%02d through %04d-%02d-%02d %02d:%02d:%02d\n",
                cert->valid_from.year, cert->valid_from.mon, cert->valid_from.day,
                cert->valid_from.hour, cert->valid_from.min, cert->valid_from.sec,
                cert->valid_to.year, cert->valid_to.mon, cert->valid_to.day, cert->valid_to.hour,
                cert->valid_to.min, cert->valid_to.sec);
        if (*flags && mbedtls_x509_crt_verify_info(reason, sizeof(reason), "  ", *flags) >= 0)
            fputs(reason, log);
        fclose(log);
    }
    /* Observe only. Preserve every verification flag and curl's strict checks. */
    return 0;
}
static CURLcode trace_tls_context(CURL *curl, void *context, void *opaque) {
    (void)opaque;
    if (curl == active_request)
        request_phase(TR("TLS handshake", "Подключение TLS"));
    last_verify_flags = 0;
    FILE *log = diagnostics ? fopen("tls-verify.log", "ab") : NULL;
    if (log) {
        ScePspDateTime utc = {0}, local = {0};
        int rtc_status = sceRtcGetCurrentClock(&utc, 0);
        int local_status = sceRtcGetCurrentClockLocalTime(&local);
        time_t value = time(NULL), original = __real_time(NULL);
        struct tm clock;
        fprintf(log, "\nTLS start; PSP RTC status=0x%08X UTC=%04d-%02d-%02d %02d:%02d:%02d\n",
                (unsigned int)rtc_status, utc.year, utc.month, utc.day, utc.hour, utc.minute,
                utc.second);
        fprintf(log, "PSP local status=0x%08X date=%04d-%02d-%02d %02d:%02d:%02d\n",
                (unsigned int)local_status, local.year, local.month, local.day, local.hour,
                local.minute, local.second);
        fprintf(log, "original libc epoch=%lld\n", (long long)original);
        if (gmtime_r(&original, &clock))
            fprintf(log, "original libc UTC=%04d-%02d-%02d %02d:%02d:%02d\n", clock.tm_year + 1900,
                    clock.tm_mon + 1, clock.tm_mday, clock.tm_hour, clock.tm_min, clock.tm_sec);
        fprintf(log, "TLS clock source=PSP RTC; epoch=%lld\n", (long long)value);
        if (gmtime_r(&value, &clock))
            fprintf(log, "TLS UTC=%04d-%02d-%02d %02d:%02d:%02d\n", clock.tm_year + 1900,
                    clock.tm_mon + 1, clock.tm_mday, clock.tm_hour, clock.tm_min, clock.tm_sec);
        fclose(log);
    }
    mbedtls_ssl_conf_verify((mbedtls_ssl_config *)context, verify_trace, curl);
    return CURLE_OK;
}
static void configure_handle(CURL *curl, const char *path) {
    char url[256];
#ifdef PSP_LICHESS_TEST_API_ORIGIN
    snprintf(url, sizeof(url), "%s%s", PSP_LICHESS_TEST_API_ORIGIN, path);
#else
    snprintf(url, sizeof(url), "https://lichess.org%s", path);
#endif
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, APP_USER_AGENT);
    curl_easy_setopt(curl, CURLOPT_CAINFO, "cacert.pem");
    /* PSPDEV's curl has a Unix default CA directory, absent on the PSP. */
    curl_easy_setopt(curl, CURLOPT_CAPATH, NULL);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_SSL_CTX_FUNCTION, trace_tls_context);
    curl_easy_setopt(curl, CURLOPT_SSLVERSION, CURL_SSLVERSION_TLSv1_2);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(curl, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, curl);
}
static CURL *base_handle(const char *path) {
    CURL *curl = curl_easy_init();
    if (curl)
        configure_handle(curl, path);
    return curl;
}
static double elapsed(double end, double start) {
    return end > start ? end - start : 0;
}
static void trace_transfer(CURL *curl, const char *operation, CURLcode result,
                           unsigned int started) {
    if (!diagnostics)
        return;
    double dns = 0, tcp = 0, tls = 0, first = 0, total = 0;
    long status = 0, connections = 0, system_error = 0;
    curl_easy_getinfo(curl, CURLINFO_NAMELOOKUP_TIME, &dns);
    curl_easy_getinfo(curl, CURLINFO_CONNECT_TIME, &tcp);
    curl_easy_getinfo(curl, CURLINFO_APPCONNECT_TIME, &tls);
    curl_easy_getinfo(curl, CURLINFO_STARTTRANSFER_TIME, &first);
    curl_easy_getinfo(curl, CURLINFO_TOTAL_TIME, &total);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_getinfo(curl, CURLINFO_NUM_CONNECTS, &connections);
    curl_easy_getinfo(curl, CURLINFO_OS_ERRNO, &system_error);
    FILE *file = fopen("request-timing.log", "ab");
    if (file) {
        fprintf(file,
                "%u %s curl=%d http=%ld connects=%ld errno=%ld dns=%.3f tcp=%.3f tls=%.3f "
                "wait=%.3f total=%.3f wall=%.3f\n",
                now(), operation, (int)result, status, connections, system_error, dns,
                elapsed(tcp, dns), elapsed(tls, tcp), elapsed(first, tls), total,
                (now() - started) / 1000.0);
        fclose(file);
    }
}
static void timing_note(const char *note) {
    if (!diagnostics)
        return;
    FILE *file = fopen("request-timing.log", "ab");
    if (file) {
        fprintf(file, "%u note %s\n", now(), note);
        fclose(file);
    }
}
static void rate_limited(void) {
    cooldown = now() + 61000;
    state_lock();
    app.cooldown_until = cooldown;
    state_unlock();
    message(
        TR("Lichess is limiting requests. Please wait.", "Lichess временно ограничил запросы."));
}
static void curl_error(CURLcode code) {
    char text[192];
    if (code == CURLE_PEER_FAILED_VERIFICATION) {
        if (last_verify_flags & MBEDTLS_X509_BADCERT_FUTURE)
            strcpy(text, TR("TLS: certificate not valid yet. Check PSP date/time.",
                            "Сертификат ещё не действует. Проверьте дату и время на PSP."));
        else if (last_verify_flags & MBEDTLS_X509_BADCERT_EXPIRED)
            strcpy(text, TR("TLS: certificate expired. Check PSP date/time.",
                            "Срок действия сертификата истёк. Проверьте дату на PSP."));
        else if (last_verify_flags & MBEDTLS_X509_BADCERT_CN_MISMATCH)
            strcpy(text, TR("TLS: certificate hostname mismatch. See tls-verify.log",
                            "Имя сайта в сертификате не совпадает. См. tls-verify.log"));
        else if (last_verify_flags & MBEDTLS_X509_BADCERT_NOT_TRUSTED)
            strcpy(text, TR("TLS: issuer not trusted. See tls-verify.log",
                            "Неизвестный издатель сертификата. См. tls-verify.log"));
        else
            snprintf(text, sizeof(text),
                     TR("TLS verification 0x%08lX. See tls-verify.log",
                        "Ошибка TLS 0x%08lX. См. tls-verify.log"),
                     (unsigned long)last_verify_flags);
    } else if (code == CURLE_SSL_CACERT_BADFILE)
        strcpy(text, TR("Missing/invalid cacert.pem", "Не удалось прочитать cacert.pem."));
    else
        snprintf(text, sizeof(text), "HTTPS: %.75s", curl_easy_strerror(code));
    message(text);
}
static size_t request_header(char *data, size_t size, size_t count, void *opaque) {
    (void)data;
    if (opaque == active_request)
        request_phase(TR("Receiving", "Получение данных"));
    return size * count;
}
/* PSPDEV's curl can replay an unanswered POST on a new socket. With a single
 * cached connection, reject that socket once any request bytes went out.
 * A stale socket detected before the send can still be replaced. */
static int move_socket(void *opaque, curl_socket_t fd, curlsocktype purpose) {
    (void)fd;
    (void)purpose;
    long sent = 0;
    if (curl_easy_getinfo((CURL *)opaque, CURLINFO_REQUEST_SIZE, &sent) != CURLE_OK || sent) {
        timing_note("move replay blocked; reconciling from game stream");
        return CURL_SOCKOPT_ERROR;
    }
    return CURL_SOCKOPT_OK;
}
static void post_form(CURL *curl, const char *form) {
    /* Creation, sign-in and non-move actions always start on fresh sockets. */
    curl_easy_setopt(curl, CURLOPT_FRESH_CONNECT, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, form);
}
static int request(const char *path, const char *post, Response *response) {
    memset(response, 0, sizeof(*response));
    if (cancelled)
        return 0;
    if (!due(cooldown)) {
        message(TR("Rate limit. Please wait.", "Lichess временно ограничил запросы."));
        return 0;
    }
    if (!request_session)
        request_session = curl_easy_init();
    CURL *curl = request_session;
    if (!curl) {
        message(TR("Cannot allocate HTTPS session", "Недостаточно памяти для подключения."));
        return 0;
    }
    /* Reset options, but retain the verified connection, DNS and TLS session cache. */
    curl_easy_reset(curl);
    configure_handle(curl, path);
    curl_easy_setopt(curl, CURLOPT_MAXCONNECTS, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
    char detail[CURL_ERROR_SIZE] = {0};
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, detail);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, response);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, request_header);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, curl);
    FILE *log = NULL;
    int network_test = !strcmp(path, "/api/version"), token_exchange = !strcmp(path, "/api/token");
    if (network_test || token_exchange)
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, NULL);
    if (network_test) {
        message(TR("Testing HTTPS to lichess.org...", "Проверяем соединение с lichess.org…"));
        log = diagnostics ? fopen("network.log", "wb") : NULL;
        if (log) {
            curl_easy_setopt(curl, CURLOPT_VERBOSE, 1L);
            curl_easy_setopt(curl, CURLOPT_DEBUGFUNCTION, debug_text);
            curl_easy_setopt(curl, CURLOPT_DEBUGDATA, log);
        }
    }
    int board_command = !strncmp(path, "/api/board/game/", 16);
    if (post && board_command && strstr(path, "/move/")) {
        curl_easy_setopt(curl, CURLOPT_SOCKOPTFUNCTION, move_socket);
        curl_easy_setopt(curl, CURLOPT_SOCKOPTDATA, curl);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, post);
    } else if (post)
        post_form(curl, post);
    unsigned int started = now();
    request_started_at = started;
    deadline_reached = 0;
    active_request = curl;
    state_lock();
    app.request_active = 1;
    app.request_started = started;
    snprintf(app.request_phase, sizeof(app.request_phase), "%s",
             TR("DNS / connect", "Подключение"));
    state_unlock();
    if (diagnostics) {
        FILE *begin = fopen("request-timing.log", "ab");
        if (begin) {
            fprintf(begin, "%u begin %s\n", started, network_test ? "network-test" : "API request");
            fclose(begin);
        }
    }
    CURLcode result = curl_easy_perform(curl);
    active_request = NULL;
    state_lock();
    app.request_active = 0;
    state_unlock();
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    trace_transfer(curl, board_command ? "board-command" : path, result, started);
    if (result == CURLE_PEER_FAILED_VERIFICATION) {
        FILE *verify_log = diagnostics ? fopen("tls-verify.log", "ab") : NULL;
        if (verify_log) {
            fprintf(verify_log, "curl=%d flags=0x%08lX detail=%s\n", (int)result,
                    (unsigned long)last_verify_flags, detail);
            fclose(verify_log);
        }
    }
    /* Clear callback and stack-buffer pointers before leaving this function.
     * curl_easy_reset preserves reusable connections and the session cache. */
    curl_easy_reset(curl);
    if (log)
        fclose(log);
    if (status == 429) {
        rate_limited();
        return 0;
    }
    if (result != CURLE_OK) {
        if (cancelled)
            return 0;
        if (deadline_reached) {
            message(TR("HTTPS deadline reached. See request-timing.log",
                       "Lichess не ответил вовремя. См. request-timing.log"));
            return 0;
        }
        if (result == CURLE_SSL_CACERT_BADFILE) {
            FILE *file = fopen("cacert.pem", "rb");
            if (!file)
                message(TR("Cannot open cacert.pem beside EBOOT",
                           "Скопируйте cacert.pem в папку с EBOOT.PBP."));
            else {
                fclose(file);
                message(detail[0] ? detail
                                  : TR("Cannot parse CA certificates",
                                       "Не удалось прочитать сертификаты."));
            }
        } else
            curl_error(result);
        return 0;
    }
    if (status < 200 || status >= 300) {
        if (token_exchange) {
            message(TR("Lichess could not complete sign-in. Scan a new code.",
                       "Не удалось завершить вход. Отсканируйте новый QR-код."));
            return -(int)status;
        }
        char error[80] = "", text[192];
        json_error(response->text, error, sizeof(error));
        if (status == 401)
            strcpy(text, TR("HTTP 401: Check your token in config.ini and restart the app.",
                            "HTTP 401. Проверьте токен в config.ini и перезапустите приложение."));
        else if (status == 403)
            strcpy(text, TR("HTTP 403: Check board:play access and game compatibility.",
                            "HTTP 403. Проверьте право board:play и доступность партии."));
        else
            snprintf(text, sizeof(text), "HTTP %ld: %.70s", status,
                     error[0] ? error : TR("request rejected", "запрос отклонён"));
        message(text);
        return -(int)status;
    }
    return 1;
}
static int connect_wifi(void) {
    static int connected_profile;
    message(TR("Connecting to saved Wi-Fi profile...", "Подключаемся к Wi-Fi…"));
    if (cancelled || !initialize_network())
        return 0;
    int state = 0;
    if (!net_check("sceNetApctlGetState", sceNetApctlGetState(&state)))
        return 0;
    if (state == 4 && (!connected_profile || connected_profile == wifi_profile))
        return 1;
    if (!select_wifi_profile())
        return 0;
    char connecting[128];
    snprintf(
        connecting, sizeof(connecting),
        TR("Connecting to saved Wi-Fi profile %d...", "Подключаемся к Wi-Fi через профиль %d…"),
        wifi_profile);
    message(connecting);
    if (state != 0) {
        sceNetApctlDisconnect();
        unsigned int disconnect_at = now();
        while (running && !cancelled && state != 0 && now() - disconnect_at < 3000) {
            sceKernelDelayThread(50000);
            sceNetApctlGetState(&state);
        }
    }
    if (cancelled || !net_check("sceNetApctlConnect", sceNetApctlConnect(wifi_profile)))
        return 0;
    unsigned int started = now();
    while (running && !cancelled && now() - started < 30000) {
        if (sceNetApctlGetState(&state) < 0)
            break;
        if (state == 4) {
            connected_profile = wifi_profile;
            return 1;
        }
        sceKernelDelayThread(100000);
    }
    sceNetApctlDisconnect();
    message(TR("Wi-Fi failed. Check WLAN switch/profile.",
               "Проверьте переключатель WLAN и профиль Wi-Fi."));
    return 0;
}
static size_t stream_header(char *ptr, size_t size, size_t nmemb, void *opaque) {
    (void)opaque;
    size_t n = size * nmemb;
    if (n > 12 && !strncmp(ptr, "HTTP/", 5)) {
        char *space = memchr(ptr, ' ', n);
        if (space)
            stream_http = strtol(space + 1, NULL, 10);
    }
    return n;
}
static size_t stream_receive(char *ptr, size_t size, size_t nmemb, void *opaque) {
    (void)opaque;
    size_t n = size * nmemb;
    if (n)
        game_activity = now();
    if (stream_http != 200)
        return n;
    for (size_t i = 0; i < n; ++i) {
        if (ptr[i] == '\n') {
            if (stream_used) {
                stream_line[stream_used] = 0;
                state_lock();
                int result = position_event(&app.pos, stream_line, stream_used);
                if (result == PRESENCE_UPDATED) {
                    app.presence_at = now();
                    ++app.revision;
                } else if (result == GAME_UPDATED) {
                    ++app.revision;
                    app.clock_at = now();
                    app.live = 1;
                    char event_type[16];
                    json_string(stream_line, "type", event_type, sizeof(event_type));
                    if (!app.pending || app.pos.ended || !strcmp(event_type, "gameFull") ||
                        (app.pending == CMD_MOVE && app.pos.ply > move_ply) ||
                        (app.pending == CMD_DRAW && app.pos.draw_offer == app.current.color) ||
                        (app.pending == CMD_DECLINE && !app.pos.draw_offer)) {
                        if (app.pending == CMD_MOVE && app.pos.ply <= move_ply && !app.pos.ended)
                            strcpy(app.message,
                                   pending_rejected
                                       ? TR("Lichess rejected the move.", "Lichess отклонил ход.")
                                       : TR("Move not confirmed. Check the board.",
                                            "Ход не подтверждён. Проверьте доску."));
                        else
                            app.message[0] = 0;
                        app.pending = 0;
                        pending_rejected = 0;
                    }
                    retry_delay = 2;
                } else if (result < 0) {
                    app.pos.valid = 0;
                    app.live = 0;
                    app.pending = 0;
                    want_stream = 0;
                    snprintf(app.message, sizeof(app.message), "%s",
                             result == -2
                                 ? TR("Only standard chess is supported",
                                      "Доступны только обычные шахматы.")
                                 : TR("Invalid game state. Refresh games.",
                                      "Не удалось прочитать позицию. Обновите список партий."));
                }
                state_unlock();
            }
            stream_used = 0;
        } else if (ptr[i] != '\r') {
            if (stream_used + 1 >= sizeof(stream_line)) {
                message(TR("Game data too large", "Слишком много данных о партии."));
                want_stream = 0;
                state_lock();
                app.pending = 0;
                app.pos.valid = 0;
                state_unlock();
                return 0;
            }
            stream_line[stream_used++] = ptr[i];
        }
    }
    return n;
}
static void close_stream(void) {
    if (stream) {
        curl_multi_remove_handle(multi, stream);
        curl_easy_cleanup(stream);
        stream = NULL;
        state_lock();
        app.live = 0;
        state_unlock();
    }
    stream_used = 0;
}
static void open_stream(void) {
    char path[128];
    snprintf(path, sizeof(path), "/api/board/game/stream/%s", game_id);
    stream = base_handle(path);
    if (!stream) {
        message(TR("Cannot allocate game stream", "Недостаточно памяти для загрузки партии."));
        want_stream = 0;
        return;
    }
    stream_used = 0;
    stream_http = 0;
    curl_easy_setopt(stream, CURLOPT_WRITEFUNCTION, stream_receive);
    curl_easy_setopt(stream, CURLOPT_HEADERFUNCTION, stream_header);
    game_activity = now();
    game_started = game_activity;
    if (curl_multi_add_handle(multi, stream) != CURLM_OK) {
        close_stream();
        message(TR("Cannot start game stream", "Не удалось подключиться к партии."));
        want_stream = 0;
        return;
    }
    message(TR("Synchronizing game...", "Сверяем позицию с Lichess…"));
}
static void choose_game(const Game *g) {
    close_stream();
    snprintf(game_id, sizeof(game_id), "%s", g->id);
    state_lock();
    app.current = *g;
    memset(&app.pos, 0, sizeof(app.pos));
    app.pending = 0;
    strcpy(app.message, TR("Opening game...", "Открываем партию…"));
    ++app.revision;
    state_unlock();
    want_stream = 1;
    retry_at = 0;
    retry_delay = 2;
}
static int list_games(Response *r) {
    if (!connect_wifi())
        return -1;
    message(TR("Checking current games...", "Проверяем список партий…"));
    if (request("/api/account/playing?nb=8", NULL, r) != 1)
        return -1;
    Game games[8];
    int count = parse_games(r->text, games, 8);
    if (count < 0) {
        message(TR("Invalid games response", "Не удалось прочитать список партий."));
        return -1;
    }
    state_lock();
    memcpy(app.games, games, (size_t)count * sizeof(Game));
    app.game_count = count;
    app.listed = 1;
    app.message[0] = 0;
    state_unlock();
    return count;
}
typedef struct {
    long status;
    char line[4096], error[256];
    size_t used, error_used;
    unsigned int activity, started;
} LobbyChannel;

static CURL *events, *seek;
static LobbyChannel event_channel, seek_channel;
static char seek_form[192];
static int seeking, match_ready, seek_finished;
static unsigned int match_deadline;
static Game matched_game;

static void remove_handle(CURL **handle) {
    if (*handle) {
        curl_multi_remove_handle(multi, *handle);
        curl_easy_cleanup(*handle);
        *handle = NULL;
    }
}

static void stop_search(void) {
    remove_handle(&seek);
    remove_handle(&events);
    seeking = 0;
    seek_finished = 0;
}

static size_t lobby_header(char *ptr, size_t size, size_t count, void *opaque) {
    LobbyChannel *channel = opaque;
    size_t n = size * count;
    if (n > 12 && !strncmp(ptr, "HTTP/", 5)) {
        char *space = memchr(ptr, ' ', n);
        if (space)
            channel->status = strtol(space + 1, NULL, 10);
    }
    channel->activity = now();
    return n;
}

static size_t lobby_receive(char *ptr, size_t size, size_t count, void *opaque) {
    LobbyChannel *channel = opaque;
    size_t n = size * count;
    if (n)
        channel->activity = now();
    if (channel->status != 200) {
        size_t room = sizeof(channel->error) - channel->error_used - 1;
        size_t copy = n < room ? n : room;
        memcpy(channel->error + channel->error_used, ptr, copy);
        channel->error_used += copy;
        channel->error[channel->error_used] = 0;
        return n;
    }
    if (channel != &event_channel)
        return n; /* Seek heartbeat has no game data. */
    for (size_t i = 0; i < n; ++i) {
        if (ptr[i] == '\n') {
            channel->line[channel->used] = 0;
            Game game;
            if (channel->used && seeking && parse_game_start(channel->line, &game) == 1) {
                matched_game = game;
                match_ready = 1;
            }
            channel->used = 0;
        } else if (ptr[i] != '\r') {
            if (channel->used + 1 >= sizeof(channel->line))
                return 0;
            channel->line[channel->used++] = ptr[i];
        }
    }
    return n;
}

static CURL *lobby_handle(const char *path, LobbyChannel *channel) {
    memset(channel, 0, sizeof(*channel));
    channel->activity = now();
    channel->started = channel->activity;
    CURL *handle = base_handle(path);
    if (!handle)
        return NULL;
    curl_easy_setopt(handle, CURLOPT_HEADERFUNCTION, lobby_header);
    curl_easy_setopt(handle, CURLOPT_HEADERDATA, channel);
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, lobby_receive);
    curl_easy_setopt(handle, CURLOPT_WRITEDATA, channel);
    return handle;
}

static void lobby_error(long status, CURLcode result, const LobbyChannel *channel) {
    if (status == 429) {
        rate_limited();
        return;
    }
    if (result != CURLE_OK) {
        curl_error(result);
        return;
    }
    char error[72] = "", text[192];
    json_error(channel->error, error, sizeof(error));
    snprintf(text, sizeof(text), TR("Search HTTP %ld: %.65s", "Поиск. HTTP %ld: %.65s"), status,
             error[0] ? error : TR("please try again", "попробуйте ещё раз"));
    message(text);
}

static int open_existing(Response *response) {
    int count = list_games(response);
    if (count > 0) {
        Game game;
        state_lock();
        game = app.games[0];
        state_unlock();
        choose_game(&game);
    }
    return count;
}

static void start_new_game(const GameOptions *options, Response *response) {
    char form[192];
    if (!game_form(options, form, sizeof(form))) {
        message(TR("Invalid game options", "Проверьте параметры партии."));
        return;
    }
    state_lock();
    int authenticated = app.connected;
    state_unlock();
    if (!authenticated) {
        message(TR("Connect to Lichess first", "Сначала войдите в Lichess."));
        return;
    }
    /* Keep this small client to one current standard game at a time. This also
     * prevents initial event-stream snapshots being mistaken for a new match. */
    int existing = open_existing(response);
    if (existing != 0)
        return;
    close_stream();
    want_stream = 0;
    if (options->opponent == OPPONENT_AI) {
        int result = request("/api/challenge/ai", form, response);
        if (result == 1) {
            Game game;
            char color[12] = "";
            memset(&game, 0, sizeof(game));
            json_string(response->text, "id", game.id, sizeof(game.id));
            json_string(response->text, "player", color, sizeof(color));
            snprintf(game.opponent, sizeof(game.opponent), "Lichess AI %d", options->level);
            game.color = !strcmp(color, "black") ? 'b' : 'w';
            if (strlen(game.id) == 8 && color[0])
                choose_game(&game);
            else if (open_existing(response) == 0)
                message(TR("Game created. Refresh current games.",
                           "Партия создана. Обновите список партий."));
        } else if (result == 0 && due(cooldown)) {
            /* Never repeat an uncertain game-creation POST. */
            if (open_existing(response) == 0)
                message(TR("Creation not confirmed. Refresh current games before retrying.",
                           "Создание партии не подтверждено. Сначала обновите список партий."));
        }
        return;
    }
    snprintf(seek_form, sizeof(seek_form), "%s", form);
    match_ready = 0;
    seek_finished = 0;
    seeking = 1;
    events = lobby_handle("/api/stream/event", &event_channel);
    if (!events) {
        seeking = 0;
        message(
            TR("Cannot allocate event stream", "Недостаточно памяти для подключения к Lichess."));
        return;
    }
    if (curl_multi_add_handle(multi, events) != CURLM_OK) {
        stop_search();
        message(TR("Cannot start event stream", "Не удалось получить события Lichess."));
        return;
    }
    message(TR("Connecting to the lobby...", "Подключаемся к Lichess…"));
}

static void maintain_search(Response *response) {
    if (!seeking)
        return;
    if (match_ready) {
        Game game = matched_game;
        stop_search();
        match_ready = 0;
        choose_game(&game);
        return;
    }
    if (!seek && !seek_finished && event_channel.status == 200) {
        /* The event stream must be open before submitting the seek. */
        seek = lobby_handle("/api/board/seek", &seek_channel);
        if (!seek) {
            stop_search();
            message(TR("Cannot allocate seek", "Недостаточно памяти для поиска."));
            return;
        }
        post_form(seek, seek_form);
        if (curl_multi_add_handle(multi, seek) != CURLM_OK) {
            stop_search();
            message(TR("Cannot start seek", "Не удалось начать поиск."));
            return;
        }
        message(TR("Searching for an opponent...", "Ищем соперника…"));
    }
    if (seek_finished && due(match_deadline)) {
        stop_search();
        if (open_existing(response) == 0)
            message(TR("Search expired or cancelled. Start a new search.",
                       "Поиск завершён. Начните новый поиск."));
        return;
    }
    if ((events && now() - event_channel.activity > 45000) ||
        (seek && now() - seek_channel.activity > 45000)) {
        stop_search();
        message(TR("Lobby connection lost. Refresh current games.",
                   "Связь с Lichess потеряна. Обновите список партий."));
    }
}

static void start_log(const char *path, const char *previous, const char *description) {
    FILE *file = fopen(path, "rb");
    if (file) {
        fclose(file);
        remove(previous);
        rename(path, previous);
    }
    /* If the card cannot rename the old file, append instead of truncating it. */
    file = fopen(path, "ab");
    if (file) {
        fprintf(file, "PSP Lichess " APP_VERSION " %s\n", description);
        fclose(file);
    }
}
static void log_session(void) {
    if (!diagnostics)
        return;
    start_log("net-init.log", "net-init.old.log", "network diagnostics; no credentials");
    start_log("tls-verify.log", "tls-verify.old.log", "RTC and public certificate diagnostics");
    start_log("request-timing.log", "request-timing.old.log",
              "transfer timings (seconds); no credentials, bodies or game IDs");
    net_log("worker started", 0);
}

static void board_action(const Command *command, Response *response) {
    state_lock();
    int active = app.live && app.pos.valid && !app.pos.ended;
    int draw_offer = app.pos.draw_offer;
    int can_claim = claim_available(&app, now());
    move_ply = app.pos.ply;
    state_unlock();
    if (!active || !game_id[0]) {
        message(TR("Wait for the game to reconnect.", "Дождитесь подключения к партии."));
        return;
    }
    if ((command->type == CMD_CLAIM_WIN || command->type == CMD_CLAIM_DRAW) && !can_claim) {
        message(TR("The claim is no longer available.", "Уже нельзя запросить результат."));
        return;
    }
    if ((command->type == CMD_DRAW || command->type == CMD_DECLINE) &&
        draw_offer != command->index) {
        message(TR("The draw offer changed. Please check the board.",
                   "Предложение ничьей изменилось. Проверьте позицию."));
        return;
    }
    char path[128];
    if (command->type == CMD_MOVE)
        snprintf(path, sizeof(path), "/api/board/game/%s/move/%s", game_id, command->move);
    else {
        const char *action;
        switch (command->type) {
        case CMD_RESIGN:
            action = "resign";
            break;
        case CMD_ABORT:
            action = "abort";
            break;
        case CMD_DRAW:
            action = "draw/yes";
            break;
        case CMD_DECLINE:
            action = "draw/no";
            break;
        case CMD_CLAIM_WIN:
            action = "claim-victory";
            break;
        case CMD_CLAIM_DRAW:
            action = "claim-draw";
            break;
        default:
            return;
        }
        snprintf(path, sizeof(path), "/api/board/game/%s/%s", game_id, action);
    }
    int result = request(path, "", response);
    pending_rejected = command->type == CMD_MOVE && result == -400;
    if (pending_rejected) {
        timing_note("move HTTP 400; reconciling from game stream");
        /* Discard the suspect connection. Only the player can submit another move. */
        curl_easy_cleanup(request_session);
        request_session = NULL;
        result = 0;
    }
    if (result < 0 || !due(cooldown))
        return;
    /* A lost response is ambiguous. Reconcile from a fresh gameFull, never
     * repeat a move, resignation or draw agreement. */
    pending_at = now();
    state_lock();
    app.pending = command->type;
    state_unlock();
    if (result == 0) {
        close_stream();
        retry_at = 0;
    }
}

static int set_headers(const char *token) {
    struct curl_slist *list =
        curl_slist_append(NULL, "Accept: application/json, application/x-ndjson");
    if (!list)
        return 0;
    char auth[1100];
    snprintf(auth, sizeof(auth), "Authorization: Bearer %s", token);
    struct curl_slist *next = curl_slist_append(list, auth);
    mbedtls_platform_zeroize(auth, sizeof(auth));
    if (!next) {
        curl_slist_free_all(list);
        return 0;
    }
    curl_slist_free_all(headers);
    headers = next;
    return 1;
}
static int save_login(const char *token) {
    FILE *f = fopen("login.tmp", "wb");
    if (!f)
        return 0;
    int ok = fwrite(token, 1, strlen(token), f) == strlen(token);
    if (fclose(f) != 0 || !ok || rename("login.tmp", SAVED_LOGIN) != 0) {
        remove("login.tmp");
        return 0;
    }
    return 1;
}
static int ask_to_remember(const char *username) {
    state_lock();
    strcpy(app.login.username, username);
    app.login.until = now() + 120000;
    state_unlock();
    int choice = LOGIN_WAIT;
    while (!request_stopped()) {
        state_lock();
        choice = app.login.choice;
        int expired = due(app.login.until);
        state_unlock();
        if (choice != LOGIN_WAIT || expired)
            break;
        sceKernelDelayThread(50000);
    }
    state_lock();
    memset(&app.login, 0, sizeof(app.login));
    if (cancelled)
        choice = LOGIN_WAIT;
    else if (choice != LOGIN_WAIT)
        app.request_cancelable = 0;
    state_unlock();
    return choice;
}
static int phone_login(Response *response, char username[32]) {
    char form[1400] = {0}, token[sizeof(access_token) + 1] = {0};
    int ok = 0;
    const char *error = sign_in_form(form, sizeof(form));
    if (error || request_stopped()) {
        if (error)
            message(error);
        goto done;
    }
    message(TR("Checking your account…", "Проверяем аккаунт…"));
    if (request("/api/token", form, response) != 1)
        goto done;
    if (!json_string(response->text, "access_token", token, sizeof(token)) || !valid_token(token) ||
        !set_headers(token)) {
        message(TR("Invalid sign-in response.", "Lichess не подтвердил вход."));
        goto done;
    }
    if (request("/api/account", NULL, response) != 1)
        goto done;
    if (!json_string(response->text, "username", username, 32) || !username[0]) {
        message(TR("Cannot load this account.", "Не удалось загрузить профиль."));
        goto done;
    }
    int choice = ask_to_remember(username);
    if (choice == LOGIN_WAIT || request_stopped()) {
        message(TR("Sign-in cancelled.", "Вход отменён."));
        goto done;
    }
    strcpy(access_token, token);
    if (choice == LOGIN_SAVE) {
        int saved = save_login(token);
        state_lock();
        app.saved_login = saved;
        app.save_failed = !saved;
        state_unlock();
    }
    ok = 1;
done:
    if (!ok) {
        curl_slist_free_all(headers);
        headers = NULL;
    }
    mbedtls_platform_zeroize(token, sizeof(token));
    mbedtls_platform_zeroize(form, sizeof(form));
    mbedtls_platform_zeroize(response, sizeof(*response));
    return ok;
}
static void sign_in(Response *response) {
    if (!due(cooldown)) {
        message(TR("Please wait before signing in again.", "Подождите перед повторным входом."));
        return;
    }
    if (!connect_wifi())
        return;
    char username[32] = "";
    if (access_token[0]) {
        if (!set_headers(access_token)) {
            message(TR("Cannot initialize HTTPS", "Не удалось запустить HTTPS."));
            return;
        }
        int result = request("/api/account", NULL, response);
        if (result == 1) {
            if (!json_string(response->text, "username", username, sizeof(username)) ||
                !username[0]) {
                message(TR("Invalid account response", "Не удалось загрузить профиль."));
                return;
            }
        } else if (result != -401)
            return;
    }
    if (!username[0] && !phone_login(response, username))
        return;
    state_lock();
    app.connected = 1;
    app.request_cancelable = 1;
    strcpy(app.account, username);
    state_unlock();
    list_games(response);
}
static void sign_out(void) {
    if (app.saved_login && remove(SAVED_LOGIN) != 0 && errno != ENOENT) {
        message(TR("Cannot remove login.token. Check the memory card.",
                   "Не удалось удалить login.token. Проверьте карту памяти."));
        return;
    }
    close_stream();
    want_stream = 0;
    game_id[0] = 0;
    mbedtls_platform_zeroize(access_token, sizeof(access_token));
    curl_slist_free_all(headers);
    headers = NULL;
    state_lock();
    app.account[0] = app.message[0] = 0;
    app.connected = app.saved_login = app.save_failed = app.game_count = app.listed = 0;
    memset(app.games, 0, sizeof(app.games));
    memset(&app.current, 0, sizeof(app.current));
    memset(&app.pos, 0, sizeof(app.pos));
    ++app.revision;
    state_unlock();
}
static int network_thread(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    log_session();
    Response *response = malloc(sizeof(*response));
    if (!response) {
        network_failed(
            TR("Not enough memory to start networking.", "Недостаточно памяти для работы сети."));
        return 0;
    }
    if (curl_global_init(CURL_GLOBAL_SSL) != CURLE_OK) {
        network_failed(TR("Cannot initialize TLS", "Не удалось запустить TLS."));
        free(response);
        return 0;
    }
    multi = curl_multi_init();
    if (!multi) {
        network_failed(TR("Cannot initialize HTTPS", "Не удалось запустить HTTPS."));
        curl_global_cleanup();
        free(response);
        return 0;
    }
    while (running) {
        Command command;
        state_lock();
        command = queued;
        queued.type = CMD_NONE;
        state_unlock();
        if (command.type) {
            if (command.type == CMD_CANCEL_SEARCH) {
                stop_search();
                match_ready = 0;
                /* Pairing can race with cancellation. Recover an already-created game. */
                if (!due(cooldown))
                    message(TR("Search cancelled. Wait for the rate limit.",
                               "Поиск отменён. Дождитесь снятия ограничения."));
                else if (open_existing(response) == 0)
                    message(TR("Search cancelled.", "Поиск отменён."));
            } else if (command.type == CMD_CONNECT) {
                stop_search();
                close_stream();
                want_stream = 0;
                state_lock();
                app.connected = 0;
                app.pending = 0;
                app.account[0] = 0;
                state_unlock();
                sign_in(response);
            } else if (command.type == CMD_SIGN_OUT) {
                sign_out();
            } else if (command.type == CMD_DIAGNOSTIC) {
                if (!diagnostics) {
                    diagnostics = 1;
                    log_session();
                }
                if (connect_wifi() && request("/api/version", NULL, response) == 1)
                    message(TR("Wi-Fi + HTTPS OK. Certificate verified.",
                               "Соединение с Lichess работает. Сертификат проверен."));
            } else if (!due(cooldown)) {
                message(TR("Rate limit. Please wait.", "Lichess временно ограничил запросы."));
            } else if (command.type == CMD_LIST) {
                list_games(response);
            } else if (command.type == CMD_OPEN) {
                Game game;
                int valid;
                state_lock();
                valid = command.index >= 0 && command.index < app.game_count;
                game = valid ? app.games[command.index] : app.current;
                state_unlock();
                if (valid)
                    choose_game(&game);
            } else if (command.type == CMD_NEW_GAME) {
                start_new_game(&command.options, response);
            } else
                board_action(&command, response);
            state_lock();
            if (cancelled) {
                app.listed = 0;
                strcpy(app.message, command.type == CMD_DIAGNOSTIC
                                        ? TR("Network test cancelled.", "Проверка сети отменена.")
                                        : TR("Request cancelled.", "Запрос отменён."));
                cancelled = 0;
            }
            app.request_cancelable = 0;
            app.searching = seeking;
            app.busy = 0;
            state_unlock();
        }
        state_lock();
        int ended = app.pos.ended, pending = app.pending && app.live;
        state_unlock();
        if (!want_stream || ended) {
            close_stream();
            if (ended)
                want_stream = 0;
        }
        if (pending && want_stream && now() - pending_at > 10000 && due(cooldown)) {
            close_stream();
            want_stream = 1;
            retry_at = 0;
            pending_at = now();
        }
        if (want_stream && !stream && due(retry_at) && due(cooldown)) {
            if (connect_wifi())
                open_stream();
            else
                retry_at = now() + 30000;
        }
        if (stream || events || seek) {
            int active;
            if (curl_multi_perform(multi, &active) != CURLM_OK) {
                timing_note("curl_multi_perform failed; closing stream");
                close_stream();
                retry_at = now() + 3000;
                if (seeking)
                    stop_search();
                message(TR("Connection error. Refresh current games.",
                           "Связь прервалась. Обновите список партий."));
            }
            int left;
            CURLMsg *event;
            while ((event = curl_multi_info_read(multi, &left))) {
                if (event->msg != CURLMSG_DONE)
                    continue;
                CURL *handle = event->easy_handle;
                CURLcode result = event->data.result;
                long status = 0;
                curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
                trace_transfer(
                    handle,
                    handle == stream ? "game-stream" : (handle == seek ? "seek" : "event-stream"),
                    result,
                    handle == stream
                        ? game_started
                        : (handle == seek ? seek_channel.started : event_channel.started));
                if (handle == stream) {
                    close_stream();
                    state_lock();
                    ended = app.pos.ended;
                    state_unlock();
                    if (ended)
                        want_stream = 0;
                    else if (status == 429)
                        rate_limited();
                    else if (status == 401 || status == 403 || status == 404) {
                        want_stream = 0;
                        message(
                            status == 404
                                ? TR("Game unavailable. Refresh current games.",
                                     "Партия недоступна. Обновите список партий.")
                                : TR("Board API denied. Check token and game type.",
                                     "Проверьте токен и тип партии. Lichess отказал в доступе."));
                    } else if (result != CURLE_OK)
                        curl_error(result);
                    else if (want_stream)
                        message(
                            TR("Connection lost. Reconnecting...", "Восстанавливаем соединение…"));
                    retry_at = now() + (unsigned int)retry_delay * 1000;
                    if (retry_delay < 30)
                        retry_delay *= 2;
                } else if (handle == seek) {
                    remove_handle(&seek);
                    if (status == 200 && result == CURLE_OK) {
                        seek_finished = 1;
                        match_deadline = now() + 5000;
                        message(TR("Search completed. Waiting for the game...",
                                   "Поиск завершён. Ждём начала партии…"));
                    } else {
                        lobby_error(status, result, &seek_channel);
                        stop_search();
                    }
                } else if (handle == events) {
                    remove_handle(&events);
                    if (!match_ready) {
                        lobby_error(status, result, &event_channel);
                        stop_search();
                    }
                }
            }
            if (stream && now() - game_activity > 45000) {
                timing_note("game-stream idle 45 s; reconnecting");
                close_stream();
                retry_at = now() + 2000;
                message(TR("Stream timed out. Reconnecting...",
                           "Нет ответа от Lichess. Подключаемся заново…"));
            }
            if (stream || events || seek) {
                int fds;
                curl_multi_wait(multi, NULL, 0, 100, &fds);
            }
        }
        if (!want_stream && game_id[0] && !ended) {
            game_id[0] = 0;
            state_lock();
            app.current.id[0] = 0;
            app.pos.valid = 0;
            app.pending = 0;
            app.live = 0;
            state_unlock();
        }
        maintain_search(response);
        /* Publish the end of a search only after its game or error is ready. */
        state_lock();
        app.searching = seeking;
        state_unlock();
        sceKernelDelayThread(20000);
    }
    stop_search();
    close_stream();
    if (request_session)
        curl_easy_cleanup(request_session);
    curl_multi_cleanup(multi);
    curl_slist_free_all(headers);
    curl_global_cleanup();
    free(response);
    return 0;
}

void network_start(void) {
    mutex = sceKernelCreateSema("lichess_state", 0, 1, 1, NULL);
    if (mutex < 0) {
        sceKernelExitGame();
        return;
    }
    SceUID thread = sceKernelCreateThread("lichess_https", network_thread, 0x18, 256 * 1024,
                                          PSP_THREAD_ATTR_USER, NULL);
    if (thread < 0 || sceKernelStartThread(thread, 0, NULL) < 0)
        network_failed(
            TR("Cannot start network thread", "Не удалось запустить сетевое подключение."));
}
