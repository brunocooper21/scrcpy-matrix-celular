/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
/* Native modeless schedule editor. Opening/closing this window never arms it. */
enum {
    AGUI_LIST=600, AGUI_TIME, AGUI_ADD, AGUI_REMOVE, AGUI_UP, AGUI_DOWN,
    AGUI_ARM, AGUI_PAUSE, AGUI_CLOSE, AGUI_CLOCK, AGUI_MSG, AGUI_PATH, AGUI_DATE
};
static HWND agenda_win;
static int agenda_ui_count=-1;

static bool agenda_ui_parse_time(const wchar_t *str,int *out){
    if(wcslen(str)!=5||str[2]!=L':')return false;
    for(int i=0;i<5;i++)if(i!=2&&(str[i]<L'0'||str[i]>L'9'))return false;
    int hh=(str[0]-L'0')*10+str[1]-L'0',mm=(str[3]-L'0')*10+str[4]-L'0';
    if(hh>=24||mm>=60)return false;
    *out=hh*60+mm;
    return true;
}
/* Gregorian calendar with day zero matching the Windows FILETIME epoch.
 * No UTC or daylight-saving conversion of the date the user typed. */
static int64_t agenda_ui_year_days(int year){
    int prior=year-1;
    return 365LL*prior+prior/4-prior/100+prior/400;
}
static int agenda_ui_month_days(int year,int month){
    static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return days[month-1]+(month==2&&year%4==0&&(year%100!=0||year%400==0));
}
static bool agenda_ui_parse_date(const wchar_t *str,int64_t *out){
    if(!*str){*out=-1;return true;}
    if(wcslen(str)!=10||str[2]!=L'/'||str[5]!=L'/')return false;
    for(int i=0;i<10;i++)if(i!=2&&i!=5&&(str[i]<L'0'||str[i]>L'9'))return false;
    int day=(str[0]-L'0')*10+str[1]-L'0',month=(str[3]-L'0')*10+str[4]-L'0',year=0;
    for(int i=6;i<10;i++)year=year*10+str[i]-L'0';
    if(year<1601||month<1||month>12||day<1||day>agenda_ui_month_days(year,month))return false;
    int64_t ordinal=agenda_ui_year_days(year)-agenda_ui_year_days(1601)+day-1;
    for(int m=1;m<month;m++)ordinal+=agenda_ui_month_days(year,m);
    *out=ordinal;return true;
}
static void agenda_ui_format_date(int64_t ordinal,wchar_t *out,size_t n){
    if(ordinal==-1){swprintf(out,n,L"Só horário");return;}
    int64_t absolute=ordinal+agenda_ui_year_days(1601);
    if(ordinal<0||absolute>=agenda_ui_year_days(10000)){swprintf(out,n,L"Data inválida");return;}
    int lo=1601,hi=10000;
    while(lo+1<hi){
        int mid=lo+(hi-lo)/2;
        if(agenda_ui_year_days(mid)<=absolute)lo=mid;else hi=mid;
    }
    int remaining=(int)(absolute-agenda_ui_year_days(lo)),month=1;
    while(remaining>=agenda_ui_month_days(lo,month))remaining-=agenda_ui_month_days(lo,month++);
    swprintf(out,n,L"%02d/%02d/%04d",remaining+1,month,lo);
}
static const wchar_t *agenda_ui_basename(const wchar_t *path){
    const wchar_t *slash=wcsrchr(path,L'\\'),*posix=wcsrchr(path,L'/');
    if(!slash||(posix&&posix>slash))slash=posix;
    return slash?slash+1:path;
}
static void agenda_ui_msg(const wchar_t *text){
    if(agenda_win)SetDlgItemTextW(agenda_win,AGUI_MSG,text);
}
static int agenda_ui_selection(void){
    if(!agenda_win)return -1;
    return ListView_GetNextItem(GetDlgItem(agenda_win,AGUI_LIST),-1,LVNI_SELECTED);
}
static void agenda_ui_list_text(HWND list,int row,int column,const wchar_t *value){
    wchar_t before[J5_SCHEDULE_PATH]=L"";
    LVITEMW cell={.iSubItem=column,.pszText=before,.cchTextMax=J5_SCHEDULE_PATH};
    SendMessageW(list,LVM_GETITEMTEXTW,row,(LPARAM)&cell);
    if(wcscmp(before,value)){
        cell.pszText=(wchar_t *)value;
        SendMessageW(list,LVM_SETITEMTEXTW,row,(LPARAM)&cell);
    }
}
static void agenda_ui_buttons(void){
    if(!agenda_win)return;
    int row=agenda_ui_selection();
    bool locked=agenda_locked(),selected=row>=0&&row<agenda.count;
    EnableWindow(GetDlgItem(agenda_win,AGUI_ADD),!locked);
    EnableWindow(GetDlgItem(agenda_win,AGUI_TIME),!locked);
    EnableWindow(GetDlgItem(agenda_win,AGUI_DATE),!locked);
    EnableWindow(GetDlgItem(agenda_win,AGUI_REMOVE),!locked&&selected);
    EnableWindow(GetDlgItem(agenda_win,AGUI_UP),!locked&&selected&&row>0);
    EnableWindow(GetDlgItem(agenda_win,AGUI_DOWN),!locked&&selected&&row+1<agenda.count);
    EnableWindow(GetDlgItem(agenda_win,AGUI_ARM),!locked&&agenda.count>0);
    EnableWindow(GetDlgItem(agenda_win,AGUI_PAUSE),locked);
    const wchar_t *path=selected?agenda.items[row].path:L"";
    wchar_t before[J5_SCHEDULE_PATH]=L"";
    GetDlgItemTextW(agenda_win,AGUI_PATH,before,J5_SCHEDULE_PATH);
    if(wcscmp(before,path))SetDlgItemTextW(agenda_win,AGUI_PATH,path);
}
static void agenda_ui_refresh(void){
    if(!agenda_win)return;
    HWND list=GetDlgItem(agenda_win,AGUI_LIST);
    if(!list)return;
    SYSTEMTIME now;GetLocalTime(&now);
    wchar_t clock[96],before[96]=L"";
    swprintf(clock,96,L"Relógio do notebook: %02u/%02u/%04u  %02u:%02u:%02u",
             now.wDay,now.wMonth,now.wYear,now.wHour,now.wMinute,now.wSecond);
    GetDlgItemTextW(agenda_win,AGUI_CLOCK,before,96);
    if(wcscmp(before,clock))SetDlgItemTextW(agenda_win,AGUI_CLOCK,clock);
    if(agenda_ui_count!=agenda.count){
        int select=agenda_ui_selection();
        SendMessageW(list,WM_SETREDRAW,FALSE,0);
        ListView_DeleteAllItems(list);
        for(int i=0;i<agenda.count;i++){
            LVITEMW item={.mask=LVIF_TEXT,.iItem=i,.pszText=L""};
            SendMessageW(list,LVM_INSERTITEMW,0,(LPARAM)&item);
        }
        if(select>=0&&agenda.count){
            if(select>=agenda.count)select=agenda.count-1;
            ListView_SetItemState(list,select,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        }
        agenda_ui_count=agenda.count;
        SendMessageW(list,WM_SETREDRAW,TRUE,0);
        InvalidateRect(list,NULL,TRUE);
    }
    for(int i=0;i<agenda.count;i++){
        const int minute=agenda.items[i].minute_of_day;
        wchar_t hour[16];swprintf(hour,16,L"%02d:%02d",minute/60,minute%60);
        wchar_t date[24];agenda_ui_format_date(agenda.items[i].civil_day,date,24);
        agenda_ui_list_text(list,i,0,date);
        agenda_ui_list_text(list,i,1,hour);
        agenda_ui_list_text(list,i,2,agenda_status(i));
        agenda_ui_list_text(list,i,3,agenda_ui_basename(agenda.items[i].path));
    }
    agenda_ui_buttons();
}
static void agenda_ui_select(int row){
    HWND list=GetDlgItem(agenda_win,AGUI_LIST);
    if(row<0||row>=agenda.count||!list)return;
    ListView_SetItemState(list,row,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    ListView_EnsureVisible(list,row,FALSE);
    agenda_ui_buttons();
}
static bool agenda_ui_date_usable(int64_t day,int minute){
    if(day<0)return true;
    int64_t now=agenda_civil_now();
    if(now<0)agenda_ui_msg(L"Não foi possível ler o relógio do notebook.");
    else if(day*1440+minute<now)
        agenda_ui_msg(L"Essa data e hora já passaram. Escolha uma data futura ou deixe a data em branco.");
    else return true;
    SetFocus(GetDlgItem(agenda_win,AGUI_DATE));
    return false;
}
static void agenda_ui_add(void){
    if(agenda_locked())return;
    wchar_t hour[6]=L"";int minute;
    GetDlgItemTextW(agenda_win,AGUI_TIME,hour,6);
    if(!agenda_ui_parse_time(hour,&minute)){
        agenda_ui_msg(L"Use 24 horas, no formato HH:MM. Exemplo: 08:05.");
        SetFocus(GetDlgItem(agenda_win,AGUI_TIME));return;
    }
    wchar_t date[11]=L"";int64_t day;
    GetDlgItemTextW(agenda_win,AGUI_DATE,date,11);
    if(!agenda_ui_parse_date(date,&day)){
        agenda_ui_msg(L"Data inválida. Use DD/MM/AAAA, por exemplo 09/08/2027, ou deixe em branco.");
        SetFocus(GetDlgItem(agenda_win,AGUI_DATE));return;
    }
    if(!agenda_ui_date_usable(day,minute))return;
    wchar_t path[J5_SCHEDULE_PATH]=L"",folder[J5_SCHEDULE_PATH]=L"";
    DWORD length=GetModuleFileNameW(NULL,folder,J5_SCHEDULE_PATH);
    if(length&&length<J5_SCHEDULE_PATH-7){
        wchar_t *last=wcsrchr(folder,L'\\');
        if(last)wcscpy(last+1,L"Fluxos");else folder[0]=0;
        DWORD attr=folder[0]?GetFileAttributesW(folder):INVALID_FILE_ATTRIBUTES;
        if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY))folder[0]=0;
    }else folder[0]=0;
    OPENFILENAMEW picker={
        .lStructSize=sizeof(picker),.hwndOwner=agenda_win,.lpstrFile=path,.nMaxFile=J5_SCHEDULE_PATH,
        .lpstrTitle=L"Escolher fluxo ou bloco para o horário",
        .lpstrFilter=L"Fluxos e blocos do celular\0*.j5fluxo;*.j5bloco\0Fluxo do celular\0*.j5fluxo\0Bloco do celular\0*.j5bloco\0\0",
        .lpstrInitialDir=folder[0]?folder:NULL,
        .Flags=OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY
    };
    if(!GetOpenFileNameW(&picker)){
        if(CommDlgExtendedError())agenda_ui_msg(L"Não foi possível abrir o seletor de arquivos.");
        return;
    }
    const wchar_t *ext=wcsrchr(agenda_ui_basename(path),L'.');
    bool block=ext&&_wcsicmp(ext,L".j5bloco")==0;
    if(!block&&(!ext||_wcsicmp(ext,L".j5fluxo"))){
        agenda_ui_msg(L"Selecione um arquivo .j5fluxo ou .j5bloco.");return;
    }
    if(!agenda_ui_date_usable(day,minute))return;
    if(agenda_add_dated(path,minute,block,day)){
        agenda_ui_refresh();agenda_ui_select(agenda.count-1);
        agenda_ui_msg(L"Adicionado. Para repetir um arquivo, adicione-o novamente com outro horário.");
    }else agenda_ui_msg(L"Não foi possível adicionar. Confira se o arquivo é válido e se há espaço.");
}
static HWND agenda_ui_control(HWND pane,const wchar_t *klass,const wchar_t *caption,int id,
                              int x,int y,int width,int height,DWORD style,DWORD ex){
    HWND h=CreateWindowExW(ex,klass,caption,WS_CHILD|WS_VISIBLE|style,x,y,width,height,pane,
        (HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    if(h)SendMessageW(h,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);
    return h;
}
static bool agenda_ui_layout(HWND pane){
    agenda_ui_control(pane,L"STATIC",L"",AGUI_CLOCK,12,10,548,20,SS_LEFT,0);
    agenda_ui_control(pane,L"STATIC",L"Horário (HH:MM)",0,12,41,95,21,SS_LEFT,0);
    HWND time=agenda_ui_control(pane,L"EDIT",L"",AGUI_TIME,108,36,67,25,WS_TABSTOP|ES_AUTOHSCROLL|ES_CENTER,WS_EX_CLIENTEDGE);
    if(!time)return false;
    SendMessageW(time,EM_SETLIMITTEXT,5,0);
    SYSTEMTIME now;GetLocalTime(&now);
    int suggestion=(now.wHour*60+now.wMinute+1)%(24*60);
    wchar_t current_time[6];swprintf(current_time,6,L"%02d:%02d",suggestion/60,suggestion%60);
    SetWindowTextW(time,current_time);
    agenda_ui_control(pane,L"STATIC",L"Data (opcional)",0,188,41,83,21,SS_LEFT,0);
    HWND date=agenda_ui_control(pane,L"EDIT",L"",AGUI_DATE,276,36,104,25,
                                WS_TABSTOP|ES_AUTOHSCROLL|ES_CENTER,WS_EX_CLIENTEDGE);
    if(!date)return false;
    SendMessageW(date,EM_SETLIMITTEXT,10,0);
    SendMessageW(date,EM_SETCUEBANNER,FALSE,(LPARAM)L"DD/MM/AAAA");
    agenda_ui_control(pane,L"BUTTON",L"Adicionar arquivo…",AGUI_ADD,397,36,168,26,WS_TABSTOP,0);
    agenda_ui_control(pane,L"STATIC",L"Data vazia: use só o horário. Data preenchida: execução única naquela data.",0,12,68,553,18,SS_LEFT,0);
    HWND list=agenda_ui_control(pane,WC_LISTVIEWW,L"",AGUI_LIST,12,93,553,196,
        WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS|LVS_NOSORTHEADER,WS_EX_CLIENTEDGE);
    if(!list)return false;
    ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_LABELTIP|LVS_EX_DOUBLEBUFFER);
    const wchar_t *headers[]={L"Data",L"Horário",L"Situação",L"Arquivo / ordem de execução"};
    const int widths[]={100,65,125,240};
    for(int i=0;i<4;i++){
        LVCOLUMNW col={.mask=LVCF_TEXT|LVCF_WIDTH,.cx=widths[i],.pszText=(wchar_t *)headers[i]};
        SendMessageW(list,LVM_INSERTCOLUMNW,i,(LPARAM)&col);
    }
    agenda_ui_control(pane,L"STATIC",L"",AGUI_PATH,12,297,553,18,SS_PATHELLIPSIS,0);
    agenda_ui_control(pane,L"BUTTON",L"Subir",AGUI_UP,12,324,65,28,WS_TABSTOP,0);
    agenda_ui_control(pane,L"BUTTON",L"Descer",AGUI_DOWN,84,324,70,28,WS_TABSTOP,0);
    agenda_ui_control(pane,L"BUTTON",L"Remover",AGUI_REMOVE,161,324,85,28,WS_TABSTOP,0);
    agenda_ui_control(pane,L"BUTTON",L"Armar",AGUI_ARM,259,324,76,28,WS_TABSTOP,0);
    agenda_ui_control(pane,L"BUTTON",L"Pausar / desarmar",AGUI_PAUSE,342,324,146,28,WS_TABSTOP,0);
    agenda_ui_control(pane,L"BUTTON",L"Fechar",AGUI_CLOSE,495,324,70,28,WS_TABSTOP,0);
    agenda_ui_control(pane,L"STATIC",L"",AGUI_MSG,12,365,553,38,SS_LEFT,0);
    return true;
}
static void agenda_ui_close(void){
    if(agenda_win)DestroyWindow(agenda_win);
}
static LRESULT CALLBACK agenda_ui_proc(HWND pane,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:
        agenda_win=pane;agenda_ui_count=-1;
        if(!agenda_ui_layout(pane))return -1;
        agenda_ui_refresh();
        agenda_ui_msg(agenda_locked()?L"Agenda armada. Fechar a janela não desarma.":L"Empates seguem a lista. Sem data, um horário já passado fica para amanhã; uma data passada não é remarcada.");
        SetTimer(pane,1,1000,NULL);
        return 0;
    case WM_TIMER:
        if(wp==1){agenda_ui_refresh();return 0;}
        break;
    case WM_COMMAND: {
        int row=agenda_ui_selection();
        switch(LOWORD(wp)){
        case AGUI_ADD: agenda_ui_add();return 0;
        case AGUI_REMOVE:
            if(row>=0&&!agenda_locked()&&agenda_remove(row))agenda_ui_msg(L"Horário removido da agenda. O arquivo não foi alterado.");
            break;
        case AGUI_UP:case AGUI_DOWN: {
            int to=row+(LOWORD(wp)==AGUI_UP?-1:1);
            if(row>=0&&to>=0&&to<agenda.count&&!agenda_locked()&&agenda_move(row,to)){
                agenda_ui_refresh();agenda_ui_select(to);
                agenda_ui_msg(L"Ordem salva na agenda. Horários diferentes seguem o relógio.");
            }
            break;
        }
        case AGUI_ARM:
            if(!agenda_locked()&&agenda_arm())agenda_ui_msg(L"Agenda armada para uma rodada. Mantenha o scrcpy aberto e o celular conectado. Uma falha encerra a agenda.");
            else agenda_ui_msg(L"Não foi possível armar. Confira os arquivos e se há uma execução em andamento.");
            break;
        case AGUI_PAUSE:
            if(agenda_locked()){agenda_disarm();agenda_ui_msg(L"Agenda desarmada.");}
            break;
        case IDCANCEL:case AGUI_CLOSE:agenda_ui_close();return 0;
        default:return DefWindowProcW(pane,msg,wp,lp);
        }
        agenda_ui_refresh();return 0;
    }
    case WM_NOTIFY: {
        NMHDR *n=(NMHDR *)lp;
        if(n&&n->idFrom==AGUI_LIST&&n->code==LVN_ITEMCHANGED)agenda_ui_buttons();
        break;
    }
    case WM_CLOSE:agenda_ui_close();return 0;
    case WM_DESTROY:
        KillTimer(pane,1);agenda_win=NULL;agenda_ui_count=-1;return 0;
    }
    return DefWindowProcW(pane,msg,wp,lp);
}
static void agenda_open(void){
    if(agenda_win){SetForegroundWindow(agenda_win);return;}
    HINSTANCE inst=GetModuleHandleW(NULL);
    static bool registered;
    if(!registered){
        WNDCLASSW cls={.lpfnWndProc=agenda_ui_proc,.hInstance=inst,
            .lpszClassName=L"ScrcpyJ5Agenda",.hCursor=LoadCursorW(NULL,(LPCWSTR)IDC_ARROW),
            .hbrBackground=(HBRUSH)(COLOR_BTNFACE+1)};
        registered=RegisterClassW(&cls)!=0;
    }
    if(!registered)return;
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN;
    RECT size={0,0,577,406};AdjustWindowRectEx(&size,style,FALSE,WS_EX_TOOLWINDOW|WS_EX_CONTROLPARENT);
    HWND owner=win?GetAncestor(win,GA_ROOT):NULL;
    int width=size.right-size.left,height=size.bottom-size.top,x=CW_USEDEFAULT,y=CW_USEDEFAULT;
    RECT host;
    if(owner&&GetWindowRect(owner,&host)){
        x=host.left+(host.right-host.left-width)/2;y=host.top+(host.bottom-host.top-height)/2;
        MONITORINFO mi={.cbSize=sizeof(mi)};
        if(GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&mi)){
            if(x+width>mi.rcWork.right)x=mi.rcWork.right-width;
            if(y+height>mi.rcWork.bottom)y=mi.rcWork.bottom-height;
            if(x<mi.rcWork.left)x=mi.rcWork.left;
            if(y<mi.rcWork.top)y=mi.rcWork.top;
        }
    }
    HWND pane=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_CONTROLPARENT,L"ScrcpyJ5Agenda",L"Agenda de fluxos",
        style,x,y,width,height,owner,NULL,inst,NULL);
    if(!pane)return;
    ShowWindow(pane,SW_SHOW);SetForegroundWindow(pane);SetFocus(GetDlgItem(pane,AGUI_TIME));
}
/* Call from sc_flow_messages(): explicit panel pumping, same GUI thread as SDL. */
static void agenda_ui_pump(void){
    MSG msg;
    while(agenda_win&&PeekMessageW(&msg,agenda_win,0,0,PM_REMOVE)){
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){agenda_ui_close();break;}
        if(!IsDialogMessageW(agenda_win,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
}
