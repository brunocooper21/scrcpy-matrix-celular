/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
/* Owner drawing changes appearance only; Win32 keeps focus, navigation,
 * command dispatch, checkbox state and submenu ownership. */
#define MT_BG RGB(0,0,0)
#define MT_INK RGB(98,234,125)
#define MT_DIM RGB(88,133,98)
#define MT_EDGE RGB(34,146,64)
#define MT_HOT RGB(12,49,23)
#define MT_ERROR RGB(255,110,120)
#define MT_LABEL (DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS)
static void mt_fill(HDC dc,const RECT *r,COLORREF color){
    HBRUSH b=CreateSolidBrush(color);
    if(b){FillRect(dc,r,b);DeleteObject(b);}
}
static void mt_frame(HDC dc,const RECT *r,COLORREF color){
    HBRUSH b=CreateSolidBrush(color);
    if(b){FrameRect(dc,r,b);DeleteObject(b);}
}
static void mt_button(HDC dc,HWND h,RECT r,bool down,bool disabled,bool focused,bool checkbox){
    int saved=SaveDC(dc);
    mt_fill(dc,&r,down&&!disabled?MT_HOT:MT_BG);
    SetTextColor(dc,disabled?MT_DIM:MT_INK);
    SetBkMode(dc,TRANSPARENT);
    HFONT font=(HFONT)SendMessageW(h,WM_GETFONT,0,0);
    if(font)SelectObject(dc,font);
    wchar_t label[192];GetWindowTextW(h,label,192);
    if(checkbox){
        RECT box={r.left+2,r.top+(r.bottom-r.top-13)/2,r.left+15,r.top+(r.bottom-r.top-13)/2+13};
        mt_frame(dc,&box,disabled?MT_DIM:MT_EDGE);
        if(SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED)
            DrawTextW(dc,L"✓",-1,&box,MT_LABEL|DT_CENTER);
        r.left+=20;
        DrawTextW(dc,label,-1,&r,MT_LABEL|DT_LEFT);
    }else{
        mt_frame(dc,&r,disabled?MT_DIM:MT_EDGE);
        InflateRect(&r,-3,-2);
        DrawTextW(dc,label,-1,&r,MT_LABEL|DT_CENTER);
    }
    if(focused){InflateRect(&r,-1,-1);DrawFocusRect(dc,&r);}
    RestoreDC(dc,saved);
}
static LRESULT CALLBACK mt_checkbox(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
    (void)id;(void)data;
    if(m==WM_PAINT||m==WM_PRINTCLIENT){
        PAINTSTRUCT ps;
        HDC dc=m==WM_PAINT?BeginPaint(h,&ps):(HDC)w;
        RECT r;GetClientRect(h,&r);
        mt_button(dc,h,r,(SendMessageW(h,BM_GETSTATE,0,0)&BST_PUSHED)!=0,
                  !IsWindowEnabled(h),GetFocus()==h,true);
        if(m==WM_PAINT)EndPaint(h,&ps);
        return 0;
    }
    LRESULT result=DefSubclassProc(h,m,w,l);
    if(m==BM_SETCHECK||m==BM_SETSTATE||m==WM_SETFOCUS||m==WM_KILLFOCUS||m==WM_ENABLE)
        InvalidateRect(h,NULL,FALSE);
    return result;
}
typedef struct MatrixMenuItem{
    struct MatrixMenuItem *next;
    bool separator,submenu;
    wchar_t title[256];
} MatrixMenuItem;
static void mt_menu_prepare(HMENU m,MatrixMenuItem **head,HBRUSH brush){
    MENUINFO colors={.cbSize=sizeof(colors),.fMask=MIM_BACKGROUND,.hbrBack=brush};
    SetMenuInfo(m,&colors);
    int count=GetMenuItemCount(m);
    for(int i=0;i<count;i++){
        MatrixMenuItem *p=calloc(1,sizeof(*p));
        if(!p)continue;
        MENUITEMINFOW q={.cbSize=sizeof(q),.fMask=MIIM_FTYPE|MIIM_STRING|MIIM_SUBMENU,
                         .dwTypeData=p->title,.cch=255};
        if(!GetMenuItemInfoW(m,i,TRUE,&q)){free(p);continue;}
        p->separator=(q.fType&MFT_SEPARATOR)!=0;p->submenu=q.hSubMenu!=NULL;
        if(q.hSubMenu)mt_menu_prepare(q.hSubMenu,head,brush);
        q.fMask=MIIM_FTYPE|MIIM_DATA;
        q.fType|=MFT_OWNERDRAW;
        q.dwItemData=(ULONG_PTR)p;
        if(!SetMenuItemInfoW(m,i,TRUE,&q)){free(p);continue;}
        p->next=*head;*head=p;
    }
}
static UINT mt_popup(HMENU m,UINT flags,int x,int y,int reserved,HWND owner,const RECT *r){
    MatrixMenuItem *items=NULL;
    mt_menu_prepare(m,&items,(HBRUSH)GetStockObject(BLACK_BRUSH));
    UINT v=TrackPopupMenu(m,flags,x,y,reserved,owner,r);
    /* The callers destroy this menu immediately after tracking returns. */
    while(items){MatrixMenuItem *next=items->next;free(items);items=next;}
    return v;
}
static void mt_draw_menu(const DRAWITEMSTRUCT *d){
    const MatrixMenuItem *p=(const MatrixMenuItem *)d->itemData;
    RECT r=d->rcItem;
    HDC dc=d->hDC;
    bool hot=(d->itemState&ODS_SELECTED)!=0;
    mt_fill(dc,&r,hot?MT_HOT:MT_BG);
    if(p->separator){
        RECT line={r.left+5,r.top+(r.bottom-r.top)/2,r.right-5,r.top+(r.bottom-r.top)/2+1};
        mt_fill(dc,&line,MT_EDGE);return;
    }
    int saved=SaveDC(dc);
    SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,d->itemState&(ODS_GRAYED|ODS_DISABLED)?MT_DIM:MT_INK);
    if(hot)mt_frame(dc,&r,MT_EDGE);
    RECT lead=r;lead.right=lead.left+19;
    if(d->itemState&ODS_CHECKED)DrawTextW(dc,L"✓",-1,&lead,MT_LABEL|DT_CENTER);
    if(p->submenu){
        RECT tail=r;tail.left=tail.right-18;DrawTextW(dc,L"›",-1,&tail,MT_LABEL|DT_CENTER);
    }
    r.left+=21;r.right-=18;
    const wchar_t *tab=wcschr(p->title,L'\t');
    if(tab){
        RECT shortcut=r;shortcut.left=shortcut.right-62;
        DrawTextW(dc,tab+1,-1,&shortcut,MT_LABEL|DT_RIGHT);
        r.right=shortcut.left-5;
    }
    DrawTextW(dc,p->title,tab?(int)(tab-p->title):-1,&r,MT_LABEL|DT_LEFT);
    RestoreDC(dc,saved);
}


static LRESULT CALLBACK mt_header(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
    (void)id;(void)data;
    if(m!=WM_PAINT&&m!=WM_PRINTCLIENT)return DefSubclassProc(h,m,w,l);
    PAINTSTRUCT ps;
    HDC dc=m==WM_PAINT?BeginPaint(h,&ps):(HDC)w;
    RECT client;GetClientRect(h,&client);
    mt_fill(dc,&client,MT_BG);
    int saved=SaveDC(dc);
    SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,MT_INK);
    int n=Header_GetItemCount(h);
    for(int i=0;i<n;i++){
        RECT r;wchar_t title[100]={0};
        HDITEMW ci={.mask=HDI_TEXT,.pszText=title,.cchTextMax=100};
        if(!Header_GetItemRect(h,i,&r)||!SendMessageW(h,HDM_GETITEMW,i,(LPARAM)&ci))continue;
        mt_frame(dc,&r,MT_EDGE);r.left+=5;r.right-=3;
        DrawTextW(dc,title,-1,&r,MT_LABEL|DT_LEFT);
    }
    RestoreDC(dc,saved);
    if(m==WM_PAINT)EndPaint(h,&ps);
    return 0;
}
