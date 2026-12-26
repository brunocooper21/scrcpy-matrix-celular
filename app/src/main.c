/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
#include "common.h"

#include <assert.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include "adb/adb.h"
#include <unistd.h>
#include <libavformat/avformat.h>
#ifdef HAVE_V4L2
# include <libavdevice/avdevice.h>
#endif
#define SDL_MAIN_HANDLED // avoid link error on Linux Windows Subsystem
#include <SDL2/SDL.h>

#include "cli.h"
#include "options.h"
#include "scrcpy.h"
#include "screen.h"
#include "flow.h"
#include "flow_device_identity.h"
#include "flow_wifi_profile.h"
#include <stdio.h>
#include "usb/scrcpy_otg.h"
#include "util/log.h"
#include "version.h"


#ifdef __WINDOWS__
#include <windows.h>
#include <tlhelp32.h>
#include <wchar.h>

// Use the binary of the running daemon, never the older bundled adb.exe.
static bool
sc_j5_prepare_adb(bool allow_bundled) {
    HANDLE processes = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (processes == INVALID_HANDLE_VALUE) {
        return false;
    }
    PROCESSENTRY32W e = {.dwSize = sizeof(e)};
    wchar_t result[4096] = {0};
    if (Process32FirstW(processes, &e)) {
        do {
            if (_wcsicmp(e.szExeFile, L"adb.exe")) {
                continue;
            }
            HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                                   e.th32ProcessID);
            if (!p) {
                CloseHandle(processes);
                return false;
            }
            wchar_t path[4096];
            DWORD len = sizeof(path) / sizeof(path[0]);
            BOOL ok = QueryFullProcessImageNameW(p, 0, path, &len);
            CloseHandle(p);
            if (!ok || (result[0] && _wcsicmp(path, result))) {
                CloseHandle(processes);
                return false;
            }
            wcscpy(result, path);
        } while (Process32NextW(processes, &e));
        if (GetLastError() != ERROR_NO_MORE_FILES) {
            CloseHandle(processes);
            return false;
        }
    } else {
        CloseHandle(processes);
        return false;
    }
    CloseHandle(processes);
    if (!result[0] && allow_bundled) {
        DWORD n = GetModuleFileNameW(NULL, result, 4096);
        if (!n || n >= 4096) return false;
        wchar_t *slash = wcsrchr(result, L'\\');
        if (!slash || (size_t)(slash - result) + 9 >= 4096) return false;
        wcscpy(slash + 1, L"adb.exe");
        DWORD a = GetFileAttributesW(result);
        if (a == INVALID_FILE_ATTRIBUTES || (a & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return false;
    }
    char utf8[4 * 4096];
    int n = result[0] ? WideCharToMultiByte(CP_UTF8, 0, result, -1,
                                            utf8, sizeof(utf8), NULL, NULL) : 0;
    return n && SDL_setenv("ADB", utf8, 1) == 0;
}

static bool
sc_j5_use_running_adb(void) { return sc_j5_prepare_adb(false); }

#include "flow_wifi_setup.inc"

static char *
sc_j5_pick_wifi(void) {
    // The owner supplies their own device serial locally; never embed it.
    const char *expected_serial = getenv("SCRCPY_J5_SERIAL");
    if (!expected_serial || !*expected_serial || !sc_j5_use_running_adb()) {
        return NULL;
    }
    struct sc_intr intr;
    if (!sc_intr_init(&intr)) {
        return NULL;
    }
    const struct sc_adb_device_selector selector = {
        .type = SC_ADB_DEVICE_SELECT_J5_WIFI,
    };
    struct sc_adb_device device;
    char *selected = NULL;
    if (sc_adb_select_device(&intr, &selector, 0, &device)) {
        char *serial = sc_adb_getprop(&intr, device.serial, "ro.serialno", 0);
        if (sc_j5_identity_matches(expected_serial, serial)) {
            selected = device.serial;
            device.serial = NULL;
        }
        free(serial);
        sc_adb_device_destroy(&device);
    }
    sc_intr_destroy(&intr);
    return selected;
}
#endif

int
main(int argc, char *argv[]) {
#ifdef __WINDOWS__
    // disable buffering, we want logs immediately
    // even line buffering (setvbuf() with mode _IOLBF) is not sufficient
    setbuf(stdout, NULL);
    setbuf(stderr, NULL);
#endif

    printf("scrcpy " SCRCPY_VERSION
           " <https://github.com/Genymobile/scrcpy>\n");

#ifdef __WINDOWS__
    if (argc == 2 && !strcmp(argv[1], "--testar-ocr-local")) {
        if(!sc_flow_test_ocr())return SCRCPY_EXIT_FAILURE;
        puts("OK: Tesseract local reconheceu texto de uma imagem sintetica. Sem ADB.");
        return SCRCPY_EXIT_SUCCESS;
    }
    if (argc == 2 && !strcmp(argv[1], "--testar-editor")) {
        if(!sc_flow_test()) return SCRCPY_EXIT_FAILURE;
        puts("OK: editor Win32, busca por cor/area, destinos, variaveis e etapas. Sem ADB.");
        return SCRCPY_EXIT_SUCCESS;
    }
#endif
    if (argc == 2 && !strcmp(argv[1], "--testar-botoes")) {
        SDL_SetMainReady();
        if (!sc_screen_test_nav()) {
            return SCRCPY_EXIT_FAILURE;
        }
        puts("OK: Voltar e Recentes em janela e tela cheia, sem ADB.");
        return SCRCPY_EXIT_SUCCESS;
    }

    if (argc == 2 && !strcmp(argv[1], "--testar-wifi")) {
        if (!sc_adb_test_j5_wifi()
                || !sc_j5_identity_matches("TEST-ABC-1", "test-abc-1")
                || sc_j5_identity_matches("TEST-ABC-1", "TEST-ABC-2")
                || sc_j5_identity_matches("", "TEST-ABC-1")
                || sc_j5_identity_matches("TEST-ABC-1", NULL)
                || !sc_matrix_profile_valid("TEST-ABC-1", "192.168.50.23")
                || sc_matrix_profile_valid("TEST-ABC-1", "8.8.8.8")
                || sc_matrix_profile_valid("TEST-ABC-1", "192.168.50.23:5555")
                || sc_matrix_setup_confirmed("N\n")
                || !sc_matrix_setup_confirmed("S\n")) {
            return SCRCPY_EXIT_FAILURE;
        }
        puts("OK: seleciona celular autorizado por Wi-Fi, valida endereco e confirmacao.");
        return SCRCPY_EXIT_SUCCESS;
    }
#ifdef __WINDOWS__
    if (argc == 2 && !strcmp(argv[1], "--verificar-conexao-j5")) {
        char *address = sc_j5_pick_wifi();
        if (!address) {
            return SCRCPY_EXIT_FAILURE;
        }
        printf("OK: Celular confirmado em %s sem iniciar o espelhamento.\n", address);
        free(address);
        return SCRCPY_EXIT_SUCCESS;
    }
#endif
    char *prepared_wifi = NULL;
    bool prepared_usb = false;
#ifdef __WINDOWS__
    if (argc == 2 && (!strcmp(argv[1], "--configurar-wifi-celular") ||
                      !strcmp(argv[1], "--conectar-wifi-celular"))) {
        prepared_wifi = !strcmp(argv[1], "--configurar-wifi-celular") ?
            sc_matrix_configure_wifi() : sc_matrix_reconnect_wifi();
        if (!prepared_wifi) return SCRCPY_EXIT_FAILURE;
        argc = 1;
    }
    if (argc == 2 && !strcmp(argv[1], "--estado-perfil-wifi")) {
        MatrixWifiProfile profile;
        return sc_matrix_profile_load(&profile) ? SCRCPY_EXIT_SUCCESS : SCRCPY_EXIT_FAILURE;
    }
    if (argc == 2 && !strcmp(argv[1], "--verificar-usb-celular")) {
        char *verified = sc_matrix_open_usb();
        if (!verified) return SCRCPY_EXIT_FAILURE;
        free(verified);
        return SCRCPY_EXIT_SUCCESS;
    }
    if (argc == 2 && !strcmp(argv[1], "--conectar-inicial-celular")) {
        prepared_wifi = sc_matrix_configure_wifi_mode(true, &prepared_usb);
        if (!prepared_wifi) return SCRCPY_EXIT_FAILURE;
        argc = 1;
    }
    if (argc == 2 && !strcmp(argv[1], "--conectar-usb-celular")) {
        prepared_wifi = sc_matrix_configure_wifi_mode(true, &prepared_usb);
        if (!prepared_wifi) return SCRCPY_EXIT_FAILURE;
        argc = 1;
    }
    if (argc == 2 && !strcmp(argv[1], "--desativar-wifi-celular")) {
        return sc_matrix_disable_wifi() ? SCRCPY_EXIT_SUCCESS : SCRCPY_EXIT_FAILURE;
    }
#endif
    puts("Edicao Matrix para celular: Wi-Fi direto, Voltar e Recentes integrados.");

    struct scrcpy_cli_args args = {
        .opts = scrcpy_options_default,
        .help = false,
        .version = false,
    };

#ifndef NDEBUG
    args.opts.log_level = SC_LOG_LEVEL_DEBUG;
#endif

    if (!scrcpy_parse_args(&args, argc, argv)) {
        return SCRCPY_EXIT_FAILURE;
    }

    sc_set_log_level(args.opts.log_level);

    if (args.help) {
        scrcpy_print_usage(argv[0]);
        return SCRCPY_EXIT_SUCCESS;
    }

    if (args.version) {
        scrcpy_print_version();
        return SCRCPY_EXIT_SUCCESS;
    }

#ifdef SCRCPY_LAVF_REQUIRES_REGISTER_ALL
    av_register_all();
#endif

#ifdef HAVE_V4L2
    if (args.opts.v4l2_device) {
        avdevice_register_all();
    }
#endif

    char *wifi_serial = prepared_wifi;
#ifdef __WINDOWS__
    if (argc == 1) {
        if (!wifi_serial) {
            wifi_serial = sc_matrix_default_connection(&prepared_usb);
        }
        if (!wifi_serial) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "scrcpy Matrix - Celular",
                "Nenhum celular autorizado foi confirmado.\n"
                "Conecte somente um celular USB e autorize no Android.\n"
                "Use ABRIR-MATRIX.cmd para configurar Wi-Fi se desejar.\n"
                "Nenhum outro aparelho foi selecionado.", NULL);
            return SCRCPY_EXIT_FAILURE;
        }
        args.opts.serial = wifi_serial;
        args.opts.force_adb_forward = !prepared_usb;
        args.opts.start_maximized = true;
        args.opts.window_title = "scrcpy Matrix - Celular";
    }
#endif
    if (avformat_network_init()) {
        free(wifi_serial);
        return SCRCPY_EXIT_FAILURE;
    }

#ifdef HAVE_USB
    enum scrcpy_exit_code ret = args.opts.otg ? scrcpy_otg(&args.opts)
                                              : scrcpy(&args.opts);
#else
    enum scrcpy_exit_code ret = scrcpy(&args.opts);
#endif

    avformat_network_deinit(); // ignore failure

    free(wifi_serial);
    return ret;
}
