/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
/* Local library. Its files are user data, never installed beside the executable. */
#include "flow_library_export.inc"

enum { LIB_FLOW, LIB_BLOCK, LIB_COMMAND, LIB_COUNT };
static const wchar_t *const library_category[]={L"Fluxos",L"Blocos",L"Comandos"};
static const wchar_t *const library_ext[]={L".j5fluxo",L".j5bloco",L".j5acao"};
static const wchar_t library_marker[]=L"Banco-Scrcpy-J5-v1.txt";
static wchar_t library_root[MAX_PATH];

static bool library_path(wchar_t *out,const wchar_t *a,const wchar_t *b) {
    int n=swprintf(out,MAX_PATH,L"%ls%ls%ls",a,*a&&a[wcslen(a)-1]==L'\\'?L"":L"\\",b);
    return n>0&&n<MAX_PATH;
}
static bool library_dir(const wchar_t *p,bool make){
    if(make&&!CreateDirectoryW(p,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    DWORD a=GetFileAttributesW(p);
    return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
static bool library_local(const wchar_t *p){
    if(wcslen(p)<3||p[1]!=L':'||p[2]!=L'\\'||wcschr(p+2,L':'))return false;
    wchar_t drive[]={p[0],L':',L'\\',0};
    UINT t=GetDriveTypeW(drive);
    return t==DRIVE_FIXED||t==DRIVE_REMOVABLE;
}
static bool library_operating_folder(const wchar_t *p){
    wchar_t app[MAX_PATH],*leaf=NULL,full[MAX_PATH];
    DWORD n=GetModuleFileNameW(NULL,app,MAX_PATH);
    if(!n||n>=MAX_PATH)return true;
    wchar_t *slash=wcsrchr(app,L'\\');if(!slash)return true;*slash=0;
    n=GetFullPathNameW(p,MAX_PATH,full,&leaf);
    if(!n||n>=MAX_PATH)return true;
    size_t size=wcslen(app);
    return !_wcsnicmp(app,full,size)&&(!full[size]||full[size]==L'\\');
}
static bool library_config(wchar_t *cfg){
    wchar_t home[MAX_PATH];
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",home,MAX_PATH);
    return n&&n<MAX_PATH&&library_local(home)&&library_path(cfg,home,L"Scrcpy-J5-Banco-v1.path");
}
static bool library_marker_ok(const wchar_t *p) {
    wchar_t file[MAX_PATH];char text[17];
    if(!library_path(file,p,library_marker)||!agent_regular(file,false))return false;
    FILE *a=_wfopen(file,L"rb");if(!a)return false;
    bool ok=fread(text,1,sizeof(text),a)==15&&!memcmp(text,"SCRCPY-J5-DB-1\n",15)&&!ferror(a);
    fclose(a);return ok;
}
static bool library_connected(void){
    if(!library_root[0]){
        wchar_t path[MAX_PATH],candidate[MAX_PATH];
        if(library_config(path)&&agent_regular(path,false)){
            FILE *a=_wfopen(path,L"rb");
            if(a){
                size_t count=fread(candidate,sizeof(*candidate),MAX_PATH,a);
                if(count>1&&count<MAX_PATH&&!ferror(a)&&fgetc(a)==EOF&&
                    candidate[count-1]==0&&wcslen(candidate)==count-1)
                    wcscpy(library_root,candidate);
                fclose(a);
            }
        }
    }
    return library_root[0]&&library_local(library_root)&&!library_operating_folder(library_root)&&
           library_dir(library_root,false)&&library_marker_ok(library_root);
}
static bool library_store_root(const wchar_t *root){
    wchar_t path[MAX_PATH],dir[MAX_PATH],temp[MAX_PATH];
    if(!library_config(path))return false;
    wcscpy(dir,path);wchar_t *end=wcsrchr(dir,L'\\');if(!end)return false;end[1]=0;
    if(!GetTempFileNameW(dir,L"j5l",0,temp))return false;
    FILE *a=_wfopen(temp,L"wb");
    bool ok=a&&fwrite(root,sizeof(*root),wcslen(root)+1,a)==wcslen(root)+1;
    if(a&&fclose(a))ok=false;
    if(ok)ok=MoveFileExW(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    if(!ok)DeleteFileW(temp);
    return ok;
}
static void library_choose_folder(void){
    BROWSEINFOW picker={.hwndOwner=win,.lpszTitle=L"Escolha a pasta para guardar o banco, fora da versão do scrcpy.",
                         .ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE};
    HRESULT hr=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
    if(FAILED(hr)){result_note(L"Não foi possível abrir o seletor de pastas.",-1);return;}
    PIDLIST_ABSOLUTE id=SHBrowseForFolderW(&picker);
    wchar_t choice[MAX_PATH],root[MAX_PATH],path[MAX_PATH];
    bool got=id&&SHGetPathFromIDListW(id,choice);
    if(id)CoTaskMemFree(id);
    CoUninitialize();
    if(!id)return;
    if(!got||!library_local(choice)){
        result_note(L"Escolha uma pasta em um disco local do notebook.",-1);return;
    }
    if(library_marker_ok(choice))wcscpy(root,choice);
    else if(!library_path(root,choice,L"Banco Scrcpy J5"))root[0]=0;
    if(!root[0]||wcslen(root)>135||library_operating_folder(root)){
        result_note(L"Escolha um caminho mais curto e fora da pasta do scrcpy.",-1);return;
    }
    DWORD attrs=GetFileAttributesW(root);
    if(attrs==INVALID_FILE_ATTRIBUTES){
        if(!library_dir(root,true)||!library_path(path,root,library_marker)||
           !agent_write(path,"SCRCPY-J5-DB-1\n",15,CREATE_NEW)){
            result_note(L"Não foi possível criar o banco na pasta escolhida.",-1);return;
        }
    }
    if(!library_dir(root,false)||!library_marker_ok(root)){
        result_note(L"Já existe uma pasta com esse nome que não é um banco do scrcpy.",-1);return;
    }
    const wchar_t *const sub[]={L"Fluxos",L"Blocos",L"Comandos",L"Imagens",L"Logica dos fluxos"};
    for(size_t i=0;i<sizeof(sub)/sizeof(*sub);i++)
        if(!library_path(path,root,sub[i])||!library_dir(path,true)){
            result_note(L"Não foi possível preparar as pastas do banco.",-1);return;
        }
    wcscpy(library_root,root);
    if(library_store_root(root))result_note(L"Banco local conectado. O programa vai lembrar a pasta.",1);
    else result_note(L"Banco conectado nesta sessão. Não foi possível lembrar o caminho.",1);
}
static bool library_pick(wchar_t *p,int category,bool from_library){
    if(!from_library)return choose_document(p,false,false,category==LIB_BLOCK);
    wchar_t dir[MAX_PATH];
    if(!library_path(dir,library_root,library_category[category])||!library_dir(dir,false))return false;
    const wchar_t *filter=category==LIB_FLOW?L"Fluxos (*.j5fluxo)\0*.j5fluxo\0\0":
                          category==LIB_BLOCK?L"Blocos (*.j5bloco)\0*.j5bloco\0\0":
                                               L"Comandos (*.j5acao)\0*.j5acao\0\0";
    OPENFILENAMEW dialog={.lStructSize=sizeof(dialog),.hwndOwner=win,.lpstrFile=p,.nMaxFile=MAX_PATH,
                         .lpstrFilter=filter,.lpstrInitialDir=dir,.lpstrTitle=L"Escolher item do banco local",
                         .Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT};
    /* Prefix the folder so Windows opens the bank, not the last unrelated folder. */
    if(!library_path(p,dir,L""))return false;
    if(!GetOpenFileNameW(&dialog))return false;
    wchar_t canonical[MAX_PATH],*leaf=NULL;
    DWORD n=GetFullPathNameW(p,MAX_PATH,canonical,&leaf);
    if(!n||n>=MAX_PATH||!leaf||leaf==canonical||wcschr(leaf,L':')||!agent_regular(p,false))return false;
    const wchar_t *ext=wcsrchr(leaf,L'.');
    if(!ext||_wcsicmp(ext,library_ext[category]))return false;
    leaf[-1]=0;
    if(_wcsicmp(canonical,dir)){
        result_note(L"Selecione um arquivo da pasta do banco escolhida no menu.",-1);return false;
    }
    return true;
}

typedef struct { int type; wchar_t name[64]; } LibraryTarget;
typedef struct { char magic[8]; int w,h; uint32_t step_bytes; LibraryTarget dest[2]; } LibraryCommand;
static const char library_action_magic[8]={'J','5','A','C','A','O','1',0};
/* Validate a stand-alone command while reserving the two document-specific
 * branch references for resolution when it's inserted. */
static bool library_check_command(const LibraryCommand *meta,Step *row){
    if(memcmp(meta->magic,library_action_magic,sizeof(meta->magic))||
       meta->step_bytes!=sizeof(Step)||row->type<IMAGE||row->type>PASTE_TEXT||
       row->type==BLOCK||row->type==BLOCK_END||row->type==LOOP||
       !wmemchr(row->loop_file,0,1024)||meta->w<4||meta->w>LIM||meta->h<4||meta->h>LIM)return false;
    int *refs[]={&row->yes,&row->no},saved[]={row->yes,row->no};
    for(int i=0;i<2;i++)if(!wmemchr(meta->dest[i].name,0,64)||
       (saved[i]>0&&(!meta->dest[i].name[0]||meta->dest[i].type<IMAGE||
        meta->dest[i].type>PASTE_TEXT||meta->dest[i].type==BLOCK_END)))return false;
    int type=row->type;
    if(type==GO_TO&&!row->loop_file[0]&&saved[0]<=0)return false;
    for(int i=0;i<2;i++)if(*refs[i]>0)*refs[i]=i?ON_MISS_NEXT:-1;
    Flow probe={.w=meta->w,.h=meta->h,.n=1,.allocated=1,.s=row};
    /* A local GO_TO needs a different row. Check the common fields on a
       neutral action, preserving the real target for insertion. */
    bool local_goto=type==GO_TO&&!row->loop_file[0];
    if(local_goto){row->type=DELAY;row->yes=-1;}
    bool ok=(!local_goto||row->name[0])&&valid(&probe);
    row->type=type;row->yes=saved[0];row->no=saved[1];
    return ok;
}
static bool library_publish_command(const wchar_t *path,const wchar_t *folder,const LibraryCommand *meta,const Step *row){
    wchar_t temp[MAX_PATH];
    if(!GetTempFileNameW(folder,L"j5c",0,temp))return false;
    FILE *a=_wfopen(temp,L"wb");
    bool ok=a&&fwrite(meta,sizeof(*meta),1,a)==1&&fwrite(row,sizeof(*row),1,a)==1;
    if(a&&fclose(a))ok=false;
    if(ok)ok=MoveFileExW(temp,path,MOVEFILE_WRITE_THROUGH);
    if(!ok)DeleteFileW(temp);
    return ok;
}
static bool library_insert_command(const LibraryCommand *meta,Step *row){
    if(!library_check_command(meta,row)||!clipboard_resolution(meta->w,meta->h))return false;
    int at=clipboard_insert_at(false),owner=clipboard_owner_at(at);
    int *refs[]={&row->yes,&row->no};
    for(int i=0;i<2;i++)if(*refs[i]>0){
        const LibraryTarget *target=&meta->dest[i];
        int ref=named_clip_ref(target->name,target->type,owner);
        if(ref<=0){
            result_note(L"Destino não encontrado ou duplicado neste bloco. Confira o nome antes de inserir.",-1);
            return false;
        }
        *refs[i]=ref;
    }
    if(!reserve_extra(1))return false;
    Undo *u=snapshot();if(!u)return false;
    shift_for_insert(at);
    memmove(f.s+at+1,f.s+at,(size_t)(f.n-at)*sizeof(Step));
    if(row->yes>at)row->yes++;
    if(row->no>at)row->no++;
    f.s[at]=*row;f.n++;sel=at;selected_end=-1;include_after_marker();
    if(!f.w){f.w=meta->w;f.h=meta->h;}
    if(!valid_blocks(&f)||!loops_stay_valid()||(row->type==GO_TO&&!valid_goto(&f,at))){
        restore_snapshot(u);undo_free(u);
        result_note(L"Este ponto de inserção deixaria um salto, bloco ou loop inválido.",-1);
        return false;
    }
    for(int b=owner;b>=0;b=block_owner(b))f.s[b].dir=1;
    remember(u);failed_row=-1;list();show_fields();
    result_note(L"Comando inserido. A cópia do banco ficou intacta.",1);return true;
}

static void library_slug(wchar_t slug[33],const wchar_t *name){
    size_t n=0;
    for(size_t i=0;name[i]&&n<32;i++){
        wchar_t c=name[i];
        if(c>=0xD800&&c<=0xDFFF){if(c<=0xDBFF&&n<31&&name[i+1]>=0xDC00&&name[i+1]<=0xDFFF){
            slug[n++]=c;slug[n++]=name[++i];
        }continue;}
        slug[n++]=c<32||wcschr(L"<>:\"/\\|?*",c)?L'_':c;
    }
    while(n&&(slug[n-1]==L' '||slug[n-1]==L'.'))n--;
    if(!n){wcscpy(slug,L"Sem nome");return;}
    slug[n]=0;
}
static bool library_destinations(const wchar_t *logic,const LibraryCommand *m){
    wchar_t path[MAX_PATH],a[410],b[410],json[1000];char utf8[4000];
    agent_json(a,410,m->dest[0].name);agent_json(b,410,m->dest[1].name);
    int n=swprintf(json,1000,L"{\"se_encontrar\":{\"nome\":\"%ls\",\"tipo_id\":%d},\"se_nao_encontrar\":{\"nome\":\"%ls\",\"tipo_id\":%d}}\n",
                            a,m->dest[0].type,b,m->dest[1].type);
    if(n<0||!library_path(path,logic,L"destinos-para-reuso.json"))return false;
    int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,json,n,utf8,sizeof(utf8),NULL,NULL);
    return bytes>0&&agent_write(path,utf8,(DWORD)bytes,CREATE_NEW);
}
/* The original appears in the selectable catalogue only after the sidecars
 * were written. Interrupted exports never overwrite a prior revision. */
static bool library_archive(const Flow *g,int category,const wchar_t *title,const LibraryCommand *m){
    wchar_t slug[33],tag[96],leaf[105],logic_base[MAX_PATH],image_base[MAX_PATH],logic[MAX_PATH],
            images[MAX_PATH],folder[MAX_PATH],native[MAX_PATH];
    SYSTEMTIME now;GetLocalTime(&now);
    static unsigned sequence;
    library_slug(slug,title);
    swprintf(tag,96,L"%ls - %04u%02u%02u-%02u%02u%02u-%03u-%lu-%u",slug,
        (unsigned)now.wYear,(unsigned)now.wMonth,(unsigned)now.wDay,(unsigned)now.wHour,
        (unsigned)now.wMinute,(unsigned)now.wSecond,(unsigned)now.wMilliseconds,
        (unsigned long)GetCurrentProcessId(),++sequence);
    swprintf(leaf,105,L"%ls%ls",tag,library_ext[category]);
    if(!library_path(logic_base,library_root,L"Logica dos fluxos")||!library_dir(logic_base,false)||
       !library_path(image_base,library_root,L"Imagens")||!library_dir(image_base,false)||
       !library_path(folder,library_root,library_category[category])||!library_dir(folder,false)||
       !library_path(logic,logic_base,tag)||!library_path(images,image_base,tag)||!library_path(native,folder,leaf)||
       !CreateDirectoryW(logic,NULL)||!CreateDirectoryW(images,NULL))return false;
    if(!library_export_metadata(g,title,logic,images)||(m&&!library_destinations(logic,m)))return false;
    return m?library_publish_command(native,folder,m,g->s):write_export_flow(native,g);
}
static bool library_external_link(const Flow *g){
    for(int i=0;i<g->n;i++)if((g->s[i].type==LOOP||g->s[i].type==GO_TO)&&g->s[i].loop_file[0])return true;
    return false;
}
static void library_receive(int category,bool current_file){
    wchar_t path[1024]=L"",title[110]=L"";
    Flow imported={0};const Flow *g=&imported;
    if(current_file){
        g=&f;store_fields();
        if(g->collection!=(category==LIB_BLOCK)||!valid(g)){
            result_note(L"Confira o tipo, os recortes e os destinos antes de guardar.",-1);return;
        }
        if(flow_file[0])loop_basename(title,110,flow_file);
        else wcscpy(title,g->collection?L"Bloco de fluxos sem nome":L"Fluxo sem nome");
    }else{
        if(!library_pick(path,category,false))return;
        if(!read_document(path,&imported,category==LIB_BLOCK)){
            result_note(L"Arquivo inválido ou incompatível. Não foi guardado.",-1);flow_dispose(&imported);return;
        }
        loop_basename(title,110,path);
    }
    wchar_t *ext=wcsrchr(title,L'.');
    if(ext&&!_wcsicmp(ext,library_ext[category]))*ext=0;
    bool external=library_external_link(g);
    if(external&&MessageBoxW(win,L"O item contém links para outros arquivos. Eles continuarão apontando para os arquivos originais; mantenha esses destinos no mesmo lugar. Guardar assim?",
                L"Destinos externos no fluxo",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES){flow_dispose(&imported);return;}
    bool ok=library_archive(g,category,title,NULL);
    flow_dispose(&imported);
    result_note(ok?L"Guardado no banco com recortes e lógica. O original não foi alterado.":
                   L"Não foi possível concluir o registro. Nenhuma versão anterior foi substituída.",ok?1:-1);
}
static void library_save_action(void){
    Step *active=current();
    if(!active||selected_end>=0||active->type==BLOCK||active->type==BLOCK_END)return;
    if(active->type==LOOP){result_note(L"Guarde o fluxo ou bloco inteiro para levar o intervalo do loop junto.",-1);return;}
    if(!f.w&&!capture())return;
    store_fields();
    Step *row=malloc(sizeof(*row));if(!row)return;
    *row=*active;
    LibraryCommand m={.w=f.w,.h=f.h,.step_bytes=sizeof(Step)};
    memcpy(m.magic,library_action_magic,sizeof(m.magic));
    int refs[]={row->yes,row->no};
    for(int i=0;i<2;i++)if(refs[i]>0&&refs[i]<=f.n){
        const Step *dest=&f.s[refs[i]-1];
        m.dest[i].type=dest->type;wcscpy(m.dest[i].name,dest->name);
    }
    if(!library_check_command(&m,row)){
        free(row);result_note(L"Preencha o comando e dê nomes aos destinos antes de guardar.",-1);return;
    }
    if(row->type==GO_TO&&row->loop_file[0]&&
       MessageBoxW(win,L"O comando continuará apontando para o fluxo externo no caminho atual. Guardar assim?",
           L"Destino externo",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES){free(row);return;}
    Flow g={.w=f.w,.h=f.h,.n=1,.allocated=1,.s=row};
    bool ok=library_archive(&g,LIB_COMMAND,row->name,&m);
    free(row);
    result_note(ok?L"Comando guardado no banco; o original não foi alterado.":L"Não foi possível guardar o comando.",ok?1:-1);
}
static void library_add(int category){
    wchar_t path[MAX_PATH]=L"";
    if(!library_pick(path,category,true))return;
    if(category==LIB_COMMAND){
        FILE *a=_wfopen(path,L"rb");
        LibraryCommand m;Step *row=malloc(sizeof(*row));
        bool valid_file=a&&row&&fread(&m,sizeof(m),1,a)==1&&fread(row,sizeof(*row),1,a)==1&&
                         fgetc(a)==EOF&&!ferror(a)&&library_check_command(&m,row);
        if(a)fclose(a);
        if(valid_file)library_insert_command(&m,row);
        else result_note(L"Comando do banco inválido ou incompatível.",-1);
        free(row);return;
    }
    Flow g={0};
    bool read=read_document(path,&g,category==LIB_BLOCK);
    bool ok=read&&insert_saved_rows(&g);
    flow_dispose(&g);
    result_note(ok?L"Inserido como cópia. O banco e o arquivo original não foram alterados.":
                  L"Não foi possível inserir. Confira a resolução e os intervalos dos loops.",ok?1:-1);
}
static void library_menu(void){
    HMENU m=CreatePopupMenu();if(!m)return;
    bool connected=library_connected();
    int disabled=connected?0:MF_GRAYED;
    AppendMenuW(m,MF_STRING,1,L"Escolher ou reconectar pasta…");
    AppendMenuW(m,MF_STRING|disabled,2,L"Abrir pasta do banco");
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING|disabled|(f.n?0:MF_GRAYED),3,f.collection?L"Guardar bloco de fluxos atual":L"Guardar fluxo atual");
    AppendMenuW(m,MF_STRING|disabled,4,L"Guardar fluxo de um arquivo…");
    AppendMenuW(m,MF_STRING|disabled,5,L"Guardar bloco de fluxos de um arquivo…");
    Step *s=current();
    AppendMenuW(m,MF_STRING|disabled|(s&&s->type!=BLOCK&&s->type!=BLOCK_END&&selected_end<0?0:MF_GRAYED),
                6,L"Guardar comando selecionado");
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING|disabled,7,L"Adicionar fluxo do banco…");
    AppendMenuW(m,MF_STRING|disabled,8,L"Adicionar bloco de fluxos do banco…");
    AppendMenuW(m,MF_STRING|disabled,9,L"Adicionar comando do banco…");
    UINT action=popup_for(HLIBRARY,m);
    if(action==1){library_choose_folder();return;}
    if(!action||!library_connected())return;
    if(action==2){
        if((INT_PTR)ShellExecuteW(win,L"explore",library_root,NULL,NULL,SW_SHOWNORMAL)<=32)
            result_note(L"Não foi possível abrir a pasta do banco.",-1);
    }else if(action==3)library_receive(f.collection?LIB_BLOCK:LIB_FLOW,true);
    else if(action==4||action==5)library_receive(action==4?LIB_FLOW:LIB_BLOCK,false);
    else if(action==6)library_save_action();
    else if(action>=7&&action<=9)library_add((int)action-7);
}
