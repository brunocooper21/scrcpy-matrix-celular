/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
/* Agenda is scoped to this open editor. Playback uses a temporary document;
 * never save or replace the editor's original flow or its undo history. */
static J5Schedule agenda;
static Flow agenda_original;
static bool agenda_swapped;
static int agenda_selection, agenda_end, agenda_failed, agenda_paste_next;
static wchar_t agenda_original_path[J5_SCHEDULE_PATH];
static uint64_t agenda_last_poll;
static WIN32_FILE_ATTRIBUTE_DATA agenda_metadata[J5_SCHEDULE_MAX];

static void agenda_ui_refresh(void);
static void agenda_ui_close(void);
static void agenda_open(void);

static bool agenda_is_armed(void){return agenda.armed;}
static bool agenda_locked(void){return agenda.armed||j5_schedule_running(&agenda)>=0;}
static int64_t agenda_civil_now(void){
    SYSTEMTIME local;
    FILETIME ft;
    GetLocalTime(&local);
    /* Treat the local civil fields as a uniform calendar for HH:MM ordering,
     * not as a UTC conversion. No timezone or Internet time lookup. */
    if(!SystemTimeToFileTime(&local,&ft))return -1;
    ULARGE_INTEGER t={.LowPart=ft.dwLowDateTime,.HighPart=ft.dwHighDateTime};
    return (int64_t)(t.QuadPart/600000000ULL);
}

static const wchar_t *agenda_status(int row){
    if(row<0||row>=agenda.count)return L"";
    switch(agenda.items[row].state){
    case J5_SCHEDULE_WAITING:return agenda.armed?L"Aguardando":L"Desarmado";
    case J5_SCHEDULE_RUNNING:return L"Executando";
    case J5_SCHEDULE_DONE:return L"Concluído";
    case J5_SCHEDULE_FAILED:return L"Interrompido / falhou";
    case J5_SCHEDULE_EXPIRED:return L"Horário perdido";
    default:return L"Na lista";
    }
}

static bool agenda_file_info(const wchar_t *path,bool collection,WIN32_FILE_ATTRIBUTE_DATA *meta){
    if(!path)return false;
    size_t len=wcslen(path);
    if(len<12||len>=J5_SCHEDULE_PATH||path[1]!=L':'||path[2]!=L'\\'||
       wcschr(path+2,L':')||_wcsicmp(path+len-8,collection?L".j5bloco":L".j5fluxo"))return false;
    wchar_t root[4]={path[0],L':',L'\\',0};
    UINT drive=GetDriveTypeW(root);
    if(drive!=DRIVE_FIXED&&drive!=DRIVE_REMOVABLE&&drive!=DRIVE_RAMDISK)return false;
    if(!GetFileAttributesExW(path,GetFileExInfoStandard,meta))return false;
    return !(meta->dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}

static bool agenda_add_dated(const wchar_t *path,int minute,bool collection,int64_t civil_day){
    WIN32_FILE_ATTRIBUTE_DATA ignored;
    if(agenda_locked()||minute<0||minute>=J5_SCHEDULE_DAY||
       civil_day<J5_SCHEDULE_DATE_NONE||civil_day>J5_SCHEDULE_LAST_CIVIL_DAY)return false;
    if(civil_day!=J5_SCHEDULE_DATE_NONE){
        int64_t now=agenda_civil_now();
        if(!j5_schedule_valid_time(now)||civil_day*J5_SCHEDULE_DAY+minute<now)return false;
    }
    if(!agenda_file_info(path,collection,&ignored))return false;
    return j5_schedule_add_dated(&agenda,path,minute,collection,civil_day);
}
static inline bool agenda_add(const wchar_t *path,int minute,bool collection){
    return agenda_add_dated(path,minute,collection,J5_SCHEDULE_DATE_NONE);
}

static bool agenda_remove(int row){return j5_schedule_remove(&agenda,row);}
static bool agenda_move(int row,int to){return j5_schedule_move(&agenda,row,to);}

static bool agenda_arm(void){
    if(offline_test||!win||!scr||!scr->has_frame||!scr->im.controller||
       detail||recording||selecting||keycap||busy||agenda_locked()||!agenda.count)
        return false;
    int64_t now=agenda_civil_now();
    if(!j5_schedule_valid_time(now))return false;
    for(int i=0;i<agenda.count;i++){
        const J5ScheduleItem *job=&agenda.items[i];
        if(!j5_schedule_eligible_to_arm(job,now))continue;
        if(!agenda_file_info(job->path,job->collection,&agenda_metadata[i])){
            result_note(L"Agenda não armada: um arquivo foi removido ou não está acessível.",-1);
            return false;
        }
    }
    if(!j5_schedule_arm(&agenda,now)){
        agenda_ui_refresh();
        result_note(L"Nenhum item disponível: as datas passaram ou já foram executadas.",-1);
        return false;
    }
    agenda_last_poll=0;
    state();
    note(L"Agenda armada. Deixe o painel aberto e o celular conectado.");
    return true;
}

static void agenda_restore(void){
    if(!agenda_swapped)return;
    agenda_swapped=false;
    flow_dispose(&f);
    f=agenda_original;
    agenda_original=(Flow){0};
    wcscpy(flow_file,agenda_original_path);
    sel=agenda_selection;selected_end=agenda_end;
    failed_row=agenda_failed;paste_next=agenda_paste_next;
    list();show_fields();refresh();
}

static void agenda_finished(bool ok){
    if(j5_schedule_running(&agenda)<0)return;
    if(ok)j5_schedule_next(&agenda,agenda_civil_now(),false);
    j5_schedule_finish(&agenda,ok);
    if(!ok)j5_schedule_disarm(&agenda);
    agenda_restore();state();agenda_ui_refresh();
}

static void agenda_disarm(void){
    bool armed=agenda_locked();
    if(j5_schedule_running(&agenda)>=0)sc_flow_stop();
    j5_schedule_disarm(&agenda);
    state();agenda_ui_refresh();
    if(armed)note(L"Agenda desarmada. Nenhum próximo item será iniciado.");
}

static void agenda_poll(void){
    if(!win||!scr||offline_test||!agenda.armed)return;
    uint64_t tick=GetTickCount64();
    if(agenda_last_poll&&tick-agenda_last_poll<300)return;
    if(agenda_last_poll&&tick-agenda_last_poll>120000){
        agenda_disarm();
        result_note(L"Agenda desarmada por pausa longa do notebook. Arme de novo para continuar.",-1);
        return;
    }
    agenda_last_poll=tick;
    bool free_to_run=!busy&&!detail&&!recording&&!selecting&&!keycap&&
        !ocr_testing&&drag_from<0&&IsWindowEnabled(win)&&
        !(GetAsyncKeyState(VK_ESCAPE)&0x8000)&&scr->has_frame&&scr->im.controller;
    bool previously_armed=agenda.armed;
    int64_t previous_minute=agenda.observed_now;
    int row=j5_schedule_next(&agenda,agenda_civil_now(),free_to_run);
    if(row>=0||agenda.armed!=previously_armed||previous_minute!=agenda.observed_now)
        agenda_ui_refresh();
    if(row<0){if(!agenda.armed){state();note(L"Agenda encerrada. Confira a situação dos itens.");}return;}
    const J5ScheduleItem *job=&agenda.items[row];
    WIN32_FILE_ATTRIBUTE_DATA meta;
    Flow work={0};
    const WIN32_FILE_ATTRIBUTE_DATA *armed_file=&agenda_metadata[row];
    if(!agenda_file_info(job->path,job->collection,&meta)||
       CompareFileTime(&meta.ftLastWriteTime,&armed_file->ftLastWriteTime)||
       meta.nFileSizeHigh!=armed_file->nFileSizeHigh||meta.nFileSizeLow!=armed_file->nFileSizeLow||
       !read_document(job->path,&work,job->collection)||!reserve_ui(work.n)){
        flow_dispose(&work);agenda_finished(false);
        result_note(L"Agenda interrompida: o arquivo mudou, sumiu ou não pôde ser aberto.",-1);
        return;
    }
    agenda_original=f;agenda_swapped=true;
    agenda_selection=sel;agenda_end=selected_end;agenda_failed=failed_row;
    agenda_paste_next=paste_next;
    wcscpy(agenda_original_path,flow_file);
    f=work;wcscpy(flow_file,job->path);
    sel=0;selected_end=failed_row=paste_next=-1;
    list();show_fields();
    run(0);
    if(!busy){
        agenda_finished(false);
        result_note(L"Agenda interrompida: o fluxo não iniciou. Confira o arquivo e a resolução do celular.",-1);
    }
}
