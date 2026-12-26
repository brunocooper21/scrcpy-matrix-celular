/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
/* Opt-in, local diagnostics from the decoded J5 frame. No desktop capture. */
static bool diag_enabled[AG_COUNT];
static uint64_t diag_last_prune;

static bool diag_dir(int who,wchar_t *dir,bool create) {
    wchar_t parent[1024],rel[100];
    return agent_dir(agent_root,false)&&
        agent_path(parent,1024,agent_folder[who])&&agent_dir(parent,false)&&
        swprintf(rel,100,L"%ls\\Diagnosticos",agent_folder[who])>=0&&
        agent_path(dir,1024,rel)&&agent_dir(dir,create);
}
static bool diag_owned(const wchar_t *s) {
    unsigned dashes=0;
    if(wcsncmp(s,L"j5diag-",7))return false;
    for(s+=7;*s&&*s!=L'.';s++){
        if(*s==L'-')dashes++;
        else if(*s<L'0'||*s>L'9')return false;
    }
    return dashes==1&&!wcscmp(s,L".bmp");
}
static uint64_t diag_filetime(FILETIME t) {
    return ((uint64_t)t.dwHighDateTime<<32)|t.dwLowDateTime;
}
static bool diag_prune(const wchar_t *dir,unsigned retain) {
    wchar_t mask[1100],path[1100];
    if(swprintf(mask,1100,L"%ls\\j5diag-*.bmp",dir)<0)return false;
    FILETIME clock;GetSystemTimeAsFileTime(&clock);
    uint64_t now=diag_filetime(clock);
    for(;;){
        WIN32_FIND_DATAW data;
        HANDLE find=FindFirstFileW(mask,&data);
        if(find==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
        unsigned count=0;
        wchar_t oldest[MAX_PATH]=L"";
        uint64_t oldest_time=UINT64_MAX;
        bool ok=true;
        do{
            if(data.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)||
               !diag_owned(data.cFileName))continue;
            uint64_t age=diag_filetime(data.ftCreationTime);
            if(!retain||(now>=age&&now-age>=600ULL*10000000)){
                if(swprintf(path,1100,L"%ls\\%ls",dir,data.cFileName)<0||
                   !DeleteFileW(path))ok=false;
                continue;
            }
            count++;
            if(age<oldest_time){oldest_time=age;wcscpy(oldest,data.cFileName);}
        }while(FindNextFileW(find,&data));
        if(GetLastError()!=ERROR_NO_MORE_FILES)ok=false;
        FindClose(find);
        if(!ok)return false;
        if(count<=retain)return true;
        if(!oldest[0]||swprintf(path,1100,L"%ls\\%ls",dir,oldest)<0||
           !DeleteFileW(path))return false;
    }
}
static bool diag_bmp(const wchar_t *path) {
    if(!agent_regular(path,true)||w<1||w>LIM||h<1||h>LIM)return false;
    DWORD bytes=(DWORD)w*h*4;
    BITMAPFILEHEADER fh={.bfType=0x4d42,.bfOffBits=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)};
    fh.bfSize=fh.bfOffBits+bytes;
    BITMAPINFOHEADER bh={.biSize=sizeof(bh),.biWidth=w,.biHeight=-h,
        .biPlanes=1,.biBitCount=32,.biCompression=BI_RGB};
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(file==INVALID_HANDLE_VALUE)return false;
    DWORD n=0;
    bool ok=WriteFile(file,&fh,sizeof(fh),&n,NULL)&&n==sizeof(fh)&&
        WriteFile(file,&bh,sizeof(bh),&n,NULL)&&n==sizeof(bh)&&
        WriteFile(file,pixels,bytes,&n,NULL)&&n==bytes;
    CloseHandle(file);
    if(!ok)DeleteFileW(path);
    return ok;
}
static void diag_capture(bool failure) {
    if(dry||!win)return;
    bool ready=false;
    for(int who=0;who<AG_COUNT;who++){
        if(!diag_enabled[who]||!agents[who].connected)continue;
        wchar_t dir[1024],out[1100];
        if(!diag_dir(who,dir,true)||!diag_prune(dir,4))continue;
        if(!ready){if(!frame(false))return;ready=true;}
        if(swprintf(out,1100,L"%ls\\j5diag-%lu-%llu.bmp",dir,
            (unsigned long)GetCurrentProcessId(),(unsigned long long)(agents[who].event_id+1))<0||
            !diag_bmp(out))continue;
        agent_publish_one(who,failure?L"captura_falha":L"captura_dia_de_sorte",false);
    }
}
static void diag_hit(const Step *s) {
    if(!s)return;
    for(const wchar_t *p=s->name;*p;p++){
        if(!_wcsnicmp(p,L"dia de sorte",12)||!_wcsnicmp(p,L"dia da sorte",12)){
            diag_capture(false);return;
        }
    }
}
static void diag_maintain(bool close_panel) {
    uint64_t now=GetTickCount64();
    if(!close_panel&&now-diag_last_prune<15000)return;
    diag_last_prune=now;
    for(int who=0;who<AG_COUNT;who++){
        wchar_t dir[1024];
        if(diag_dir(who,dir,false))diag_prune(dir,close_panel?0:5);
        if(close_panel)diag_enabled[who]=false;
    }
}
static void diag_toggle(int who) {
    wchar_t dir[1024];
    if(diag_enabled[who]){
        diag_enabled[who]=false;
        if(diag_dir(who,dir,false))diag_prune(dir,0);
        agent_local_note(L"Capturas de diagnóstico desligadas.",0);
    }else if(agents[who].connected&&diag_dir(who,dir,true)&&diag_prune(dir,0)){
        diag_enabled[who]=true;
        agent_local_note(L"Capturas temporárias ligadas para este agente.",1);
    }else agent_local_note(L"Não foi possível ativar as capturas de diagnóstico.",-1);
}
static bool diag_test(void) {
    wchar_t temp[MAX_PATH],dir[MAX_PATH],path[1100];
    DWORD n=GetTempPathW(MAX_PATH,temp);
    if(!n||n>=MAX_PATH||!GetTempFileNameW(temp,L"j5d",0,dir))return false;
    if(!DeleteFileW(dir)||!CreateDirectoryW(dir,NULL))return false;
    int old_w=w,old_h=h;w=h=8;
    bool ok=true;
    for(unsigned i=0;i<6;i++){
        if(swprintf(path,1100,L"%ls\\j5diag-1-%u.bmp",dir,i)<0||!diag_bmp(path)){
            ok=false;break;
        }
    }
    if(ok){
        swprintf(path,1100,L"%ls\\j5diag-1-0.bmp",dir);
        HANDLE file=CreateFileW(path,FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ,NULL,
                                OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
        FILETIME clock;GetSystemTimeAsFileTime(&clock);
        uint64_t ticks=diag_filetime(clock)-601ULL*10000000;
        clock=(FILETIME){(DWORD)ticks,(DWORD)(ticks>>32)};
        ok=file!=INVALID_HANDLE_VALUE&&SetFileTime(file,&clock,NULL,NULL);
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
        if(ok)ok=diag_prune(dir,5)&&GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES;
    }
    if(ok){
        swprintf(path,1100,L"%ls\\j5diag-1-5.bmp",dir);
        WIN32_FILE_ATTRIBUTE_DATA info;
        ok=GetFileAttributesExW(path,GetFileExInfoStandard,&info)&&
            info.nFileSizeLow==sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+8*8*4;
    }
    bool removed=diag_prune(dir,0);
    ok=RemoveDirectoryW(dir)&&removed&&ok;w=old_w;h=old_h;
    return ok;
}
