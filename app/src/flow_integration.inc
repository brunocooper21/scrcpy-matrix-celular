/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
/* Local workstation integration. No listener, command queue, or device action. */
static wchar_t agent_root[1024],agent_base[1024];
enum { AG_C, AG_M, AG_COUNT, AG_RETRY_MS=10000, AG_HEARTBEAT_MS=5000 };
typedef struct {
    bool enabled,connected,pref_loaded,pref_dirty;
    unsigned export_id;
    uint64_t last_publish,event_id,retry_at,pref_retry_at;
} AgentSession;
static AgentSession agents[AG_COUNT];
static const wchar_t *agent_folder[AG_COUNT]={L"Socrates C",L"Socrates M"};
static const wchar_t *agent_id[AG_COUNT]={L"C",L"M"};
static bool agent_quiet,agent_panel_active;
static void agent_caption(void);

static bool agent_dir(const wchar_t *path,bool create){
    DWORD a=GetFileAttributesW(path);
    if(a==INVALID_FILE_ATTRIBUTES&&create){
        if(!CreateDirectoryW(path,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
        a=GetFileAttributesW(path);
    }
    return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
static bool agent_path(wchar_t *out,size_t cap,const wchar_t *relative) {
    return agent_root[0]&&swprintf(out,cap,L"%ls\\%ls",agent_root,relative)>=0;
}
static bool agent_layout_one(const wchar_t *base,int who) {
    wchar_t p[1024],suffix[96];
    if(swprintf(agent_root,1024,L"%ls\\Integracao",base)<0||!agent_dir(agent_root,true)||
       !agent_path(p,1024,agent_folder[who])||!agent_dir(p,true))return false;
    const wchar_t *parts[]={L"Copias",L"Corrigidos"};
    for(size_t i=0;i<sizeof(parts)/sizeof(*parts);i++)
        if(swprintf(suffix,96,L"%ls\\%ls",agent_folder[who],parts[i])<0||
           !agent_path(p,1024,suffix)||!agent_dir(p,true))return false;
    return true;
}
static bool agent_layout(const wchar_t *base) {
    return agent_layout_one(base,AG_C)&&agent_layout_one(base,AG_M);
}
static bool agent_subdir(int who,const wchar_t *sub,wchar_t *dir){
    wchar_t parent[1024],suffix[96];
    return who>=0&&who<AG_COUNT&&agent_dir(agent_root,false)&&
        agent_path(parent,1024,agent_folder[who])&&agent_dir(parent,false)&&
        swprintf(suffix,96,L"%ls\\%ls",agent_folder[who],sub)>=0&&agent_path(dir,1024,suffix)&&agent_dir(dir,false);
}
static bool agent_regular(const wchar_t *path,bool allow_missing){
    DWORD a=GetFileAttributesW(path);
    return a==INVALID_FILE_ATTRIBUTES?allow_missing:!(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
static bool agent_inside_corrections(int who,const wchar_t *input){
    wchar_t dir[1024],full[1024],*leaf=NULL;
    if(!agent_subdir(who,L"Corrigidos",dir)||!agent_regular(input,false))return false;
    DWORD n=GetFullPathNameW(input,1024,full,&leaf);
    if(!n||n>=1024||!leaf||leaf==full||wcschr(leaf,L':'))return false;
    leaf[-1]=0;
    return !_wcsicmp(full,dir);
}
static void agent_json(wchar_t *out,size_t cap,const wchar_t *src){
    size_t n=0;
    while(*src&&n+8<cap){
        wchar_t c=*src++;
        if(c==L'"'||c==L'\\'){out[n++]=L'\\';out[n++]=c;}
        else if(c<32){swprintf(out+n,cap-n,L"\\u%04X",(unsigned)c);n+=6;}
        else if(c>=0xD800&&c<=0xDBFF){
            if(*src>=0xDC00&&*src<=0xDFFF){out[n++]=c;out[n++]=*src++;}
            else out[n++]=0xFFFD;
        }else if(c>=0xDC00&&c<=0xDFFF)out[n++]=0xFFFD;
        else out[n++]=c;
    }
    out[n]=0;
}
static bool agent_write(const wchar_t *path,const char *text,DWORD bytes,DWORD creation){
    if(!agent_regular(path,true))return false;
    HANDLE h=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,NULL,creation,
                         FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    bool ok=WriteFile(h,text,bytes,&written,NULL)&&written==bytes;
    CloseHandle(h);return ok;
}
static bool agent_emit_one(int who,const wchar_t *event,bool heartbeat){
    AgentSession *a=&agents[who];
    wchar_t dir[1024];
    if(!agent_dir(agent_root,false)||!agent_path(dir,1024,agent_folder[who])||!agent_dir(dir,false))return false;
    int row=busy?active_row:failed_row>=0?failed_row:sel;
    Step *step=row>=0&&row<f.n?&f.s[row]:NULL;
    wchar_t doc[160]=L"",step_name[420],doc_name[1024],body[4000],kind_name[120],diagnostic[1380];
    if(item[HDOCNAME])GetWindowTextW(item[HDOCNAME],doc,160);
    agent_json(doc_name,1024,doc);
    agent_json(step_name,420,step?step->name:L"");
    agent_json(kind_name,120,step?kind(step->type):L"");
    agent_json(diagnostic,1380,agent_diagnosis);
    SYSTEMTIME now;GetSystemTime(&now);
    if(!heartbeat)a->event_id++;
    int n=swprintf(body,4000,
        L"{\"schema\":1,\"motor\":\"scrcpy-j5\",\"agente\":\"%ls\",\"pid\":%lu,\"id_evento\":%llu,"
        L"\"utc\":\"%04d-%02d-%02dT%02d:%02d:%02d.%03dZ\","
        L"\"conectado\":%ls,\"situacao\":\"%ls\",\"evento\":\"%ls\","
        L"\"documento\":\"%ls\",\"tipo\":\"%ls\",\"etapa\":%d,\"total\":%d,"
        L"\"nome_etapa\":\"%ls\",\"acao\":\"%ls\",\"erro\":%ls,\"diagnostico\":\"%ls\","
        L"\"loop_passagem\":%d,\"resolucao\":[%d,%d]}\n",
        agent_id[who],(unsigned long)GetCurrentProcessId(),(unsigned long long)a->event_id,
        now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond,now.wMilliseconds,
        !wcscmp(event,L"desconectado")?L"false":L"true",
        busy?L"executando":recording?L"gravando":detail?L"editando":L"parado",event,
        doc_name,f.collection?L"bloco":L"fluxo",step?row+1:0,f.n,step_name,kind_name,
        failed_row>=0?L"true":L"false",diagnostic,loop_pass,f.w,f.h);
    if(n<=0)return false;
    char json[16000];
    int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,body,n,json,sizeof(json),NULL,NULL);
    if(bytes<=0)return false;
    wchar_t path[1100],temp[1100],prev[1100];
    if(swprintf(path,1100,L"%ls\\estado.json",dir)<0||
       swprintf(temp,1100,L"%ls\\.estado-%lu.tmp",dir,(unsigned long)GetCurrentProcessId())<0)return false;
    if(!agent_regular(path,true)||!agent_write(temp,json,(DWORD)bytes,CREATE_ALWAYS))
        return false;
    if(!MoveFileExW(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        DeleteFileW(temp);return false;
    }
    a->last_publish=GetTickCount64();
    if(heartbeat)return true;
    if(swprintf(path,1100,L"%ls\\eventos.jsonl",dir)<0||
       swprintf(prev,1100,L"%ls\\eventos-anteriores.jsonl",dir)<0||!agent_regular(path,true))return true;
    WIN32_FILE_ATTRIBUTE_DATA info;
    if(GetFileAttributesExW(path,GetFileExInfoStandard,&info)&&
       (info.nFileSizeHigh||info.nFileSizeLow>2u*1024*1024)){
        if(!agent_regular(prev,true)||!MoveFileExW(path,prev,MOVEFILE_REPLACE_EXISTING))return true;
    }
    HANDLE log=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ,NULL,OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(log!=INVALID_HANDLE_VALUE){DWORD written;WriteFile(log,json,(DWORD)bytes,&written,NULL);CloseHandle(log);}
    return true;
}
static void agent_publish_one(int who,const wchar_t *event,bool heartbeat){
    AgentSession *a=&agents[who];
    uint64_t now=GetTickCount64();
    if(!a->connected||(heartbeat&&now-a->last_publish<AG_HEARTBEAT_MS))return;
    if(!agent_emit_one(who,event,heartbeat)){
        a->connected=false;a->retry_at=now+AG_RETRY_MS;
        agent_caption();
    }
}
static void agent_publish(const wchar_t *event,bool heartbeat){
    if(!agent_quiet)for(int who=0;who<AG_COUNT;who++)agent_publish_one(who,event,heartbeat);
}
static bool agent_pending(int who){
    return agents[who].enabled&&!agents[who].connected;
}
static void agent_caption(void){
    if(item[HSOCRATES])
        SetWindowTextW(item[HSOCRATES],agents[AG_C].connected&&agents[AG_M].connected?L"Sócrates C + Muse ▾":
            agent_pending(AG_C)||agent_pending(AG_M)?L"Sócrates: reconectando ▾":
            agents[AG_C].connected?L"Sócrates C: ligado ▾":
            agents[AG_M].connected?L"Muse: ligado ▾":L"Sócrates ▾");
}
static void agent_local_note(const wchar_t *msg,int color){
    bool quiet=agent_quiet;
    agent_quiet=true;result_note(msg,color);agent_quiet=quiet;
}

#include "flow_diagnostics.inc"

static bool agent_pref_path(int who,wchar_t *out,size_t cap){
    return agent_base[0]&&swprintf(out,cap,L"%ls\\Socrates-%ls-local.cfg",agent_base,agent_id[who])>=0;
}
/* No credentials. A missing, malformed, or reparse-point preference opts out. */
static bool agent_load_pref(int who){
    AgentSession *a=&agents[who];
    wchar_t path[1100];
    if(!agent_pref_path(who,path,1100))return false;
    DWORD attr=GetFileAttributesW(path);
    if(attr==INVALID_FILE_ATTRIBUTES){
        DWORD e=GetLastError();
        if(e!=ERROR_FILE_NOT_FOUND&&e!=ERROR_PATH_NOT_FOUND)return false;
        a->enabled=false;return true;
    }
    if(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)){
        a->enabled=false;return true;
    }
    HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                         OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(h==INVALID_HANDLE_VALUE)return false;
    BY_HANDLE_FILE_INFORMATION info;
    char data[16]={0};DWORD got=0;
    bool safe=GetFileInformationByHandle(h,&info)&&
        !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
    bool ok=safe&&ReadFile(h,data,sizeof(data),&got,NULL);
    CloseHandle(h);
    if(!ok)return false;
    static const char format[]="J5AUTO1\n1\n";
    a->enabled=got==sizeof(format)-1&&!memcmp(data,format,sizeof(format)-1);
    return true;
}
static bool agent_save_pref(int who){
    wchar_t path[1100],temp[1100];
    if(!agent_pref_path(who,path,1100)||!agent_regular(path,true)||
       swprintf(temp,1100,L"%ls.%lu.tmp",path,(unsigned long)GetCurrentProcessId())<0)
        return false;
    const char *data=agents[who].enabled?"J5AUTO1\n1\n":"J5AUTO1\n0\n";
    if(!agent_write(temp,data,10,CREATE_ALWAYS))return false;
    if(MoveFileExW(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    DeleteFileW(temp);return false;
}
static bool agent_try_connect(int who,uint64_t now){
    AgentSession *a=&agents[who];
    if(!agent_panel_active||!a->enabled)return false;
    a->retry_at=now+AG_RETRY_MS;
    a->connected=agent_base[0]&&agent_layout_one(agent_base,who)&&
        agent_emit_one(who,L"conectado",false);
    agent_caption();
    return a->connected;
}
static void agent_service(uint64_t now){
    if(!agent_panel_active)return;
    for(int who=0;who<AG_COUNT;who++){
        AgentSession *a=&agents[who];
        if(now>=a->pref_retry_at&&(!a->pref_loaded||a->pref_dirty)){
            a->pref_retry_at=now+AG_RETRY_MS;
            if(!a->pref_loaded)a->pref_loaded=agent_load_pref(who);
            else if(agent_save_pref(who))a->pref_dirty=false;
        }
        if(a->enabled&&!a->connected&&now>=a->retry_at)agent_try_connect(who,now);
    }
}
static void agent_panel_start(const wchar_t *base,uint64_t now){
    if(base&&wcslen(base)<1024)wcscpy(agent_base,base);
    agent_panel_active=true;
    for(int who=0;who<AG_COUNT;who++)agents[who].retry_at=0;
    agent_service(now);
    agent_caption();
}
static void agent_panel_open(void){
    wchar_t base[1024];DWORD n=GetModuleFileNameW(NULL,base,1024);
    wchar_t *slash=n>0&&n<1024?wcsrchr(base,L'\\'):NULL;
    if(!slash)return;
    *slash=0;
    agent_panel_start(base,GetTickCount64());
}
static void agent_disconnect_session(int who,bool announce){
    if(announce)agent_emit_one(who,L"desconectado",false);
    agents[who].connected=false;
}
static void agent_panel_close(void){
    agent_panel_active=false;
    for(int who=0;who<AG_COUNT;who++){
        AgentSession *a=&agents[who];
        agent_disconnect_session(who,a->connected);
        if(a->pref_dirty&&agent_save_pref(who))a->pref_dirty=false;
    }
}
static void agent_connection(int who,bool on){
    AgentSession *a=&agents[who];
    uint64_t now=GetTickCount64();
    bool was_active=a->enabled||a->connected;
    a->enabled=on;a->pref_loaded=true;
    a->pref_dirty=!agent_save_pref(who);a->pref_retry_at=now+AG_RETRY_MS;
    if(on)agent_try_connect(who,now);
    else{
        if(diag_enabled[who]){
            wchar_t diag_folder[1024];
            diag_enabled[who]=false;
            if(diag_dir(who,diag_folder,false))diag_prune(diag_folder,0);
        }
        agent_disconnect_session(who,was_active);
    }
    agent_caption();
    if(a->pref_dirty){
        agent_local_note(on?L"Ativado nesta sessão. Não foi possível salvar a preferência local.":
                            L"Desconectado nesta sessão. Não foi possível salvar a preferência local.",-1);
    }else if(!on)agent_local_note(L"Integração local desconectada. Não será reconectada automaticamente.",1);
    else if(a->connected)agent_local_note(who==AG_C?L"Sócrates C ligado para acompanhamento local.":
                                                 L"Muse ligado para acompanhamento local.",1);
    else agent_local_note(L"Reconexão automática ativada. Aguardando a publicação local.",0);
}
static bool agent_copy_path(int who,wchar_t *out,size_t cap){
    wchar_t folder[1024];SYSTEMTIME t;GetSystemTime(&t);
    return agent_subdir(who,L"Copias",folder)&&
        swprintf(out,cap,L"%ls\\Copia-%04d%02d%02d-%02d%02d%02d-%lu-%u.%ls",folder,
                 t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,
                 (unsigned long)GetCurrentProcessId(),++agents[who].export_id,f.collection?L"j5bloco":L"j5fluxo")>=0;
}
static void agent_export_copy(int who){
    wchar_t p[1024];
    if(!agents[who].connected||!valid(&f)){
        agent_local_note(L"Ative a conexão e abra um fluxo válido para enviar uma cópia.",-1);return;
    }
    bool ok=agent_copy_path(who,p,1024)&&write_document(p,true);
    agent_local_note(ok?(who==AG_C?L"Cópia salva em Sócrates C > Cópias. Original preservado.":
                                    L"Cópia salva em Sócrates M > Cópias. Original preservado."):
                        L"Não foi possível criar a cópia do fluxo.",ok?1:-1);
    if(ok)agent_publish_one(who,L"copia_exportada",false);
}
#include "flow_correction_picker.inc"

static void agent_open_correction(int who){
    wchar_t dir[1024],p[1024]=L"";
    if(!agents[who].connected||!agent_subdir(who,L"Corrigidos",dir))return;
    HRESULT hr=correction_choose_file(win,dir,p,sizeof(p)/sizeof(*p));
    if(FAILED(hr)){
        if(hr!=HRESULT_FROM_WIN32(ERROR_CANCELLED))
            agent_local_note(L"Não foi possível abrir a pasta Corrigidos do agente selecionado.",-1);
        return;
    }
    if(!agent_inside_corrections(who,p)){
        agent_local_note(L"Escolha um arquivo da pasta Corrigidos do agente selecionado.",-1);return;
    }
    const wchar_t *ext=wcsrchr(p,L'.');
    bool blocks=ext&&!_wcsicmp(ext,L".j5bloco");
    if(!blocks&&(!ext||_wcsicmp(ext,L".j5fluxo"))){
        result_note(L"A cópia precisa ser um fluxo ou bloco do scrcpy.",-1);return;
    }
    if(f.n&&MessageBoxW(win,L"Abrir a cópia no editor sem executar? Salve antes se houver alterações que queira manter.",
             L"Abrir cópia corrigida",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
    bool ok=load_document_path(p,blocks);
    result_note(ok?L"Cópia corrigida aberta para revisar. Nada foi executado.":
                   L"Arquivo corrigido inválido ou incompatível.",ok?1:-1);
    if(ok)agent_publish_one(who,L"copia_aberta",false);
}
static void agent_menu(void){
    HMENU m=CreatePopupMenu();if(!m)return;
    for(int who=0;who<AG_COUNT;who++){
        HMENU submenu=CreatePopupMenu();if(!submenu)continue;
        bool connected=agents[who].connected;
        UINT base=(UINT)(who*10);
        AppendMenuW(submenu,MF_STRING,base+1,agents[who].enabled?L"Desconectar":L"Conectar (local)");
        AppendMenuW(submenu,MF_STRING|(connected&&!busy&&!recording?0:MF_GRAYED),base+2,L"Enviar cópia do fluxo atual");
        AppendMenuW(submenu,MF_STRING|(connected&&!busy&&!recording?0:MF_GRAYED),base+3,L"Abrir cópia corrigida");
        AppendMenuW(submenu,MF_STRING|(connected?0:MF_GRAYED)|(diag_enabled[who]?MF_CHECKED:0),base+4,L"Capturas de diagnóstico (temporárias)");
        if(!AppendMenuW(m,MF_POPUP|(connected?MF_CHECKED:0),(UINT_PTR)submenu,
            who==AG_C?(agent_pending(who)?L"Sócrates C (reconectando)":L"Sócrates C"):
                      (agent_pending(who)?L"Sócrates M (reconectando)":L"Sócrates M (Muse)")))DestroyMenu(submenu);
    }
    UINT choice=popup_for(HSOCRATES,m);
    int who=(int)(choice/10);
    if(who<0||who>=AG_COUNT)return;
    switch(choice%10){
    case 1:agent_connection(who,!agents[who].enabled);break;
    case 2:agent_export_copy(who);break;
    case 3:agent_open_correction(who);break;
    case 4:diag_toggle(who);break;
    }
}
