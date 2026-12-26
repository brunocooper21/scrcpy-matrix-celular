/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
/* Guided setup for a single, explicitly authorized USB phone. No network
 * scanning, no automatic authorization and no embedded device identity. */
typedef struct {
    char serial[65];
    char ip[16];
} MatrixWifiProfile;

static bool
sc_matrix_local_profile_path(wchar_t path[MAX_PATH], bool create) {
    wchar_t dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH);
    if (!n || n >= MAX_PATH - 45) return false;
    wcscat(dir, L"\\ScrcpyMatrix");
    DWORD attr = GetFileAttributesW(dir);
    if (attr == INVALID_FILE_ATTRIBUTES && create) {
        if (!CreateDirectoryW(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
        attr = GetFileAttributesW(dir);
    }
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)
            || (attr & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    wcscpy(path, dir);
    wcscat(path, L"\\celular-wifi-v1.local");
    attr = GetFileAttributesW(path);
    return attr == INVALID_FILE_ATTRIBUTES ||
        !(attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

static bool
sc_matrix_trim_line(char *s) {
    size_t n = strlen(s);
    if (!n || s[n - 1] != '\n') return false;
    s[--n] = '\0';
    if (n && s[n - 1] == '\r') s[n - 1] = '\0';
    return true;
}

static bool
sc_matrix_profile_load(MatrixWifiProfile *out) {
    wchar_t path[MAX_PATH];
    if (!sc_matrix_local_profile_path(path, false)) return false;
    FILE *f = _wfopen(path, L"rb");
    if (!f) return false;
    char magic[32], serial[80], ip[32];
    bool ok = fgets(magic, sizeof(magic), f) && fgets(serial, sizeof(serial), f)
        && fgets(ip, sizeof(ip), f) && fgetc(f) == EOF && !ferror(f)
        && sc_matrix_trim_line(magic) && sc_matrix_trim_line(serial)
        && sc_matrix_trim_line(ip) && !strcmp(magic, "MATRIX-WIFI-1")
        && sc_matrix_profile_valid(serial, ip);
    fclose(f);
    if (ok) {
        strcpy(out->serial, serial);
        strcpy(out->ip, ip);
    }
    return ok;
}

static bool
sc_matrix_profile_save(const MatrixWifiProfile *p) {
    wchar_t path[MAX_PATH], temp[MAX_PATH];
    if (!sc_matrix_profile_valid(p->serial, p->ip)
            || !sc_matrix_local_profile_path(path, true)) return false;
    if (wcslen(path) > MAX_PATH - 20) return false;
    swprintf(temp, MAX_PATH, L"%ls-%lu.tmp", path, (unsigned long)GetCurrentProcessId());
    HANDLE f = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    char text[128];
    int n = snprintf(text, sizeof(text), "MATRIX-WIFI-1\n%s\n%s\n", p->serial, p->ip);
    DWORD written = 0;
    bool ok = n > 0 && (size_t)n < sizeof(text) &&
        WriteFile(f, text, (DWORD)n, &written, NULL) && written == (DWORD)n &&
        FlushFileBuffers(f);
    CloseHandle(f);
    if (ok && sc_matrix_local_profile_path(path, true)) {
        ok = MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    } else ok = false;
    if (!ok) DeleteFileW(temp);
    return ok;
}

static bool
sc_matrix_identity_ok(struct sc_intr *intr, const char *target,
                      const char *expected) {
    char *serial = sc_adb_getprop(intr, target, "ro.serialno", SC_ADB_SILENT);
    /* Model names are metadata, not an authorization or identity criterion.
     * ADB authorization and the exact serial of the explicitly selected USB
     * phone remain mandatory. Never substitute a different device. */
    bool ok = sc_matrix_serial_valid(expected) &&
        sc_j5_identity_matches(expected, serial);
    free(serial);
    return ok;
}

static bool
sc_matrix_connected_target(struct sc_intr *intr, const char *endpoint,
                           const char *serial, bool *present) {
    const struct sc_adb_device_selector selector = {
        .type = SC_ADB_DEVICE_SELECT_SERIAL, .serial = endpoint,
    };
    struct sc_adb_device d;
    *present = sc_adb_select_device(intr, &selector, SC_ADB_SILENT, &d);
    if (!*present) return false;
    bool ok = sc_matrix_identity_ok(intr, d.serial, serial);
    sc_adb_device_destroy(&d);
    return ok;
}

enum { MATRIX_STATUS_USB = 1, MATRIX_STATUS_WIFI = 2, MATRIX_STATUS_SAVED = 4 };

static unsigned
sc_matrix_connection_status(struct sc_intr *intr, const char *serial,
                            const char *verified_endpoint) {
    unsigned state = 0;
    if (!sc_matrix_serial_valid(serial)) return state;
    if (sc_matrix_identity_ok(intr, serial, serial)) state |= MATRIX_STATUS_USB;
    MatrixWifiProfile profile;
    bool saved = sc_matrix_profile_load(&profile) &&
        sc_j5_identity_matches(serial, profile.serial);
    char local_endpoint[22];
    if (saved) {
        state |= MATRIX_STATUS_SAVED;
        snprintf(local_endpoint, sizeof(local_endpoint), "%s:5555", profile.ip);
    }
    const char *endpoint = verified_endpoint ? verified_endpoint :
        saved ? local_endpoint : NULL;
    /* Status probes already-established ADB transports only; no connect. */
    if (endpoint && sc_matrix_identity_ok(intr, endpoint, serial)) {
        state |= MATRIX_STATUS_WIFI;
    }
    return state;
}

static void
sc_matrix_print_connections(struct sc_intr *intr, const char *serial,
                            const char *verified_endpoint) {
    unsigned state = sc_matrix_connection_status(intr, serial, verified_endpoint);
    puts("\n====================================");
    puts("STATUS DAS CONEXOES - SCRCPY MATRIX");
    puts("====================================");
    printf("USB:   %s\n", state & MATRIX_STATUS_USB ? "ATIVA - celular confirmado" : "NAO DETECTADA");
    printf("WI-FI: %s\n", state & MATRIX_STATUS_WIFI ? "ATIVA - celular confirmado" :
           state & MATRIX_STATUS_SAVED ? "CONFIGURADA, MAS INATIVA" : "NAO CONFIGURADA / NAO VERIFICADA");
    puts("PROXIMA CONEXAO:");
    puts("USB: automatica com cabo e um unico celular autorizado.");
    if (state & MATRIX_STATUS_SAVED) {
        puts("Wi-Fi: automatica se IP, rede privada e depuracao continuarem ativos.");
        if (!(state & MATRIX_STATUS_WIFI)) puts("Wi-Fi inativa agora: tente reconectar pelo menu.");
        puts("Se o IP mudar ou a depuracao for desligada, configure novamente pelo cabo.");
    } else {
        puts("Wi-Fi: perfil nao salvo; configure pelo cabo se desejar usar Wi-Fi depois.");
    }
    puts("Sempre permitir no Android memoriza a confianca neste computador, nao ativa Wi-Fi.");
    puts("ADB TCP legado nao e criptografado. Use rede privada; desative quando terminar.");
    puts("====================================\n");
}

/* Query only the saved or USB-discovered address. Never scan a subnet and
 * never send input before confirming the exact identity. */
static bool
sc_matrix_connect_target(struct sc_intr *intr, const char *endpoint,
                         const char *serial, unsigned tries) {
    for (unsigned i = 0; i < tries; ++i) {
        bool present;
        if (sc_matrix_connected_target(intr, endpoint, serial, &present)) return true;
        if (present) {
            puts("DISPOSITIVO DIFERENTE - conexao interrompida sem controlar nenhum aparelho.");
            return false;
        }
        bool attempted = sc_adb_connect(intr, endpoint, SC_ADB_SILENT);
        if (sc_matrix_connected_target(intr, endpoint, serial, &present)) return true;
        if (present) {
            if (attempted) sc_adb_disconnect(intr, endpoint, SC_ADB_SILENT);
            puts("Identidade nao confirmada. Nenhum espelhamento iniciado.");
            return false;
        }
        /* If ADB accepted connection but it never became authorized, drop it. */
        if (attempted) {
            sc_adb_disconnect(intr, endpoint, SC_ADB_SILENT);
            return false;
        }
        if (i + 1 < tries) SDL_Delay(500);
    }
    return false;
}

static char *
sc_matrix_configure_wifi_mode(bool initial_usb, bool *via_usb) {
    if (via_usb) *via_usb = false;
    puts("\nVerificando a conexao USB...");
    puts("Autorize no Android somente se confiar neste computador.");
    if (!sc_j5_prepare_adb(true)) {
        puts("Nao foi possivel selecionar um ADB conhecido. Verifique as dependencias.");
        return NULL;
    }
    struct sc_intr intr;
    if (!sc_intr_init(&intr)) return NULL;
    char *result = NULL;
    char *serial = NULL, *ip = NULL;
    struct sc_adb_device usb = {0};
    bool selected = false, enabled_here = false;
    const struct sc_adb_device_selector selector = {.type = SC_ADB_DEVICE_SELECT_USB};
    if (!sc_adb_start_server(&intr, SC_ADB_SILENT) ||
        !sc_adb_select_device(&intr, &selector, 0, &usb)) goto finish;
    selected = true;
    serial = sc_adb_getprop(&intr, usb.serial, "ro.serialno", SC_ADB_SILENT);
    if (!sc_matrix_serial_valid(serial) || !sc_j5_identity_matches(usb.serial, serial)) {
        puts("Identidade do celular USB nao confirmada.");
        goto finish;
    }
    /* Keep the connection wizard visually separate from diagnostics. */
    puts("\n========================================================");
    puts("                      SCRCPY MATRIX");
    puts("========================================================");
#ifdef __WINDOWS__
    HANDLE console_out = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO original_color;
    bool color_ok = GetConsoleScreenBufferInfo(console_out, &original_color);
    if (color_ok) SetConsoleTextAttribute(console_out,
        (original_color.wAttributes & 0xfff0) | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
#endif
    puts("  [OK]  CONECTADO VIA CABO USB");
#ifdef __WINDOWS__
    if (color_ok) SetConsoleTextAttribute(console_out, original_color.wAttributes);
#endif
    puts("        Autorizacao do Android confirmada.");
    puts("--------------------------------------------------------");
    /* A matching previously saved profile does not need another collection.
     * If the user connects a different USB phone, ask before any WLAN query. */
    MatrixWifiProfile existing_profile;
    if (initial_usb && sc_matrix_profile_load(&existing_profile) &&
            sc_j5_identity_matches(existing_profile.serial, serial)) {
        if (sc_matrix_identity_ok(&intr, usb.serial, serial)) {
            if (via_usb) *via_usb = true;
            result = strdup(usb.serial);
        }
        goto finish;
    }
    puts("\n  COMO DESEJA CONTINUAR?\n");
    puts("  [S]  CONFIGURAR CONEXAO WI-FI");
    puts("       Permitir consulta do IP e identidade deste celular.");
    puts("");
    puts("  [N]  INICIAR SOMENTE VIA CABO USB");
    puts("       Abrir sem consultar o IP Wi-Fi.");
    puts("\n========================================================");
    fputs("  Escolha [S/N]: ", stdout);
    fflush(stdout);
    char answer[16];
    if (!fgets(answer, sizeof(answer), stdin) || !sc_matrix_setup_confirmed(answer)) {
        puts("Coleta de IP Wi-Fi nao autorizada. Nenhuma configuracao Wi-Fi alterada.");
        if (initial_usb && sc_matrix_identity_ok(&intr, usb.serial, serial)) {
            puts("Continuando somente via cabo USB.");
            if (via_usb) *via_usb = true;
            result = strdup(usb.serial);
        }
        goto finish;
    }
    ip = sc_adb_get_device_ip(&intr, usb.serial, SC_ADB_SILENT);
    if (!sc_matrix_private_ipv4(ip)) {
        puts("Endereco Wi-Fi privado nao encontrado. Confira a rede.");
        if (initial_usb && sc_matrix_identity_ok(&intr, usb.serial, serial)) {
            puts("Abrindo exclusivamente pelo cabo USB.");
            if (via_usb) *via_usb = true;
            result = strdup(usb.serial);
        }
        goto finish;
    }
    puts("\n========================================================");
    puts("                  CONFIGURACAO WI-FI");
    puts("========================================================");
    printf("  IP Wi-Fi encontrado: %s\n", ip);
    puts("  Use apenas uma rede privada e confiavel.");
    puts("  ADB TCP/5555 nao e criptografado.");
    puts("--------------------------------------------------------");
    puts("\n  [S]  CONFIRMAR WI-FI E GUARDAR NESTE PC");
    puts(initial_usb ?
        "  [N]  CONTINUAR SOMENTE VIA CABO USB" :
        "  [N]  CANCELAR CONFIGURACAO WI-FI");
    puts("\n========================================================");
    fputs("  Escolha [S/N]: ", stdout);
    fflush(stdout);
    if (!fgets(answer, sizeof(answer), stdin) || !sc_matrix_setup_confirmed(answer)) {
        puts("Depuracao Wi-Fi nao foi alterada.");
        if (initial_usb && sc_matrix_identity_ok(&intr, usb.serial, serial)) {
            puts("Continuando pelo cabo USB.");
            if (via_usb) *via_usb = true;
            result = strdup(usb.serial);
        }
        goto finish;
    }
    /* Recheck USB identity and address after the consent, in case of a swap. */
    char *ip_now = sc_adb_get_device_ip(&intr, usb.serial, SC_ADB_SILENT);
    bool same_ip = ip_now && !strcmp(ip_now, ip);
    free(ip_now);
    if (!same_ip || !sc_matrix_identity_ok(&intr, usb.serial, serial)) {
        puts("O celular ou endereco mudou. Nenhuma alteracao realizada.");
        goto finish;
    }
    char endpoint[22];
    snprintf(endpoint, sizeof(endpoint), "%s:5555", ip);
    char *port = sc_adb_getprop(&intr, usb.serial, "service.adb.tcp.port", SC_ADB_SILENT);
    bool already = port && !strcmp(port, "5555");
    free(port);
    if (!already) {
        enabled_here = true;
        if (!sc_adb_tcpip(&intr, usb.serial, 5555, SC_ADB_NO_STDOUT)) goto rollback;
        SDL_Delay(1000);
    }
    if (!sc_matrix_connect_target(&intr, endpoint, serial, 4)) goto rollback;
    MatrixWifiProfile profile = {0};
    strcpy(profile.serial, serial);
    strcpy(profile.ip, ip);
    if (sc_matrix_profile_save(&profile)) {
        puts("WI-FI CONFIGURADO - identidade confirmada e perfil local salvo.");
    } else {
        puts("WI-FI CONFIGURADO - identidade confirmada. Perfil local nao salvo.");
    }
    result = strdup(endpoint);
    goto finish;
rollback:
    puts("Nao foi possivel confirmar a conexao Wi-Fi.");
    if (enabled_here && sc_matrix_identity_ok(&intr, usb.serial, serial)
            && sc_adb_usb(&intr, usb.serial, SC_ADB_SILENT)) {
        puts("Modo USB restaurado.");
    } else if (enabled_here) {
        puts("Mantenha o cabo e desative a depuracao no celular se o retorno a USB falhar.");
    }
finish:
    if (result && serial) sc_matrix_print_connections(&intr, serial, strchr(result, ':') ? result : NULL);
    if (selected) sc_adb_device_destroy(&usb);
    free(serial); free(ip);
    sc_intr_destroy(&intr);
    return result;
}

static char *
sc_matrix_configure_wifi(void) {
    return sc_matrix_configure_wifi_mode(false, NULL);
}

static char *
sc_matrix_reconnect_wifi(void) {
    MatrixWifiProfile profile;
    if (!sc_matrix_profile_load(&profile)) {
        puts("Dispositivo ainda nao configurado. Use a configuracao inicial por cabo.");
        return NULL;
    }
    if (!sc_j5_prepare_adb(true)) return NULL;
    struct sc_intr intr;
    if (!sc_intr_init(&intr)) return NULL;
    char endpoint[22];
    snprintf(endpoint, sizeof(endpoint), "%s:5555", profile.ip);
    char *result = NULL;
    if (sc_adb_start_server(&intr, SC_ADB_SILENT) &&
        sc_matrix_connect_target(&intr, endpoint, profile.serial, 2)) {
        puts("DISPOSITIVO CONFIGURADO - identidade do celular confirmada.");
        result = strdup(endpoint);
        sc_matrix_print_connections(&intr, profile.serial, endpoint);
    } else {
        puts("Conexao anterior indisponivel. Se o IP mudou ou o Wi-Fi ADB foi desativado, refaca a configuracao por cabo.");
    }
    sc_intr_destroy(&intr);
    return result;
}

static bool
sc_matrix_disable_wifi(void) {
    MatrixWifiProfile profile;
    if (!sc_matrix_profile_load(&profile) || !sc_j5_prepare_adb(false)) return false;
    struct sc_intr intr;
    if (!sc_intr_init(&intr)) return false;
    char endpoint[22];
    snprintf(endpoint, sizeof(endpoint), "%s:5555", profile.ip);
    bool present, ok = false;
    if (sc_matrix_connected_target(&intr, endpoint, profile.serial, &present)) {
        puts("Desativar ADB via Wi-Fi e retornar ao modo USB? [S/N]");
        char answer[16];
        if (fgets(answer, sizeof(answer), stdin) && sc_matrix_setup_confirmed(answer)
            && sc_matrix_identity_ok(&intr, endpoint, profile.serial)) {
            ok = sc_adb_usb(&intr, endpoint, SC_ADB_SILENT);
            if (ok) {
                sc_adb_disconnect(&intr, endpoint, SC_ADB_SILENT);
                puts("ADB via Wi-Fi desativado. Para reativar, use o cabo.");
            }
        }
    }
    if (!ok) puts("Acao nao concluida. Se necessario, desative a depuracao no Android.");
    sc_intr_destroy(&intr);
    return ok;
}


/* USB menu entry: the user explicitly chose cable mode. Select exactly one
 * authorized USB device and confirm its identity, regardless of model.
 * A saved Wi-Fi profile is not a restriction on an explicit cable connection;
 * it is used only for Wi-Fi reconnect and is not overwritten by USB. */
static char *
sc_matrix_open_usb(void) {
    if (!sc_j5_prepare_adb(true)) return NULL;
    struct sc_intr intr;
    if (!sc_intr_init(&intr)) return NULL;
    struct sc_adb_device usb = {0};
    const struct sc_adb_device_selector selector = {.type = SC_ADB_DEVICE_SELECT_USB};
    char *result = NULL;
    if (sc_adb_start_server(&intr, SC_ADB_SILENT) &&
        sc_adb_select_device(&intr, &selector, 0, &usb)) {
        if (sc_matrix_serial_valid(usb.serial)
                && sc_matrix_identity_ok(&intr, usb.serial, usb.serial)) {
            puts("DISPOSITIVO CONFIGURADO - CELULAR via USB.");
            result = strdup(usb.serial);
            sc_matrix_print_connections(&intr, usb.serial, NULL);
        } else {
            puts("Identidade do celular autorizado nao confirmada. Nenhum espelhamento iniciado.");
        }
        sc_adb_device_destroy(&usb);
    } else {
        puts("Conecte um unico celular USB autorizado. Nao foi selecionado nenhum aparelho.");
    }
    sc_intr_destroy(&intr);
    return result;
}

/* Default icon: prefer an explicitly attached USB phone. Never fall back to
 * the previous Wi-Fi phone if USB is present but unauthorized or ambiguous.
 * If no USB exists, only a saved, identity-verified Wi-Fi profile is used. */
static char *
sc_matrix_default_connection(bool *via_usb) {
    *via_usb = false;
    if (!sc_j5_prepare_adb(true)) return NULL;
    struct sc_intr intr;
    if (!sc_intr_init(&intr)) return NULL;
    size_t usb_count = 0;
    bool ok = sc_adb_start_server(&intr, SC_ADB_SILENT) &&
        sc_adb_count_usb(&intr, SC_ADB_SILENT, &usb_count);
    sc_intr_destroy(&intr);
    if (!ok) return NULL;
    if (usb_count > 1) {
        puts("Conecte somente um celular USB autorizado. Nenhum aparelho foi selecionado.");
        return NULL;
    }
    MatrixWifiProfile profile;
    bool saved = sc_matrix_profile_load(&profile);
    if (usb_count == 1) {
        return sc_matrix_configure_wifi_mode(true, via_usb);
    }
    return saved ? sc_matrix_reconnect_wifi() : NULL;
}
