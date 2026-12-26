/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
#include "flow.h"
#include "screen.h"
#include "android/input.h"
#include "android/keycodes.h"
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <SDL2/SDL_syswm.h>
#include <stdint.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "flow_schedule_core.h"

static void agenda_poll(void);
static void agenda_finished(bool ok);
static bool agenda_is_armed(void);
static void agenda_disarm(void);
static void agenda_ui_pump(void);

enum { ROW_MAX=(INT_MAX-10)/2, SZ=128, LIM=640, PW=124, PH=176, EW=544, EH=577 };
enum { IMAGE=1, DELAY, CLICK, OCR, KEY, CHORD, WRITE, MOVE, PATH, SCROLL, CURCLICK, POSITION, PHONE_BACK, PHONE_RECENT, LOOP, GO_TO, BLOCK, BLOCK_END, PASTE_TEXT };
enum { LIST=101, ADDIMG, ADDWAIT, ADDCLICK, DEL, CAP, CROP, REGION, PICK_POINT,
       CLEAR, TEST, RUN, DRY, STOP, SAVE, OPEN, NAME, TOL, WAIT, YES, NO,
       MODE, ACT, INFO, FIELDS, UP, DOWN, VARX, VARY, ALIGN, IMPORT, HOME, HPLAY, HREC, HSTOP, HMOUSE, HTEXT, HWAIT, HIMG, HLIST, HOPEN, HSAVE, HEDIT, HNEW, HINFO, HCOUNT, HUP, HDOWN, HDEL, HDRY, OCRTEXT, ADDOCR, DETECT, PCLOSE, HCLOSE, UNIT, PICK_A, PICK_B, KEYCAP, DIR, EXTRA, SAVEAS, HSAVEAS, OKAY, LIVE, HPHONE, ADD_BACK_CMD, ADD_RECENT_CMD, VARPOS, JITTER, OCRACT, DPLUS, DMINUS, ADDKEY=300, ADDCHORD, ADDWRITE, ADDMOVE, ADDPATH, ADDSCROLL, ADDSECOND=307, ADDMINUTE, ADDPASTE, ADDRELCLICK };
enum { LCOUNT=200, LFIRST, LLAST, LACTION, LOPEN, LFILE, ADDLOOP=350 };
enum { GDEST=214, GOPEN, GFILE, ADDGOTO=351 };
enum { CLICKWAIT=206, TESTRES, TESTSTAMP, CLICKWAIT_MAX=900000 };
typedef struct { int x,y,w,h; } Box;
typedef struct { Box box; uint32_t pixels[SZ*SZ]; } ImageRef;
enum { IMAGE_SLOTS=3 };
typedef struct {
    int type,tol,ms,yes,no,mode,act,align;
    wchar_t name[64], vx[24], vy[24];
    Box roi, tpl, xy;
    uint32_t pixels[SZ*SZ];
    wchar_t text[160];
    int unit, nk, dir;
    int keys[8];
    Box other;
    int jitter;
    int loop_first,loop_last,loop_count;
    wchar_t loop_file[1024];
    int before_click_ms;
    int drag_flags;
    wchar_t observation[512];
    ImageRef extra_images[IMAGE_SLOTS-1];
} Step;
enum { OBS_CAP=512, DRAG_A=1, DRAG_B=2, DRAG_BOTH=3,
       OBSERVATION=220, PRESS_A=221, PRESS_B=222,
       DELTA_X=223, DELTA_Y=224, DELTA_X_LABEL=225, DELTA_Y_LABEL=226, DELTA_HINT=227,
       CLICK_RELATIVE=3, CLICK_MOUSE_EXACT, CLICK_NAME_OFFSET, CLICK_NAME_EXACT,
       CLICK_IGNORE=236, CLICK_POSITION_LABEL=238, CLICK_JITTER_LABEL=239, DELTA_LIMIT=4096 };
enum { CLICK_SOURCE_MOUSE, CLICK_SOURCE_NAME, CLICK_SOURCE_IMAGE };
static bool click_name(int mode){return mode==2||mode==CLICK_NAME_OFFSET||mode==CLICK_NAME_EXACT;}
static bool click_delta(int mode){return mode==CLICK_RELATIVE||mode==CLICK_NAME_OFFSET;}
static bool click_ignore(int mode){return mode==2||mode==CLICK_MOUSE_EXACT||mode==CLICK_NAME_EXACT;}
static int click_source(int mode){return mode==1?CLICK_SOURCE_IMAGE:click_name(mode)?CLICK_SOURCE_NAME:CLICK_SOURCE_MOUSE;}
static bool live_click_pointer(int *x,int *y);
_Static_assert(offsetof(Step,drag_flags)==68288&&offsetof(Step,extra_images)==69316&&
               sizeof(Step)==200420,"Formato binário das cópias J5");
enum { CROP2=228, CROP3, IMGTEST1, IMGTEST2, IMGTEST3, IMGRES1, IMGRES2, IMGRES3 };
enum { IMAGE_DEFAULT_TOL=5 };
static const int crop_ids[]={CROP,CROP2,CROP3};
static int image_crop_slot(int id) {
    for(int i=0;i<IMAGE_SLOTS;i++)if(id==crop_ids[i])return i;
    return -1;
}
static Box image_template(const Step *,int slot);
static const uint32_t *image_pixels(const Step *,int slot);
static void image_store(Step *,int slot,Box clip,const uint32_t *data,int stride);
static bool scan_image(const Step *,int slot,int *x,int *y);
typedef struct { int w,h,n; Step *s; int allocated; bool collection; } Flow;
static bool flow_reserve(Flow *g,int count){
    if(count<0||count>ROW_MAX||(size_t)count>SIZE_MAX/sizeof(Step))return false;
    if(count<=g->allocated)return true;
    int capacity=g->allocated?g->allocated:8;
    while(capacity<count){
        if(capacity>ROW_MAX/2){capacity=count;break;}
        capacity*=2;
    }
    if((size_t)capacity>SIZE_MAX/sizeof(Step))capacity=count;
    Step *rows=realloc(g->s,(size_t)capacity*sizeof(*rows));
    if(!rows&&capacity!=count){capacity=count;rows=realloc(g->s,(size_t)capacity*sizeof(*rows));}
    if(!rows)return false;
    g->s=rows;g->allocated=capacity;return true;
}
static void flow_dispose(Flow *g){
    free(g->s);*g=(Flow){0};
}
static void flow_free(Flow *g){if(g){flow_dispose(g);free(g);}}
static void flow_clear(Flow *g){g->w=g->h=g->n=0;g->collection=false;}
static Flow f;
enum { ON_MISS_NEXT=-2, JITTER_MAX=10 };
typedef struct Undo {
    int w,h,n,sel,failed,end,prefix,tail,copy_scope;
    bool collection;
    struct Undo *next;
    uint64_t clipboard_token;
    Step *copy;
    Step steps[];
} Undo;
static Undo *undo_stack,*edit_from,*record_from;
static uint64_t revision,document_id=1,clipboard_token;
/* Keep the edited flow intact when a chain loads another file. */
static Flow *loop_source;
static wchar_t loop_source_file[1024];
static int loop_source_row;
static int loop_at=-1,loop_pass,loop_hops;
static bool loop_finished;
static bool read_flow(const wchar_t *p,Flow *g);
static bool read_document(const wchar_t *p,Flow *g,bool blocks);
static int loop_basename(wchar_t *out,size_t cap,const wchar_t *path);

static HWND win, item[241];
static Step copied;
static bool has_copy;
static int copied_scope,copied_w,copied_h,group_w,group_h;
static uint64_t copied_document;
static struct {wchar_t name[64];int type;} copied_dest[2];
static Step *clip_rows;
static int *clip_scopes;
static int clip_count,paste_next=-1,paste_anchor=-1;
static bool clip_external;
static uint64_t clip_revision,paste_revision;
static int real_row(int v);
static void list_selection_changed(void);
static void clear_group_clip(void){
    free(clip_rows);clip_rows=NULL;free(clip_scopes);clip_scopes=NULL;
    clip_count=0;clip_external=false;paste_next=-1;
}
static int selection_count(void){
    return item[HLIST]?(int)ListView_GetSelectedCount(item[HLIST]):0;
}
static bool row_selected(int row){
    return item[HLIST]&&(ListView_GetItemState(item[HLIST],row,LVIS_SELECTED)&LVIS_SELECTED)!=0;
}
static bool loops_stay_valid(void);
enum { HBLOCK=210, HDOCNAME=211, HREORDER=212, HADD_FLOW=213, HSOCRATES=218, HSAVEBLOCK=219, HAGENDA=237, HLIBRARY=240, DRAG_TICK=15 };
static int active_row=-1, failed_row=-1, drag_from=-1, drag_target=-1;
static int drag_block_target=-1;
static bool drag_block_after;
static int selected_end=-1;
static bool return_to_end;
static void end_controls(void);
static bool block_export_selected(void);
static int *visual_rows,*step_rows,*end_rows,*action_prefix,visual_n,ui_capacity;
static bool reserve_ui(int rows){
    if(rows<=ui_capacity)return true;
    int *visual=malloc((size_t)rows*2*sizeof(int)),*steps_map=malloc((size_t)rows*sizeof(int));
    int *ends=malloc((size_t)rows*sizeof(int)),*prefix=malloc(((size_t)rows+1)*sizeof(int));
    if(!visual||!steps_map||!ends||!prefix){
        free(visual);free(steps_map);free(ends);free(prefix);return false;
    }
    if(ui_capacity){
        memcpy(visual,visual_rows,(size_t)visual_n*sizeof(int));
        memcpy(steps_map,step_rows,(size_t)ui_capacity*sizeof(int));
    }
    free(visual_rows);free(step_rows);free(end_rows);free(action_prefix);
    visual_rows=visual;step_rows=steps_map;end_rows=ends;action_prefix=prefix;ui_capacity=rows;
    return true;
}
static void cancel_drag(void);
static void shift_for_insert(int i);
static bool capture(void);
static void result_note(const wchar_t *,int);
static void diag_capture(bool failure);
static void diag_hit(const Step *s);
static void agent_publish(const wchar_t *,bool);
static wchar_t agent_diagnosis[230];
static int capacity(void){return ROW_MAX;}
static bool reserve_extra(int count){
    if(count<0||count>capacity()-f.n||!flow_reserve(&f,f.n+count)||!reserve_ui(f.n+count)){
        result_note(L"Memória insuficiente para adicionar todos os comandos.",-1);
        return false;
    }
    return true;
}
static int execution_owner=-2;
static int block_end(int i){
    if(i<0||i>=f.n||f.s[i].type!=BLOCK)return -1;
    int end=f.s[i].loop_last-1;
    return end>i&&end<f.n&&f.s[end].type==BLOCK_END?end:-1;
}

static int block_owner(int row){
    if(!f.collection)return -1;
    for(int b=(row<f.n?row:f.n)-1;b>=0;b--){
        if(f.s[b].type==BLOCK&&block_end(b)>row)return b;
    }
    return -1;
}
static unsigned rng=0x37bd1925u;
static void select_row(int row);
static bool home_build, detail, recording, sync_list, adding;
static int message_color, tested, detail_mask, test_color;
static Step original_step, tested_step;
#define T(t) (1 << (t))
static uint64_t last_record;
static int cursor_x=-1,cursor_y=-1,kcount,ktemp[8],substep;
static int relative_x=-1,relative_y=-1;
static void relative_reset(void){relative_x=relative_y=-1;}
static void mark_flow_pointer(int x,int y){cursor_x=relative_x=x;cursor_y=relative_y=y;}
static bool keycap,kwait,save_key;
static wchar_t flow_file[1024];
static void show_document_name(void){
    if(!item[HDOCNAME])return;
    if(!flow_file[0]){
        SetWindowTextW(item[HDOCNAME],f.collection?L"Bloco de fluxos sem nome":L"Fluxo sem nome");
        return;
    }
    const wchar_t *name=wcsrchr(flow_file,L'\\');
    name=name?name+1:flow_file;
    const wchar_t *ext=wcsrchr(name,L'.');
    int size=ext&&(!_wcsicmp(ext,L".j5fluxo")||!_wcsicmp(ext,L".j5bloco"))?(int)(ext-name):(int)wcslen(name);
    wchar_t label[1050];swprintf(label,1050,L"%.*ls",size,name);
    SetWindowTextW(item[HDOCNAME],label);
}
static void record_position(void);
static void keyboard_poll(void);
static void home_table(void);
static void mode_view(bool);
static void list(void);
static void show_fields(void);
static const wchar_t *kind(int type);
static void record_stop(void);
static void ocr_end(void);
static void ocr_test_poll(void);
static void leave_capture(bool);
static void try_image(int slot,bool explicit_test);
static struct sc_screen *scr;
static uint32_t pixels[LIM*LIM], preview[LIM*LIM];
static int w,h,srcw,srch,pw,ph,px,py,sel=-1,tool,matchx=-1,matchy=-1;
static int insertion_point(void){
    if(sel<0||sel>=f.n)return f.n;
    int end=block_end(sel);
    return selected_end<0&&end>=0&&!f.s[sel].dir?end+1:sel+1;
}
static int pc;
static uint64_t steps;
static int jump_anchor=-1;
static uint64_t jump_span,jump_power;
static bool captured, busy, dry, searching;
static bool stamp_on,stamp_test_requested;
static int stamp_w,stamp_h,stamp_srcw,stamp_srch;
static Box stamp_region;
static bool point_space_down;
static struct sc_controller *gesture_controller;
static struct sc_control_msg gesture_last;
static void release_gesture(void);
static bool press_point_tool(int id){return id==PRESS_A||id==PRESS_B;}
static bool point_tool(int id){
    return id==PICK_A||id==PICK_B||press_point_tool(id)||id==PICK_POINT;
}
static bool path_touch_flags(int mode){return mode==0||mode==DRAG_BOTH;}
static Box waiting_click;
enum { TOUCH_BUBBLE_MS=380, TOUCH_BUBBLES=8 };
typedef struct { uint64_t start,end; int x,y,w,h; bool preview; } TouchBubble;
static TouchBubble touch_bubbles[TOUCH_BUBBLES];
static unsigned touch_bubble_next;
static uint64_t touch_bubble_last_draw;
static void touch_bubble_redraw(void){
    if(scr&&scr->has_frame&&scr->window&&scr->renderer&&
       !(SDL_GetWindowFlags(scr->window)&(SDL_WINDOW_MINIMIZED|SDL_WINDOW_HIDDEN)))
        sc_screen_redraw(scr);
}
static void touch_bubble_note(int x,int y,int width,int height,bool preview){
    if(x<0||y<0||x>=width||y>=height)return;
    uint64_t t=GetTickCount64();
    unsigned slot=touch_bubble_next++%TOUCH_BUBBLES;
    touch_bubbles[slot]=(TouchBubble){t,t+TOUCH_BUBBLE_MS,x,y,width,height,preview};
    touch_bubble_last_draw=t;
    touch_bubble_redraw();
}
static void touch_bubble_preview(int x,int y){
    if(!scr||!scr->frame||f.w<=0||f.h<=0||x<0||y<0||x>=f.w||y>=f.h||
       scr->frame->width!=srcw||scr->frame->height!=srch)return;
    touch_bubble_note(x*srcw/f.w,y*srch/f.h,srcw,srch,true);
}
static void touch_bubble_service(void){
    uint64_t now=GetTickCount64();bool active=false,expired=false;
    for(int i=0;i<TOUCH_BUBBLES;i++){
        TouchBubble *b=&touch_bubbles[i];
        if(!b->end)continue;
        if(b->end<=now){b->end=0;expired=true;}else active=true;
    }
    if(expired||(active&&now-touch_bubble_last_draw>=30)){
        touch_bubble_last_draw=now;touch_bubble_redraw();
    }
}
static bool selecting, started_drag, swallow_left, swallow_esc, offline_test;
static int real_start_x,real_start_y,real_end_x,real_end_y;
static char *old_title;
static HWND mirror;
static WINDOWPLACEMENT saved_phone;
static bool phone_saved, phone_repositioned;
static LONG_PTR saved_style;
static int old_minw,old_minh;
static const int pane_gap=5;
static uint64_t due, deadline;
static const wchar_t magic[]=L"J5FLW10", v9magic[]=L"J5FLOW9", v8magic[]=L"J5FLOW8", v7magic[]=L"J5FLOW7", v6magic[]=L"J5FLOW6", lastmagic[]=L"J5FLOW5";
static const wchar_t blockmagic[]=L"J5BLCK4", blockv3[]=L"J5BLCK3", blockv2[]=L"J5BLCK2", blockv1[]=L"J5BLCK1", oldmagic[]=L"J5FLOW3", midmagic[]=L"J5FLOW4";
/* Capacity of the named value stores, not a playback budget. */
enum { VALUES_MAX=2000, POSITIONS_MAX=1000 };
static struct {wchar_t name[24];int value;} vars[VALUES_MAX];
static int nvars;
enum { IMG_PREVIEW_X=12, IMG_PREVIEW_Y=391, IMG_PREVIEW_W=46, IMG_PREVIEW_H=58, IMG_PREVIEW_GAP=3 };
static int image_test_slot=-1,image_test_color[3];

static int mn(int a,int b) {return a<b?a:b;}
static int mx(int a,int b) {return a>b?a:b;}
static int clamp(int a,int m) {return mx(0,mn(m,a));}
static bool in(Box b,int x,int y) {return x>=b.x&&y>=b.y&&x-b.x<b.w&&y-b.y<b.h;}
static bool boxok(Box b,int sw,int sh) {
    return b.x>=0&&b.y>=0&&b.w>0&&b.h>0&&
           b.x<=sw&&b.y<=sh&&b.w<=sw-b.x&&b.h<=sh-b.y;
}
static bool fullbox(Box b) {return !b.x&&!b.y&&!b.w&&!b.h;}
static void result_note(const wchar_t *s,int color) {
    message_color=color;
    if(win){
        SetWindowTextW(item[INFO],s);SetWindowTextW(item[HINFO],s);
        InvalidateRect(item[INFO],NULL,TRUE);InvalidateRect(item[HINFO],NULL,TRUE);
    }
    if(*s){
        wcsncpy(agent_diagnosis,s,229);agent_diagnosis[229]=0;
        wchar_t *raw=wcsstr(agent_diagnosis,L" | OCR leu:");
        if(raw)*raw=0; // Do not persist raw text read from the screen.
        agent_publish(color<0?L"aviso":color>0?L"confirmado":L"atualizacao",false);
    }
}
static void note(const wchar_t *s) {result_note(s,0);}
static void set_image_badge(int slot,const wchar_t *label,int color) {
    image_test_color[slot]=color;
    if(win&&item[IMGRES1+slot]){
        SetWindowTextW(item[IMGRES1+slot],label);
        InvalidateRect(item[IMGRES1+slot],NULL,TRUE);
    }
}
static void test_badge(const wchar_t *label,int color) {
    if(image_test_slot>=0){set_image_badge(image_test_slot,label,color);return;}
    test_color=color;
    if(win&&item[TESTRES]){
        SetWindowTextW(item[TESTRES],label);
        InvalidateRect(item[TESTRES],NULL,TRUE);
    }
}
static void clear_stamp_overlay(void) {
    if(!stamp_on)return;
    stamp_on=false;
    if(item[TESTSTAMP])InvalidateRect(item[TESTSTAMP],NULL,TRUE);
    if(scr)sc_screen_redraw(scr);
}
static void clear_active_test(void) {
    tested=0;stamp_test_requested=false;clear_stamp_overlay();
    if(item[TESTSTAMP])ShowWindow(item[TESTSTAMP],SW_HIDE);
}
static void clear_test(void) {
    clear_active_test();image_test_slot=-1;test_badge(L"",0);
    for(int i=0;i<3;i++)set_image_badge(i,L"",0);
}
static bool stamp_test_ready(void);
static void test_note(const wchar_t *msg,int outcome) {
    Step *s=sel>=0&&sel<f.n?&f.s[sel]:NULL;
    if(s){tested=outcome;tested_step=*s;}
    if(item[TESTSTAMP])ShowWindow(item[TESTSTAMP],stamp_test_ready()?SW_SHOWNOACTIVATE:SW_HIDE);
    test_badge(outcome>0?L"✓ Encontrado":L"✕ Não encontrado",outcome);
    result_note(msg,outcome);
}
static Step *current(void) {return sel>=0&&sel<f.n?&f.s[sel]:NULL;}
static void refresh(void) {
    if(win){
        const RECT a={10,IMG_PREVIEW_Y,IMG_PREVIEW_X+3*(IMG_PREVIEW_W+IMG_PREVIEW_GAP),IMG_PREVIEW_Y+IMG_PREVIEW_H};
        InvalidateRect(win,&a,TRUE);
    }
}
static void image_controls(void) {
    Step *s=current();
    for(int i=0;i<3;i++){
        bool ready=s&&s->type==IMAGE&&image_template(s,i).w>=4;
        if(item[IMGTEST1+i])EnableWindow(item[IMGTEST1+i],ready);
    }
}
static void state(void) {
    for (int id=LIST;id<=HSAVEAS;id++) if(item[id]&&id!=STOP&&id!=INFO&&id!=FIELDS)
        EnableWindow(item[id], !busy);
    EnableWindow(item[STOP],busy);
    for (int id=HOME;id<=HDRY;id++) if(item[id]&&id!=HTEXT&&id!=HSTOP&&id!=HINFO&&id!=HCOUNT&&id!=HLIST)
        EnableWindow(item[id],!busy&&!recording);

    EnableWindow(item[HSTOP],busy||recording||agenda_is_armed());
    EnableWindow(item[HPHONE],!busy&&!recording);
    EnableWindow(item[HREORDER],!busy&&!recording);
    EnableWindow(item[HBLOCK],!busy&&!recording);
    EnableWindow(item[HADD_FLOW],!busy&&!recording);
    EnableWindow(item[HLIBRARY],!busy&&!recording);
    EnableWindow(item[HSOCRATES],TRUE);
    EnableWindow(item[HLIST],TRUE);
    end_controls();
}
bool sc_flow_active(void) {return win != NULL;}
bool sc_flow_busy(void) {return busy;}

static void loop_reset(void) {
    loop_at=-1;loop_pass=loop_hops=0;loop_finished=false;execution_owner=-2;
    jump_anchor=-1;
}
static void loop_restore(void) {
    if(loop_source) {
        failed_row=-1;flow_dispose(&f);f=*loop_source;
        free(loop_source);loop_source=NULL;
        wcscpy(flow_file,loop_source_file);
        sel=loop_source_row;
        list();show_fields();
    }
    loop_reset();
}
static void stop_playback(void) {
    if(recording)record_stop();
    keycap=false;
    release_gesture();
    relative_reset();
    waiting_click=(Box){0};
    ocr_end();
    if (!busy) return;
    busy=false; searching=false; matchx=matchy=-1; state();
    select_row(active_row);active_row=-1;
    loop_restore();
    note(L"Fluxo parado."); refresh();
}

void sc_flow_stop(void) {
    stop_playback();
    agenda_finished(false);
    if(agenda_is_armed())agenda_disarm();
}

/* Keep a configured stop editable even if playback entered a folded block.
   A linked file is temporary: reveal its calling row in the restored flow. */
static void select_configured_stop(int row){
    if(row<0||row>=f.n)return;
    bool open=false;
    for(int owner=block_owner(row);owner>=0;owner=block_owner(owner)){
        if(!f.s[owner].dir){f.s[owner].dir=1;open=true;}
    }
    if(open)list();
    select_row(row);active_row=-1;
    end_controls();show_fields();
}
static void end_result_at(const wchar_t *s,bool failed,int stop_row) {
    wchar_t msg[320],name[110];
    if(loop_source){loop_basename(name,110,flow_file);swprintf(msg,320,L"%ls | %ls, etapa %d",s,name,
                                                        stop_row>=0?stop_row+1:mn(pc+1,f.n));}
    bool chained=loop_source!=NULL;int error_row=stop_row>=0?stop_row:active_row;
    int target=chained?loop_source_row:stop_row;
    bool capture_failure=failed&&busy&&!dry;
    stop_playback();
    if(stop_row>=0)select_configured_stop(target);
    if(failed&&sel>=0&&sel<f.n)failed_row=chained?sel:(error_row>=0&&error_row<f.n?error_row:sel);
    if(item[HLIST]){InvalidateRect(item[HLIST],NULL,FALSE);UpdateWindow(item[HLIST]);}
    result_note(chained?msg:s,failed?-1:0);
    if(capture_failure)diag_capture(true);
    agenda_finished(!failed);
}
static void end_result(const wchar_t *s,bool failed){end_result_at(s,failed,-1);}
static void end(const wchar_t *s){end_result(s,true);}


static bool frame(bool for_preview) {
    if (!scr || !scr->frame) return false;
    const AVFrame *a=scr->frame;
    if (!a->data[0]||!a->data[1]||!a->data[2]||a->width<8||a->height<8||
        (a->format!=AV_PIX_FMT_YUV420P&&a->format!=AV_PIX_FMT_YUVJ420P))
        return false;
    int factor=mx(1,(mx(a->width,a->height)+LIM-1)/LIM);
    int nw=a->width/factor, nh=a->height/factor;
    if (nw<4||nh<4||nw>LIM||nh>LIM) return false;
    if ((!for_preview && (a->width!=srcw||a->height!=srch)) ||
        (f.n&&f.w>0&&(nw!=f.w||nh!=f.h)))
        return false;
    w=nw;h=nh;srcw=a->width;srch=a->height;
    for(int y=0;y<h;y++) {
        int sy=y*srch/h;
        const uint8_t *Y=a->data[0]+sy*a->linesize[0];
        const uint8_t *U=a->data[1]+(sy/2)*a->linesize[1];
        const uint8_t *V=a->data[2]+(sy/2)*a->linesize[2];
        for(int x=0;x<w;x++) {
            int sx=x*srcw/w;
            int l=298*mx(0,Y[sx]-16), u=U[sx/2]-128, v=V[sx/2]-128;
            int r=clamp((l+409*v+128)>>8,255);
            int g=clamp((l-100*u-208*v+128)>>8,255);
            int b=clamp((l+516*u+128)>>8,255);
            pixels[y*w+x]=(r<<16)|(g<<8)|b;
        }
    }
    if (for_preview) {
        memcpy(preview,pixels,w*h*sizeof(*pixels)); captured=true;
        pw=PW; ph=h*pw/w;
        if(ph>PH) {ph=PH;pw=w*ph/h;}
        px=12+(PW-pw)/2;py=52+(PH-ph)/2; refresh();
    }
    return true;
}


static int colorerr(uint32_t a,uint32_t b) {
    return abs((int)(a&255)-(int)(b&255))+
           abs((int)((a>>8)&255)-(int)((b>>8)&255))+
           abs((int)((a>>16)&255)-(int)((b>>16)&255));
}
static Box image_template(const Step *s,int slot){
    if(!s||slot<0||slot>=IMAGE_SLOTS)return (Box){0};
    return slot?s->extra_images[slot-1].box:s->tpl;
}
static const uint32_t *image_pixels(const Step *s,int slot){
    if(!s||slot<0||slot>=IMAGE_SLOTS)return NULL;
    return slot?s->extra_images[slot-1].pixels:s->pixels;
}
static void image_store(Step *s,int slot,Box clip,const uint32_t *data,int stride){
    if(!s||slot<0||slot>=IMAGE_SLOTS)return;
    Box *box=slot?&s->extra_images[slot-1].box:&s->tpl;
    uint32_t *out=slot?s->extra_images[slot-1].pixels:s->pixels;
    *box=(Box){0};memset(out,0,SZ*SZ*sizeof(*out));
    if(!data||clip.w<4||clip.h<4||clip.w>SZ||clip.h>SZ||clip.w>stride)return;
    for(int y=0;y<clip.h;y++)memcpy(out+y*clip.w,data+y*stride,clip.w*sizeof(*out));
    *box=clip;
}
static bool image_configuration_valid(const Step *s,int width,int height){
    Box area=s->roi;
    if(fullbox(area))area=(Box){0,0,width,height};
    if(!boxok(area,width,height))return false;
    bool found=false;
    for(int slot=0;slot<IMAGE_SLOTS;slot++){
        Box b=image_template(s,slot);
        if(fullbox(b))continue;
        if(!boxok(b,width,height)||b.w<4||b.h<4||b.w>SZ||b.h>SZ||b.w>area.w||b.h>area.h)return false;
        found=true;
    }
    return found;
}
static bool scan_image(const Step *s,int slot,int *outx,int *outy) {
    Box q=s->roi;
    if(fullbox(q)) q=(Box){0,0,w,h};
    Box ref=image_template(s,slot);int tw=ref.w,th=ref.h;
    const uint32_t *reference=image_pixels(s,slot);
    if(!reference||!boxok(q,w,h)||tw<4||th<4||tw>SZ||th>SZ||tw>q.w||th>q.h) return false;
    int best=INT32_MAX, bx=-1,by=-1;
    for(int y=q.y;y<=q.y+q.h-th;y++) for(int x=q.x;x<=q.x+q.w-tw;x++) {
        int right=tw-1, bot=th-1, mid=th/2;
        const uint32_t *a=&pixels[y*w+x],*b=reference;
        int probe=colorerr(a[0],b[0])+colorerr(a[right],b[right])+
          colorerr(a[bot*w],b[bot*tw])+colorerr(a[bot*w+right],b[bot*tw+right])+
          colorerr(a[mid*w+tw/2],b[mid*tw+tw/2]);
        if(probe>s->tol*15) continue;
        int e=0,n=0;
        for(int j=0;j<th;j+=2) for(int i=0;i<tw;i+=2) {
            e+=colorerr(a[j*w+i],b[j*tw+i]);n++;
        }
        if(e>s->tol*3*n || e>=best) continue;
        best=e;bx=x;by=y;
        if(!best) goto found;
    }
found:
    if(bx<0) return false;
    *outx=bx+(s->align?0:tw/2);*outy=by+(s->align?0:th/2);return true;
}

/* One capture per polling iteration. Stop after the first hit on that immutable
 * frame, so simultaneous hits are decided by slot order and never double-click. */
static int scan_images(const Step *s,int *x,int *y){
    for(int slot=0;slot<IMAGE_SLOTS;slot++)
        if(scan_image(s,slot,x,y))return slot;
    return -1;
}
static bool scan(const Step *s,int *x,int *y){return scan_image(s,0,x,y);}
static void offset_click(int *x,int *y,int radius,int frame_w,int frame_h) {
    if(radius<2||radius>JITTER_MAX||!in((Box){0,0,frame_w,frame_h},*x,*y))return;
    Box choices[(2*JITTER_MAX+1)*(2*JITTER_MAX+1)];unsigned n=0;
    for(int dy=-radius;dy<=radius;dy++)for(int dx=-radius;dx<=radius;dx++){
        if(dx*dx+dy*dy<=radius*radius&&in((Box){0,0,frame_w,frame_h},*x+dx,*y+dy))
            choices[n++]=(Box){*x+dx,*y+dy,1,1};
    }
    rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
    unsigned selected=rng%n;*x=choices[selected].x;*y=choices[selected].y;
}
static bool emit_native(int x,int y,int jitter) {
    if(!in((Box){0,0,srcw,srch},x,y))return false;
    if(dry)return true;
    if(!scr||!scr->im.controller)return false;
    struct sc_controller *c=scr->im.controller;
    offset_click(&x,&y,jitter,srcw,srch);
    struct sc_control_msg m={.type=SC_CONTROL_MSG_TYPE_INJECT_TOUCH_EVENT,
       .inject_touch_event={.pointer_id=0x6a35,.action=AMOTION_EVENT_ACTION_DOWN,
       .position={.screen_size=scr->frame_size,.point={x,y}},
       .pressure=1.f,.buttons=0}};
    // Enqueue the pair together; a full queue never leaves a lone press.
    sc_mutex_lock(&c->mutex);
    bool ok=(c->queue.head+1)%cbuf_size_(&c->queue)!=c->queue.tail &&
            (c->queue.head+2)%cbuf_size_(&c->queue)!=c->queue.tail;
    if(ok) {
        cbuf_push(&c->queue,m);
        m.inject_touch_event.action=AMOTION_EVENT_ACTION_UP;
        m.inject_touch_event.pressure=0.f;
        cbuf_push(&c->queue,m);
        sc_cond_signal(&c->msg_cond);
    }
    sc_mutex_unlock(&c->mutex);
    if(ok)touch_bubble_note(m.inject_touch_event.position.point.x,m.inject_touch_event.position.point.y,
                            m.inject_touch_event.position.screen_size.width,
                            m.inject_touch_event.position.screen_size.height,false);
    return ok;
}



static bool emit_at(int x,int y,int jitter){
    if(dry)return true;
    if(!in((Box){0,0,f.w,f.h},x,y))return false;
    return emit_native(x*srcw/f.w,y*srch/f.h,jitter);
}
static bool relative_target(int x,int y,int width,int height,int native_w,int native_h,
                            unsigned rotation,int dx,int dy,int *px,int *py){
    if(!in((Box){0,0,width,height},x,y)||native_w<1||native_h<1||rotation>3||
       dx< -DELTA_LIMIT||dx>DELTA_LIMIT||dy< -DELTA_LIMIT||dy>DELTA_LIMIT)return false;
    int ox=dx,oy=dy;
    if(rotation==1){ox=-dy;oy=dx;}
    if(rotation==2){ox=-dx;oy=-dy;}
    if(rotation==3){ox=dy;oy=-dx;}
    int64_t nx=(int64_t)x*native_w/width+ox,ny=(int64_t)y*native_h/height+oy;
    if(nx<0||ny<0||nx>=native_w||ny>=native_h)return false;
    *px=(int)nx;*py=(int)ny;return true;
}
static bool emit(int x,int y){return emit_at(x,y,0);}
static const int units[]={1,1000,60000};
static const wchar_t *unit_names[]={L"ms",L"s",L"min"};
static int android_vk(int k) {
    if(k>='A'&&k<='Z') return AKEYCODE_A+k-'A';
    if(k>='0'&&k<='9') return AKEYCODE_0+k-'0';
    if(k>=VK_F1&&k<=VK_F12) return AKEYCODE_F1+k-VK_F1;
    if(k>=VK_NUMPAD0&&k<=VK_NUMPAD9) return AKEYCODE_NUMPAD_0+k-VK_NUMPAD0;
    switch(k) {
#define KEYMAP(v,a) case v:return AKEYCODE_##a
        KEYMAP(VK_BACK,DEL); KEYMAP(VK_TAB,TAB); KEYMAP(VK_RETURN,ENTER);
        KEYMAP(VK_SPACE,SPACE); KEYMAP(VK_LEFT,DPAD_LEFT); KEYMAP(VK_RIGHT,DPAD_RIGHT);
        KEYMAP(VK_UP,DPAD_UP); KEYMAP(VK_DOWN,DPAD_DOWN); KEYMAP(VK_DELETE,FORWARD_DEL);
        KEYMAP(VK_HOME,MOVE_HOME); KEYMAP(VK_END,MOVE_END); KEYMAP(VK_INSERT,INSERT);
        KEYMAP(VK_PRIOR,PAGE_UP); KEYMAP(VK_NEXT,PAGE_DOWN);
        KEYMAP(VK_LSHIFT,SHIFT_LEFT); KEYMAP(VK_RSHIFT,SHIFT_RIGHT);
        KEYMAP(VK_LCONTROL,CTRL_LEFT); KEYMAP(VK_RCONTROL,CTRL_RIGHT);
        KEYMAP(VK_LMENU,ALT_LEFT); KEYMAP(VK_RMENU,ALT_RIGHT);
        KEYMAP(VK_CAPITAL,CAPS_LOCK); KEYMAP(VK_NUMLOCK,NUM_LOCK);
        KEYMAP(VK_OEM_PLUS,EQUALS); KEYMAP(VK_OEM_MINUS,MINUS);
        KEYMAP(VK_OEM_COMMA,COMMA); KEYMAP(VK_OEM_PERIOD,PERIOD);
        KEYMAP(VK_OEM_1,SEMICOLON); KEYMAP(VK_OEM_2,SLASH);
        KEYMAP(VK_OEM_3,GRAVE); KEYMAP(VK_OEM_4,LEFT_BRACKET);
        KEYMAP(VK_OEM_5,BACKSLASH); KEYMAP(VK_OEM_6,RIGHT_BRACKET);
        KEYMAP(VK_OEM_7,APOSTROPHE);
#undef KEYMAP
        default:return 0;
    }
}
static int meta_vk(int k) {
    switch(k){
    case VK_LSHIFT:return AMETA_SHIFT_ON|AMETA_SHIFT_LEFT_ON;
    case VK_RSHIFT:return AMETA_SHIFT_ON|AMETA_SHIFT_RIGHT_ON;
    case VK_LCONTROL:return AMETA_CTRL_ON|AMETA_CTRL_LEFT_ON;
    case VK_RCONTROL:return AMETA_CTRL_ON|AMETA_CTRL_RIGHT_ON;
    case VK_LMENU:return AMETA_ALT_ON|AMETA_ALT_LEFT_ON;
    case VK_RMENU:return AMETA_ALT_ON|AMETA_ALT_RIGHT_ON;
    default:return 0;
    }
}
static void key_names(const Step *s,wchar_t *out,size_t cap) {
    out[0]=0;
    for(int i=0;i<s->nk&&i<8;i++) {
        wchar_t b[40];UINT scan=MapVirtualKeyW(s->keys[i],MAPVK_VK_TO_VSC_EX);
        int flags=(scan&0xff)<<16 | ((scan>>8)?0x01000000:0);
        if(!GetKeyNameTextW(flags,b,40))swprintf(b,40,L"VK %d",s->keys[i]);
        if(i&&wcslen(out)+3<cap)wcsncat(out,L" + ",cap-wcslen(out)-1);
        wcsncat(out,b,cap-wcslen(out)-1);
    }
}
static bool send_keys(const Step *s) {
    if(dry)return true;
    struct sc_controller *c=scr?scr->im.controller:NULL;
    if(!c||s->nk<1||s->nk>8)return false;
    int ordered[8],n=0;
    // Modifiers must be down before ordinary keys; release in reverse order.
    for(int pass=0;pass<2;pass++)for(int i=0;i<s->nk;i++)
        if(!!meta_vk(s->keys[i])==(pass==0))ordered[n++]=s->keys[i];
    sc_mutex_lock(&c->mutex);
    size_t free_n=(c->queue.tail+cbuf_size_(&c->queue)-c->queue.head-1)%cbuf_size_(&c->queue);
    bool ok=free_n>=(size_t)(2*n);
    if(ok){
        for(int i=0;i<n;i++) {
            int state=0;for(int j=0;j<=i;j++)state|=meta_vk(ordered[j]);
            struct sc_control_msg q={.type=SC_CONTROL_MSG_TYPE_INJECT_KEYCODE,
                .inject_keycode={.action=AKEY_EVENT_ACTION_DOWN,.keycode=android_vk(ordered[i]),.metastate=state}};
            cbuf_push(&c->queue,q);
        }
        for(int i=n-1;i>=0;i--) {
            int state=0;for(int j=0;j<i;j++)state|=meta_vk(ordered[j]);
            struct sc_control_msg q={.type=SC_CONTROL_MSG_TYPE_INJECT_KEYCODE,
                .inject_keycode={.action=AKEY_EVENT_ACTION_UP,.keycode=android_vk(ordered[i]),.metastate=state}};
            cbuf_push(&c->queue,q);
        }
        sc_cond_signal(&c->msg_cond);
    }
    sc_mutex_unlock(&c->mutex);
    return ok;
}
static bool send_phone(bool recent) {
    if(dry)return true;
    struct sc_controller *c=scr?scr->im.controller:NULL;
    if(!c)return false;
    struct sc_control_msg key={.type=SC_CONTROL_MSG_TYPE_INJECT_KEYCODE,
        .inject_keycode={.action=AKEY_EVENT_ACTION_DOWN,
                         .keycode=recent?AKEYCODE_APP_SWITCH:AKEYCODE_BACK}};
    sc_mutex_lock(&c->mutex);
    size_t free_n=(c->queue.tail+cbuf_size_(&c->queue)-c->queue.head-1)%cbuf_size_(&c->queue);
    if(free_n>=2){
        cbuf_push(&c->queue,key);
        key.inject_keycode.action=AKEY_EVENT_ACTION_UP;
        cbuf_push(&c->queue,key);sc_cond_signal(&c->msg_cond);
    }
    sc_mutex_unlock(&c->mutex);
    return free_n>=2;
}
static bool send_char(wchar_t wc) {
    if(dry)return true;
    if(!scr||!scr->im.controller)return false;
    if(wc==L'\n'||wc==L'\t') {
        Step k={.nk=1,.keys={wc==L'\n'?VK_RETURN:VK_TAB}};
        return send_keys(&k);
    }
    char b[8]={0};
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,&wc,1,b,sizeof(b)-1,NULL,NULL))return false;
    struct sc_control_msg m={.type=SC_CONTROL_MSG_TYPE_INJECT_TEXT,.inject_text={.text=strdup(b)}};
    if(!m.inject_text.text)return false;
    if(!sc_controller_push_msg(scr->im.controller,&m)){free(m.inject_text.text);return false;}
    return true;
}
/* Unicode paste goes straight to Android, not through the Windows clipboard
 * or the per-character Android key map. The control queue owns the UTF-8 copy. */
static bool send_paste_text(const wchar_t *text) {
    if (!*text) return false;
    int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1,
                                   NULL, 0, NULL, NULL);
    if (size <= 1 || (size_t) (size - 1) > SC_CONTROL_MSG_CLIPBOARD_TEXT_MAX_LENGTH)
        return false;
    if (dry) return true;
    if (!scr || !scr->im.controller) return false;
    char *utf8 = malloc((size_t) size);
    if (!utf8) return false;
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1,
                            utf8, size, NULL, NULL) != size) {
        free(utf8);
        return false;
    }
    struct sc_control_msg msg = {
        .type = SC_CONTROL_MSG_TYPE_SET_CLIPBOARD,
        .set_clipboard = {.sequence = 0, .paste = true, .text = utf8},
    };
    if (!sc_controller_push_msg(scr->im.controller, &msg)) {
        free(utf8);
        return false;
    }
    return true;
}
/* An unfocused/minimized desktop must not move the user's Windows pointer.
 * The flow still carries its own coordinates for follow-up click/scroll. */
static bool flow_can_warp_pointer(void) {
    return mirror&&GetForegroundWindow()==mirror&&!IsIconic(mirror);
}
static bool move_mouse(int x,int y) {
    if(!scr||x<0||y<0||x>=f.w||y>=f.h)return false;
    if(!dry&&flow_can_warp_pointer()){
        int ww,hh,dw,dh;
        if(!scr->window)return false;
        SDL_GetWindowSize(scr->window,&ww,&hh);
        SDL_GL_GetDrawableSize(scr->window,&dw,&dh);
        if(dw<1||dh<1||ww<1||hh<1||scr->rect.w<1||scr->rect.h<1)return false;
        int xx=x,yy=y,gw=f.w,gh=f.h;
        switch(scr->rotation){
        case 0:break;
        case 1:xx=y;yy=f.w-1-x;gw=f.h;gh=f.w;break;
        case 2:xx=f.w-1-x;yy=f.h-1-y;break;
        case 3:xx=f.h-1-y;yy=x;gw=f.h;gh=f.w;break;
        default:return false;
        }
        SDL_WarpMouseInWindow(scr->window,
            (int)((scr->rect.x+(int64_t)(2*xx+1)*scr->rect.w/(2*gw))*ww/dw),
            (int)((scr->rect.y+(int64_t)(2*yy+1)*scr->rect.h/(2*gh))*hh/dh));
    }
    mark_flow_pointer(x,y);return true;
}
/* Reserve room for the release before the first press. Only the flow path
 * writes touch messages directly during a gesture; manual input is suppressed. */
static bool gesture_touch(int x,int y,uint8_t action) {
    if(dry)return true;
    struct sc_controller *c=scr?scr->im.controller:NULL;
    if(!c||!in((Box){0,0,f.w,f.h},x,y))return false;
    struct sc_control_msg m={.type=SC_CONTROL_MSG_TYPE_INJECT_TOUCH_EVENT,
        .inject_touch_event={.pointer_id=0x6a36,.action=action,
        .position={.screen_size=scr->frame_size,.point={x*srcw/f.w,y*srch/f.h}},
        .pressure=action==AMOTION_EVENT_ACTION_UP?0.f:1.f,.buttons=0}};
    sc_mutex_lock(&c->mutex);
    size_t open=(c->queue.tail+cbuf_size_(&c->queue)-c->queue.head-1)%cbuf_size_(&c->queue);
    bool starting=action==AMOTION_EVENT_ACTION_DOWN,ending=action==AMOTION_EVENT_ACTION_UP;
    bool ok=!c->stopped&&(starting?!gesture_controller:gesture_controller==c)&&open>=(ending?1:2);
    if(ok&&cbuf_push(&c->queue,m)){
        c->flow_release_reserved=!ending;
        if(ending)++c->flow_release_pending;
        gesture_controller=ending?NULL:c;
        gesture_last=m;
        sc_cond_signal(&c->msg_cond);
    }else ok=false;
    sc_mutex_unlock(&c->mutex);
    return ok;
}
static void release_gesture(void) {
    struct sc_controller *c=gesture_controller;
    if(!c)return;
    sc_mutex_lock(&c->mutex);
    gesture_last.inject_touch_event.action=AMOTION_EVENT_ACTION_UP;
    gesture_last.inject_touch_event.pressure=0.f;
    if(!c->stopped&&cbuf_push(&c->queue,gesture_last)){
        ++c->flow_release_pending;
        sc_cond_signal(&c->msg_cond);
    }
    c->flow_release_reserved=false;
    gesture_controller=NULL;
    sc_mutex_unlock(&c->mutex);
}
static int path_interpolate(int a,int b,int step,int total){
    return a+(b-a)*step/total;
}
static bool send_scroll(int x,int y,int dir) {
    if(!scr||!in((Box){0,0,f.w,f.h},x,y))return false;
    if(dry)return true;
    struct sc_controller *c=scr->im.controller;
    struct sc_control_msg m={.type=SC_CONTROL_MSG_TYPE_INJECT_SCROLL_EVENT,
        .inject_scroll_event={.position={.screen_size=scr->frame_size,
            .point={x*srcw/f.w,y*srch/f.h}},.vscroll=dir? -1.f:1.f}};
    return c&&sc_controller_push_msg(c,&m);
}

static HANDLE ocr_process;
static wchar_t ocr_input[MAX_PATH], ocr_base[MAX_PATH], ocr_output[MAX_PATH+8];
static wchar_t ocr_tsv[MAX_PATH+8];
static Box ocr_area;
enum { OCR_SCALE = 2, OCR_MAX_WORDS = 80 };
static uint64_t ocr_started;
static bool ocr_testing;

static void ocr_end(void) {
    if(ocr_process) {
        if(WaitForSingleObject(ocr_process,0)==WAIT_TIMEOUT) {
            TerminateProcess(ocr_process,1);
            WaitForSingleObject(ocr_process,80);
        }
        CloseHandle(ocr_process);ocr_process=NULL;
    }
    if(ocr_input[0])DeleteFileW(ocr_input);
    if(ocr_output[0])DeleteFileW(ocr_output);
    if(ocr_tsv[0])DeleteFileW(ocr_tsv);
    ocr_input[0]=ocr_output[0]=ocr_tsv[0]=0;ocr_testing=false;
}
static bool ocr_exe(wchar_t *exe) {
    wchar_t dir[MAX_PATH];
    DWORD n=GetEnvironmentVariableW(L"ProgramFiles",dir,MAX_PATH);
    if(n&&n<MAX_PATH-40) {
        swprintf(exe,MAX_PATH,L"%ls\\Tesseract-OCR\\tesseract.exe",dir);
        DWORD a=GetFileAttributesW(exe);
        if(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_DIRECTORY))return true;
    }
    n=GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH);
    if(n&&n<MAX_PATH-52) {
        swprintf(exe,MAX_PATH,L"%ls\\Programs\\Tesseract-OCR\\tesseract.exe",dir);
        DWORD a=GetFileAttributesW(exe);
        if(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_DIRECTORY))return true;
    }
    return false;
}
static bool ocr_launch(Box b,bool testing,bool locate) {
    wchar_t exe[MAX_PATH],tmp[MAX_PATH],cmd[4*MAX_PATH];
    if(ocr_process)return false;
    if(!ocr_exe(exe))return false;
    if(fullbox(b))b=(Box){0,0,w,h};
    if(!boxok(b,w,h))return false;
    if(!GetTempPathW(MAX_PATH,tmp)||!GetTempFileNameW(tmp,L"j5O",0,ocr_input))return false;
    wcscpy(ocr_base,ocr_input);swprintf(ocr_output,MAX_PATH+8,L"%ls.txt",ocr_base);
    if(locate)swprintf(ocr_tsv,MAX_PATH+8,L"%ls.tsv",ocr_base);
    ocr_area=b;
    int scale=OCR_SCALE,row=b.w*scale,out_h=b.h*scale;
    BITMAPFILEHEADER fh={.bfType=0x4d42,.bfOffBits=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)};
    fh.bfSize=fh.bfOffBits+row*out_h*4;
    BITMAPINFOHEADER bh={.biSize=sizeof(bh),.biWidth=row,.biHeight=-out_h,
        .biPlanes=1,.biBitCount=32,.biCompression=BI_RGB};
    uint32_t line[2*LIM];
    FILE *fimg=_wfopen(ocr_input,L"wb");
    bool ok=fimg&&fwrite(&fh,sizeof(fh),1,fimg)==1&&fwrite(&bh,sizeof(bh),1,fimg)==1;
    for(int yy=0;ok&&yy<out_h;yy++) {
        for(int x=0;x<row;x++)line[x]=pixels[(b.y+yy/scale)*w+b.x+x/scale];
        ok=fwrite(line,4,row,fimg)==(size_t)row;
    }
    if(fimg&&fclose(fimg))ok=false;
    if(!ok){ocr_end();return false;}
    swprintf(cmd,4*MAX_PATH,L"\"%ls\" \"%ls\" \"%ls\" -l por+eng --psm 6%ls",
              exe,ocr_input,ocr_base,locate?L" txt tsv":L"");
    STARTUPINFOW si={.cb=sizeof(si)};PROCESS_INFORMATION pi;
    if(!CreateProcessW(exe,cmd,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi)){
        ocr_end();return false;
    }
    CloseHandle(pi.hThread);ocr_process=pi.hProcess;ocr_started=GetTickCount64();ocr_testing=testing;
    return true;
}
static void trim_space(wchar_t *s) {
    wchar_t *d=s;bool sp=true;
    for(;*s;s++) {
        if(*s==L' '||*s==L'\r'||*s==L'\n'||*s==L'\t') {if(!sp)*d++=L' ';sp=true;}
        else {*d++=*s;sp=false;}
    }
    *d=0;
}
static bool text_contains(wchar_t *hay,const wchar_t *wanted) {
    wchar_t target[160];wcsncpy(target,wanted,159);target[159]=0;
    trim_space(target);trim_space(hay);
    size_t n=wcslen(target);while(n&&target[n-1]==L' ')target[--n]=0;
    if(!n)return false;
    return FindNLSStringEx(L"pt-BR",FIND_FROMSTART|NORM_IGNORECASE|NORM_IGNORENONSPACE,
                          hay,-1,target,-1,NULL,NULL,NULL,0)>=0;
}

/* Match complete OCR tokens in one paragraph and require exactly one hit.
 * Use a middle word's box, not the midpoint of the ROI or a gap between lines.
 * A clipped/malformed file is rejected because it cannot establish uniqueness. */
typedef struct {
    wchar_t target[160], *terms[OCR_MAX_WORDS];
    Box boxes[OCR_MAX_WORDS];
    wchar_t words[OCR_MAX_WORDS][160];
    int nt, cursor, count, hits, page, block, paragraph;
    Box point;
} OcrSpan;

static bool ocr_span_init(OcrSpan *span,const wchar_t *phrase) {
    memset(span,0,sizeof(*span));
    wcsncpy(span->target,phrase,159);
    trim_space(span->target);
    wchar_t *at=span->target;
    while(*at) {
        if(span->nt==OCR_MAX_WORDS)return false;
        span->terms[span->nt++]=at;
        wchar_t *adj=wcschr(at,L' ');
        if(!adj)break;
        *adj=0;at=adj+1;
    }
    return span->nt>0;
}

static bool ocr_span_row(OcrSpan *span,char *row,Box roi) {
    char *p=row;
    int a[10];
    for(int i=0;i<10;i++) {
        char *end;
        long v=strtol(p,&end,10);
        if(end==p||*end!='\t'||v<0||v>1000000)return false;
        a[i]=(int)v;p=end+1;
    }
    char *token=strchr(p,'\t');
    if(!token||a[0]<1||a[0]>5)return false;
    if(a[0]!=5)return true;
    ++token;
    token[strcspn(token,"\r\n")]=0;
    if(!a[1]||!a[2]||!a[3]||!a[4]||!a[5]||!a[8]||!a[9]||
       a[6]+a[8]>roi.w*OCR_SCALE||a[7]+a[9]>roi.h*OCR_SCALE)return false;
    if(a[1]!=span->page||a[2]!=span->block||a[3]!=span->paragraph){
        span->page=a[1];span->block=a[2];span->paragraph=a[3];
        span->count=span->cursor=0;
    }
    if(!*token)return true;
    int j=span->cursor;
    int chars=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,token,-1,span->words[j],160);
    if(!chars)return false;
    span->boxes[j]=(Box){a[6],a[7],a[8],a[9]};
    span->cursor=(j+1)%span->nt;
    if(span->count<span->nt)span->count++;
    if(span->count<span->nt)return true;
    for(int i=0;i<span->nt;i++){
        const wchar_t *word=span->words[(span->cursor+i)%span->nt];
        if(CompareStringEx(L"pt-BR",NORM_IGNORECASE|NORM_IGNORENONSPACE,
                           word,-1,span->terms[i],-1,NULL,NULL,0)!=CSTR_EQUAL)return true;
    }
    Box a_mid=span->boxes[(span->cursor+(span->nt-1)/2)%span->nt];
    span->point=(Box){roi.x+(a_mid.x+a_mid.w/2)/OCR_SCALE,
                      roi.y+(a_mid.y+a_mid.h/2)/OCR_SCALE,1,1};
    ++span->hits;
    return true;
}

static Box ocr_locate(FILE *tsv,const wchar_t *phrase,Box roi) {
    if(!tsv||roi.w<1||roi.h<1)return (Box){0};
    OcrSpan span;
    if(!ocr_span_init(&span,phrase))return (Box){0};
    char row[4096];
    static const char head[]="level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\twidth\theight\tconf\ttext";
    if(!fgets(row,sizeof(row),tsv))return (Box){0};
    row[strcspn(row,"\r\n")]=0;
    if(strcmp(row,head))return (Box){0};
    int lines=0;
    while(fgets(row,sizeof(row),tsv)){
        if(++lines>16000||(!strchr(row,'\n')&&!feof(tsv))||
           !ocr_span_row(&span,row,roi)||span.hits>1)return (Box){0};
    }
    return !ferror(tsv)&&span.hits==1?span.point:(Box){0};
}

// 0 pending, -1 operational error, 1 completed (possibly empty text).
static int ocr_collect(wchar_t *out,int capacity,const wchar_t *phrase,Box *point) {
    if(point)*point=(Box){0};
    if(!ocr_process)return -1;
    DWORD result=WaitForSingleObject(ocr_process,0);
    if(result==WAIT_TIMEOUT&&GetTickCount64()-ocr_started<8000)return 0;
    DWORD code=1;
    if(result!=WAIT_OBJECT_0||!GetExitCodeProcess(ocr_process,&code)||code){
        ocr_end();return -1;
    }
    FILE *a=_wfopen(ocr_output,L"rb");
    if(!a){ocr_end();return -1;}
    char b[8193];size_t n=fread(b,1,sizeof(b)-1,a);fclose(a);b[n]=0;
    if(!MultiByteToWideChar(CP_UTF8,0,b,-1,out,capacity)){
        ocr_end();return -1;
    }
    if(point&&phrase&&ocr_tsv[0]){
        FILE *tsv=_wfopen(ocr_tsv,L"rb");
        if(!tsv){ocr_end();return -1;}
        *point=ocr_locate(tsv,phrase,ocr_area);
        fclose(tsv);
    }
    ocr_end();return 1;
}
static void ocr_test_poll(void) {
    if(!ocr_testing)return;
    Step *s=current();
    bool locate=s&&s->type==OCR&&s->act!=0;
    Box point;
    wchar_t text[8193];int status=ocr_collect(text,8193,locate?s->text:NULL,&point);
    if(!status)return;
    if(status<0){test_badge(L"✕ Erro no OCR",-1);note(L"OCR falhou. Confirme o Tesseract e os idiomas por e eng.");return;}
    bool read=s&&s->type==OCR&&text_contains(text,s->text);
    bool match=locate?point.w!=0:read;
    wchar_t msg[230];
    if(locate&&match)swprintf(msg,230,L"X=%d, Y=%d.",point.x,point.y);
    else swprintf(msg,230,L"%ls | OCR leu: %.115ls",
        match?L"Texto encontrado":locate&&read?L"Não há uma posição única para esse texto":L"Texto não encontrado",
        text[0]?text:L"(vazio)");
    test_note(msg,match?1:-1);
    if(locate&&match&&stamp_test_requested)touch_bubble_preview(point.x,point.y);
    if(locate&&read&&!match)test_badge(L"✕ Ambíguo",-1);
}


static int loop_basename(wchar_t *out,size_t cap,const wchar_t *path) {
    const wchar_t *slash=wcsrchr(path,L'\\');
    return swprintf(out,cap,L"%.100ls",slash?slash+1:path);
}

static bool loop_local_path(const wchar_t *p) {
    size_t len=wcslen(p);
    if(len<12||p[1]!=L':'||p[2]!=L'\\'||wcschr(p+2,L':')||
          _wcsicmp(p+len-8,L".j5fluxo"))return false;
    wchar_t root[4]={p[0],L':',L'\\',0};
    UINT t=GetDriveTypeW(root);
    return t==DRIVE_FIXED||t==DRIVE_REMOVABLE||t==DRIVE_RAMDISK;
}

static bool loop_shape(const Flow *g,int at,bool draft) {
    const Step *l=&g->s[at];
    if(l->loop_count<1||l->loop_count>999||!l->name[0]||
       l->loop_first<1||l->loop_last<l->loop_first||l->loop_last>g->n||
       (!draft&&at>=l->loop_first-1)||
       !wmemchr(l->loop_file,0,1024)||
       (l->loop_file[0]&&!loop_local_path(l->loop_file)))return false;
    for(int i=0;i<g->n;i++) if(i!=at&&g->s[i].type==LOOP) {
        const Step *other=&g->s[i];
        if(i+1>=l->loop_first&&i+1<=l->loop_last)return false;
        if(other->loop_first>0&&other->loop_last>=other->loop_first&&
           (l->loop_first<=other->loop_last&&l->loop_last>=other->loop_first))return false;
    }
    return true;
}
static bool valid_goto(const Flow *g,int at){
    const Step *s=&g->s[at];
    if(!wmemchr(s->loop_file,0,1024)||!s->name[0])return false;
    if(s->loop_file[0])return s->yes==0&&loop_local_path(s->loop_file);
    return s->yes>0&&s->yes<=g->n&&s->yes!=at+1;
}
static bool valid_blocks(const Flow *g) {
    int *ends=g->collection&&g->n?malloc((size_t)g->n*sizeof(*ends)):NULL;
    if(g->collection&&g->n&&!ends)return false;
    int depth=0;bool ok=true;
    for(int i=0;ok&&i<g->n;i++){
        const Step *s=&g->s[i];
        if(s->type==BLOCK){
            if(!ends||!s->name[0]||s->loop_last<=i+1||s->loop_last>g->n||
               (depth&&s->loop_last>=ends[depth-1])||g->s[s->loop_last-1].type!=BLOCK_END)ok=false;
            else ends[depth++]=s->loop_last;
        }else if(s->type==BLOCK_END){
            if(!depth||ends[depth-1]!=i+1)ok=false;
            else depth--;
        }
    }
    free(ends);return ok&&!depth;
}
static bool valid(const Flow *g) {
    if(g->n<1||g->n>ROW_MAX||g->n>g->allocated||!g->s||g->w<4||g->w>LIM||g->h<4||g->h>LIM) return false;
    if(!valid_blocks(g))return false;
    for(int i=0;i<g->n;i++) {
        const Step *s=&g->s[i];
        if(s->type==LOOP&&!loop_shape(g,i,false))return false;
        if(s->type==GO_TO&&!valid_goto(g,i))return false;
        if(s->type<IMAGE||s->type>PASTE_TEXT||!wmemchr(s->name,0,64)||!wmemchr(s->text,0,160)
           ||s->ms<0||s->ms>900000||s->tol<0||s->tol>255||
           s->before_click_ms<0||s->before_click_ms>CLICKWAIT_MAX||
           s->yes< -1||s->yes>g->n||s->no<ON_MISS_NEXT||s->no>g->n||
           s->mode<0||s->mode>(s->type==CLICK?CLICK_NAME_EXACT:2)||s->act<0||s->act>2||s->align<0||s->align>1||
           !wmemchr(s->vx,0,24)||!wmemchr(s->vy,0,24)||
           (s->jitter!=0&&(s->jitter<2||s->jitter>JITTER_MAX))
           ||s->unit<0||s->unit>2||s->nk<0||s->nk>8||s->dir<0||s->dir>1) return false;
        if((s->type==MOVE||s->type==PATH||s->type==POSITION)&&!boxok(s->xy,g->w,g->h))return false;
        if(!wmemchr(s->observation,0,OBS_CAP))return false;
        if(s->type==PATH&&(!boxok(s->other,g->w,g->h)||!path_touch_flags(s->drag_flags)))return false;
        if(s->type!=PATH&&s->drag_flags)return false;
        if(s->type==SCROLL&&(s->ms<1||s->ms>25))return false;
        if(s->type==KEY&&s->nk!=1)return false;
        if(s->type==CHORD&&s->nk<2)return false;
        for(int k=0;k<s->nk;k++)if(!android_vk(s->keys[k]))return false;
        if((s->type==WRITE||s->type==PASTE_TEXT)&&!s->text[0])return false;
        if(s->type==IMAGE&&!image_configuration_valid(s,g->w,g->h))return false;
        if(s->type!=IMAGE&&(!fullbox(s->extra_images[0].box)||!fullbox(s->extra_images[1].box)))return false;
        if(s->type==OCR&&(!s->text[0]||(!fullbox(s->roi)&&!boxok(s->roi,g->w,g->h)))) return false;
        if(s->type==CLICK&&click_delta(s->mode)&&
           (s->other.x< -DELTA_LIMIT||s->other.x>DELTA_LIMIT||s->other.y< -DELTA_LIMIT||s->other.y>DELTA_LIMIT))return false;
        if(s->type==CLICK && !s->mode && !boxok(s->xy,g->w,g->h)) return false;
        if(s->type==CLICK && click_name(s->mode) && (!s->vx[0]||!s->vy[0])) return false;
    }
    return true;
}

static int var_get(const wchar_t *name) {
    for(int i=0;i<nvars;i++) if(!wcscmp(vars[i].name,name)) return vars[i].value;
    return -1;
}
static void var_set(const wchar_t *name,int value) {
    if(!*name) return;
    int i=0;
    for(;i<nvars;i++) if(!wcscmp(vars[i].name,name)) break;
    if(i==nvars) {
        if(nvars>=VALUES_MAX) return;
        wcscpy(vars[nvars++].name,name);
    }
    vars[i].value=value;
}

static struct {wchar_t name[24];int x,y;} pos[POSITIONS_MAX];
static int npos;
static int find_pos(const wchar_t *name) {
    for(int i=0;i<npos;i++)if(!wcscmp(pos[i].name,name))return i;
    return -1;
}
static void save_pos(const wchar_t *name,int x,int y) {
    if(!*name)return;
    int i=find_pos(name);
    if(i<0){
        if(npos>=POSITIONS_MAX)return;
        i=npos++;wcscpy(pos[i].name,name);
    }
    pos[i].x=x;pos[i].y=y;
}
static bool named_pos(const Step *s) {return s->vx[0]&&!wcscmp(s->vx,s->vy);}

/* Existing v6 loop steps left mode at zero.  No new on-disk field. */
enum { LOOP_MODE_NEXT=1, LOOP_CHOICE_STOP=0, LOOP_CHOICE_OTHER=1, LOOP_CHOICE_NEXT=2 };

static void chain_to(const wchar_t *path,int origin){
    if(loop_hops>=8||!loop_local_path(path)||
       (flow_file[0]&&!_wcsicmp(path,flow_file))||
       (loop_source_file[0]&&loop_source&&!_wcsicmp(path,loop_source_file))){
        end(L"Encadeamento cancelado: destino local inválido, circular ou limite atingido.");
        return;
    }
    Flow *g=calloc(1,sizeof(*g));
    if(!g||!read_flow(path,g)||g->w!=f.w||g->h!=f.h||!reserve_ui(g->n)){
        flow_free(g);
        end(L"Não foi possível abrir o fluxo de destino com a mesma resolução.");
        return;
    }
    if(!loop_source){
        loop_source=malloc(sizeof(*loop_source));
        if(!loop_source){flow_free(g);end(L"Não foi possível preservar o fluxo original.");return;}
        *loop_source=f;
        wcscpy(loop_source_file,flow_file);
        loop_source_row=origin;
    }else flow_dispose(&f);
    wcscpy(flow_file,path);
    f=*g;free(g);
    loop_at=-1;loop_pass=0;loop_finished=false;loop_hops++;execution_owner=-2;
    searching=false;nvars=substep=npos=0;matchx=matchy=-1;cursor_x=cursor_y=-1;relative_reset();
    pc=0;sel=0;active_row=-1;list();show_fields();
}
static void loop_boundary(void) {
    Step *l=&f.s[loop_at];
    loop_finished=false;
    if(loop_pass<l->loop_count){
        loop_pass++;
        pc=l->loop_first-1;
        return;
    }
    if(!l->loop_file[0]){
        if(l->mode==LOOP_MODE_NEXT){
            /* loop_last is 1-based, so it doubles as the next 0-based index. */
            pc=l->loop_last;
            loop_at=-1;loop_pass=0;searching=false;substep=0;
        }else end_result_at(L"Loop concluído. Fluxo parado.",false,loop_at);
        return;
    }
    chain_to(l->loop_file,loop_at);
}
static void branch(int);
static void miss(const Step *s) {
    if(s->no==ON_MISS_NEXT)branch(-1);
    else if(s->no<=0)end_result_at(L"Não encontrado no tempo definido. Fluxo parado.",true,pc);
    else branch(s->no);
}
static void branch(int dest) {
    if(dest==0){
        end_result_at(L"Fluxo parado conforme configurado nesta etapa.",false,pc);
        return;
    }
    int next=dest==-1?pc+1:dest-1;
    if(loop_at>=0){
        const Step *l=&f.s[loop_at];
        bool outside=next<l->loop_first-1||next>l->loop_last-1;
        if(dest>0&&outside){
            loop_at=-1;loop_pass=0;loop_finished=false;
        }else{
            if(pc==l->loop_last-1){
                loop_finished=true;searching=false;substep=0;return;
            }
            if(outside){
                end(L"Um desvio saiu da faixa do loop antes da última etapa.");
                return;
            }
        }
    }
    pc=next;
    searching=false;substep=0;
}
static void emit_search_click(const Step *s,Box point,uint64_t t) {
    int jitter=s->type==IMAGE?s->jitter:0;
    if(!emit_at(point.x,point.y,jitter)){
        end(s->type==OCR?L"Não foi possível clicar no texto encontrado.":L"Não foi possível enviar o clique.");
        return;
    }
    refresh();branch(s->yes);due=t+300;
}
static void search_click(const Step *s,Box point,uint64_t t) {
    if(!s->before_click_ms){emit_search_click(s,point,t);return;}
    waiting_click=point;
    due=t+s->before_click_ms;
    wchar_t msg[160];
    swprintf(msg,160,L"Etapa %d: encontrado. Aguardando %d ms para clicar.",pc+1,s->before_click_ms);
    note(msg);
}
/* Brent's cycle detection, only for consecutive unconditional local jumps.
 * Entering any wait, search, loop, file transition, or executable action
 * clears the probe. There is no elapsed-time or step-count threshold. */
static bool jump_cycle(int row){
    if(jump_anchor<0){
        jump_anchor=row;jump_span=0;jump_power=1;
        return false;
    }
    if(row==jump_anchor)return true;
    if(++jump_span==jump_power){
        jump_anchor=row;
        jump_span=0;
        jump_power*=2;
    }
    return false;
}
static void ocr_found(const Step *s,Box point,uint64_t t){
    if(s->act==1)search_click(s,point,t);
    else if(s->act==2){
        if(!move_mouse(point.x,point.y)){end(L"Não foi possível mover o mouse para o texto.");return;}
        due=t+300;branch(s->yes);
    }else {due=t+120;branch(s->yes);}
}
void sc_flow_tick(void) {
    agenda_poll();
    if(!busy){ocr_test_poll();return;}
    uint64_t t=GetTickCount64();
    if(waiting_click.w&&(!scr||!scr->frame||scr->frame->width!=srcw||scr->frame->height!=srch)){
        end(L"A resolução mudou antes do clique. Fluxo parado.");return;
    }
    if(t<due) return;
    if(loop_finished){
        loop_boundary();
        return;
    }
    if(pc>=f.n) {end_result(dry?L"Teste concluído.":L"Fluxo concluído.",false);return;}
    if(!scr||!scr->frame||scr->frame->width!=srcw||scr->frame->height!=srch) {
        end(L"A resolucao mudou ou a imagem foi perdida. Fluxo parado.");return;
    }
    Step *s=&f.s[pc];
    bool local_jump=s->type==GO_TO&&!s->loop_file[0]&&loop_at<0;
    if(!local_jump)jump_anchor=-1;
    if(f.collection&&!searching&&!substep&&!waiting_click.w){
        int owner=s->type==BLOCK?pc:block_owner(pc);
        if(owner!=execution_owner){
            execution_owner=owner;
            nvars=npos=0;matchx=matchy=cursor_x=cursor_y=-1;relative_reset();
        }
    }
    if(waiting_click.w){
        Box point=waiting_click;waiting_click=(Box){0};
        emit_search_click(s,point,t);
        return;
    }
    if(!searching&&!substep) {
        select_row(pc);
        wchar_t status[128]; swprintf(status,128,L"%ls: etapa %d - %ls",dry?L"Teste":L"Executando",pc+1,s->name);
        note(status); if(steps<UINT64_MAX)steps++;
    }
    if(s->type==BLOCK||s->type==BLOCK_END){
        branch(-1);return;
    }
    if(s->type==GO_TO){
        if(!valid_goto(&f,pc)){end(L"Revise o destino da ação Vá para.");return;}
        if(local_jump&&jump_cycle(pc)){
            end(L"Ciclo de ações Vá para sem espera ou execução. Fluxo parado.");
            return;
        }
        if(s->loop_file[0])chain_to(s->loop_file,pc);
        else{
            if(f.s[s->yes-1].type==BLOCK&&s->yes-1!=block_owner(pc)){
                loop_at=-1;loop_pass=0;loop_finished=false;
            }
            branch(s->yes);
        }
        return;
    }
    if(s->type==LOOP){
        if(loop_at>=0||!loop_shape(&f,pc,false)){end(L"Revise o início e o fim do loop.");return;}
        loop_at=pc;loop_pass=1;pc=s->loop_first-1;
        return;
    }
    if(s->type==DELAY) {due=t+s->ms;branch(-1);return;}
    if(s->type==PHONE_BACK||s->type==PHONE_RECENT){
        if(!send_phone(s->type==PHONE_RECENT)){end(L"Não foi possível enviar o comando ao celular.");return;}
        due=t+300;branch(-1);return;
    }
    if(s->type==CLICK) {
        int x=s->mode==1?matchx:s->xy.x,y=s->mode==1?matchy:s->xy.y;
        if(click_name(s->mode)) {
            if(named_pos(s)){
                int i=find_pos(s->vx);x=i>=0?pos[i].x:-1;y=i>=0?pos[i].y:-1;
            }else{x=var_get(s->vx);y=var_get(s->vy);}
        }
        if(s->mode>=CLICK_RELATIVE){
            if(!click_name(s->mode)){
                x=relative_x;y=relative_y;
                if(s->mode==CLICK_MOUSE_EXACT&&(x<0||y<0))
                    live_click_pointer(&x,&y);
            }
            if(x<0||y<0){
                end(click_name(s->mode)?L"Posição pelo nome ainda não encontrada neste bloco.":
                    L"Sem posição do mouse no vídeo do celular. Posicione o mouse ou use Mover mouse antes do clique.");return;
            }
            int px,py,dx=click_delta(s->mode)?s->other.x:0,dy=click_delta(s->mode)?s->other.y:0;
            if(!relative_target(x,y,f.w,f.h,srcw,srch,scr->rotation,dx,dy,&px,&py)){
                end(L"O deslocamento aponta para fora do vídeo. Clique cancelado.");return;
            }
            if(!emit_native(px,py,0)){end(L"Não foi possível enviar o clique relativo.");return;}
            refresh();due=t+300;branch(-1);return;
        }
        if(x<0||y<0) {end(L"Posição ainda não confirmada. Clique cancelado.");return;}
        if(!emit_at(x,y,s->jitter)) {end(L"Nao foi possivel enviar o clique.");return;}
        refresh();due=t+300;branch(-1);return;
    }
    if(s->type==KEY||s->type==CHORD) {
        if(!send_keys(s)){end(L"Nao foi possivel enviar as teclas.");return;}
        due=t+100;branch(-1);return;
    }
    if(s->type==WRITE) {
        if(!s->text[substep]){branch(-1);due=t+100;return;}
        if(!send_char(s->text[substep++])){end(L"Caractere nao suportado nesta etapa.");return;}
        due=t+mx(35,s->ms);return;
    }
    if(s->type==PASTE_TEXT) {
        if(!send_paste_text(s->text)){end(L"Não foi possível enviar o texto para colar.");return;}
        due=t+300;branch(-1);return;
    }
    if(s->type==POSITION) {mark_flow_pointer(s->xy.x,s->xy.y);branch(-1);return;}
    if(s->type==MOVE||s->type==PATH) {
        int count=s->type==PATH?mx(1,mn(60,s->ms/40)):0;
        int x=s->xy.x,y=s->xy.y;
        if(count){x=path_interpolate(x,s->other.x,substep,count);y=path_interpolate(y,s->other.y,substep,count);}
        if(s->type==PATH&&s->drag_flags==DRAG_BOTH){
            uint8_t action=!substep?AMOTION_EVENT_ACTION_DOWN:substep==count?
                AMOTION_EVENT_ACTION_UP:AMOTION_EVENT_ACTION_MOVE;
            if(!gesture_touch(x,y,action)){end(L"Não foi possível arrastar. Fluxo parado.");return;}
            mark_flow_pointer(x,y);
        }else if(!move_mouse(x,y)){end(L"Nao foi possivel mover o mouse no espelhamento.");return;}
        if(substep++>=count)branch(-1);
        due=t+(count?mx(16,s->ms/count):100);return;
    }
    if(s->type==CURCLICK) {
        int x=cursor_x,y=cursor_y;
        if(x<0||y<0||!emit_at(x,y,s->jitter)){
            end(L"Posicione o ponteiro no celular antes de clicar.");return;
        }
        due=t+300;branch(-1);return;
    }
    if(s->type==SCROLL) {
        int x=s->xy.w?s->xy.x:cursor_x,y=s->xy.w?s->xy.y:cursor_y;
        if(!send_scroll(x,y,s->dir)){end(L"Defina o ponto ou posicione o ponteiro no celular.");return;}
        if(++substep>=s->ms)branch(-1);
        due=t+100;return;
    }
    if(s->type==OCR) {
        bool first=!searching;
        if(first){searching=true;deadline=t+s->ms;matchx=matchy=-1;if(s->act==2)relative_reset();}
        if(!ocr_process) {
            if(!first&&t>=deadline){miss(s);due=t+120;return;}
            if(!frame(false)||!ocr_launch(s->roi,false,s->act!=0)) {
                end(L"OCR indisponivel. Confirme a instalacao do Tesseract por+eng.");return;
            }
            due=t+100;return;
        }
        wchar_t result[8193];Box point;
        bool locate=s->act!=0;
        int status=ocr_collect(result,8193,locate?s->text:NULL,&point);
        if(status<0){end(L"OCR falhou. Fluxo parado sem clicar.");return;}
        if(!status){due=t+100;return;}
        if(locate?point.w!=0:text_contains(result,s->text)){
            diag_hit(s);
            ocr_found(s,point,t);
            return;
        }
        if(t>=deadline){miss(s);due=t+120;return;}
        due=t+500;return;
    }
    if(!searching) {
        searching=true;deadline=t+s->ms;matchx=matchy=-1;
        if(s->act==2)relative_reset();
        if(named_pos(s))save_pos(s->vx,-1,-1);
        else {var_set(s->vx,-1);var_set(s->vy,-1);}
    }
    if(!frame(false)) {end(L"Nao foi possivel ler a imagem do celular.");return;}
    if(scan_images(s,&matchx,&matchy)>=0) {
        diag_hit(s);
        if(named_pos(s))save_pos(s->vx,matchx,matchy);
        else {var_set(s->vx,matchx);var_set(s->vy,matchy);}
        if(s->act==1){
            refresh();search_click(s,(Box){matchx,matchy,1,1},t);
            return;
        }
        if(s->act==2&&!move_mouse(matchx,matchy)){
            end(L"Não foi possível mover o mouse para a imagem.");return;
        }
        refresh();due=t+(s->act?300:120);branch(s->yes);
    } else if(t>=deadline) {miss(s);due=t+120;refresh();}
    else due=t+180;
}

static void setnum(int id,int value) {
    wchar_t b[20];swprintf(b,20,L"%d",value);SetWindowTextW(item[id],b);
}
static int number(int id,int d,int low,int hi) {
    wchar_t b[30],*end;
    GetWindowTextW(item[id],b,30);
    long n=wcstol(b,&end,10);
    return end==b||*end?d:(int)mx(low,mn(hi,n));
}
/* Unit displayed with WAIT; changing the combo must not reinterpret old text. */
static int delay_display_unit;
static void put_delay_time(int unit,int ms){
    wchar_t b[40];swprintf(b,40,L"%.9g",(double)ms/units[unit]);
    SetWindowTextW(item[WAIT],b);delay_display_unit=unit;
}
static int delay_ms(int unit,int fallback) {
    if(unit<0||unit>2)return fallback;
    wchar_t b[40],*e;GetWindowTextW(item[WAIT],b,40);
    for(wchar_t *p=b;*p;p++)if(*p==L',')*p=L'.';
    double d=wcstod(b,&e)*units[unit];
    if(e==b||*e||!(d>=0&&d<=900000))return fallback;
    return (int)(d+0.5);
}
static void delay_unit_changed(void){
    Step *s=current();
    if(!detail||!s||s->type!=DELAY)return;
    int unit=(int)SendMessageW(item[UNIT],CB_GETCURSEL,0,0);
    if(unit<0||unit>2||unit==delay_display_unit)return;
    int ms=unit?units[unit]:delay_ms(delay_display_unit,s->ms);
    put_delay_time(unit,ms);
}
static void put_dest(int id,int value) {
    if(id==NO&&value==-1)value=0;
    HWND c=item[id];int count=(int)SendMessageW(c,CB_GETCOUNT,0,0);
    for(int i=0;i<count;i++)if((int)SendMessageW(c,CB_GETITEMDATA,i,0)==value){
        SendMessageW(c,CB_SETCURSEL,i,0);return;
    }
    SendMessageW(c,CB_SETCURSEL,0,0);
}
enum { DEST_INVALID=-3, DEST_AMBIGUOUS=-4 };
/* Block numbers are presentation only. Saved jumps keep the actual header row. */
static int block_number(int row) {
    int number=0;
    for(int i=0;i<=row&&i<f.n;i++)if(f.s[i].type==BLOCK)number++;
    return number;
}
static void format_destination(wchar_t *out,size_t len,int row,int ordinal){
    const Step *s=&f.s[row];
    if(s->type==BLOCK)swprintf(out,len,L"Bloco %d — %ls",ordinal,s->name);
    else swprintf(out,len,L"%02d - %ls%ls",row+1,
        s->type==LOOP?L"Início do loop: ":L"",s->name);
}
static bool same_dest(const wchar_t *a,const wchar_t *b){
    return CompareStringOrdinal(a,-1,b,-1,TRUE)==CSTR_EQUAL;
}
static bool dest_space(wchar_t c){
    return c==L' '||c==L'\t'||c==L'\r'||c==L'\n'||c==0xa0;
}
static int typed_destination(int id){
    wchar_t raw[160],label[112];
    GetWindowTextW(item[id],raw,160);
    wchar_t *value=raw;
    while(dest_space(*value))value++;
    size_t n=wcslen(value);
    while(n&&dest_space(value[n-1]))value[--n]=0;
    if(!n)return DEST_INVALID;
    if(same_dest(value,L"Parar fluxo"))return 0;
    if(same_dest(value,L"Próxima etapa"))return id==YES?-1:ON_MISS_NEXT;
    wchar_t *number=value;
    if(*number==L'#')number++;
    wchar_t *end;
    if(*number>=L'0'&&*number<=L'9'){
        long row=wcstol(number,&end,10);
        if(!*end)return row>=1&&row<=f.n&&f.s[row-1].type!=BLOCK_END?(int)row:DEST_INVALID;
    }
    long exact_block=0;
    if(n>6&&CompareStringOrdinal(value,5,L"Bloco",5,TRUE)==CSTR_EQUAL&&dest_space(value[5])){
        wchar_t *digit=value+6;
        while(dest_space(*digit))digit++;
        if(*digit>=L'1'&&*digit<=L'9'){
            long k=wcstol(digit,&end,10);
            if(!*end&&k<=f.n)exact_block=k;
        }
    }
    int found=0,local=0,owner=block_owner(sel),ordinal=0;
    for(int row=0;row<f.n;row++)if(f.s[row].type!=BLOCK_END){
        if(f.s[row].type==BLOCK){
            ordinal++;
            if(ordinal==exact_block)return row+1;
            // Accept an explicit legacy label copied from older releases.
            swprintf(label,112,L"%02d - Bloco: %ls",row+1,f.s[row].name);
            if(same_dest(value,label))return row+1;
        }
        format_destination(label,112,row,ordinal);
        if(same_dest(value,label))return row+1;
        if(same_dest(value,f.s[row].name)){
            if(found>0)found=DEST_AMBIGUOUS;
            else if(!found)found=row+1;
            if(owner>=0&&block_owner(row)==owner){
                if(local>0)local=DEST_AMBIGUOUS;
                else if(!local)local=row+1;
            }
        }
    }
    // A bare name in a block is always local. A numbered/list choice is explicit.
    if(owner>=0)return local?local:DEST_INVALID;
    return found?found:DEST_INVALID;
}
static int clickwait_value(void) {
    wchar_t raw[20],*end;
    GetWindowTextW(item[CLICKWAIT],raw,20);
    if(!raw[0])return 0;
    long value=wcstol(raw,&end,10);
    return end!=raw&&!*end&&value>=0&&value<=CLICKWAIT_MAX?(int)value:-1;
}
static bool delta_value(int id,int *out){
    wchar_t raw[20],*end;
    GetWindowTextW(item[id],raw,20);
    if(!raw[0]){*out=0;return true;}
    long v=wcstol(raw,&end,10);
    if(end==raw||*end||v< -DELTA_LIMIT||v>DELTA_LIMIT)return false;
    *out=(int)v;return true;
}
static void store_fields(void) {
    if(!detail)return;
    Step *s=current();if(!s) return;
    GetWindowTextW(item[NAME],s->name,64);
    if(s->type==BLOCK){if(!s->name[0])wcscpy(s->name,L"Bloco");return;}
    if(s->type==GO_TO){
        if(!s->name[0])wcscpy(s->name,L"Vá para");
        int picked=(int)SendMessageW(item[GDEST],CB_GETCURSEL,0,0);
        s->yes=picked<0?0:(int)SendMessageW(item[GDEST],CB_GETITEMDATA,picked,0);
        if(s->yes!=0||picked<0)s->loop_file[0]=0;
        return;
    }
    if(s->type==LOOP){
        int first=(int)SendMessageW(item[LFIRST],CB_GETCURSEL,0,0);
        int last=(int)SendMessageW(item[LLAST],CB_GETCURSEL,0,0);
        s->loop_first=first>=0?(int)SendMessageW(item[LFIRST],CB_GETITEMDATA,first,0):0;
        s->loop_last=last>=0?(int)SendMessageW(item[LLAST],CB_GETITEMDATA,last,0):0;
        wchar_t count[32],*end;
        GetWindowTextW(item[LCOUNT],count,32);
        long n=wcstol(count,&end,10);
        s->loop_count=end!=count&&!*end&&n>=1&&n<=999?(int)n:0;
        LRESULT after=SendMessageW(item[LACTION],CB_GETCURSEL,0,0);
        s->mode=after==LOOP_CHOICE_NEXT?LOOP_MODE_NEXT:0;
        if(after!=LOOP_CHOICE_OTHER)s->loop_file[0]=0;
        return;
    }
    if(!s->name[0])wcscpy(s->name,kind(s->type));
    GetWindowTextW(item[OCRTEXT],s->text,160);
    if(s->type==IMAGE||s->type==OCR)GetWindowTextW(item[OBSERVATION],s->observation,OBS_CAP);
    bool legacy=!named_pos(s)&&(s->vx[0]||s->vy[0]);
    /* Image position assignment is hidden, not erased from existing flows. */
    if(s->type!=IMAGE){
        if(s->type==CLICK&&!legacy){
            GetWindowTextW(item[VARPOS],s->vx,24);wcscpy(s->vy,s->vx);
        }else{
            GetWindowTextW(item[VARX],s->vx,24);GetWindowTextW(item[VARY],s->vy,24);
        }
    }
    int j=(int)SendMessageW(item[JITTER],CB_GETCURSEL,0,0);
    s->jitter=j>0?j+1:0;
    if(s->type==IMAGE)s->tol=number(TOL,s->tol,0,255);
    s->unit=mx(0,SendMessageW(item[UNIT],CB_GETCURSEL,0,0));
    s->dir=mx(0,SendMessageW(item[DIR],CB_GETCURSEL,0,0));
    if(s->type==DELAY)s->ms=delay_ms(s->unit,s->ms);
    else s->ms=number(WAIT,s->type==SCROLL?3:800,s->type==SCROLL?1:0,
        s->type==SCROLL?25:s->type==WRITE?2000:s->type==PATH?10000:120000);
    if(s->type==IMAGE||s->type==OCR){
        int success=typed_destination(YES),failure=typed_destination(NO);
        if(success>=ON_MISS_NEXT)s->yes=success;
        if(failure>=ON_MISS_NEXT)s->no=failure;
    }
    if(s->type==CLICK&&s->mode){
        int source=(int)SendMessageW(item[MODE],CB_GETCURSEL,0,0);
        bool ignore=SendMessageW(item[CLICK_IGNORE],BM_GETCHECK,0,0)==BST_CHECKED;
        if(source==CLICK_SOURCE_IMAGE)s->mode=1;
        else if(source==CLICK_SOURCE_NAME)
            s->mode=ignore?(s->mode==2?2:CLICK_NAME_EXACT):CLICK_NAME_OFFSET;
        else s->mode=ignore?CLICK_MOUSE_EXACT:CLICK_RELATIVE;
        if(click_delta(s->mode)){
            delta_value(DELTA_X,&s->other.x);delta_value(DELTA_Y,&s->other.y);
        }
    }else if(s->type!=CLICK)s->mode=mx(0,SendMessageW(item[MODE],CB_GETCURSEL,0,0));
    s->act=mx(0,SendMessageW(item[s->type==OCR?OCRACT:ACT],CB_GETCURSEL,0,0));
    s->align=mx(0,SendMessageW(item[ALIGN],CB_GETCURSEL,0,0));
    if(s->type==IMAGE||s->type==OCR){
        int wait=clickwait_value();
        if(wait>=0)s->before_click_ms=wait;
    }
}
static const wchar_t *kind(int type) {
    if(type==LOOP)return L"Inserir loop";
    if(type==GO_TO)return L"Vá para";
    if(type==BLOCK)return L"Bloco";
    if(type==BLOCK_END)return L"Fim do bloco";
    if(type==PASTE_TEXT)return L"Colar texto";
    static const wchar_t *types[]={L"",L"Buscar imagem",L"Delay",L"Clique",L"Reconhecer texto",
      L"Pressionar tecla",L"Combinar teclas",L"Inserir texto",L"Mover mouse",L"Mover de A para B",
      L"Rolar tela",L"Clicar na posicao do mouse",L"Localizacao gravada",L"Voltar",L"Recentes"};
    return type>=1&&type<=PHONE_RECENT?types[type]:L"Ação";
}
static void list(void) {
    show_document_name();home_table();
    int ids[2]={YES,NO};
    for(int j=0;j<2;j++) {
        HWND c=item[ids[j]];
        SendMessageW(c,CB_RESETCONTENT,0,0);
        SendMessageW(c,CB_ADDSTRING,0,(LPARAM)(j?L"Parar fluxo":L"Próxima etapa"));
        SendMessageW(c,CB_ADDSTRING,0,(LPARAM)(j?L"Próxima etapa":L"Parar fluxo"));
        SendMessageW(c,CB_SETITEMDATA,0,j?0:-1);
        SendMessageW(c,CB_SETITEMDATA,1,j?ON_MISS_NEXT:0);
        int ordinal=0;
        for(int i=0;i<f.n;i++) if(f.s[i].type!=BLOCK_END) {
            if(f.s[i].type==BLOCK)ordinal++;
            wchar_t b[112];format_destination(b,112,i,ordinal);
            LRESULT r=SendMessageW(c,CB_ADDSTRING,0,(LPARAM)b);
            if(r>=0)SendMessageW(c,CB_SETITEMDATA,r,i+1);
        }
    }
}
static void show_fields(void) {
    Step *s=current();
    SetWindowTextW(item[NAME],s?s->name:L"");
    if(s&&s->type==GO_TO){
        HWND dest=item[GDEST];
        SendMessageW(dest,CB_RESETCONTENT,0,0);
        LRESULT other=SendMessageW(dest,CB_ADDSTRING,0,(LPARAM)L"Outro fluxo salvo");
        if(other>=0){
            SendMessageW(dest,CB_SETITEMDATA,other,0);
            if(s->loop_file[0])SendMessageW(dest,CB_SETCURSEL,other,0);
        }
        int own=block_owner(sel),ordinal=0;
        for(int i=0;i<f.n;i++){
            if(f.s[i].type==BLOCK)ordinal++;
            if(i==sel||f.s[i].type==BLOCK_END)continue;
            wchar_t title[130];
            if(f.s[i].type==BLOCK){
                if(i==own&&s->yes!=i+1)continue;
                swprintf(title,130,L"Ir para outro bloco: Bloco %d — %ls",ordinal,f.s[i].name);
            }else format_destination(title,130,i,ordinal);
            LRESULT n=SendMessageW(dest,CB_ADDSTRING,0,(LPARAM)title);
            if(n>=0){
                SendMessageW(dest,CB_SETITEMDATA,n,i+1);
                if(!s->loop_file[0]&&s->yes==i+1)SendMessageW(dest,CB_SETCURSEL,n,0);
            }
        }
        wchar_t named[110];loop_basename(named,110,s->loop_file);
        SetWindowTextW(item[GFILE],named);
    }
    if(s&&s->type==LOOP){
        HWND pairs[2]={item[LFIRST],item[LLAST]};
        int chosen[2]={s->loop_first,s->loop_last};
        for(int j=0;j<2;j++){
            SendMessageW(pairs[j],CB_RESETCONTENT,0,0);
            for(int i=0;i<f.n;i++) if(f.s[i].type!=LOOP&&f.s[i].type!=BLOCK_END){
                wchar_t label[100];swprintf(label,100,L"%02d - %ls",i+1,f.s[i].name);
                LRESULT n=SendMessageW(pairs[j],CB_ADDSTRING,0,(LPARAM)label);
                if(n>=0){
                    SendMessageW(pairs[j],CB_SETITEMDATA,n,i+1);
                    if(i+1==chosen[j])SendMessageW(pairs[j],CB_SETCURSEL,n,0);
                }
            }
        }
        setnum(LCOUNT,s->loop_count?s->loop_count:2);
        SendMessageW(item[LACTION],CB_SETCURSEL,s->loop_file[0]?LOOP_CHOICE_OTHER:
            s->mode==LOOP_MODE_NEXT?LOOP_CHOICE_NEXT:LOOP_CHOICE_STOP,0);
        wchar_t named[110];loop_basename(named,110,s->loop_file);SetWindowTextW(item[LFILE],named);
    }
    SetWindowTextW(item[OCRTEXT],s?s->text:L"");
    EnableWindow(item[OCRTEXT],s&&(s->type==OCR||s->type==WRITE||s->type==PASTE_TEXT));
    EnableWindow(item[DETECT],s&&(s->type==OCR||s->type==IMAGE));
    SendMessageW(item[DETECT],CB_SETCURSEL,s&&s->type==OCR?1:0,0);
    SetWindowTextW(item[VARX],s?s->vx:L"");SetWindowTextW(item[VARY],s?s->vy:L"");
    HWND vp=item[VARPOS];SendMessageW(vp,CB_RESETCONTENT,0,0);
    for(int i=0;i<f.n;i++) if(f.s[i].type==IMAGE&&named_pos(&f.s[i])&&
        SendMessageW(vp,CB_FINDSTRINGEXACT,(WPARAM)-1,(LPARAM)f.s[i].vx)==CB_ERR)
        SendMessageW(vp,CB_ADDSTRING,0,(LPARAM)f.s[i].vx);
    SetWindowTextW(vp,s&&named_pos(s)?s->vx:L"");
    SendMessageW(item[JITTER],CB_SETCURSEL,s&&s->jitter?s->jitter-1:0,0);
    setnum(TOL,s?s->tol:19);
    setnum(CLICKWAIT,s?s->before_click_ms:0);
    SetWindowTextW(item[OBSERVATION],s&&(s->type==IMAGE||s->type==OCR)?s->observation:L"");
    if(item[PRESS_A]&&s&&s->type==PATH){
        SetWindowTextW(item[PICK_A],s->xy.w&&!(s->drag_flags&DRAG_A)?L"✓ Capturar local A":L"Capturar local A");
        SetWindowTextW(item[PICK_B],s->other.w&&!(s->drag_flags&DRAG_B)?L"✓ Capturar local B":L"Capturar local B");
        SetWindowTextW(item[PRESS_A],s->xy.w&&(s->drag_flags&DRAG_A)?L"✓ Pressionar A":L"Pressionar A");
        SetWindowTextW(item[PRESS_B],s->other.w&&(s->drag_flags&DRAG_B)?L"✓ Pressionar B":L"Pressionar B");
    }else if(item[PICK_A])SetWindowTextW(item[PICK_A],L"Capturar local A");
    EnableWindow(item[CLICKWAIT],s&&(s->type==IMAGE||s->type==OCR)&&s->act==1);
    SendMessageW(item[UNIT],CB_SETCURSEL,s?s->unit:0,0);
    SendMessageW(item[DIR],CB_SETCURSEL,s?s->dir:0,0);
    if(s&&s->type==DELAY)put_delay_time(s->unit,s->ms);
    else setnum(WAIT,s?s->ms:800);
    put_dest(YES,s?s->yes:-1);
    int no=s?s->no:0;
    put_dest(NO,no);
    SendMessageW(item[MODE],CB_SETCURSEL,s&&s->type==CLICK?click_source(s->mode):s?s->mode:0,0);
    SendMessageW(item[CLICK_IGNORE],BM_SETCHECK,s&&s->type==CLICK&&click_ignore(s->mode)?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(item[ACT],CB_SETCURSEL,s?s->act:0,0);
    SendMessageW(item[OCRACT],CB_SETCURSEL,s?s->act:0,0);
    setnum(DELTA_X,s&&s->type==CLICK?s->other.x:0);
    setnum(DELTA_Y,s&&s->type==CLICK?s->other.y:0);
    SendMessageW(item[ALIGN],CB_SETCURSEL,s?s->align:0,0);
    SetWindowTextW(item[FIELDS],s&&s->type==CLICK?(s->mode?L"Clique relativo à posição do mouse":L"Clique fixo"):
                   s?kind(s->type):L"Selecione ou adicione uma etapa");
    wchar_t k[130]=L"";
    if(s&&(s->type==KEY||s->type==CHORD))key_names(s,k,130);
    else if(s&&(s->type==MOVE||s->type==PATH||s->type==SCROLL||s->type==POSITION)&&s->xy.w)
        swprintf(k,130,L"A: %d,%d%ls%d,%d",s->xy.x,s->xy.y,s->other.w?L"   B: ":L"   B (vazio): ",s->other.x,s->other.y);
    else if(s&&s->type==CLICK&&s->xy.w)swprintf(k,130,L"X: %d  Y: %d",s->xy.x,s->xy.y);
    SetWindowTextW(item[EXTRA],k);
    EnableWindow(item[UNIT],s&&s->type==DELAY);
    EnableWindow(item[DIR],s&&s->type==SCROLL);
    EnableWindow(item[KEYCAP],s&&(s->type==KEY||s->type==CHORD));
    EnableWindow(item[PICK_A],s&&(s->type==MOVE||s->type==PATH||s->type==SCROLL));
    EnableWindow(item[PICK_B],s&&s->type==PATH);
    refresh();
}
static void undo_free(Undo *u){
    if(u){free(u->copy);free(u);}
}
static Undo *snapshot(void){
    Undo *u=malloc(sizeof(*u)+f.n*sizeof(Step));
    if(u){
        u->copy=has_copy?malloc(sizeof(Step)):NULL;
        if(has_copy&&!u->copy){free(u);u=NULL;}
    }
    if(!u){result_note(L"Memória insuficiente para guardar a edição. Nada foi alterado.",-1);return NULL;}
    u->collection=f.collection;u->w=f.w;u->h=f.h;u->n=f.n;u->sel=sel;u->failed=failed_row;u->end=selected_end;
    u->prefix=u->tail=0;u->next=NULL;
    u->copy_scope=copied_scope;u->clipboard_token=clipboard_token;
    if(u->copy)*u->copy=copied;
    memcpy(u->steps,f.s,f.n*sizeof(Step));
    return u;
}
static void restore_snapshot(const Undo *u){
    if(u->tail)memmove(&f.s[u->n-u->tail],&f.s[f.n-u->tail],u->tail*sizeof(Step));
    memcpy(&f.s[u->prefix],u->steps,(u->n-u->prefix-u->tail)*sizeof(Step));
    f.collection=u->collection;f.w=u->w;f.h=u->h;f.n=u->n;sel=u->sel;failed_row=u->failed;selected_end=u->end;

    if(u->clipboard_token==clipboard_token){
        has_copy=u->copy!=NULL;if(u->copy){copied=*u->copy;copied_scope=u->copy_scope;}
    }else if(has_copy)copied_document=0; // names are safer after undoing a newer copy's source

}
static void remember(Undo *u){
    if(!u)return;
    /* Keep only changed rows. A dynamic stack has no fixed edit count. */
    int common=mn(u->n,f.n);
    while(u->prefix<common&&!memcmp(&u->steps[u->prefix],&f.s[u->prefix],sizeof(Step)))u->prefix++;
    while(u->tail<common-u->prefix&&
          !memcmp(&u->steps[u->n-u->tail-1],&f.s[f.n-u->tail-1],sizeof(Step)))u->tail++;
    int changed=u->n-u->prefix-u->tail;
    memmove(u->steps,u->steps+u->prefix,changed*sizeof(Step));
    Undo *small=realloc(u,sizeof(*u)+changed*sizeof(Step));
    if(small)u=small;
    u->next=undo_stack;undo_stack=u;revision++;
}
static void undo_edit(void){
    if(!undo_stack){note(L"Não há edição para desfazer neste fluxo.");return;}
    Undo *u=undo_stack;undo_stack=u->next;restore_snapshot(u);undo_free(u);revision++;
    // Keep the current clip type authoritative after undo.
    if(clip_count)has_copy=false;
    list();show_fields();note(L"Última edição desfeita.");
}
static void clear_undo(void){
    while(undo_stack){Undo *u=undo_stack;undo_stack=u->next;undo_free(u);}
    revision++;
}
static void insert_at(int type,int i) {
    if(!reserve_extra(1))return;
    store_fields();
    shift_for_insert(i);
    memmove(&f.s[i+1],&f.s[i],(f.n-i)*sizeof(Step));
    Step *s=&f.s[i];
    memset(s,0,sizeof(*s));s->type=type;s->tol=type==IMAGE?IMAGE_DEFAULT_TOL:19;s->ms=type==OCR?1500:type==IMAGE?1000:type==DELAY?800:type==PATH?500:type==SCROLL?3:type==WRITE?70:0;
    s->yes=-1;s->no=0;wcscpy(s->name,kind(type));
    if(type==LOOP)s->loop_count=2;
    f.n++;sel=i;selected_end=failed_row=-1;list();show_fields();
}
static void add(int type){insert_at(type,f.n);}
static void add_here(int type){insert_at(type,insertion_point());}
static void include_after_marker(void){
    if(sel<1||sel>=f.n||f.s[sel].type==LOOP)return;
    Step *before=&f.s[sel-1];
    if(before->type==LOOP&&before->loop_first==sel+2)before->loop_first=sel+1;
}
static int update_dest(int v,int a,int b,bool remove) {
    if(v<1) return v;
    if(remove) return v==a+1?0:v>a+1?v-1:v;
    return v==a+1?b+1:v==b+1?a+1:v;
}
static int move_ref(int ref,int from,int to) {
    if(ref<1)return ref;
    int i=ref-1;
    if(i==from)i=to;
    else if(from>to&&i>=to&&i<from)i++;
    else if(from<to&&i>from&&i<=to)i--;
    return i+1;
}
static void move_row(int a,int b) {
    if(a==b)return;
    Step mov=f.s[a];
    if(a>b)memmove(&f.s[b+1],&f.s[b],(a-b)*sizeof(Step));
    else memmove(&f.s[a],&f.s[a+1],(b-a)*sizeof(Step));
    f.s[b]=mov;sel=b;
    for(int i=0;i<f.n;i++){
        Step *s=&f.s[i];
        s->yes=move_ref(s->yes,a,b);s->no=move_ref(s->no,a,b);
        s->loop_first=move_ref(s->loop_first,a,b);s->loop_last=move_ref(s->loop_last,a,b);
    }
    if(has_copy&&copied_document==document_id){
        copied_scope=move_ref(copied_scope,a,b);
        copied.yes=move_ref(copied.yes,a,b);copied.no=move_ref(copied.no,a,b);
        copied.loop_first=move_ref(copied.loop_first,a,b);copied.loop_last=move_ref(copied.loop_last,a,b);
    }
}
static bool loops_stay_valid(void){
    for(int i=0;i<f.n;i++){
        Step *l=&f.s[i];
        if(l->type!=LOOP||(!l->loop_first&&!l->loop_last))continue;
        if(!loop_shape(&f,i,false)||l->loop_first!=i+2)return false;
    }
    return true;
}
static bool reorder_rows(int a,int b) {
    if(a<0||a>=f.n||b<0||b>=f.n||a==b)return false;
    if(f.s[a].type==BLOCK||f.s[a].type==BLOCK_END||f.s[b].type==BLOCK||f.s[b].type==BLOCK_END){
        note(L"Expanda o bloco para reorganizar as ações dentro dele.");return false;
    }
    for(int i=mn(a,b);i<=mx(a,b);i++)if(f.s[i].type>=BLOCK){
        note(L"A ação não pode atravessar o limite de outro bloco.");return false;
    }
    Undo *u=snapshot();if(!u)return false;
    move_row(a,b);
    if(!loops_stay_valid()||!valid_blocks(&f)){
        restore_snapshot(u);undo_free(u);list();show_fields();
        note(L"Movimento não aplicado: alteraria o início, o fim ou o limite de um loop.");
        return false;
    }
    remember(u);failed_row=-1;list();show_fields();return true;
}
/* Map a row's identity through moving the whole span [first, after) to
   an original gap. All stored destinations refer to those row identities. */
static int block_move_row(int row,int first,int after,int gap){
    int count=after-first;
    if(row>=first&&row<after)return row-first+(gap<first?gap:gap-count);
    if(gap<first&&row>=gap&&row<first)return row+count;
    if(gap>after&&row>=after&&row<gap)return row-count;
    return row;
}
static int block_move_ref(int ref,int first,int after,int gap){
    return ref>0?block_move_row(ref-1,first,after,gap)+1:ref;
}
static int block_drop_gap(int first,int target,bool after_target){
    int end=block_end(first),dest=block_end(target);
    if(end<0||dest<0||first==target||block_owner(first)!=block_owner(target))return -1;
    int gap=after_target?dest+1:target;
    return gap>=first&&gap<=end+1?-1:gap;
}
static bool block_move_keeps_loops(int first,int after,int gap){
    for(int i=0;i<f.n;i++){
        const Step *s=&f.s[i];
        if(s->type!=LOOP||(!s->loop_first&&!s->loop_last))continue;
        int lo=s->loop_first-1,hi=s->loop_last-1;
        if(lo<=i||hi<lo||hi>=f.n)return false;
        int nl=block_move_row(lo,first,after,gap),nh=block_move_row(hi,first,after,gap);
        int marker=block_move_row(i,first,after,gap);
        if(nh-nl!=hi-lo||nl<=marker||(lo==i+1&&nl!=marker+1))return false;
        for(int j=lo;j<=hi;j++){
            int row=block_move_row(j,first,after,gap);
            if(row<nl||row>nh)return false;
        }
    }
    return true;
}
static bool reorder_block(int first,int target,bool after_target){
    int gap=block_drop_gap(first,target,after_target);
    if(gap<0)return false;
    int end=block_end(first)+1;
    if(!valid_blocks(&f)||!block_move_keeps_loops(first,end,gap)){
        note(L"Movimento não aplicado: mudaria os limites de um bloco ou loop.");return false;
    }
    Undo *u=snapshot();if(!u)return false;
    int lo=mn(first,gap),hi=mx(end,gap);
    for(int i=lo;i<hi;i++)f.s[block_move_row(i,first,end,gap)]=u->steps[i];
    for(int i=0;i<f.n;i++){
        Step *s=&f.s[i];
        s->yes=block_move_ref(s->yes,first,end,gap);
        s->no=block_move_ref(s->no,first,end,gap);
        s->loop_first=block_move_ref(s->loop_first,first,end,gap);
        s->loop_last=block_move_ref(s->loop_last,first,end,gap);
    }
    if(has_copy&&copied_document==document_id){
        copied_scope=block_move_ref(copied_scope,first,end,gap);
        copied.yes=block_move_ref(copied.yes,first,end,gap);
        copied.no=block_move_ref(copied.no,first,end,gap);
        copied.loop_first=block_move_ref(copied.loop_first,first,end,gap);
        copied.loop_last=block_move_ref(copied.loop_last,first,end,gap);
    }
    if(!valid_blocks(&f)){
        restore_snapshot(u);undo_free(u);
        note(L"Movimento não aplicado: mudaria os limites de um bloco.");return false;
    }
    sel=block_move_row(first,first,end,gap);selected_end=failed_row=-1;
    remember(u);list();show_fields();return true;
}
static void reorder(int delta){reorder_rows(sel,sel+delta);}
static void loop_place(void){
    int a=sel,b=f.s[a].loop_first-1;
    if(a<b)b--;
    move_row(a,b);
}
/* The flattened collection also has structural rows that the editor never
   exposes. Keep model selection aligned with the visible keyboard target. */
static int visible_after_delete(int at){
    int prev=-1;
    for(int i=0;i<f.n;i++){
        if(f.s[i].type==BLOCK_END)continue;
        if(i>=at)return i;
        prev=i;
        if(f.s[i].type==BLOCK&&!f.s[i].dir){
            int end=block_end(i);
            if(end>=i)i=end;
        }
    }
    return prev;
}
static void finish_delete(int at){
    sel=visible_after_delete(at);selected_end=failed_row=-1;
    list();show_fields();
}
static void remove_step_at(int a){
    memmove(&f.s[a],&f.s[a+1],(f.n-a-1)*sizeof(Step));f.n--;
    for(int i=0;i<f.n;i++) {
        f.s[i].yes=update_dest(f.s[i].yes,a,0,true);
        f.s[i].no=update_dest(f.s[i].no,a,0,true);
        f.s[i].loop_first=update_dest(f.s[i].loop_first,a,0,true);
        f.s[i].loop_last=update_dest(f.s[i].loop_last,a,0,true);
    }
    if(has_copy&&copied_document==document_id){copied_scope=update_dest(copied_scope,a,0,true);copied.yes=update_dest(copied.yes,a,0,true);copied.no=update_dest(copied.no,a,0,true);copied.loop_first=update_dest(copied.loop_first,a,0,true);copied.loop_last=update_dest(copied.loop_last,a,0,true);}
}
static void remove_step_raw(void){
    if(!current())return;
    store_fields();
    int at=sel;remove_step_at(at);finish_delete(at);
}
static bool remove_confirmed_span(int first,int last){
    Undo *u=snapshot();if(!u)return false;
    store_fields();
    for(int i=last;i>=first;i--)remove_step_at(i);
    finish_delete(first);
    remember(u);return true;
}
static bool remove_step(void){
    if(!current()||current()->type==BLOCK_END||selected_end>=0)return false;
    int first=sel,last=block_end(sel);
    if(last>=0&&MessageBoxW(win,L"Excluir este bloco e todas as ações dentro dele? O arquivo original não será alterado.",
                           L"Excluir bloco",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return false;
    return remove_confirmed_span(first,last>=0?last:first);
}
static void shift_for_span(int i,int count){
    for(int row=0;row<f.n;row++){
        if(f.s[row].yes>i)f.s[row].yes+=count;
        if(f.s[row].no>i)f.s[row].no+=count;
        if(f.s[row].loop_first>i)f.s[row].loop_first+=count;
        if(f.s[row].loop_last>i)f.s[row].loop_last+=count;
    }
    if(has_copy&&copied_document==document_id){
        if(copied_scope>i)copied_scope+=count;
        if(copied.yes>i)copied.yes+=count;
        if(copied.no>i)copied.no+=count;
        if(copied.loop_first>i)copied.loop_first+=count;
        if(copied.loop_last>i)copied.loop_last+=count;
    }
}
static void shift_for_insert(int i){shift_for_span(i,1);}
/* For insertion before an end marker, that block still owns the new row. */
static int clipboard_owner_at(int at){
    if(!f.collection)return -1;
    for(int b=at-1;b>=0;b--)if(block_end(b)>=at)return b;
    return -1;
}
static int clipboard_insert_at(bool includes_block){
    int end=selected_end<0?block_end(sel):-1;
    if(end>=0)return includes_block||!f.s[sel].dir?end+1:end;
    return insertion_point();
}
static int named_clip_ref(const wchar_t *name,int type,int target){
    if(!name[0]||type==BLOCK_END)return -3;
    int found=-3;
    int end=target<0?f.n:block_end(target);
    for(int i=target+1;i<end;i++)if(f.s[i].type==type&&
        same_dest(f.s[i].name,name)&&block_owner(i)==target){
        if(found>0)return -3;
        found=i+1;
    }
    return found;
}
static int cross_copy_ref(int ref,int source_owner,int dst){
    if(ref<=0)return ref;
    if(ref>f.n||f.s[ref-1].type==BLOCK_END)return -3;
    if(source_owner==dst||block_owner(ref-1)!=source_owner)return ref;
    const Step *old=&f.s[ref-1];
    return named_clip_ref(old->name,old->type,dst);
}
static int portable_single_ref(int which,int target){
    int ref=which?copied.no:copied.yes;
    if(ref<=0)return ref;
    return named_clip_ref(copied_dest[which].name,copied_dest[which].type,target);
}
static bool clipboard_resolution(int cw,int ch){
    if(cw&&f.w&&(f.w!=cw||f.h!=ch)){
        result_note(L"A cópia foi feita em outra resolução. Refaça os pontos e imagens na resolução correta.",-1);
        return false;
    }
    return true;
}
static void clipboard_step(bool paste) {
    if(!paste){
        if(current()&&current()->type<BLOCK){
            clear_group_clip();copied=*current();copied_scope=block_owner(sel)+1;has_copy=true;
            copied_document=document_id;copied_w=f.w;copied_h=f.h;clipboard_token++;
            memset(copied_dest,0,sizeof(copied_dest));
            int refs[]={copied.yes,copied.no};
            for(int k=0;k<2;k++)if(refs[k]>0&&refs[k]<=f.n){
                const Step *dest=&f.s[refs[k]-1];
                wcscpy(copied_dest[k].name,dest->name);copied_dest[k].type=dest->type;
            }
            note(L"Ação copiada. Ctrl+V insere uma cópia.");
        }
        return;
    }
    if(!has_copy){note(L"Copie uma ação deste fluxo primeiro.");return;}
    int at=clipboard_insert_at(false),target=clipboard_owner_at(at);
    Step v=copied;bool portable=copied_document!=document_id;
    if(!clipboard_resolution(copied_w,copied_h))return;
    if(portable||target!=copied_scope-1){
        if(v.type==LOOP){
            result_note(L"Para transferir um loop, copie também o intervalo completo.",-1);return;
        }
        v.yes=portable?portable_single_ref(0,target):cross_copy_ref(v.yes,copied_scope-1,target);
        v.no=portable?portable_single_ref(1,target):cross_copy_ref(v.no,copied_scope-1,target);
        if(v.yes<ON_MISS_NEXT||v.no<ON_MISS_NEXT){
            result_note(L"O bloco de destino precisa ter os comandos usados nos saltos, com nomes únicos.",-1);
            return;
        }
    }
    if(!reserve_extra(1))return;
    Undo *u=snapshot();if(!u)return;
    shift_for_insert(at);
    memmove(&f.s[at+1],&f.s[at],(f.n-at)*sizeof(Step));
    if(v.yes>at)v.yes++;
    if(v.no>at)v.no++;
    if(v.loop_first>at)v.loop_first++;
    if(v.loop_last>at)v.loop_last++;
    f.s[at]=v;f.n++;sel=at;selected_end=-1;include_after_marker();
    if(!f.w&&copied_w){f.w=copied_w;f.h=copied_h;}
    if(!valid_blocks(&f)||(v.type==GO_TO&&!valid_goto(&f,at))){
        restore_snapshot(u);undo_free(u);result_note(L"Não foi possível colar nesse ponto do bloco.",-1);return;
    }
    for(int b=target;b>=0;b=block_owner(b))f.s[b].dir=1;
    remember(u);failed_row=-1;list();show_fields();
    note(v.type==LOOP?L"Loop copiado. Edite o intervalo da cópia antes de executar.":
         target>=0?L"Ação colada no bloco.":L"Ação colada fora do bloco.");
}
// Negative IDs <= -3 refer to a row in the clipboard, never a runtime branch.
static void pack_reference(int *value,const int *map,bool *external){
    if(*value>0){
        int n=*value<=f.n?map[*value-1]:-1;
        if(n>=0)*value=-3-n;
        else *external=true;
    }
}
static int paste_reference(int v,int at,int count){
    if(v<=-3)return at+(-3-v)+1;
    return v>at?v+count:v;
}
static bool collect_rows(bool *chosen){
    if(selection_count()>1){
        for(int v=-1;item[HLIST]&&(v=ListView_GetNextItem(item[HLIST],v,LVNI_SELECTED))>=0;){
            int r=real_row(v);if(r>=0&&r<f.n)chosen[r]=true;
        }
    }else if(current()&&selected_end<0)chosen[sel]=true;
    for(int i=0;i<f.n;i++)if(chosen[i]&&f.s[i].type==BLOCK){
        int end=block_end(i);if(end<0)return false;
        for(int j=i+1;j<=end;j++)chosen[j]=true;
        i=end;
    }
    return true;
}
static int deleted_ref(int ref,const int *map,int oldn){
    return ref>0&&ref<=oldn?map[ref-1]:ref;
}
static bool delete_selected_group(bool ask){
    int n=f.n;
    bool *chosen=calloc((size_t)n,sizeof(*chosen));
    int *map=malloc((size_t)n*sizeof(*map));
    bool ok=false;
    if(!chosen||!map){result_note(L"Memória insuficiente para excluir a seleção.",-1);goto done;}
    if(!collect_rows(chosen))goto done;
    int remain=0,first=n,commands=0,blocks=0;
    for(int i=0;i<n;i++){
        map[i]=chosen[i]?0:++remain;
        if(chosen[i]){
            if(first==n)first=i;
            if(f.s[i].type==BLOCK)blocks++;
            else if(f.s[i].type!=BLOCK_END)commands++;
        }
    }
    if(remain==n)goto done;
    if(ask){
        wchar_t msg[175];
        swprintf(msg,175,L"Excluir %d bloco(s) e %d comando(s) da seleção? Ctrl+Z restaura tudo junto.",blocks,commands);
        if(MessageBoxW(win,msg,L"Excluir seleção",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)goto done;
    }
    Undo *u=snapshot();if(!u)goto done;
    for(int i=0;i<n;i++)if(!chosen[i]){
        Step *v=&f.s[i];
        if(v->type==LOOP&&v->loop_first>=1&&v->loop_last>=v->loop_first&&v->loop_last<=n){
            int lo=v->loop_first-1,hi=v->loop_last-1;
            while(lo<=hi&&chosen[lo])lo++;
            while(hi>=lo&&chosen[hi])hi--;
            v->loop_first=lo<=hi?map[lo]:0;
            v->loop_last=lo<=hi?map[hi]:0;
        }else{
            v->loop_first=deleted_ref(v->loop_first,map,n);
            v->loop_last=deleted_ref(v->loop_last,map,n);
        }
        v->yes=deleted_ref(v->yes,map,n);v->no=deleted_ref(v->no,map,n);
        if(map[i]-1!=i)f.s[map[i]-1]=*v;
    }
    if(has_copy&&copied_document==document_id){
        copied_scope=deleted_ref(copied_scope,map,n);
        copied.yes=deleted_ref(copied.yes,map,n);copied.no=deleted_ref(copied.no,map,n);
        copied.loop_first=deleted_ref(copied.loop_first,map,n);copied.loop_last=deleted_ref(copied.loop_last,map,n);
    }
    f.n=remain;
    if(!valid_blocks(&f)){restore_snapshot(u);undo_free(u);goto done;}
    remember(u);finish_delete(first);
    note(L"Seleção excluída. Ctrl+Z restaura a exclusão inteira.");ok=true;
done:
    free(chosen);free(map);return ok;
}
static void delete_current_selection(void){
    if(busy||recording||detail||selecting||keycap||drag_from>=0)return;
    bool deleted=selection_count()>1?delete_selected_group(true):remove_step();
    /* The toolbar button and confirmation dialog can own focus; selected
       ListView items alone do not receive the next keyboard event. */
    HWND t=item[HLIST];
    if(deleted&&t&&IsWindowVisible(t)&&IsWindowEnabled(t)&&GetFocus()!=t)SetFocus(t);
}
static bool clipboard_group_copy(void){
    bool *chosen=calloc((size_t)f.n,sizeof(*chosen));
    int *map=malloc((size_t)f.n*sizeof(*map));
    bool ok=false;
    if(!chosen||!map){result_note(L"Memória insuficiente para copiar a seleção.",-1);goto done;}
    if(!collect_rows(chosen))goto done;
    int count=0;
    for(int i=0;i<f.n;i++)map[i]=chosen[i]?count++:-1;
    if(!count)goto done;
    for(int i=0;i<f.n;i++)if(chosen[i]&&f.s[i].type==LOOP){
        int lo=f.s[i].loop_first,hi=f.s[i].loop_last;
        if(lo<1||hi<lo||hi>f.n||map[lo-1]<0||map[hi-1]-map[lo-1]!=hi-lo){
            result_note(L"Para copiar um loop, selecione também todas as etapas que ele repete.",-1);goto done;
        }
    }
    Step *buf=malloc((size_t)count*sizeof(*buf));
    int *scopes=malloc((size_t)count*sizeof(*scopes));
    if(!buf||!scopes){
        free(buf);free(scopes);result_note(L"Memória insuficiente para copiar a seleção.",-1);goto done;
    }
    bool external=false;
    for(int i=0;i<f.n;i++)if(map[i]>=0){
        Step *v=&buf[map[i]];*v=f.s[i];
        int owner=block_owner(i);
        scopes[map[i]]=owner>=0&&map[owner]>=0?-3-map[owner]:owner;
        pack_reference(&v->yes,map,&external);
        pack_reference(&v->no,map,&external);
        pack_reference(&v->loop_first,map,&external);
        pack_reference(&v->loop_last,map,&external);
    }
    clear_group_clip();clip_rows=buf;clip_scopes=scopes;clip_count=count;clip_external=external;
    clip_revision=revision;group_w=f.w;group_h=f.h;clipboard_token++;has_copy=false;ok=true;
    note(L"Seleção copiada. Ctrl+V cola todas as ações e blocos marcados.");
done:
    free(chosen);free(map);return ok;
}
static bool clipboard_group_paste(void){
    if(!clip_count||!clipboard_resolution(group_w,group_h)||!reserve_extra(clip_count))return false;
    if(clip_external&&clip_revision!=revision){
        result_note(L"A seleção usa destinos externos. Copie novamente depois de editar o fluxo.",-1);return false;
    }
    bool includes_block=false;
    for(int i=0;i<clip_count;i++)if(clip_rows[i].type==BLOCK){includes_block=true;break;}
    int at=paste_next>=0&&paste_revision==revision&&sel==paste_anchor&&selected_end<0?paste_next:
           clipboard_insert_at(includes_block);
    int target=clipboard_owner_at(at);
    int (*links)[2]=NULL;
    if(clip_external){
        links=malloc((size_t)clip_count*sizeof(*links));
        if(!links){result_note(L"Memória insuficiente para colar a seleção.",-1);return false;}
        for(int i=0;i<clip_count;i++){
            const Step *v=&clip_rows[i];
            links[i][0]=v->yes;links[i][1]=v->no;
            for(int k=0;k<2;k++)if(links[i][k]>0){
                int scope=clip_scopes[i];
                /* Full copied blocks retain their internal scope. Their remaining
                   positive links were intentionally outside the copied block. */
                if(scope>=-1)links[i][k]=cross_copy_ref(links[i][k],scope,target);
                if(links[i][k]<ON_MISS_NEXT){
                    free(links);
                    result_note(L"O destino da cópia precisa ter os comandos usados nos saltos, com nomes únicos.",-1);
                    return false;
                }
            }
        }
    }
    Undo *u=snapshot();if(!u){free(links);return false;}
    shift_for_span(at,clip_count);
    memmove(&f.s[at+clip_count],&f.s[at],(f.n-at)*sizeof(Step));
    for(int i=0;i<clip_count;i++){
        Step *v=&f.s[at+i];*v=clip_rows[i];
        v->yes=paste_reference(links?links[i][0]:v->yes,at,clip_count);
        v->no=paste_reference(links?links[i][1]:v->no,at,clip_count);
        v->loop_first=paste_reference(v->loop_first,at,clip_count);
        v->loop_last=paste_reference(v->loop_last,at,clip_count);
    }
    free(links);
    f.n+=clip_count;sel=at;
    if(!f.w&&group_w){f.w=group_w;f.h=group_h;}
    if(selected_end<0&&at>0&&f.s[at-1].type==LOOP&&f.s[at-1].loop_first==at+clip_count+1)
        f.s[at-1].loop_first=at+1;
    bool branches_ok=true;
    for(int i=at;i<at+clip_count;i++)if(f.s[i].type==GO_TO&&!valid_goto(&f,i)){branches_ok=false;break;}
    if(!branches_ok||!loops_stay_valid()||!valid_blocks(&f)){
        restore_snapshot(u);undo_free(u);
        result_note(L"Não foi possível colar nesse ponto: um salto ou intervalo de loop ou bloco ficaria inválido.",-1);
        return false;
    }
    for(int i=0;i<clip_count;i++){
        Step *v=&clip_rows[i];
        if(clip_scopes[i]>=at)clip_scopes[i]+=clip_count;
        if(v->yes>at)v->yes+=clip_count;
        if(v->no>at)v->no+=clip_count;
        if(v->loop_first>at)v->loop_first+=clip_count;
        if(v->loop_last>at)v->loop_last+=clip_count;
    }
    remember(u);clip_revision=revision;
    int last=at+clip_count-1;
    sel=last;
    if(f.s[last].type==BLOCK_END){
        for(int i=last-1;i>=at;i--)if(block_end(i)==last){sel=i;break;}
    }
    paste_next=last+1;paste_anchor=sel;paste_revision=revision;
    selected_end=failed_row=-1;list();show_fields();note(L"Seleção colada.");
    return true;
}
static bool choose_document(wchar_t *p,bool save,bool bmp,bool blocks) {
    wchar_t folder[1024]=L"";
    if(!bmp){
        DWORD n=GetModuleFileNameW(NULL,folder,1024);
        if(n&&n<1002) {
            wchar_t *end=wcsrchr(folder,L'\\');
            if(end){
                wcscpy(end+1,L"Fluxos");
                if(save)CreateDirectoryW(folder,NULL);
                DWORD a=GetFileAttributesW(folder);
                if(a==INVALID_FILE_ATTRIBUTES||!(a&FILE_ATTRIBUTE_DIRECTORY))folder[0]=0;
            } else folder[0]=0;
        } else folder[0]=0;
    }
    OPENFILENAMEW d={.lStructSize=sizeof(d),.hwndOwner=win,.lpstrFile=p,.nMaxFile=1024,
      .lpstrFilter=bmp?L"Bitmap BMP\0*.bmp\0\0":blocks?L"Bloco de fluxos (*.j5bloco)\0*.j5bloco\0\0":L"Fluxo scrcpy (*.j5fluxo)\0*.j5fluxo\0\0",
      .lpstrInitialDir=folder[0]?folder:NULL,.lpstrDefExt=bmp?L"bmp":blocks?L"j5bloco":L"j5fluxo",.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|
                         (save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST)};
    return save?GetSaveFileNameW(&d):GetOpenFileNameW(&d);
}

static bool choose_file(wchar_t *p,bool save,bool bmp){return choose_document(p,save,bmp,false);}
static bool read_document(const wchar_t *p,Flow *g,bool blocks) {
    wchar_t m[sizeof(magic)/sizeof(wchar_t)];
    FILE *a=_wfopen(p,L"rb");
    if(!a)return false;
    size_t sz=0;
    if(fread(m,sizeof(m),1,a)==1){
        if(blocks){
            if(!memcmp(m,blockmagic,sizeof(m)))sz=sizeof(Step);
            else if(!memcmp(m,blockv3,sizeof(m))||!memcmp(m,blockv2,sizeof(m)))sz=offsetof(Step,extra_images);
            else if(!memcmp(m,blockv1,sizeof(m)))sz=offsetof(Step,drag_flags);
        }
        else if(!memcmp(m,oldmagic,sizeof(m)))sz=offsetof(Step,text);
        else if(!memcmp(m,midmagic,sizeof(m)))sz=offsetof(Step,unit);
        else if(!memcmp(m,lastmagic,sizeof(m)))sz=offsetof(Step,jitter);
        else if(!memcmp(m,v6magic,sizeof(m)))sz=offsetof(Step,before_click_ms);
        else if(!memcmp(m,v7magic,sizeof(m)))sz=offsetof(Step,drag_flags);
        else if(!memcmp(m,magic,sizeof(m)))sz=sizeof(Step);
        else if(!memcmp(m,v9magic,sizeof(m))||!memcmp(m,v8magic,sizeof(m)))sz=offsetof(Step,extra_images);
    }
    flow_clear(g);g->collection=blocks;
    bool ok=sz&&fread(g,3*sizeof(int),1,a)==1&&g->n>0&&g->n<=ROW_MAX;
    if(ok){
        long long head=_ftelli64(a);
        ok=head>=0&&!_fseeki64(a,0,SEEK_END)&&
            _ftelli64(a)==head+(long long)g->n*(long long)sz&&
            !_fseeki64(a,head,SEEK_SET)&&flow_reserve(g,g->n);
    }
    for(int i=0;ok&&i<g->n;i++){
        g->s[i]=(Step){0};
        ok=fread(&g->s[i],sz,1,a)==1;
        if(ok&&sz<offsetof(Step,before_click_ms)&&g->s[i].type>POSITION)ok=false;
        if(ok&&sz<offsetof(Step,drag_flags)&&g->s[i].type==GO_TO)ok=false;
    }
    ok=ok&&fgetc(a)==EOF&&!ferror(a)&&valid(g);
    fclose(a);
    return ok;
}
static bool read_flow(const wchar_t *p,Flow *g){return read_document(p,g,false);}

static void loop_choose_file(void) {
    Step *s=current();
    if(!s||(s->type!=LOOP&&s->type!=GO_TO))return;
    wchar_t p[1024]=L"";
    if(!choose_file(p,false,false))return;
    if(!loop_local_path(p)){
        result_note(L"Escolha um arquivo .j5fluxo local.",-1);return;
    }
    Flow *g=calloc(1,sizeof(*g));
    bool ok=g&&read_flow(p,g)&&g->w==f.w&&g->h==f.h&&(!flow_file[0]||_wcsicmp(p,flow_file));
    flow_free(g);
    if(!ok){result_note(L"Escolha outro fluxo válido na mesma resolução.",-1);return;}
    wcscpy(s->loop_file,p);

    if(s->type==GO_TO){s->yes=0;SendMessageW(item[GDEST],CB_SETCURSEL,0,0);}
    else SendMessageW(item[LACTION],CB_SETCURSEL,LOOP_CHOICE_OTHER,0);
    wchar_t name[110];loop_basename(name,110,p);
    SetWindowTextW(item[s->type==GO_TO?GFILE:LFILE],name);
}
static const wchar_t *document_magic(const Flow *g){
    bool newer=false;
    for(int i=0;i<g->n;i++){
        const Step *s=&g->s[i];
        if(s->type==IMAGE&&(!fullbox(image_template(s,1))||!fullbox(image_template(s,2))))
            return g->collection?blockmagic:magic;
        if((s->type==CLICK&&s->mode>=CLICK_RELATIVE)||(s->type==OCR&&s->act==2))newer=true;
    }
    if(newer)return g->collection?blockv3:v9magic;
    return g->collection?blockv2:v8magic;
}
static bool write_flow_rows(FILE *a,const Flow *g){
    const wchar_t *header=document_magic(g);
    size_t size=header==magic||header==blockmagic?sizeof(Step):offsetof(Step,extra_images);
    if(fwrite(header,sizeof(magic),1,a)!=1||fwrite(g,3*sizeof(int),1,a)!=1)return false;
    if(size==sizeof(Step))return fwrite(g->s,size,g->n,a)==(size_t)g->n;
    for(int i=0;i<g->n;i++)if(fwrite(&g->s[i],size,1,a)!=1)return false;
    return true;
}
static bool write_document(const wchar_t *p,bool separate){
    wchar_t temp[1030];swprintf(temp,1030,L"%ls.tmp",p);
    FILE *a=_wfopen(temp,L"wb");
    bool ok=a&&write_flow_rows(a,&f);
    if(a&&fclose(a))ok=false;
    if(ok)ok=MoveFileExW(temp,p,MOVEFILE_WRITE_THROUGH|(separate?0:MOVEFILE_REPLACE_EXISTING))!=0;
    if(!ok)DeleteFileW(temp);
    return ok;
}
enum block_export_status { EXPORT_OK, EXPORT_EMPTY, EXPORT_NESTED, EXPORT_EXTERNAL, EXPORT_INVALID };
static enum block_export_status export_block_flow(const Flow *source,int first,int end,Flow *out){
    if(!source->collection||first<0||end>=source->n||first>=end||
       source->s[first].type!=BLOCK||source->s[first].loop_last!=end+1||
       source->s[end].type!=BLOCK_END)return EXPORT_INVALID;
    int n=end-first-1;
    if(!n)return EXPORT_EMPTY;
    for(int i=first+1;i<end;i++){
        const Step *x=&source->s[i];
        if(x->type==BLOCK||x->type==BLOCK_END)return EXPORT_NESTED;
        int refs[]={x->yes,x->no,x->type==LOOP?x->loop_first:0,x->type==LOOP?x->loop_last:0};
        for(size_t k=0;k<sizeof(refs)/sizeof(refs[0]);k++)
            if(refs[k]>0&&(refs[k]<=first+1||refs[k]>end))return EXPORT_EXTERNAL;
    }
    if(!flow_reserve(out,n))return EXPORT_INVALID;
    out->w=source->w;out->h=source->h;out->n=n;out->collection=false;
    for(int i=0;i<n;i++){
        Step *x=&out->s[i];*x=source->s[first+1+i];
        if(x->yes>0)x->yes-=first+1;
        if(x->no>0)x->no-=first+1;
        if(x->type==LOOP){x->loop_first-=first+1;x->loop_last-=first+1;}
    }
    return valid(out)?EXPORT_OK:EXPORT_INVALID;
}
static bool export_block_logic_test(void){
    Flow source={.w=40,.h=32,.collection=true},out={0};
    if(!flow_reserve(&source,9))return false;
    source.n=9;
    source.s[0]=(Step){.type=DELAY,.name=L"Antes"};
    source.s[1]=(Step){.type=BLOCK,.name=L"Caça",.loop_last=8};
    source.s[2]=(Step){.type=LOOP,.name=L"Repetição",.loop_first=4,.loop_last=5,.loop_count=2,.mode=1};
    source.s[3]=(Step){.type=OCR,.text=L"Marcha",.yes=6,.no=ON_MISS_NEXT};
    source.s[4]=(Step){.type=DELAY,.name=L"Espera",.ms=10000};
    source.s[5]=(Step){.type=CLICK,.xy={4,5,1,1},.name=L"Ponto"};
    source.s[6]=(Step){.type=GO_TO,.name=L"Voltar",.yes=4};
    source.s[7]=(Step){.type=BLOCK_END};
    source.s[8]=(Step){.type=DELAY,.name=L"Depois"};
    bool ok=valid(&source)&&export_block_flow(&source,1,7,&out)==EXPORT_OK&&
        !out.collection&&out.w==40&&out.h==32&&out.n==5&&
        out.s[0].loop_first==2&&out.s[0].loop_last==3&&
        out.s[1].yes==4&&out.s[1].no==ON_MISS_NEXT&&
        out.s[2].ms==10000&&out.s[3].xy.x==4&&out.s[4].yes==2&&
        source.n==9&&source.s[1].loop_last==8&&source.s[3].yes==6&&source.s[6].yes==4;
    source.s[6].yes=9; // Explicit jump to a command after this block.
    ok=ok&&export_block_flow(&source,1,7,&out)==EXPORT_EXTERNAL;
    source.s[6].yes=4;source.s[2].loop_last=9;
    ok=ok&&export_block_flow(&source,1,7,&out)==EXPORT_EXTERNAL;
    source.s[2].loop_last=5;
    source.s[4]=(Step){.type=BLOCK,.name=L"Sub-bloco",.loop_last=6};
    source.s[5]=(Step){.type=BLOCK_END};
    ok=ok&&export_block_flow(&source,1,7,&out)==EXPORT_NESTED;
    source.s[1].loop_last=3;source.s[2]=(Step){.type=BLOCK_END};
    ok=ok&&export_block_flow(&source,1,2,&out)==EXPORT_EMPTY;
    flow_dispose(&source);flow_dispose(&out);
    return ok;
}
static bool write_export_flow(const wchar_t *p,const Flow *g){
    wchar_t folder[1024],temp[MAX_PATH];
    size_t length=wcslen(p);
    if(length>=sizeof(folder)/sizeof(folder[0]))return false;
    wcscpy(folder,p);
    wchar_t *slash=wcsrchr(folder,L'\\');
    if(!slash)return false;
    slash[1]=0;
    if(!GetTempFileNameW(folder,L"j5e",0,temp))return false;
    FILE *a=_wfopen(temp,L"wb");
    bool ok=a&&write_flow_rows(a,g);
    if(a&&fclose(a))ok=false;
    if(ok)ok=MoveFileExW(temp,p,MOVEFILE_WRITE_THROUGH)!=0;
    if(!ok)DeleteFileW(temp);
    return ok;
}
static bool export_block_file_test(void){
    wchar_t folder[MAX_PATH]=L"",stem[MAX_PATH]=L"",path[MAX_PATH+16]=L"";
    Flow g={.w=32,.h=32,.n=1},read={0};
    bool ok=false;
    if(!flow_reserve(&g,1))goto done;
    g.s[0]=(Step){.type=DELAY,.name=L"Espera",.ms=10000};
    if(!GetTempPathW(MAX_PATH,folder)||!GetTempFileNameW(folder,L"j5p",0,stem))goto done;
    swprintf(path,MAX_PATH+16,L"%ls.j5fluxo",stem);
    ok=write_export_flow(path,&g);
    g.s[0].ms=5000;
    ok=ok&&!write_export_flow(path,&g)&&read_document(path,&read,false)&&
        read.n==1&&read.s[0].ms==10000;
done:
    if(path[0])DeleteFileW(path);
    if(stem[0])DeleteFileW(stem);
    flow_dispose(&g);flow_dispose(&read);
    return ok;
}
static bool multi_image_disk_test(void){
    wchar_t folder[MAX_PATH]=L"",stem[MAX_PATH]=L"",path[MAX_PATH+16]=L"";
    Flow g={.w=32,.h=32,.n=1},read={0};
    uint32_t tile[16];
    bool ok=false;
    if(!flow_reserve(&g,1))return false;
    g.s[0]=(Step){.type=IMAGE,.name=L"Três recortes",.yes=-1,.no=ON_MISS_NEXT};
    for(int slot=0;slot<3;slot++){
        for(int i=0;i<16;i++)tile[i]=0x1144bb+slot*17+i;
        image_store(&g.s[0],slot,(Box){2*slot,3*slot,4,4},tile,4);
    }
    if(!valid(&g)||!GetTempPathW(MAX_PATH,folder)||!GetTempFileNameW(folder,L"j5t",0,stem))goto done;
    swprintf(path,MAX_PATH+16,L"%ls.j5fluxo",stem);
    if(!write_export_flow(path,&g)||!read_document(path,&read,false))goto done;
    ok=read.n==1&&image_template(&read.s[0],2).y==6&&
        image_pixels(&read.s[0],0)[0]==0x1144bb&&
        image_pixels(&read.s[0],1)[0]==0x1144bb+17&&
        image_pixels(&read.s[0],2)[15]==0x1144bb+34+15&&
        read.s[0].no==ON_MISS_NEXT;
    if(ok){
        flow_dispose(&read);
        image_store(&g.s[0],0,(Box){0},NULL,0);
        ok=DeleteFileW(path)&&valid(&g)&&write_export_flow(path,&g)&&read_document(path,&read,false)&&
            read.n==1&&!image_template(&read.s[0],0).w&&!image_pixels(&read.s[0],0)[0]&&
            image_pixels(&read.s[0],1)[0]==0x1144bb+17&&
            image_pixels(&read.s[0],2)[15]==0x1144bb+34+15;
    }
done:
    if(path[0])DeleteFileW(path);
    if(stem[0])DeleteFileW(stem);
    flow_dispose(&g);flow_dispose(&read);
    return ok;
}
static void save_block_as_flow(void){
    if(!block_export_selected())return;
    Flow g={0};
    enum block_export_status status=export_block_flow(&f,sel,block_end(sel),&g);
    if(status!=EXPORT_OK){
        static const wchar_t *const errors[]={
            L"",L"O bloco está vazio.",
            L"Há sub-blocos. Salve cada sub-bloco separadamente ou mantenha a coleção.",
            L"Há saltos ou loops para fora do bloco. Ajuste os destinos antes de exportar.",
            L"Preencha os recortes, pontos e destinos do bloco antes de salvar."
        };
        result_note(errors[status],-1);
    }else{
        wchar_t p[1024]=L"";
        if(choose_document(p,true,false,false)){
            const wchar_t *ext=wcsrchr(p,L'.');
            if(!ext||_wcsicmp(ext,L".j5fluxo"))result_note(L"Use a extensão .j5fluxo.",-1);
            else if(GetFileAttributesW(p)!=INVALID_FILE_ATTRIBUTES)
                result_note(L"Escolha um nome novo. Nenhum arquivo foi substituído.",-1);
            else if(write_export_flow(p,&g))result_note(L"Bloco salvo como fluxo. A coleção não foi alterada.",1);
            else result_note(L"Não foi possível salvar o fluxo separado.",-1);
        }
    }
    flow_dispose(&g);
}
static bool load_document_path(const wchar_t *p,bool blocks){
    Flow *g=calloc(1,sizeof(*g));
    bool ok=g&&read_document(p,g,blocks)&&reserve_ui(g->n);
    if(ok){
        clear_undo();document_id++;paste_next=-1;flow_dispose(&f);f=*g;g->s=NULL;sel=0;selected_end=failed_row=-1;
        // A collection always opens with one line per block.
        for(int i=0;i<f.n;i++)if(f.s[i].type==BLOCK)f.s[i].dir=0;
        wcscpy(flow_file,p);list();show_fields();state();
    }
    flow_free(g);
    return ok;
}
static void open_document(bool blocks){
    wchar_t p[1024]=L"";
    if(!choose_document(p,false,false,blocks))return;
    bool ok=load_document_path(p,blocks);
    note(ok?(blocks?L"Bloco de fluxos aberto. Dê dois cliques para expandir.":L"Fluxo aberto."):
             L"Arquivo inválido ou incompatível com o tipo escolhido.");
}
static void disk(bool save,bool separate) {
    if(!save){open_document(false);return;}
    wchar_t p[1024]=L"";store_fields();
    if(f.collection&&f.n&&!f.w&&!capture())return;
    if(!valid(&f)){note(L"Preencha recortes, pontos e destinos antes de salvar.");return;}
    const wchar_t *expected=f.collection?L".j5bloco":L".j5fluxo";
    const wchar_t *current_ext=wcsrchr(flow_file,L'.');
    if(flow_file[0]&&(!current_ext||_wcsicmp(current_ext,expected)))separate=true;
    if(flow_file[0]&&!separate)wcscpy(p,flow_file);
    else if(!choose_document(p,true,false,f.collection))return;
    const wchar_t *ext=wcsrchr(p,L'.');
    if(!ext||_wcsicmp(ext,expected)){
        note(f.collection?L"Use a extensão .j5bloco.":L"Use a extensão .j5fluxo.");return;
    }
    if(separate&&GetFileAttributesW(p)!=INVALID_FILE_ATTRIBUTES){
        note(L"Salvar como precisa de um nome novo. O original não foi alterado.");return;
    }
    bool ok=write_document(p,separate);
    if(ok){wcscpy(flow_file,p);show_document_name();}
    note(ok?(f.collection?L"Bloco de fluxos salvo.":L"Fluxo salvo."):L"Não foi possível salvar.");
}
static bool insert_block_transaction(const Flow *source,const wchar_t *name,int i,int reveal,Undo **pending) {
    int take=source?source->n:0,add=take+2;
    if(i<0||i>f.n)return false;
    if(!name||!*name||
       (source&&(source->collection||(f.w&&(f.w!=source->w||f.h!=source->h))))||!reserve_extra(add))return false;
    Undo *u=snapshot();if(!u)return false;
    f.collection=true;
    shift_for_span(i,add);
    memmove(&f.s[i+add],&f.s[i],(f.n-i)*sizeof(Step));
    f.s[i]=(Step){.type=BLOCK,.loop_last=i+add,.dir=source?0:1};
    wcsncpy(f.s[i].name,name,63);f.s[i].name[63]=0;
    f.s[i+add-1]=(Step){.type=BLOCK_END};
    if(source){
        if(!f.w){f.w=source->w;f.h=source->h;}
        for(int j=0;j<take;j++){
            Step *x=&f.s[i+1+j];*x=source->s[j];
            if(x->yes>0)x->yes+=i+1;
            if(x->no>0)x->no+=i+1;
            if(x->loop_first>0)x->loop_first+=i+1;
            if(x->loop_last>0)x->loop_last+=i+1;
        }
    }
    f.n+=add;
    int before=i-1;
    if(selected_end<0&&before>=0&&f.s[before].type==LOOP&&f.s[before].loop_first==i+add+1)
        f.s[before].loop_first=i+1;
    if(!loops_stay_valid()||!valid_blocks(&f)){
        restore_snapshot(u);undo_free(u);return false;
    }
    if(reveal>=0&&reveal<i&&f.s[reveal].type==BLOCK)f.s[reveal].dir=1;
    if(pending)*pending=u;else remember(u);
    sel=i;selected_end=failed_row=-1;list();show_fields();
    return true;
}
static bool insert_block_at(const Flow *source,const wchar_t *name,int i,int reveal){
    return insert_block_transaction(source,name,i,reveal,NULL);
}
static bool insert_block(const Flow *source,const wchar_t *name){
    return insert_block_at(source,name,insertion_point(),-1);
}
static int import_destination(int selected,int choice,int *reveal){
    *reveal=-1;
    if(selected<0||selected>=f.n)return f.n;
    int owner=block_end(selected)>=0?selected:block_owner(selected);
    if(owner<0)return insertion_point();
    if(choice==2)return block_end(owner)+1;
    *reveal=owner;
    return owner==selected?block_end(owner):insertion_point();
}
static bool insert_saved_rows(const Flow *source);
static void import_flow_block(int choice){
    wchar_t path[1024]=L"",name[110];
    if(!choose_file(path,false,false))return;
    Flow *g=calloc(1,sizeof(*g));
    bool read=g&&read_flow(path,g);
    if(read){
        loop_basename(name,110,path);wchar_t *ext=wcsrchr(name,L'.');
        if(ext&&!_wcsicmp(ext,L".j5fluxo"))*ext=0;
    }
    int reveal=-1;int dest=import_destination(sel,choice,&reveal);
    bool ok=read&&(choice==0?insert_saved_rows(g):insert_block_at(g,name,dest,reveal));
    flow_free(g);
    result_note(ok?(choice==0?L"Ações adicionadas ao fluxo. O original não foi alterado.":
                              L"Fluxo copiado para o bloco. O original não foi alterado.") :
                L"Não inserido. Confira a resolução, o limite e o intervalo dos loops.",ok?1:-1);
}
/* Imported collections stay at the root, never inside a selected block or
   between a loop header and the end of its range. Indices here are gaps. */
static int collection_import_at(int selected){
    int at=selected<0||selected>=f.n?f.n:selected+1;
    for(int i=0;i<at;i++){
        const Step *s=&f.s[i];
        if((s->type==BLOCK||s->type==LOOP)&&s->loop_last>at&&s->loop_last<=f.n)
            at=s->loop_last;
    }
    return at;
}
static bool insert_saved_rows(const Flow *source){
    if(!source||source==&f||!valid(source)||
       (f.w&&(f.w!=source->w||f.h!=source->h)))return false;
    int i=collection_import_at(sel),add=source->n;
    if(!reserve_extra(add))return false;
    Undo *u=snapshot();if(!u)return false;
    if(source->collection)f.collection=true;
    shift_for_span(i,add);
    memmove(&f.s[i+add],&f.s[i],(size_t)(f.n-i)*sizeof(Step));
    memcpy(&f.s[i],source->s,(size_t)add*sizeof(Step));
    for(int j=i;j<i+add;j++){
        Step *s=&f.s[j];
        if(s->yes>0)s->yes+=i;
        if(s->no>0)s->no+=i;
        if(s->type==LOOP)s->loop_first+=i;
        if(s->type==LOOP||s->type==BLOCK)s->loop_last+=i;
        if(s->type==BLOCK)s->dir=0;
    }
    f.n+=add;
    if(!f.w){f.w=source->w;f.h=source->h;}
    bool structurally_valid=valid_blocks(&f);
    /* Older saved collections can start a loop farther after its header.
       The import shifts the full interval without requiring adjacency. */
    for(int row=0;structurally_valid&&row<f.n;row++){
        const Step *s=&f.s[row];
        if(s->type==LOOP&&(s->loop_first||s->loop_last)&&!loop_shape(&f,row,false))
            structurally_valid=false;
    }
    if(!structurally_valid){
        restore_snapshot(u);undo_free(u);return false;
    }
    remember(u);sel=i;selected_end=failed_row=-1;list();show_fields();
    return true;
}
static bool insert_collection(const Flow *source){
    return source&&source->collection&&insert_saved_rows(source);
}
static void import_collection(void){
    wchar_t path[1024]=L"";
    if(!choose_document(path,false,false,true))return;
    const wchar_t *ext=wcsrchr(path,L'.');
    Flow g={0};
    bool read=ext&&!_wcsicmp(ext,L".j5bloco")&&read_document(path,&g,true);
    if(!read)result_note(L"Arquivo de bloco inválido ou incompatível.",-1);
    else if(f.w&&(f.w!=g.w||f.h!=g.h))
        result_note(L"Use um bloco salvo na mesma resolução da coleção atual.",-1);
    else if(!insert_collection(&g))
        result_note(L"Bloco não importado. Confira o espaço e os intervalos dos loops.",-1);
    else result_note(L"Bloco importado na coleção. Os arquivos originais não foram alterados.",1);
    flow_dispose(&g);
}
static bool capture(void) {
    if(!frame(true)) {note(L"Sem imagem do celular para capturar.");return false;}
    if(!f.w||(!f.n&&(f.w!=w||f.h!=h))) {f.w=w;f.h=h;}
    if(f.w!=w||f.h!=h) {note(L"Resolucao diferente do fluxo salvo.");return false;}
    return true;
}
static int image_preview_slot(int x,int y){
    int dx=x-IMG_PREVIEW_X,stride=IMG_PREVIEW_W+IMG_PREVIEW_GAP;
    if(dx<0||y<IMG_PREVIEW_Y||y>=IMG_PREVIEW_Y+IMG_PREVIEW_H||
       dx>=IMAGE_SLOTS*stride||dx%stride>=IMG_PREVIEW_W)return -1;
    return dx/stride;
}
#include "flow_matrix_theme.inc"
static bool image_preview_menu(int x,int y){
    Step *s=current();
    if(!detail||!s||s->type!=IMAGE||selecting||busy)return false;
    const int slot=image_preview_slot(x,y);
    if(slot<0||slot>=IMAGE_SLOTS||!image_template(s,slot).w)return false;
    HMENU menu=CreatePopupMenu();
    if(!menu)return false;
    POINT p={x,y};
    UINT clicked=0;
    if(AppendMenuW(menu,MF_STRING,1,L"Remover imagem")&&ClientToScreen(win,&p))
        clicked=mt_popup(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,
                              p.x,p.y,0,win,NULL);
    DestroyMenu(menu);
    if(clicked==1&&detail&&s==current()){
        image_store(s,slot,(Box){0},NULL,0);
        clear_active_test();set_image_badge(slot,L"",0);image_controls();refresh();
    }
    return true;
}
static void select_pixels(int id) {
    Step *s=current();
    if(!s||(id==PICK_A&&s->type!=MOVE&&s->type!=PATH&&s->type!=SCROLL)||
          ((id==PICK_B||id==PRESS_A||id==PRESS_B)&&s->type!=PATH)||(image_crop_slot(id)>=0&&s->type!=IMAGE)||(id==REGION&&s->type!=IMAGE&&s->type!=OCR)||
          (id==PICK_POINT&&s->type!=CLICK)) {
        note(L"Selecione uma etapa do tipo correto.");return;
    }
    if(!capture())return;
    ocr_end();store_fields();tool=id;selecting=true;started_drag=false;
    point_space_down=(GetAsyncKeyState(VK_SPACE)&0x8000)!=0;
    swallow_left=swallow_esc=false;
    old_title=strdup(SDL_GetWindowTitle(scr->window));
    SDL_SetWindowTitle(scr->window,press_point_tool(id)||id==PICK_POINT?
        "scrcpy Matrix - Celular - Clique ou pressione ESPACO para marcar (Esc cancela)":
       point_tool(id)?"scrcpy Matrix - Celular - Mova o mouse e pressione ESPACO (Esc cancela)":
       s->type==OCR?"scrcpy Matrix - Celular - Arraste sobre o texto (Esc cancela)":
                    "scrcpy Matrix - Celular - Arraste o recorte na tela (Esc cancela)");
    SetWindowTextW(item[LIVE],press_point_tool(id)?
        L"Clique ou pressione Espaço sobre o vídeo. Esc cancela.":L"Mova sobre a tela do celular e pressione Espaço.");
    EnableWindow(win,FALSE);
    SDL_RaiseWindow(scr->window);
    if(point_tool(id)&&mirror&&GetForegroundWindow()==mirror)SetFocus(mirror);
    sc_screen_redraw(scr);
}

static Box clip_box(int ax,int ay,int bx,int by,int width,int height) {
    ax=clamp(ax,width-1);ay=clamp(ay,height-1);
    bx=clamp(bx,width-1);by=clamp(by,height-1);
    return (Box){mn(ax,bx),mn(ay,by),abs(bx-ax)+1,abs(by-ay)+1};
}
static void apply_live(Box b) {
    Step *s=current();if(!s||!boxok(b,w,h))return;
    if(point_tool(tool)&&tool!=PICK_POINT) {
        bool a=tool==PICK_A||tool==PRESS_A,press=press_point_tool(tool);
        Box loc={b.x,b.y,1,1};
        if(a)s->xy=loc;else s->other=loc;
        int bit=a?DRAG_A:DRAG_B;
        s->drag_flags=press?s->drag_flags|bit:s->drag_flags&~bit;
        show_fields();wchar_t msg[110];
        swprintf(msg,110,press?L"Pressionar %lc configurado · X: %d, Y: %d":L"Local %lc capturado · X: %d, Y: %d",
            a?L'A':L'B',b.x,b.y);result_note(msg,1);
    } else if(tool==PICK_POINT) {
        s->xy=(Box){b.x,b.y,1,1};s->mode=0;
        show_fields();wchar_t msg[110];
        swprintf(msg,110,L"Ponto fixo capturado: X=%d, Y=%d.",b.x,b.y);result_note(msg,1);
    } else if(tool==REGION) {
        s->roi=b;note(s->type==OCR?L"Area de texto selecionada na tela do celular.":
                                  L"Area de busca selecionada na tela do celular.");
    } else {
        int slot=image_crop_slot(tool);
        if(slot<0||s->type!=IMAGE)return;
        if(b.w<4||b.h<4||b.w>SZ||b.h>SZ){
            note(L"Recorte deve ter entre 4 e 128 pixels por lado na escala do editor.");
            return;
        }
        image_store(s,slot,b,preview+(b.y*w+b.x),w);
        image_controls();
        try_image(slot,false);
    }
}

static void leave_capture(bool cancel) {
    if(!selecting)return;
    selecting=false;started_drag=false;tool=0;
    SDL_CaptureMouse(SDL_FALSE);
    if(scr&&scr->window) {
        SDL_SetWindowTitle(scr->window,old_title?old_title:"scrcpy Matrix - Celular");
        sc_screen_redraw(scr);
    }
    free(old_title);old_title=NULL;
    if(win&&!offline_test) {EnableWindow(win,TRUE);ShowWindow(win,SW_SHOWNOACTIVATE);}
    if(cancel)note(L"Captura cancelada. Nenhum toque enviado ao celular.");
    refresh();
}
static bool cursor_capture_box(struct sc_screen *s,int dx,int dy,Box *out){
    if(!s||!s->frame||!in((Box){s->rect.x,s->rect.y,s->rect.w,s->rect.h},dx,dy)||
       !srcw||!srch||s->frame->width!=srcw||s->frame->height!=srch)return false;
    struct sc_point q=sc_screen_convert_drawable_to_frame_coords(s,dx,dy);
    *out=(Box){clamp(q.x*w/srcw,w-1),clamp(q.y*h/srch,h-1),1,1};
    return true;
}
static bool live_click_pointer(int *x,int *y){
    if(dry||!scr||!scr->window||!flow_can_warp_pointer())return false;
    int dw,dh;SDL_GL_GetDrawableSize(scr->window,&dw,&dh);
    RECT client;POINT mouse;
    if(dw<=0||dh<=0||!GetClientRect(mirror,&client)||client.right<=0||client.bottom<=0||
       !GetCursorPos(&mouse)||!ScreenToClient(mirror,&mouse)||!PtInRect(&client,mouse))return false;
    int dx=(int)((int64_t)mouse.x*dw/client.right),dy=(int)((int64_t)mouse.y*dh/client.bottom);
    if(!scr->frame||!in((Box){scr->rect.x,scr->rect.y,scr->rect.w,scr->rect.h},dx,dy))return false;
    struct sc_point q=sc_screen_convert_drawable_to_frame_coords(scr,dx,dy);
    if(q.x<0||q.y<0||q.x>=srcw||q.y>=srch)return false;
    *x=(int)((int64_t)q.x*f.w/srcw);*y=(int)((int64_t)q.y*f.h/srch);
    return true;
}
static void confirm_point(void){
    if(!selecting||!point_tool(tool)||!scr||!mirror)return;
    int dw,dh;SDL_GL_GetDrawableSize(scr->window,&dw,&dh);
    RECT client;POINT mouse;Box point;
    if(dw<=0||dh<=0||!GetClientRect(mirror,&client)||client.right<=0||client.bottom<=0||
       !GetCursorPos(&mouse)||!ScreenToClient(mirror,&mouse)||!PtInRect(&client,mouse)||
       !cursor_capture_box(scr,(int)((int64_t)mouse.x*dw/client.right),
           (int)((int64_t)mouse.y*dh/client.bottom),&point)){
        result_note(L"Posicione o ponteiro sobre o vídeo do celular e aperte Espaço de novo.",-1);
        return;
    }
    apply_live(point);swallow_left=started_drag;swallow_esc=true;leave_capture(false);
}
bool sc_flow_capture_event(struct sc_screen *s,const SDL_Event *ev) {
    if(s!=scr||!win)return false;
    if(!selecting&&stamp_on&&ev->type==SDL_KEYDOWN&&ev->key.keysym.sym==SDLK_ESCAPE){
        swallow_esc=true;clear_stamp_overlay();return true;
    }
    if(gesture_controller){
        if((ev->type>=SDL_KEYDOWN&&ev->type<=SDL_TEXTINPUT)||
           (ev->type>=SDL_MOUSEMOTION&&ev->type<=SDL_MOUSEWHEEL)||
           (ev->type>=SDL_FINGERDOWN&&ev->type<=SDL_FINGERMOTION))return true;
    }
    if(keycap&&ev->type>=SDL_KEYDOWN&&ev->type<=SDL_TEXTINPUT)return true;
    if(!busy&&ev->type==SDL_MOUSEMOTION&&s->frame&&f.w>0&&f.h>0) {
        int32_t dx=ev->motion.x,dy=ev->motion.y;
        sc_screen_hidpi_scale_coords(s,&dx,&dy);
        if(in((Box){s->rect.x,s->rect.y,s->rect.w,s->rect.h},dx,dy)) {
            struct sc_point q=sc_screen_convert_drawable_to_frame_coords(s,dx,dy);
            cursor_x=clamp(q.x*f.w/s->frame->width,f.w-1);cursor_y=clamp(q.y*f.h/s->frame->height,f.h-1);
            if(recording||point_tool(tool)) {
                wchar_t position[115];
                swprintf(position,115,L"X: %d   Y: %d   |   Espaço captura a posição",cursor_x,cursor_y);
                SetWindowTextW(item[LIVE],position);
                char title[144];snprintf(title,sizeof(title),"scrcpy Matrix - Celular - X=%d Y=%d | ESPACO captura | Esc cancela",
                    cursor_x,cursor_y);SDL_SetWindowTitle(s->window,title);
            }
        } else if(selecting||recording){
            cursor_x=cursor_y=-1;
            SetWindowTextW(item[LIVE],L"Mova sobre a tela do celular e pressione Espaço.");
        }
    }
    if(!selecting) {
        if(recording) {
            if(ev->type==SDL_KEYDOWN&&ev->key.keysym.sym==SDLK_ESCAPE){
                swallow_esc=true;sc_flow_stop();return true;
            }
            if(ev->type==SDL_KEYDOWN&&ev->key.keysym.sym==SDLK_SPACE&&!ev->key.repeat)record_position();
            if((ev->type>=SDL_KEYDOWN&&ev->type<=SDL_TEXTINPUT)||
               (ev->type>=SDL_MOUSEMOTION&&ev->type<=SDL_MOUSEWHEEL))return true;
        }
        if(swallow_left&&ev->type==SDL_MOUSEBUTTONUP&&ev->button.button==SDL_BUTTON_LEFT) {
            swallow_left=false;return true;
        }
        if(swallow_esc&&ev->type==SDL_KEYUP&&(ev->key.keysym.sym==SDLK_ESCAPE||ev->key.keysym.sym==SDLK_SPACE)) {
            swallow_esc=false;return true;
        }
        if(ev->type==SDL_MOUSEBUTTONDOWN)swallow_left=false;
        if(ev->type==SDL_KEYDOWN)swallow_esc=false;
        return false;
    }
    if(ev->type==SDL_KEYDOWN&&ev->key.keysym.sym==SDLK_SPACE&&point_tool(tool)){
        if(!ev->key.repeat&&!point_space_down){point_space_down=true;confirm_point();}
        return true;
    }
    if(ev->type==SDL_KEYUP&&ev->key.keysym.sym==SDLK_SPACE)point_space_down=false;
    if(ev->type==SDL_KEYDOWN&&ev->key.keysym.sym==SDLK_ESCAPE) {
        swallow_left=started_drag;swallow_esc=true;leave_capture(true);return true;
    }
    if(ev->type==SDL_KEYDOWN||ev->type==SDL_KEYUP||ev->type==SDL_TEXTINPUT||
       ev->type==SDL_MOUSEWHEEL||(ev->type>=SDL_FINGERDOWN&&ev->type<=SDL_FINGERMOTION))
        return true;
    if(ev->type==SDL_WINDOWEVENT&&
       (ev->window.event==SDL_WINDOWEVENT_FOCUS_LOST||ev->window.event==SDL_WINDOWEVENT_SIZE_CHANGED)
        && started_drag) {
        swallow_left=true;leave_capture(true);return false;
    }
    if(ev->type!=SDL_MOUSEMOTION&&ev->type!=SDL_MOUSEBUTTONDOWN&&ev->type!=SDL_MOUSEBUTTONUP)
        return false;
    int32_t x=ev->type==SDL_MOUSEMOTION?ev->motion.x:ev->button.x;
    int32_t y=ev->type==SDL_MOUSEMOTION?ev->motion.y:ev->button.y;
    sc_screen_hidpi_scale_coords(s,&x,&y);
    Box image={s->rect.x,s->rect.y,s->rect.w,s->rect.h};
    if(image.w<1||image.h<1)return true;
    if(ev->type==SDL_MOUSEBUTTONDOWN&&ev->button.button==SDL_BUTTON_LEFT) {
        if(point_tool(tool)&&tool!=PICK_POINT&&!press_point_tool(tool))return true;
        if(!in(image,x,y))return true;
        real_start_x=real_end_x=x;real_start_y=real_end_y=y;started_drag=true;
        SDL_CaptureMouse(SDL_TRUE);sc_screen_redraw(s);return true;
    }
    if(started_drag) {
        real_end_x=image.x+clamp(x-image.x,image.w-1);
        real_end_y=image.y+clamp(y-image.y,image.h-1);
        if(ev->type==SDL_MOUSEBUTTONUP&&ev->button.button==SDL_BUTTON_LEFT) {
            if(press_point_tool(tool)&&!in(image,x,y)){leave_capture(true);return true;}
            int fw=srcw,fh=srch;
            if(s->frame&&s->frame->width==fw&&s->frame->height==fh&&capture()) {
                struct sc_point a=sc_screen_convert_drawable_to_frame_coords(s,real_start_x,real_start_y);
                struct sc_point b=sc_screen_convert_drawable_to_frame_coords(s,real_end_x,real_end_y);
                if(tool==PICK_POINT||press_point_tool(tool))a=b;
                apply_live(clip_box(a.x*w/fw,a.y*h/fh,b.x*w/fw,b.y*h/fh,w,h));
                leave_capture(false);
            } else leave_capture(true);
            return true;
        }
        sc_screen_redraw(s);
    }
    return true;
}

/* Use the same frame pixel as emit_at() would use for an exact click. Use
 * its center before applying scrcpy's CCW display rotation and letterbox. */
static bool fixed_cross_position(const struct sc_screen *s,Box xy,
                    int grid_w,int grid_h,int raw_w,int raw_h,SDL_Point *point) {
    if(!boxok(xy,grid_w,grid_h)||raw_w<1||raw_h<1||s->rect.w<1||s->rect.h<1)return false;
    int64_t x=(int64_t)xy.x*raw_w/grid_w*2+1;
    int64_t y=(int64_t)xy.y*raw_h/grid_h*2+1;
    int64_t w2=2LL*raw_w,h2=2LL*raw_h,rx,ry,sw,sh;
    switch(s->rotation){
    case 0:rx=x;ry=y;sw=w2;sh=h2;break;
    case 1:rx=y;ry=w2-x;sw=h2;sh=w2;break;
    case 2:rx=w2-x;ry=h2-y;sw=w2;sh=h2;break;
    case 3:rx=h2-y;ry=x;sw=h2;sh=w2;break;
    default:return false;
    }
    point->x=s->rect.x+(int)(rx*s->rect.w/sw);
    point->y=s->rect.y+(int)(ry*s->rect.h/sh);
    return true;
}
static void draw_fixed_cross(struct sc_screen *s) {
    Step *step=detail?current():NULL;
    if(!step||step->type!=CLICK||!s->frame||s->frame_size.width!=srcw
            ||s->frame_size.height!=srch||
        SendMessageW(item[MODE],CB_GETCURSEL,0,0)!=0)return;
    SDL_Point center;
    if(!fixed_cross_position(s,step->xy,f.w,f.h,srcw,srch,&center))return;
    const SDL_Rect r=s->rect;
    int xmin=r.x,xmax=r.x+r.w-1,ymin=r.y,ymax=r.y+r.h-1;
    int left=mx(xmin,center.x-10),right=mn(xmax,center.x+10);
    int top=mx(ymin,center.y-10),bottom=mn(ymax,center.y+10);
    SDL_SetRenderDrawColor(s->renderer,16,8,8,255);
    for(int d=-1;d<=1;d++){
        if(center.y+d>=ymin&&center.y+d<=ymax)
            SDL_RenderDrawLine(s->renderer,left,center.y+d,right,center.y+d);
        if(center.x+d>=xmin&&center.x+d<=xmax)
            SDL_RenderDrawLine(s->renderer,center.x+d,top,center.x+d,bottom);
    }
    SDL_SetRenderDrawColor(s->renderer,255,35,51,255);
    SDL_RenderDrawLine(s->renderer,left,center.y,right,center.y);
    SDL_RenderDrawLine(s->renderer,center.x,top,center.x,bottom);
    SDL_SetRenderDrawColor(s->renderer,0,0,0,255);
}
static bool stamp_region_defined(Box area,int gw,int gh){
    /* A manually boxed area has dimensions; Tela toda uses a zero sentinel. */
    return boxok(area,gw,gh);
}
static bool stamp_drawable_box(const struct sc_screen *s,Box area,int gw,int gh,SDL_Rect *result) {
    if(!stamp_region_defined(area,gw,gh)||s->rect.w<1||s->rect.h<1)return false;
    Box rotated;
    switch(s->rotation){
    case 0:rotated=area;break;
    case 1:rotated=(Box){area.y,gw-area.x-area.w,area.h,area.w};break;
    case 2:rotated=(Box){gw-area.x-area.w,gh-area.y-area.h,area.w,area.h};break;
    case 3:rotated=(Box){gh-area.y-area.h,area.x,area.h,area.w};break;
    default:return false;
    }
    int sw=s->rotation&1?gh:gw,sh=s->rotation&1?gw:gh;
    int left=(int)((int64_t)rotated.x*s->rect.w/sw);
    int top=(int)((int64_t)rotated.y*s->rect.h/sh);
    int right=(int)(((int64_t)(rotated.x+rotated.w)*s->rect.w+sw-1)/sw);
    int bottom=(int)(((int64_t)(rotated.y+rotated.h)*s->rect.h+sh-1)/sh);
    *result=(SDL_Rect){s->rect.x+left,s->rect.y+top,right-left,bottom-top};
    return result->w>0&&result->h>0;
}
static bool stamp_test_ready(void){
    const Step *s=current();
    return stamp_test_requested&&detail&&!busy&&s&&(s->type==IMAGE||s->type==OCR)&&
        (tested==1||tested==-1)&&stamp_region_defined(s->roi,f.w,f.h)&&
        s->roi.x==tested_step.roi.x&&s->roi.y==tested_step.roi.y&&
        s->roi.w==tested_step.roi.w&&s->roi.h==tested_step.roi.h;
}
static void toggle_test_stamp(void){
    if(stamp_on){clear_stamp_overlay();return;}
    if(!stamp_test_ready()||!scr||!scr->frame)return;
    stamp_region=current()->roi; // Deliberately show the search area, never the reference crop.
    stamp_w=f.w;stamp_h=f.h;stamp_srcw=srcw;stamp_srch=srch;
    stamp_on=true;
    if(item[TESTSTAMP])InvalidateRect(item[TESTSTAMP],NULL,TRUE);
    sc_screen_redraw(scr);
}
static void draw_test_stamp(struct sc_screen *s){
    if(!stamp_on||!detail||!s->frame||s->frame->width!=stamp_srcw||s->frame->height!=stamp_srch)return;
    SDL_Rect area;
    if(!stamp_drawable_box(s,stamp_region,stamp_w,stamp_h,&area))return;
    SDL_SetRenderDrawColor(s->renderer,52,250,132,255);
    SDL_RenderDrawRect(s->renderer,&area);
    if(area.w>2&&area.h>2){area.x++;area.y++;area.w-=2;area.h-=2;SDL_RenderDrawRect(s->renderer,&area);}
    SDL_SetRenderDrawColor(s->renderer,0,0,0,255);
}
static void touch_disk(SDL_Renderer *r,SDL_Rect area,SDL_Point p,int radius){
    for(int dy=-radius;dy<=radius;dy++){
        int row=p.y+dy;
        if(row<area.y||row>=area.y+area.h)continue;
        int edge=radius;
        while(edge*edge+dy*dy>radius*radius)edge--;
        int left=mx(area.x,p.x-edge),right=mn(area.x+area.w-1,p.x+edge);
        if(left<=right)SDL_RenderDrawLine(r,left,row,right,row);
    }
}
static void draw_touch_bubbles(struct sc_screen *s){
    if(!s->frame)return;
    uint64_t now=GetTickCount64();
    SDL_Renderer *r=s->renderer;
    bool changed=false;
    SDL_BlendMode blend=SDL_BLENDMODE_NONE;
    uint8_t red=0,green=0,blue=0,alpha=255;
    /* Draw oldest first if a new touch happens while the previous one fades. */
    for(unsigned i=0;i<TOUCH_BUBBLES;i++){
        const TouchBubble *b=&touch_bubbles[(touch_bubble_next+i)%TOUCH_BUBBLES];
        SDL_Point p;
        if(b->end<=now||b->w!=s->frame->width||b->h!=s->frame->height||
           !fixed_cross_position(s,(Box){b->x,b->y,1,1},b->w,b->h,b->w,b->h,&p))continue;
        if(!changed){
            SDL_GetRenderDrawColor(r,&red,&green,&blue,&alpha);
            SDL_GetRenderDrawBlendMode(r,&blend);
            SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);changed=true;
        }
        int elapsed=(int)(now-b->start),left=TOUCH_BUBBLE_MS-elapsed;
        int radius=10+4*elapsed/TOUCH_BUBBLE_MS;
        int opacity=left>180?255:left*255/180;
        SDL_SetRenderDrawColor(r,20,20,20,opacity*150/255);
        touch_disk(r,s->rect,p,radius);
        SDL_SetRenderDrawColor(r,b->preview?154:255,b->preview?223:255,255,opacity*225/255);
        touch_disk(r,s->rect,p,radius-2);
        SDL_SetRenderDrawColor(r,255,255,255,opacity);
        touch_disk(r,s->rect,p,3);
    }
    if(changed){SDL_SetRenderDrawBlendMode(r,blend);SDL_SetRenderDrawColor(r,red,green,blue,alpha);}
}
void sc_flow_capture_draw(struct sc_screen *s) {
    if(s!=scr||!s->renderer)return;
    if(!selecting){draw_fixed_cross(s);draw_test_stamp(s);draw_touch_bubbles(s);return;}
    SDL_Renderer *r=s->renderer;
    SDL_Rect rim=s->rect;
    SDL_SetRenderDrawColor(r,83,222,255,255);SDL_RenderDrawRect(r,&rim);
    if(started_drag) {
        SDL_Rect drag={mn(real_start_x,real_end_x),mn(real_start_y,real_end_y),
                       abs(real_end_x-real_start_x)+1,abs(real_end_y-real_start_y)+1};
        SDL_SetRenderDrawColor(r,40,255,155,255);SDL_RenderDrawRect(r,&drag);
        if(drag.w>2&&drag.h>2) {
            drag.x++;drag.y++;drag.w-=2;drag.h-=2;SDL_RenderDrawRect(r,&drag);
        }
    }
    SDL_SetRenderDrawColor(r,0,0,0,255);
}
static void try_image(int slot,bool explicit_test) {
    clear_active_test();image_test_slot=slot;test_badge(L"",0);stamp_test_requested=explicit_test;
    Step *s=current();store_fields();matchx=matchy=-1;
    if(s&&s->type==OCR) {
        ocr_end();
        if(!s->text[0]){note(L"Digite o trecho esperado antes de testar.");return;}
        if(!capture())return;
        if(!ocr_launch(s->roi,true,s->act!=0)){note(L"Tesseract nao encontrado. Confira a instalacao por+eng.");return;}
        test_badge(L"Lendo…",0);
        note(L"Lendo texto da área selecionada.");return;
    }
    if(!s||s->type!=IMAGE||slot<0||slot>2||image_template(s,slot).w<4){
        note(L"Adicione um recorte antes de testar.");return;
    }
    if(!capture())return;
    wchar_t b[128];
    if(scan_image(s,slot,&matchx,&matchy)) {
        swprintf(b,128,L"Imagem %d: X=%d, Y=%d.",slot+1,matchx,matchy);
        test_note(b,1);
        if(explicit_test)touch_bubble_preview(matchx,matchy);
    } else {
        swprintf(b,128,L"Imagem %d: não encontrada.",slot+1);
        test_note(b,-1);
    }
    refresh();
}
static void run(int start) {
    if(start<0||start>=f.n){note(L"Selecione uma etapa para executar.");return;}
    ocr_end();store_fields();
    if(f.collection&&!f.w&&!capture())return;
    if(!valid(&f)){note(L"Revise a configuração das ações, inclusive imagens, pontos e intervalos dos loops.");return;}
    if(!capture())return;
    if(!scr->im.controller){note(L"Espelhamento sem controle.");return;}
    selected_end=-1;
    loop_reset();
    waiting_click=(Box){0};
    busy=true;dry=false;pc=start;steps=nvars=substep=0;npos=0;due=0;
    rng^=(unsigned)GetTickCount64();if(!rng)rng=0x37bd1925u;
    failed_row=active_row=-1;select_row(start);
    matchx=matchy=-1;searching=false;tool=0;relative_reset();state();
}
#include "flow_schedule_run.inc"
#include "flow_schedule_ui.inc"

static bool list_edit_key(UINT key,bool ctrl,bool in_list){
    if(busy||recording||detail||selecting||keycap||drag_from>=0)return false;
    if(ctrl&&(key=='C'||key=='V')){
        if(key=='V'){if(clip_count)clipboard_group_paste();else clipboard_step(true);}
        else if(selection_count()>1||(selected_end<0&&block_end(sel)>=0))clipboard_group_copy();
        else if(selected_end<0)clipboard_step(false);
        else note(L"Selecione uma ação, não o marcador de fim, para copiar.");
        return true;
    }
    if(ctrl&&key=='Z'){undo_edit();return true;}
    if(in_list&&key==VK_DELETE){delete_current_selection();return true;}
    return false;
}
static bool select_modified_click(HWND q,WPARAM keys,LPARAM coords){
    if(q!=item[HLIST]||busy||recording||detail||!(keys&(MK_CONTROL|MK_SHIFT)))return false;
    LVHITTESTINFO hit={.pt={GET_X_LPARAM(coords),GET_Y_LPARAM(coords)}};
    int row=ListView_HitTest(q,&hit);
    if(row<0)return true; // Preserve the current selection on a modified blank click.
    int anchor=ListView_GetSelectionMark(q);
    if(anchor<0||anchor>=visual_n)anchor=row;
    SetFocus(q);
    bool keep=row_selected(row);
    sync_list=true;
    if(keys&MK_SHIFT){
        if(!(keys&MK_CONTROL))ListView_SetItemState(q,-1,0,LVIS_SELECTED);
        for(int i=mn(anchor,row);i<=mx(anchor,row);i++)
            ListView_SetItemState(q,i,LVIS_SELECTED,LVIS_SELECTED);
    }else{
        ListView_SetItemState(q,row,keep?0:LVIS_SELECTED,LVIS_SELECTED);
        ListView_SetSelectionMark(q,row);
    }
    ListView_SetItemState(q,-1,0,LVIS_FOCUSED);
    ListView_SetItemState(q,row,LVIS_FOCUSED,LVIS_FOCUSED);
    sync_list=false;
    list_selection_changed();
    return true;
}
/* SDL can dispatch the child messages itself, so handle Enter in the actual
 * Windows recipients rather than relying on one of the two message pumps. */
static bool detail_enter_down;
static HWND detail_enter_char;
static bool detail_enter_message(HWND target,UINT msg,WPARAM key,LPARAM flags){
    if(key!=VK_RETURN)return false;
    if(msg==WM_CHAR){
        if(detail_enter_char!=target)return false;
        detail_enter_char=NULL;
        return true;
    }
    if(msg==WM_KEYUP){
        detail_enter_down=false;
        return false;
    }
    if(msg!=WM_KEYDOWN)return false;
    bool repeated=((UINT_PTR)flags&((UINT_PTR)1<<30))!=0;
    if(!repeated){detail_enter_down=false;detail_enter_char=NULL;}
    if(repeated&&detail_enter_down){detail_enter_char=target;return true;}
    if(!win||!detail||!current()||busy||recording||selecting||keycap||
       target==item[OBSERVATION]||!item[OKAY]||!IsWindowEnabled(item[OKAY])||
       ((GetKeyState(VK_CONTROL)|GetKeyState(VK_MENU)|GetKeyState(VK_SHIFT))&0x8000))return false;
    /* Let the native combo consume Enter when selecting from an open list. */
    for(size_t i=0;i<sizeof(item)/sizeof(*item);i++)if(item[i]){
        wchar_t klass[16];
        if(GetClassNameW(item[i],klass,16)&&!_wcsicmp(klass,L"ComboBox")&&
           SendMessageW(item[i],CB_GETDROPPEDSTATE,0,0))return false;
    }
    detail_enter_char=target;
    if(!repeated){
        detail_enter_down=true;
        SendMessageW(win,WM_COMMAND,MAKEWPARAM(OKAY,BN_CLICKED),(LPARAM)item[OKAY]);
    }
    return true;
}
static LRESULT CALLBACK list_shortcut(HWND q,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    (void)data;
    if(msg==WM_NCDESTROY){
        if(detail_enter_char==q)detail_enter_char=NULL;
        RemoveWindowSubclass(q,list_shortcut,id);
    }
    if(detail_enter_message(q,msg,wp,lp))return 0;
    if(msg==WM_LBUTTONDOWN&&q==item[HLIST]&&!busy){
        paste_next=-1;
        if(select_modified_click(q,wp,lp))return 0;
    }
    if(msg==WM_KEYDOWN&&list_edit_key((UINT)wp,(GetKeyState(VK_CONTROL)&0x8000)!=0,q==item[HLIST]))
        return 0;
    if(msg==WM_CHAR&&!busy&&!recording&&!detail&&!selecting&&
       (wp==3||wp==22||wp==26)&&(GetKeyState(VK_CONTROL)&0x8000))return 0;
    return DefSubclassProc(q,msg,wp,lp);
}
static HWND control(const wchar_t *cls,const wchar_t *txt,int id,int x,int y,
                    int cw,int ch,DWORD flags) {
    const bool btn=!wcscmp(cls,L"BUTTON");
    const bool checkbox=btn&&((flags&BS_TYPEMASK)==BS_AUTOCHECKBOX||(flags&BS_TYPEMASK)==BS_CHECKBOX);
    if(btn&&!checkbox)flags=(flags&~BS_TYPEMASK)|BS_OWNERDRAW;
    HWND q=CreateWindowExW(!wcscmp(cls,L"EDIT")?WS_EX_CLIENTEDGE:0,cls,txt,
      WS_CHILD|WS_VISIBLE|flags,x,y,cw,ch,win,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    if(q){SendMessageW(q,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);
        if(checkbox)SetWindowSubclass(q,mt_checkbox,11,0);
        if(home_build)SetPropW(q,L"J5Home",q);
        else SetPropW(q,L"J5Types",(HANDLE)(UINT_PTR)detail_mask);
        if(flags&WS_TABSTOP)SetWindowSubclass(q,list_shortcut,10,0);
        if(!home_build&&!_wcsicmp(cls,L"COMBOBOX")&&(flags&3)==CBS_DROPDOWN){
            COMBOBOXINFO ci={.cbSize=sizeof(ci)};
            if(GetComboBoxInfo(q,&ci)&&ci.hwndItem&&ci.hwndItem!=q)
                SetWindowSubclass(ci.hwndItem,list_shortcut,10,0);
        }
    }
    if(id>0&&id<(int)(sizeof(item)/sizeof(*item)))item[id]=q;
    return q;
}
static void label(const wchar_t *t,int x,int y,int wi) {control(L"STATIC",t,0,x,y,wi,18,0);}
static void button(const wchar_t *t,int id,int x,int y,int wi) {control(L"BUTTON",t,id,x,y,wi,25,WS_TABSTOP);}
static void edit(int id,int x,int y,int wi,int len) {
    SendMessageW(control(L"EDIT",L"",id,x,y,wi,22,ES_AUTOHSCROLL|WS_TABSTOP),EM_SETLIMITTEXT,len,0);
}
static HWND combo(int id,int x,int y,int wi) {
    return control(L"COMBOBOX",L"",id,x,y,wi,190,CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP);
}
static void opt(HWND q,const wchar_t *s) {SendMessageW(q,CB_ADDSTRING,0,(LPARAM)s);}
static int real_row(int v){return v>=0&&v<visual_n?visual_rows[v]:-1;}
static int end_owner(int v){
    int real=real_row(v),loop=-real-2;
    if(real>=-1||loop<0||loop>=f.n||f.s[loop].type!=LOOP)return -1;
    int last=f.s[loop].loop_last;
    return last>loop+1&&last<=f.n?loop:-1;
}
static bool block_export_selected(void){
    return !detail&&!busy&&!recording&&selected_end<0&&selection_count()==1&&block_end(sel)>=0;
}
static void block_export_control(void){
    if(item[HSAVEBLOCK])ShowWindow(item[HSAVEBLOCK],block_export_selected()?SW_SHOW:SW_HIDE);
}
static void end_controls(void){
    block_export_control();
    bool enable=!busy&&!recording&&selected_end<0&&selection_count()<2;
    bool canmove=enable&&current()&&current()->type!=BLOCK;
    EnableWindow(item[HUP],canmove);EnableWindow(item[HDOWN],canmove);
    EnableWindow(item[HDEL],!busy&&!recording&&(selection_count()>1||(current()&&selected_end<0)));
}
static int selected_start(void){
    int i=selected_end>=0?sel+1:sel;
    return i>=0&&i<f.n?i:-1;
}
static void select_end(int loop){
    selected_end=loop;sel=f.s[loop].loop_last-1;
    end_controls();
}
static void list_selection_changed(void){
    HWND t=item[HLIST];
    int v=ListView_GetNextItem(t,-1,LVNI_FOCUSED);
    if(v<0||!row_selected(v))v=ListView_GetNextItem(t,-1,LVNI_SELECTED);
    int row=real_row(v),end=end_owner(v);
    if(end>=0){
        select_end(end);
        if(selection_count()==1)note(L"Fim do loop: adicione abaixo ou dê dois cliques para configurar.");
    }else{
        ocr_end();sel=row;selected_end=-1;
        end_controls();show_fields();
    }
    InvalidateRect(t,NULL,FALSE);
}
static void insert_visual(HWND table,int real,const wchar_t *number,
                          const wchar_t *action,const wchar_t *value,const wchar_t *name){
    if(visual_n>=2*ui_capacity)return;
    int p=visual_n++;
    visual_rows[p]=real;
    if(real>=0)step_rows[real]=p;
    LVITEMW row={.mask=LVIF_TEXT,.iItem=p,.pszText=(wchar_t *)number};
    SendMessageW(table,LVM_INSERTITEMW,0,(LPARAM)&row);
    const wchar_t *columns[]={action,value,name};
    for(int j=0;j<3;j++){
        row.iSubItem=j+1;row.pszText=(wchar_t *)columns[j];
        SendMessageW(table,LVM_SETITEMTEXTW,p,(LPARAM)&row);
    }
}
static void home_table(void) {
    HWND table=item[HLIST]; if(!table)return;
    sync_list=true;
    ListView_DeleteAllItems(table);visual_n=0;
    if(!reserve_ui(f.n)){sync_list=false;return;}
    int folded=-1,fold_end=-1;
    if(f.n){
        action_prefix[0]=0;
        for(int i=0;i<f.n;i++)end_rows[i]=-1;
        for(int i=0;i<f.n;i++){
            const Step *s=&f.s[i];
            action_prefix[i+1]=action_prefix[i]+(s->type!=BLOCK&&s->type!=BLOCK_END);
            if(s->type==LOOP&&s->loop_last>i+1&&s->loop_last<=f.n)
                end_rows[s->loop_last-1]=i;
        }
    }
    int ordinal=0;
    for(int i=0;i<f.n;i++) {
        Step *s=&f.s[i];
        wchar_t n[16],val[158],name[110],block_label[32];
        const wchar_t *action=s->type==LOOP?L"Início do loop":
            s->type==CLICK?(s->mode?L"Clique relativo":L"Clique fixo"):
            s->type==CURCLICK?L"Clique relativo":kind(s->type);
        if(s->type==BLOCK)ordinal++;
        if(i<=fold_end){step_rows[i]=step_rows[folded];continue;}
        if(s->type==BLOCK_END){
            step_rows[i]=i>0?step_rows[i-1]:0;continue;
        }
        swprintf(n,16,s->type==LOOP?L"↓ %d":L"%d",i+1);
        swprintf(name,110,L"%ls",s->name);
        if(s->type==BLOCK){
            int end=block_end(i),count=end>=0?action_prefix[end]-action_prefix[i+1]:0;
            swprintf(val,158,L"%d %ls",count,count==1?L"ação":L"ações");
            wcscpy(n,s->dir?L"▾":L"▸");
            swprintf(block_label,32,L"Bloco %d",ordinal);action=block_label;
            if(block_owner(i)>=0)swprintf(name,110,L"↳ %ls",s->name);
            if(!s->dir&&end>=0){folded=i;fold_end=end;}
        }else
        if(s->type==GO_TO){
            if(s->loop_file[0]){
                wchar_t nameonly[110];loop_basename(nameonly,110,s->loop_file);
                swprintf(val,158,L"Fluxo: %ls",nameonly);
            }else if(s->yes>0&&s->yes<=f.n){
                const Step *target=&f.s[s->yes-1];
                format_destination(val,158,s->yes-1,target->type==BLOCK?block_number(s->yes-1):0);
            }else wcscpy(val,L"Defina o destino");
        }else
        if(s->type==LOOP){
            if(s->loop_first>0&&s->loop_first<=f.n&&s->loop_last>0&&s->loop_last<=f.n)
                swprintf(val,158,L"%d× | %02d %.40ls → %02d %.40ls",s->loop_count,s->loop_first,
                    f.s[s->loop_first-1].name,s->loop_last,f.s[s->loop_last-1].name);
            else wcscpy(val,L"Defina início e fim");
        }else
        if(s->type==DELAY)swprintf(val,158,L"%g %ls",(double)s->ms/units[s->unit],unit_names[s->unit]);
        else if(s->type==CLICK) {
            if(s->mode==CLICK_MOUSE_EXACT)wcscpy(val,L"Posição do mouse (sem deslocamento)");
            else if(click_delta(s->mode))
                swprintf(val,158,L"%ls%lsΔX %+d, ΔY %+d",click_name(s->mode)?s->vx:L"",
                    click_name(s->mode)?L": ":L"",s->other.x,s->other.y);
            else if(s->mode==1)wcscpy(val,L"Ultima imagem encontrada");
            else if(click_name(s->mode))swprintf(val,158,named_pos(s)?L"Posição: %ls":L"X: %ls  Y: %ls",s->vx,s->vy);
            else if(s->xy.w)swprintf(val,158,L"X: %d  Y: %d",s->xy.x,s->xy.y);
            else wcscpy(val,L"Ponto a definir");
        } else if(s->type==OCR||s->type==WRITE)swprintf(val,158,L"Texto: %.125ls",s->text);
        else if(s->type==KEY||s->type==CHORD)key_names(s,val,158);
        else if(s->type==PATH)swprintf(val,158,L"%ls: %d,%d → %d,%d",s->drag_flags==DRAG_BOTH?L"Arrastar":L"Mover",s->xy.x,s->xy.y,s->other.x,s->other.y);
        else if(s->type==MOVE||s->type==POSITION)swprintf(val,158,L"X=%d, Y=%d",s->xy.x,s->xy.y);
        else if(s->type==SCROLL)swprintf(val,158,L"%ls x %d",s->dir?L"Para baixo":L"Para cima",s->ms);
        else if(s->type==CURCLICK)wcscpy(val,L"Ultima posicao sobre o celular");
        else if(s->type==PHONE_BACK||s->type==PHONE_RECENT)wcscpy(val,L"Comando do celular");
        else if(s->type==IMAGE) {
            int n=0;for(int k=0;k<IMAGE_SLOTS;k++)if(image_template(s,k).w)n++;
            if(n)swprintf(val,158,L"%d %ls | tolerância %d | %d ms",n,n==1?L"recorte":L"recortes",s->tol,s->ms);
            else wcscpy(val,L"Imagem a definir");
        } else wcscpy(val,L"");
        insert_visual(table,i,n,action,val,name);
        int l=end_rows[i];
        if(l>=0)insert_visual(table,-l-2,L"↑",L"Fim do loop",L"",f.s[l].name);
    }
    if(sel>=0&&sel<f.n) {
        int row=step_rows[sel];
        if(selected_end>=0)for(int v=0;v<visual_n;v++)if(end_owner(v)==selected_end){row=v;break;}
        ListView_SetItemState(table,row,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        ListView_SetSelectionMark(table,row);
        ListView_EnsureVisible(table,row,FALSE);
    }
    wchar_t count[48];int total=f.n?action_prefix[f.n]:0;
    swprintf(count,48,L"%d %ls",total,total==1?L"ação":L"ações");
    SetWindowTextW(item[HCOUNT],count);
    sync_list=false;end_controls();
}
static void select_row(int row){
    if(row<0||row>=f.n)return;
    int old=active_row;active_row=row;sel=row;selected_end=-1;
    HWND t=item[HLIST];if(!t)return;
    int v=step_rows[row];
    sync_list=true;
    ListView_SetItemState(t,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
    ListView_SetItemState(t,v,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    ListView_EnsureVisible(t,v,FALSE);
    if(!busy&&real_row(v)>=0)sel=real_row(v);
    sync_list=false;
    if(old>=0&&old<f.n)ListView_RedrawItems(t,step_rows[old],step_rows[old]);
    ListView_RedrawItems(t,v,v);
    UpdateWindow(t);
}
static int drop_after_header(HWND t) {
    RECT head;
    HWND h=ListView_GetHeader(t);
    if(!h||!GetWindowRect(h,&head))return 0;
    POINT bottom={head.left,head.bottom};
    ScreenToClient(t,&bottom);
    return mx(0,bottom.y);
}
static int drop_gap(int row,RECT box,int y) {
    int gap=row+(y>=box.top+(box.bottom-box.top)/2);
    while(gap<visual_n&&real_row(gap)<0)gap++;
    return gap;
}
static int drop_destination(int from,int gap) {
    if(gap<0||gap>visual_n||from<0||from>=f.n)return -1;
    while(gap<visual_n&&real_row(gap)<0)gap++;
    int insert=gap==visual_n?f.n:real_row(gap);
    return insert-(from<insert);
}
static void draw_drop_line(HDC dc) {
    if(drag_from<0||drag_target<0||drag_target>visual_n||!visual_n||
       (block_end(drag_from)<0&&drop_destination(drag_from,drag_target)==drag_from))return;
    HWND t=item[HLIST];
    RECT client,row;
    if(!GetClientRect(t,&client)||
       !ListView_GetItemRect(t,mn(drag_target,visual_n-1),&row,LVIR_BOUNDS))return;
    int y=drag_target==visual_n?row.bottom:row.top;
    int top=drop_after_header(t);
    if(y<top||y>client.bottom||client.right<8)return;
    int py=mx(top,mn(y-1,client.bottom-3));
    RECT line={0,py,client.right, mn(py+3,client.bottom)};
    HBRUSH ink=CreateSolidBrush(RGB(0,97,199));
    if(ink){FillRect(dc,&line,ink);DeleteObject(ink);}
}
static LRESULT draw_flow_list(NMLVCUSTOMDRAW *d) {
    if(d->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW|CDRF_NOTIFYPOSTPAINT;
    if(d->nmcd.dwDrawStage==CDDS_POSTPAINT){draw_drop_line(d->nmcd.hdc);return CDRF_DODEFAULT;}
    if(d->nmcd.dwDrawStage!=CDDS_ITEMPREPAINT)return CDRF_DODEFAULT;
    int v=(int)d->nmcd.dwItemSpec;
    if(v<0||v>=visual_n)return CDRF_DODEFAULT;
    int i=real_row(v);
    bool error=i>=0&&failed_row>=0&&failed_row<f.n&&v==step_rows[failed_row]&&!busy;
    bool active=i>=0&&active_row>=0&&active_row<f.n&&v==step_rows[active_row]&&busy;
    bool marker=i<0||(i<f.n&&(f.s[i].type==LOOP||f.s[i].type==BLOCK));
    bool selected=!busy&&row_selected(v);
    if(!(error||active||selected||marker))return CDRF_DODEFAULT;
    HWND t=item[HLIST];RECT row;
    if(!ListView_GetItemRect(t,v,&row,LVIR_BOUNDS))return CDRF_DODEFAULT;
    COLORREF bg=error?RGB(175,25,38):active?RGB(17,92,174):
                selected?RGB(105,52,170):MT_HOT;
    HDC dc=d->nmcd.hdc;
    HBRUSH brush=CreateSolidBrush(bg);
    FillRect(dc,&row,brush);DeleteObject(brush);
    int saved=SaveDC(dc);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,error||active||selected?RGB(255,255,255):MT_INK);
    int x=row.left;
    for(int col=0;col<4;col++){
        int width=ListView_GetColumnWidth(t,col);
        RECT cell={x+4,row.top,x+width-4,row.bottom};
        wchar_t str[180];LVITEMW cell_text={.iSubItem=col,.pszText=str,.cchTextMax=180};
        str[0]=0;SendMessageW(t,LVM_GETITEMTEXTW,v,(LPARAM)&cell_text);
        if(col==0&&i>=0&&(error||active))swprintf(str,180,error?L"! %d":L"▶ %d",(error?failed_row:active_row)+1);
        DrawTextW(dc,str,-1,&cell,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        x+=width;
    }
    RestoreDC(dc,saved);
    return CDRF_SKIPDEFAULT;
}
static int block_drag_visual_gap(int visual,RECT row,int y){
    int target=real_row(visual);
    bool after=y>=row.top+(row.bottom-row.top)/2;
    int at=block_drop_gap(drag_from,target,after);
    if(at<0)return -1;
    drag_block_target=target;drag_block_after=after;
    if(!after)return visual;
    while(++visual<visual_n){
        int real=real_row(visual);
        if(real>=at)break;
    }
    return visual;
}
static int drag_gap(POINT p,bool scroll) {
    HWND table=item[HLIST];RECT client,r;
    bool block=block_end(drag_from)>=0;
    drag_block_target=-1;
    if(!visual_n||!ScreenToClient(table,&p)||!GetClientRect(table,&client))return -1;
    int header=drop_after_header(table);
    if(p.x<0||p.x>=client.right||p.y<header||p.y>=client.bottom)return -1;
    if(scroll){
        int height=ListView_GetItemRect(table,ListView_GetTopIndex(table),&r,LVIR_BOUNDS)?
                   mx(1,r.bottom-r.top):18;
        if(p.y<header+mn(18,height))ListView_Scroll(table,0,-height);
        else if(p.y>=client.bottom-mn(20,height))ListView_Scroll(table,0,height);
    }
    for(int v=mx(0,ListView_GetTopIndex(table));v<visual_n;v++){
        if(!ListView_GetItemRect(table,v,&r,LVIR_BOUNDS)||r.top>=client.bottom)break;
        if(p.y<r.top)return block?-1:drop_gap(v,r,r.top);
        if(p.y<r.bottom)return block?block_drag_visual_gap(v,r,p.y):drop_gap(v,r,p.y);
        if(v==visual_n-1)return block?-1:visual_n; /* Blank space below the final row. */
    }
    return -1;
}
static void cancel_drag(void){
    if(drag_from<0)return;
    drag_from=drag_target=drag_block_target=-1;
    KillTimer(win,DRAG_TICK);
    if(GetCapture()==win)ReleaseCapture();
    if(item[HLIST])InvalidateRect(item[HLIST],NULL,FALSE);
}
static BOOL CALLBACK view_child(HWND child,LPARAM editing) {
    if(GetParent(child)!=win)return TRUE;
    bool h=GetPropW(child,L"J5Home")!=NULL;
    unsigned flags=(unsigned)(UINT_PTR)GetPropW(child,L"J5Types");
    Step *s=current();
    bool show=editing?!h&&s&&(flags&T(s->type)):h;
    int id=GetDlgCtrlID(child);
    if(id==TESTSTAMP)show=show&&stamp_test_ready();
    if(show&&editing&&s&&s->type==CLICK){
        int source=(int)SendMessageW(item[MODE],CB_GETCURSEL,0,0);
        bool relative=s->mode!=0,coordinates=relative&&source!=CLICK_SOURCE_IMAGE;
        bool ignore=SendMessageW(item[CLICK_IGNORE],BM_GETCHECK,0,0)==BST_CHECKED;
        if(id==MODE)show=relative;
        if(id==CLICK_IGNORE)show=coordinates;
        if(id>=DELTA_X&&id<=DELTA_HINT)show=coordinates&&!ignore;
        if(id==PICK_POINT||id==LIVE||id==EXTRA)show=!relative;
        if(id==CLICK_POSITION_LABEL||id==VARPOS||id==VARX||id==VARY)
            show=relative&&source==CLICK_SOURCE_NAME;
        if(id==JITTER||id==CLICK_JITTER_LABEL){
            show=!relative||source==CLICK_SOURCE_IMAGE||(s->mode==2&&source==CLICK_SOURCE_NAME&&ignore);
            EnableWindow(child,show);
        }
    }
    if(show&&editing&&(id==VARPOS||id==VARX||id==VARY)){
        bool legacy=s&&(s->vx[0]||s->vy[0])&&!named_pos(s);
        show=id==VARPOS?!legacy:legacy;
    }
    ShowWindow(child,show?SW_SHOW:SW_HIDE);
    return TRUE;
}
/* The editor stays docked at the original width. Only its list and
 * bottom controls move, leaving the phone rectangle and the divider alone. */
static void panel_size_children(int height) {
    if(!win||!item[HLIST]||height<1)return;
    int extra=mx(0,height-EH);
    int footer=height-53;
    MoveWindow(item[HLIST],12,154,504,mx(1,footer-158),TRUE);
    MoveWindow(item[HEDIT],288,footer,49,21,TRUE);
    MoveWindow(item[HUP],341,footer,41,21,TRUE);
    MoveWindow(item[HDOWN],386,footer,54,21,TRUE);
    MoveWindow(item[HDEL],444,footer,72,21,TRUE);
    MoveWindow(item[HREORDER],12,footer,185,21,TRUE);
    MoveWindow(item[HCOUNT],12,footer+24,69,20,TRUE);
    MoveWindow(item[HINFO],85,footer+23,431,27,TRUE);
    const Step *row=current();
    bool image_settings=detail&&row&&(row->type==IMAGE||row->type==OCR);
    MoveWindow(item[INFO],12,(image_settings?531:495)+extra,504,image_settings?40:65,TRUE);
}
static void mode_view(bool edit_view) {
    if(!win)return;
    detail=edit_view;
    Step *row=current();
    if(row&&edit_view){
        bool images=row->type==IMAGE;
        MoveWindow(item[REGION],images?361:12,images?110:153,images?147:144,25,TRUE);
        MoveWindow(item[CLEAR],images?361:164,images?136:153,images?147:103,25,TRUE);
        MoveWindow(item[TESTSTAMP],images?361:336,images?162:153,72,25,TRUE);
    }
    image_controls();
    EnumChildWindows(win,view_child,detail);
    RECT client;
    if(GetClientRect(win,&client))panel_size_children(client.bottom-client.top);
    block_export_control();
    InvalidateRect(win,NULL,TRUE);
}
static void begin_detail(bool is_new) {
    if(!is_new){edit_from=snapshot();if(!edit_from)return;}
    adding=is_new;original_step=*current();clear_test();
    if(current()->type==CURCLICK){current()->type=CLICK;current()->mode=CLICK_MOUSE_EXACT;}
    note(L"");
    show_fields();mode_view(true);
    if(scr)sc_screen_redraw(scr);
    if(current()->type==KEY||current()->type==CHORD){
        SetFocus(win);keycap=true;kwait=true;kcount=0;
        note(current()->type==KEY?L"Pressione e solte a tecla desejada. Esc cancela a captura.":
                                  L"Segure duas ou mais teclas juntas e solte. Esc cancela a captura.");
    }else if((current()->type==CLICK&&!current()->mode&&!current()->xy.w)||
             (current()->type==MOVE&&!current()->xy.w)){
        select_pixels(current()->type==CLICK?PICK_POINT:PICK_A);
    }else if(current()->type==PATH&&!current()->xy.w){
        note(L"Escolha Pressionar A ou B para marcar diretamente o ponto do arrasto.");
    }
}
static void finish_detail(bool commit) {
    Step *s=current();if(!detail||!s)return;
    if(commit&&ocr_testing){note(L"Aguarde o resultado do teste.");return;}
    if(commit&&s->type==DELAY&&delay_ms((int)SendMessageW(item[UNIT],CB_GETCURSEL,0,0),-1)<0) {
        result_note(L"Informe uma duração de até 15 minutos.",-1);return;
    }
    if(commit) {
        if(s->type==PATH&&!path_touch_flags(s->drag_flags)){
            result_note(L"Use Capturar A e B para mover, ou Pressionar A e B para arrastar.",-1);
            return;
        }
        if(s->type==IMAGE||s->type==OCR){
            int ids[]={YES,NO};
            for(int i=0;i<2;i++){
                int value=typed_destination(ids[i]);
                if(value<ON_MISS_NEXT){
                    result_note(value==DEST_AMBIGUOUS?L"Há comandos com esse nome. Use o número da linha.":L"Destino não encontrado. Escolha na lista ou informe um nome ou número válido.",-1);
                    COMBOBOXINFO box={.cbSize=sizeof(box)};
                    if(GetComboBoxInfo(item[ids[i]],&box)){SetFocus(box.hwndItem);SendMessageW(box.hwndItem,EM_SETSEL,0,-1);}
                    return;
                }
            }
        }
        if((s->type==IMAGE||s->type==OCR)&&clickwait_value()<0){
            result_note(L"Antes de clicar: informe de 0 a 900000 ms.",-1);return;
        }
        int dx,dy;
        if(s->type==CLICK&&s->mode&&SendMessageW(item[MODE],CB_GETCURSEL,0,0)!=CLICK_SOURCE_IMAGE&&
           SendMessageW(item[CLICK_IGNORE],BM_GETCHECK,0,0)!=BST_CHECKED&&
           (!delta_value(DELTA_X,&dx)||!delta_value(DELTA_Y,&dy))){
            result_note(L"Informe ΔX e ΔY em pixels inteiros, de -4096 a +4096.",-1);return;
        }
        store_fields();
        bool ok=s->type==GO_TO?valid_goto(&f,sel):
                s->type==LOOP?loop_shape(&f,sel,true)&&
                (SendMessageW(item[LACTION],CB_GETCURSEL,0,0)!=LOOP_CHOICE_OTHER||s->loop_file[0]):
                s->type==IMAGE?image_configuration_valid(s,f.w,f.h):
                s->type==OCR||s->type==WRITE||s->type==PASTE_TEXT?s->text[0]!=0:
                s->type==KEY?s->nk==1:s->type==CHORD?s->nk>=2:
                s->type==CLICK?(click_name(s->mode)?s->vx[0]&&s->vy[0]:s->mode||boxok(s->xy,f.w,f.h)):
                s->type==MOVE||s->type==POSITION?boxok(s->xy,f.w,f.h):
                s->type==PATH?boxok(s->xy,f.w,f.h)&&boxok(s->other,f.w,f.h):true;

        if(!ok){
            result_note(s->type==GO_TO?L"Escolha uma ação do fluxo ou selecione outro arquivo .j5fluxo.":
                        s->type==LOOP?L"Informe nome, 1 a 999 repetições, início/fim válidos e outro fluxo se escolhido. A faixa não pode cruzar outro loop.":
                                  s->type==IMAGE?L"Capture uma imagem e deixe espaço na região de busca para todos os recortes.":
                                  L"Preencha os dados desta ação antes de confirmar.",-1);
            return;
        }
    }
    int verified=commit&&!memcmp(s,&tested_step,offsetof(Step,observation))&&
        !memcmp(s->extra_images,tested_step.extra_images,sizeof(s->extra_images))?tested:0;
    ocr_end();leave_capture(true);keycap=false;
    if(!commit){
        if(edit_from)restore_snapshot(edit_from);
        else if(adding){mode_view(false);remove_step_raw();}
        else *s=original_step;
        undo_free(edit_from);edit_from=NULL;
    }
    if(commit){
        failed_row=-1;
        if(s->type==LOOP)loop_place();else if(adding)include_after_marker();
    }
    if(commit&&return_to_end&&current()&&current()->type==LOOP)select_end(sel);
    return_to_end=false;
    if(commit&&edit_from){
        Undo *u=edit_from;edit_from=NULL;
        if(adding||sel!=u->sel||f.n!=u->n||memcmp(f.s,u->steps,f.n*sizeof(Step)))remember(u);
        else undo_free(u);
    }
    adding=false;clear_test();mode_view(false);list();show_fields();
    if(item[HLIST]&&IsWindowVisible(win))SetFocus(item[HLIST]);
    if(scr)sc_screen_redraw(scr);
    result_note(!commit?L"Alterações descartadas.":verified>0?L"Etapa confirmada. Teste passou.":
                verified<0?L"Etapa confirmada. O último teste não encontrou a referência.":
                           L"Etapa confirmada.",verified);
}
static void edit_list_selection(void){
    int loop=selected_end;
    if(loop>=0&&loop<f.n&&f.s[loop].type==LOOP){
        int last=sel;
        sel=loop;selected_end=-1;
        begin_detail(false);
        if(detail&&edit_from){
            edit_from->sel=last;edit_from->end=loop;return_to_end=true;
        }else{sel=last;selected_end=loop;}
    }else if(current())begin_detail(false);
}
static void menu_action(int id) {
    HMENU m=CreatePopupMenu();if(!m)return;
    if(id==HMOUSE) {
        AppendMenuW(m,MF_STRING,ADDCLICK,L"Clique fixo");
        AppendMenuW(m,MF_STRING,ADDRELCLICK,L"Clique relativo à posição do mouse");
        AppendMenuW(m,MF_STRING,ADDMOVE,L"Mover mouse para localizacao");
        AppendMenuW(m,MF_STRING,ADDPATH,L"Mover mouse de A para B");
        AppendMenuW(m,MF_STRING,ADDSCROLL,L"Rolar para cima ou para baixo");
    }
    if(id==HPHONE){
        AppendMenuW(m,MF_STRING,ADD_BACK_CMD,L"Voltar");
        AppendMenuW(m,MF_STRING,ADD_RECENT_CMD,L"Recentes");
    }
    if(id==HTEXT) {
        AppendMenuW(m,MF_STRING,ADDKEY,L"Pressionar tecla");
        AppendMenuW(m,MF_STRING,ADDCHORD,L"Combinar teclas");
        AppendMenuW(m,MF_STRING,ADDWRITE,L"Inserir texto");
        AppendMenuW(m,MF_STRING,ADDPASTE,L"Colar texto");
    }
    if(id==HIMG) {
        AppendMenuW(m,MF_STRING,ADDIMG,L"Buscar imagem");
        AppendMenuW(m,MF_STRING,ADDOCR,L"Reconhecer texto (OCR)");
    }
    if(id==HWAIT) {
        AppendMenuW(m,MF_STRING,ADDWAIT,L"Inserir delay");
        AppendMenuW(m,MF_STRING|(f.n?0:MF_GRAYED),ADDLOOP,L"Inserir loop");
        AppendMenuW(m,MF_STRING,ADDGOTO,L"Vá para");
    }
    RECT r;GetWindowRect(item[id],&r);
    UINT choice=mt_popup(m,TPM_RETURNCMD|TPM_NONOTIFY,r.left,r.bottom,0,win,NULL);
    DestroyMenu(m);
    if(!choice)return;
    if(!reserve_extra(1))return;
    edit_from=snapshot();if(!edit_from)return;
    switch(choice){
    case ADD_BACK_CMD:case ADD_RECENT_CMD:
        add_here(choice==ADD_BACK_CMD?PHONE_BACK:PHONE_RECENT);
        include_after_marker();remember(edit_from);edit_from=NULL;list();
        SetFocus(item[HLIST]);
        note(L"Ação do celular adicionada. Nenhum comando foi enviado.");
        return;
    case ADDCLICK:add_here(CLICK);break;
    case ADDRELCLICK:
        add_here(CLICK);current()->mode=CLICK_RELATIVE;
        wcscpy(current()->name,L"Clique relativo à posição do mouse");break;
    case ADDMOVE:add_here(MOVE);break;
    case ADDPATH:add_here(PATH);break;
    case ADDSCROLL:add_here(SCROLL);break;
    case ADDKEY:add_here(KEY);break;
    case ADDCHORD:add_here(CHORD);break;
    case ADDWRITE:add_here(WRITE);break;
    case ADDPASTE:add_here(PASTE_TEXT);break;
    case ADDLOOP:if(!f.n){undo_free(edit_from);edit_from=NULL;return;}add_here(LOOP);break;
    case ADDGOTO:add_here(GO_TO);break;
    case ADDWAIT:add_here(DELAY);break;
    case ADDSECOND:add_here(DELAY);if(current()){current()->unit=1;current()->ms=1000;show_fields();}break;
    case ADDMINUTE:add_here(DELAY);if(current()){current()->unit=2;current()->ms=60000;show_fields();}break;
    case ADDIMG:add_here(IMAGE);break;
    case ADDOCR:add_here(OCR);break;
    default:undo_free(edit_from);edit_from=NULL;return;
    }
    begin_detail(true);
}
static void execution_menu(void) {
    HMENU m=CreatePopupMenu();if(!m)return;
    AppendMenuW(m,MF_STRING|(f.n?0:MF_GRAYED),1,L"Executar desde o início");
    int start=selected_start();
    AppendMenuW(m,MF_STRING|(start>=0?0:MF_GRAYED),2,
        selected_end>=0?L"Executar depois do fim do loop":L"Executar da etapa selecionada em diante");
    RECT r;GetWindowRect(item[HPLAY],&r);
    UINT choice=mt_popup(m,TPM_RETURNCMD|TPM_NONOTIFY,r.left,r.bottom,0,win,NULL);
    DestroyMenu(m);
    if(choice==1)run(0);else if(choice==2)run(start);
}
static void new_document(bool blocks){
    if(f.n&&MessageBoxW(win,L"Limpar a lista atual? Os arquivos salvos não serão alterados.",
                         L"Novo",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
    clear_undo();document_id++;paste_next=-1;flow_clear(&f);f.collection=blocks;
    // Do not inherit dimensions from a previously opened file.
    if(frame(false)){f.w=w;f.h=h;}
    flow_file[0]=0;selected_end=failed_row=sel=-1;
    list();show_fields();state();
    note(blocks?L"Use Adicionar bloco para importar um fluxo ou criar uma ligação.":L"Novo fluxo.");
}
static UINT popup_for(int id,HMENU m){
    RECT r;GetWindowRect(item[id],&r);
    UINT choice=mt_popup(m,TPM_RETURNCMD|TPM_NONOTIFY,r.left,r.bottom,0,win,NULL);
    DestroyMenu(m);return choice;
}
#include "flow_integration.inc"
#include "flow_library.inc"

static void document_menu(int id){
    HMENU m=CreatePopupMenu();if(!m)return;
    AppendMenuW(m,MF_STRING,1,id==HOPEN?L"Abrir fluxo":L"Novo fluxo");
    AppendMenuW(m,MF_STRING,2,id==HOPEN?L"Abrir bloco de fluxos":L"Novo bloco de fluxos");
    UINT c=popup_for(id,m);
    if(c){if(id==HOPEN)open_document(c==2);else new_document(c==2);}
}
static void import_flow_menu(int button_id){
    if(!f.collection){
        import_flow_block(button_id==HADD_FLOW?0:1);
        return;
    }
    if(block_end(sel)<0&&block_owner(sel)<0){import_flow_block(1);return;}
    HMENU m=CreatePopupMenu();if(!m)return;
    AppendMenuW(m,MF_STRING,1,L"Inserir dentro do bloco");
    AppendMenuW(m,MF_STRING,2,L"Inserir depois do bloco");
    UINT c=popup_for(button_id,m);
    if(c)import_flow_block((int)c);
}
static void block_menu(void){
    HMENU m=CreatePopupMenu();if(!m)return;
    AppendMenuW(m,MF_STRING,1,L"Inserir fluxo salvo");
    AppendMenuW(m,MF_STRING,4,L"Importar bloco salvo");
    AppendMenuW(m,MF_STRING,2,L"Criar bloco de ligação");
    if(current()&&current()->type==BLOCK){
        AppendMenuW(m,MF_SEPARATOR,0,NULL);
        AppendMenuW(m,MF_STRING,3,current()->dir?L"Recolher bloco":L"Expandir bloco");
    }
    UINT c=popup_for(HBLOCK,m);
    if(c==1)import_flow_menu(HBLOCK);
    if(c==4)import_collection();
    if(c==3&&current()&&current()->type==BLOCK){current()->dir=!current()->dir;list();}
    if(c==2){
        if(!insert_block_transaction(NULL,L"Ligação",insertion_point(),-1,&edit_from)){
            result_note(L"Não há espaço ou a inserção invalida um loop.",-1);return;
        }
        begin_detail(true);
    }
}
static void list_context_menu(int row){
    int i=real_row(row),loop=end_owner(row);
    if(i>=0&&i<f.n){sel=i;selected_end=-1;if(!row_selected(row))list();}
    else if(loop>=0){select_end(loop);if(!row_selected(row))list();}
    HMENU m=CreatePopupMenu();if(!m)return;
    bool multi=selection_count()>1;
    bool header=!multi&&current()&&current()->type==BLOCK;
    if(header){
        AppendMenuW(m,MF_STRING,3,current()->dir?L"Recolher bloco":L"Expandir bloco");
        AppendMenuW(m,MF_STRING,4,L"Renomear bloco");
        AppendMenuW(m,MF_STRING,5,L"Salvar bloco como fluxo");
        AppendMenuW(m,MF_SEPARATOR,0,NULL);
    }
    AppendMenuW(m,MF_STRING|((multi||(current()&&selected_end<0))?0:MF_GRAYED),1,
                multi?L"Copiar seleção	Ctrl+C":header?L"Copiar bloco	Ctrl+C":L"Copiar ação	Ctrl+C");
    AppendMenuW(m,MF_STRING|((has_copy||clip_count)&&f.n+(clip_count?clip_count:1)<=capacity()?0:MF_GRAYED),2,
                clip_count?L"Colar seleção abaixo	Ctrl+V":L"Colar ação abaixo	Ctrl+V");
    POINT p;UINT c=0;
    if(GetCursorPos(&p))c=mt_popup(m,TPM_RETURNCMD|TPM_NONOTIFY,p.x,p.y,0,win,NULL);
    DestroyMenu(m);
    if(c==1||c==2)list_edit_key(c==1?'C':'V',true,true);
    else if(c==3&&header){current()->dir=!current()->dir;list();}
    else if(c==4&&header){begin_detail(false);return;}
    else if(c==5&&header){save_block_as_flow();}
    SetFocus(item[HLIST]);
}

static void home_layout(void) {
    home_build=true;
    label(L"Reproduzir e gravar",12,10,130);
    control(L"STATIC",L"",HDOCNAME,148,10,368,18,SS_LEFT|SS_ENDELLIPSIS|SS_NOPREFIX);
    button(L"Executar",HPLAY,12,30,74);button(L"Gravar",HREC,92,30,74);
    button(L"Parar",HSTOP,172,30,70);button(L"Agenda",HAGENDA,248,30,73);
    button(L"Sócrates ▾",HSOCRATES,327,30,108);
    button(L"Fechar painel",HCLOSE,443,30,77);
    label(L"Adicionar uma ação",12,63,150);
    button(L"Banco de dados ▾",HLIBRARY,164,56,154);
    button(L"Salvar bloco como fluxo",HSAVEBLOCK,349,56,167);
    button(L"Mouse ▾",HMOUSE,12,83,79);
    button(L"Texto/tecla ▾",HTEXT,96,83,105);
    button(L"Esperar ▾",HWAIT,206,83,79);
    button(L"Imagem/OCR ▾",HIMG,290,83,122);
    button(L"Celular ▾",HPHONE,417,83,99);
    HWND t=control(WC_LISTVIEWW,L"",HLIST,12,154,504,292,
           LVS_REPORT|LVS_SHOWSELALWAYS|WS_BORDER|WS_TABSTOP|WS_VSCROLL);
    ListView_SetExtendedListViewStyle(t,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
    ListView_SetBkColor(t,MT_BG);
    ListView_SetTextBkColor(t,MT_BG);
    ListView_SetTextColor(t,MT_INK);
    HWND header=ListView_GetHeader(t);
    if(header)SetWindowSubclass(header,mt_header,12,0);
    const wchar_t *head[]={L"#",L"Acao",L"Valor",L"Nome"};
    int size[]={44,128,166,140};
    for(int i=0;i<4;i++) {
        LVCOLUMNW col={.mask=LVCF_TEXT|LVCF_WIDTH,.cx=size[i],.pszText=(wchar_t *)head[i]};
        SendMessageW(t,LVM_INSERTCOLUMNW,i,(LPARAM)&col);
    }
    button(L"Novo ▾",HNEW,12,116,65);button(L"Abrir ▾",HOPEN,82,116,65);button(L"Salvar",HSAVE,152,116,55);
    button(L"Salvar como",HSAVEAS,212,116,88);
    button(L"Adicionar bloco ▾",HBLOCK,303,116,106);
    button(L"Adicionar fluxo",HADD_FLOW,412,116,104);button(L"Editar",HEDIT,267,455,53);
    button(L"Subir",HUP,325,455,47);button(L"Descer",HDOWN,377,455,58);
    button(L"Excluir",HDEL,440,455,65);
    control(L"BUTTON",L"Reordenar por arraste",HREORDER,85,455,176,22,BS_AUTOCHECKBOX|WS_TABSTOP);
    control(L"STATIC",L"0 acoes",HCOUNT,12,496,70,34,0);
    control(L"STATIC",L"",HINFO,85,496,430,44,SS_LEFT);
    home_build=false;
}
static void layout(void) {
    int image=T(IMAGE),ocr=T(OCR),mouse=T(CLICK)|T(MOVE)|T(PATH)|T(SCROLL)|T(POSITION);
    int search=image|ocr, keys=T(KEY)|T(CHORD), write=T(WRITE), delay=T(DELAY);
    detail_mask=~0;
    button(L"Cancelar",HOME,12,10,102);
    button(L"OK",OKAY,414,10,102);
    control(L"STATIC",L"",FIELDS,12,49,485,22,0);
    control(L"STATIC",L"",INFO,12,495,504,65,SS_LEFT);
    detail_mask=search;
    detail_mask=~0;
    label(L"Nome",12,83,64);edit(NAME,78,79,430,63);
    detail_mask=search;
    button(L"Definir área no celular",REGION,12,153,144);
    button(L"Tela toda",CLEAR,164,153,103);
    control(L"BUTTON",L"✓ Área",TESTSTAMP,336,153,72,25,BS_OWNERDRAW|WS_TABSTOP);
    detail_mask=ocr;
    button(L"Testar",TEST,275,153,56);
    control(L"STATIC",L"",TESTRES,414,157,102,25,SS_LEFT);
    detail_mask=search;
    label(L"Antes de clicar (ms)",164,418,165);edit(CLICKWAIT,332,414,91,8);
    label(L"Espera máxima (ms)",12,199,142);
    detail_mask=search|write|delay|T(PATH)|T(SCROLL);
    edit(WAIT,164,195,86,14);
    detail_mask=search;
    label(L"Escolha na lista ou cole o nome / digite o número do comando.",164,279,350);
    label(L"Se encontrar",12,306,140);
    HWND yes=control(L"COMBOBOX",L"",YES,164,299,344,190,CBS_DROPDOWN|WS_VSCROLL|WS_TABSTOP);
    SendMessageW(yes,CB_LIMITTEXT,140,0);
    label(L"Observações (só para consulta)",164,453,310);
    SendMessageW(control(L"EDIT",L"",OBSERVATION,12,473,504,54,
                ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|WS_VSCROLL|WS_TABSTOP),
                EM_SETLIMITTEXT,OBS_CAP-1,0);
    label(L"Se não encontrar",12,341,145);
    HWND no=control(L"COMBOBOX",L"",NO,164,334,344,190,CBS_DROPDOWN|WS_VSCROLL|WS_TABSTOP);
    SendMessageW(no,CB_LIMITTEXT,140,0);
    detail_mask=image;
    for(int i=0;i<3;i++){
        const int y=110+26*i;
        wchar_t crop[32],test[24];
        swprintf(crop,32,L"Recortar IMG %d",i+1);
        swprintf(test,24,L"Testar %d",i+1);
        button(crop,crop_ids[i],12,y,139);
        button(test,IMGTEST1+i,157,y,65);
        control(L"STATIC",L"",IMGRES1+i,229,y+4,97,22,SS_LEFT);
    }
    label(L"Tolerância",275,199,82);edit(TOL,369,195,60,4);
    label(L"Ação ao encontrar",12,235,140);
    HWND c=combo(ACT,164,229,147);opt(c,L"Nenhuma ação");opt(c,L"Clicar");opt(c,L"Mover mouse");
    c=combo(ALIGN,322,229,186);opt(c,L"Centralizado");opt(c,L"Canto sup. esquerdo");
    detail_mask=ocr;
    label(L"Ação ao encontrar",12,235,140);
    HWND o=combo(OCRACT,164,229,187);opt(o,L"Nenhuma ação");opt(o,L"Clicar no texto");opt(o,L"Mover mouse");
    detail_mask=image|T(CLICK)|T(CURCLICK);
    control(L"STATIC",L"Deslocamento do clique",CLICK_JITTER_LABEL,12,375,164,20,SS_LEFT);
    HWND ji=combo(JITTER,180,368,173);opt(ji,L"Exato");
    for(int radius=2;radius<=JITTER_MAX;radius++){
        wchar_t val[40];swprintf(val,40,L"Sortear até %d pixels",radius);opt(ji,val);
    }
    detail_mask=T(CLICK);
    control(L"STATIC",L"Nome da posição",CLICK_POSITION_LABEL,12,270,140,20,SS_LEFT);
    HWND vp=control(L"COMBOBOX",L"",VARPOS,164,264,344,167,CBS_DROPDOWN|WS_VSCROLL|WS_TABSTOP);
    SendMessageW(vp,CB_LIMITTEXT,23,0);
    edit(VARX,164,266,147,23);edit(VARY,322,266,186,23);
    detail_mask=ocr|write|T(PASTE_TEXT);
    label(L"Texto",12,119,64);edit(OCRTEXT,78,115,430,159);
    detail_mask=T(PASTE_TEXT);
    label(L"Cole o texto inteiro no campo que estiver ativo no celular.",12,155,500);
    detail_mask=write;
    label(L"Intervalo por letra (ms)",12,199,152);
    detail_mask=delay;
    label(L"Quantidade",12,199,144);
    HWND un=combo(UNIT,260,193,160);
    opt(un,L"Milissegundos");opt(un,L"Segundos");opt(un,L"Minutos");
    button(L"↑",DPLUS,425,193,38);button(L"↓",DMINUS,469,193,38);
    detail_mask=keys;
    button(L"Capturar novamente",KEYCAP,12,109,160);
    detail_mask=keys|mouse;
    control(L"STATIC",L"",EXTRA,12,395,485,27,0);
    detail_mask=mouse;
    control(L"STATIC",L"Mova o mouse na tela do celular. Pressione Espaço para capturar.",LIVE,12,336,501,24,0);
    detail_mask=T(CLICK);
    c=combo(MODE,12,109,253);opt(c,L"Posição do mouse");opt(c,L"Posição pelo nome");opt(c,L"Última imagem");
    control(L"BUTTON",L"Ignorar coordenadas",CLICK_IGNORE,274,110,205,24,BS_AUTOCHECKBOX|WS_TABSTOP);
    button(L"Capturar ponto",PICK_POINT,12,110,149);
    control(L"STATIC",L"ΔX (px)",DELTA_X_LABEL,12,162,68,18,0);
    edit(DELTA_X,82,157,76,6);
    control(L"STATIC",L"ΔY (px)",DELTA_Y_LABEL,176,162,68,18,0);
    edit(DELTA_Y,248,157,76,6);
    control(L"STATIC",L"X: + direita / − esquerda. Y: + baixo / − cima.",DELTA_HINT,12,195,483,36,0);
    detail_mask=T(MOVE)|T(PATH)|T(SCROLL);
    button(L"Capturar local A",PICK_A,12,110,143);
    detail_mask=T(PATH);
    button(L"Capturar local B",PICK_B,163,110,143);
    button(L"Pressionar A",PRESS_A,12,145,143);
    button(L"Pressionar B",PRESS_B,163,145,143);
    label(L"Pressionar A e B marca o arrasto; Capturar A e B apenas move.",12,245,498);
    label(L"No vídeo: Espaço marca o local. Para Pressionar, também pode clicar.",12,270,498);
    label(L"Duração (ms)",12,199,140);
    detail_mask=T(SCROLL);
    HWND direction=combo(DIR,163,150,125);opt(direction,L"Cima");opt(direction,L"Baixo");
    label(L"Quantidade de passos",12,199,148);

    detail_mask=T(LOOP);
    label(L"Total de repetições",12,121,145);edit(LCOUNT,164,117,87,3);
    label(L"Começar na etapa",12,160,145);combo(LFIRST,164,153,344);
    label(L"Terminar na etapa",12,196,145);combo(LLAST,164,189,344);
    label(L"Quando acabar",12,232,145);
    HWND lc=combo(LACTION,164,225,344);opt(lc,L"Parar fluxo");opt(lc,L"Ir para outro fluxo salvo");
    opt(lc,L"Ir para a próxima ação");
    button(L"Escolher outro fluxo…",LOPEN,12,268,150);
    control(L"STATIC",L"",LFILE,171,274,337,38,SS_LEFT);
    control(L"STATIC",L"A etapa de loop fica logo antes do início escolhido. O total inclui a primeira passagem.",
            0,12,330,496,50,SS_LEFT);

    detail_mask=T(GO_TO);
    label(L"Destino",12,128,145);combo(GDEST,164,120,344);
    button(L"Escolher outro fluxo…",GOPEN,12,161,150);
    control(L"STATIC",L"",GFILE,171,166,337,38,SS_LEFT);
    label(L"Escolha uma ação pelo nome ou selecione outro fluxo já salvo.",12,224,496);
    home_layout();list();show_fields();state();mode_view(false);
}
static void paint(HWND hwin) {
    PAINTSTRUCT p;HDC dc=BeginPaint(hwin,&p);
    RECT client;GetClientRect(hwin,&client);mt_frame(dc,&client,MT_EDGE);
    Step *s=current();
    if(detail&&s&&s->type==IMAGE)for(int i=0;i<3;i++){
        int x=IMG_PREVIEW_X+i*(IMG_PREVIEW_W+IMG_PREVIEW_GAP),y=IMG_PREVIEW_Y;
        RECT label={x,y,x+IMG_PREVIEW_W,y+15};
        RECT tile={x,y+15,x+IMG_PREVIEW_W,y+IMG_PREVIEW_H};
        wchar_t caption[16];swprintf(caption,16,L"Imagem %d",i+1);
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,MT_INK);
        HGDIOBJ old_font=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
        DrawTextW(dc,caption,-1,&label,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        mt_frame(dc,&tile,MT_EDGE);
        Box tpl=image_template(s,i);
        const uint32_t *rgb=image_pixels(s,i);
        InflateRect(&tile,-1,-1);
        if(tpl.w>0&&tpl.h>0&&rgb){
            BITMAPINFO t={.bmiHeader={.biSize=sizeof(BITMAPINFOHEADER),
                .biWidth=tpl.w,.biHeight=-tpl.h,.biPlanes=1,.biBitCount=32,.biCompression=BI_RGB}};
            int maxw=tile.right-tile.left,maxh=tile.bottom-tile.top;
            int iw=mx(1,mn(maxw,maxh*tpl.w/tpl.h)),ih=mx(1,mn(maxh,maxw*tpl.h/tpl.w));
            StretchDIBits(dc,tile.left+(maxw-iw)/2,tile.top+(maxh-ih)/2,iw,ih,
                0,0,tpl.w,tpl.h,rgb,&t,DIB_RGB_COLORS,SRCCOPY);
        }else{
            SetTextColor(dc,MT_DIM);
            DrawTextW(dc,L"—",-1,&tile,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        }
        if(old_font)SelectObject(dc,old_font);
    }
    EndPaint(hwin,&p);
}
static LRESULT CALLBACK procedure(HWND hwin,UINT msg,WPARAM wp,LPARAM lp) {
    if(detail_enter_message(hwin,msg,wp,lp))return 0;
    switch(msg) {
    case WM_SIZE:
        if(hwin==win&&wp!=SIZE_MINIMIZED)panel_size_children(HIWORD(lp));
        break;
    case WM_PAINT: paint(hwin);return 0;
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *m=(MEASUREITEMSTRUCT *)lp;
        if(m&&m->CtlType==ODT_MENU&&m->itemData){
            const MatrixMenuItem *p=(const MatrixMenuItem *)m->itemData;
            HDC dc=GetDC(hwin);SIZE size={0};
            if(dc){
                HGDIOBJ old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
                GetTextExtentPoint32W(dc,p->title,(int)wcslen(p->title),&size);
                SelectObject(dc,old);ReleaseDC(hwin,dc);
            }
            m->itemWidth=(UINT)mx(120,size.cx+54);
            m->itemHeight=p->separator?8:(UINT)mx(23,size.cy+8);
            return TRUE;
        }
        break;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *ds=(const DRAWITEMSTRUCT *)lp;
        if(ds&&ds->CtlID==TESTSTAMP){
            RECT r=ds->rcItem;
            COLORREF green=stamp_on||ds->itemState&ODS_SELECTED?RGB(0,81,42):RGB(11,115,63);
            HBRUSH ink=CreateSolidBrush(green);
            if(ink){FillRect(ds->hDC,&r,ink);DeleteObject(ink);}
            SetBkMode(ds->hDC,TRANSPARENT);SetTextColor(ds->hDC,RGB(255,255,255));
            DrawTextW(ds->hDC,L"✓ Área",-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
            if(ds->itemState&ODS_FOCUS){InflateRect(&r,-3,-3);DrawFocusRect(ds->hDC,&r);}
            return TRUE;
        }
        if(ds&&ds->CtlType==ODT_MENU&&ds->itemData){mt_draw_menu(ds);return TRUE;}
        if(ds&&ds->CtlType==ODT_BUTTON&&ds->hwndItem){
            mt_button(ds->hDC,ds->hwndItem,ds->rcItem,
                      (ds->itemState&ODS_SELECTED)!=0,(ds->itemState&ODS_DISABLED)!=0,
                      (ds->itemState&ODS_FOCUS)!=0,false);
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN: {
        HWND control_hwnd=(HWND)lp;
        int id=GetDlgCtrlID(control_hwnd);
        bool image_badge=id>=IMGRES1&&id<=IMGRES3;
        int color=image_badge?image_test_color[id-IMGRES1]:control_hwnd==item[TESTRES]?test_color:
                  (control_hwnd==item[INFO]||control_hwnd==item[HINFO])?message_color:0;
        SetTextColor((HDC)wp,color<0?MT_ERROR:IsWindowEnabled(control_hwnd)?MT_INK:MT_DIM);
        SetBkColor((HDC)wp,MT_BG);
        return (LRESULT)GetStockObject(BLACK_BRUSH);
    }
    case WM_NOTIFY: {
        NMHDR *n=(NMHDR *)lp;
        if(n->idFrom==HLIST&&n->code==NM_CUSTOMDRAW)return draw_flow_list((NMLVCUSTOMDRAW *)lp);
        if(n->idFrom==HLIST&&n->code==NM_RCLICK&&!busy&&!recording&&!detail){
            list_context_menu(((NMITEMACTIVATE *)lp)->iItem);return TRUE;
        }
        if(n->idFrom==HLIST&&n->code==LVN_ITEMCHANGING&&!sync_list){
            NMLISTVIEW *change=(NMLISTVIEW *)lp;
            if((change->uChanged&LVIF_STATE)&&
                ((change->uOldState^change->uNewState)&(LVIS_SELECTED|LVIS_FOCUSED))&&
                busy)return TRUE;
        }
        if(n->idFrom==HLIST&&n->code==LVN_BEGINDRAG&&!busy&&!recording&&!detail&&
           SendMessageW(item[HREORDER],BM_GETCHECK,0,0)==BST_CHECKED){
            int row=real_row(((NMLISTVIEW *)lp)->iItem);
            if(row>=0&&selection_count()<2){
                drag_from=row;drag_target=drag_block_target=-1;SetCapture(win);
                if(GetCapture()!=win||!SetTimer(win,DRAG_TICK,100,NULL))cancel_drag();
                else note(block_end(row)>=0?
                    L"Arraste para a metade de cima ou de baixo de outro bloco do mesmo nível. Esc cancela.":
                    L"Arraste até a linha azul entre duas ações e solte. Esc cancela.");
            }
            return 0;
        }
        if(n->idFrom==HLIST&&n->code==LVN_KEYDOWN&&!busy&&!recording&&!detail&&GetFocus()==item[HLIST]){
            WORD key=((NMLVKEYDOWN *)lp)->wVKey;
            bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
            if(list_edit_key(key,ctrl,true))return 0;
        }
        if(n->idFrom==HLIST&&!sync_list&&!busy&&!recording) {
            if(n->code==LVN_ITEMCHANGED&&(((NMLISTVIEW *)lp)->uChanged&LVIF_STATE)){
                list_selection_changed();
            }else if(n->code==NM_CLICK&&((NMITEMACTIVATE *)lp)->iItem<0&&selection_count()==0){
                list_selection_changed();
            } else if(n->code==NM_DBLCLK&&selection_count()<2) {
                int v=((NMITEMACTIVATE *)lp)->iItem;
                int clicked=real_row(v),loop=end_owner(v);
                if(loop>=0){select_end(loop);edit_list_selection();}
                else if(clicked>=0&&clicked<f.n){
                    sel=clicked;selected_end=-1;
                    if(f.s[clicked].type==BLOCK){f.s[clicked].dir=!f.s[clicked].dir;list();}
                    else begin_detail(false);
                }
            }
        }
        break;
    }
    case WM_MOUSEMOVE:case WM_TIMER:
        if(drag_from>=0&&(msg==WM_MOUSEMOVE||wp==DRAG_TICK)){
            POINT p;if(GetCursorPos(&p)){
                int gap=drag_gap(p,msg==WM_TIMER);
                if(gap!=drag_target||msg==WM_TIMER){
                    drag_target=gap;InvalidateRect(item[HLIST],NULL,FALSE);
                }
            }
            return 0;
        }
        break;
    case WM_RBUTTONUP:
        if(image_preview_menu(GET_X_LPARAM(lp),GET_Y_LPARAM(lp)))return 0;
        break;
    case WM_LBUTTONUP:
        if(drag_from>=0){
            POINT p;int a=drag_from,b=-1;bool block=block_end(a)>=0;
            int v=GetCursorPos(&p)?drag_gap(p,false):-1;
            if(v>=0)b=block?drag_block_target:drop_destination(a,v);
            bool after=drag_block_after;
            cancel_drag();
            if(a==b||b<0)note(L"Posição mantida.");
            else if(block){if(reorder_block(a,b,after))note(L"Bloco inteiro reposicionado.");}
            else if(reorder_rows(a,b))note(L"Ação reposicionada.");
            return 0;
        }
        if(image_preview_menu(GET_X_LPARAM(lp),GET_Y_LPARAM(lp)))return 0;
        break;
    case WM_CAPTURECHANGED:
        if(drag_from>=0)cancel_drag();
        break;
    case WM_COMMAND: {
        int id=LOWORD(wp);
        if(id==STOP||id==HSTOP){sc_flow_stop();return 0;}
        if(id==PCLOSE||id==HCLOSE){sc_flow_close();return 0;}
        if(id==HSOCRATES&&!keycap){agent_menu();return 0;}
        if(id==HAGENDA&&!detail&&!keycap&&!selecting){agenda_open();return 0;}
        if(busy||recording||keycap)return 0;
        switch(id) {
        case KEYCAP:
            if(current()&&(current()->type==KEY||current()->type==CHORD)) {
                SetFocus(win);keycap=true;kwait=true;kcount=0;
                note(L"Pressione e solte a tecla ou combinação. Esc cancela.");
            }
            break;
        case MODE:case CLICK_IGNORE:
            if(HIWORD(wp)==(id==MODE?CBN_SELCHANGE:BN_CLICKED)){
                if(detail)mode_view(true);
                if(scr)sc_screen_redraw(scr);
            }
            break;
        case ACT:case OCRACT:case ALIGN:
            if(HIWORD(wp)==CBN_SELCHANGE){
                ocr_end();clear_test();
                if(id!=ALIGN)EnableWindow(item[CLICKWAIT],SendMessageW(item[id],CB_GETCURSEL,0,0)==1);
            }
            break;
        case OCRTEXT:case TOL:case WAIT:case CLICKWAIT:case VARX:case VARY:
            if(HIWORD(wp)==EN_CHANGE){ocr_end();clear_test();}
            break;
        case JITTER:case YES:case NO:case VARPOS:
            if(HIWORD(wp)==CBN_SELCHANGE||HIWORD(wp)==CBN_EDITCHANGE){ocr_end();clear_test();}
            break;
        case TESTSTAMP:
            if(HIWORD(wp)==BN_CLICKED)toggle_test_stamp();
            break;
        case PICK_A:case PICK_B:case PRESS_A:case PRESS_B:select_pixels(id);break;
        case HOME:finish_detail(false);break;
        case OKAY:finish_detail(true);break;
        case HWAIT:menu_action(id);break;
        case LOPEN:case GOPEN:loop_choose_file();break;
        case UNIT:
            if(HIWORD(wp)==CBN_SELCHANGE)delay_unit_changed();
            break;
        case DPLUS:case DMINUS: {
            if(!current()||current()->type!=DELAY)break;
            int u=mx(0,(int)SendMessageW(item[UNIT],CB_GETCURSEL,0,0));
            int ms=delay_ms(u,current()->ms)+(id==DPLUS?units[u]:-units[u]);
            put_delay_time(u,mx(0,mn(900000,ms)));break;
        }
        case HPLAY:execution_menu();break;
        case HREC:
            store_fields();
            if(!reserve_extra(1))break;
            if(capture()){
                record_from=snapshot();if(!record_from)break;
                recording=true;last_record=0;cursor_x=cursor_y=-1;state();
                note(L"Gravando apenas local e intervalo. Mova e pressione Espaco.");
                SDL_RaiseWindow(scr->window);
            }
            break;
        case HMOUSE:case HTEXT:case HIMG:case HPHONE:menu_action(id);break;
        case HOPEN:document_menu(HOPEN);break;
        case HBLOCK:block_menu();break;
        case HSAVEBLOCK:save_block_as_flow();break;
        case HADD_FLOW:import_flow_menu(HADD_FLOW);break;
        case HLIBRARY:if(!detail&&!selecting)library_menu();break;
        case HSAVE:disk(true,false);break;
        case SAVEAS:case HSAVEAS:disk(true,true);break;
        case HEDIT:edit_list_selection();break;
        case HUP:if(selected_end<0)reorder(-1);break;
        case HDOWN:if(selected_end<0)reorder(1);break;
        case HDEL:delete_current_selection();break;
        case HNEW:document_menu(HNEW);break;
        case ADDIMG:add(IMAGE);break;
        case ADDWAIT:add(DELAY);break;
        case ADDCLICK:add(CLICK);break;
        case UP:reorder(-1);break;
        case DOWN:reorder(1);break;
        case DEL:remove_step();break;
        case CAP:if(capture())note(L"Imagem atualizada.");break;
        case CROP:case CROP2:case CROP3:
            ocr_end();clear_active_test();select_pixels(id);break;
        case REGION:ocr_end();clear_test();select_pixels(id);break;
        case PICK_POINT:select_pixels(id);break;
        case CLEAR:if(current()){ocr_end();clear_test();current()->roi=(Box){0};note(L"Busca em toda a imagem do celular.");refresh();}break;
        case IMGTEST1:case IMGTEST2:case IMGTEST3:try_image(id-IMGTEST1,true);break;
        case TEST:try_image(-1,true);break;
        case OPEN:disk(false,false);break;
        case SAVE:disk(true,false);break;
        }
        return 0;
    }
    case WM_CLOSE: sc_flow_close();return 0;
    }
    return DefWindowProcW(hwin,msg,wp,lp);
}
static bool open_ui(HWND parent,bool visible) {
    HINSTANCE inst=GetModuleHandleW(NULL);
    INITCOMMONCONTROLSEX cc={sizeof(cc),ICC_LISTVIEW_CLASSES};
    if(!InitCommonControlsEx(&cc))return false;
    static bool registered;
    if(!registered) {
        WNDCLASSW c={.lpfnWndProc=procedure,.hInstance=inst,.lpszClassName=L"ScrcpyJ5FlowNative",
                    .hCursor=LoadCursorW(NULL,(LPCWSTR)IDC_ARROW),.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH)};
        registered=RegisterClassW(&c)!=0;
    }
    if(!registered||!parent)return false;
    // This control is born as a child: it cannot become a floating editor.
    win=CreateWindowExW(WS_EX_CONTROLPARENT,L"ScrcpyJ5FlowNative",L"Editor de fluxo",
        WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,EW,EH,
        parent,NULL,inst,NULL);
    if(!win)return false;
    layout();
    note(L"Adicione Buscar imagem, OCR, Delay ou Clique. Um fluxo por vez.");
    if(visible){ShowWindow(win,SW_SHOWNOACTIVATE);UpdateWindow(win);}
    return true;
}
static bool dock_geometry(RECT work,int cw,int ch,RECT *whole) {
    int ww=work.right-work.left,wh=work.bottom-work.top;
    if(ww<EW+240||wh<EH+45||cw<1||ch<1)return false;
    int h=wh-12;
    int w=mn(ww-16,(h-38)*cw/ch+EW+88);
    int x=work.left+(ww-w)/2,y=work.top+6;
    *whole=(RECT){x,y,x+w,y+h};
    return true;
}
int sc_flow_panel_width(struct sc_screen *s) {
    return win&&s==scr&&mirror?EW+pane_gap:0;
}
void sc_flow_panel_layout(struct sc_screen *s) {
    if(!sc_flow_panel_width(s))return;
    RECT c,old;
    if(!GetClientRect(mirror,&c)||!GetWindowRect(win,&old))return;
    POINT p={old.left,old.top};ScreenToClient(mirror,&p);
    int height=c.bottom-c.top;
    if(height<1)return;
    if(p.x||p.y||old.right-old.left!=EW||old.bottom-old.top!=height)
        SetWindowPos(win,NULL,0,0,EW,height,SWP_NOZORDER|SWP_NOACTIVATE);
}
static HWND sdl_hwnd(SDL_Window *window) {
    SDL_SysWMinfo wm;SDL_VERSION(&wm.version);
    if(!SDL_GetWindowWMInfo(window,&wm)||wm.subsystem!=SDL_SYSWM_WINDOWS)return NULL;
    return wm.info.win.window;
}
void sc_flow_open(struct sc_screen *s) {
    if(win){sc_flow_close();return;}
    if(!s||!s->has_frame)return;
    HWND m=sdl_hwnd(s->window);
    if(!m)return;
    MONITORINFO mi={.cbSize=sizeof(mi)};
    RECT whole;
    if(!GetMonitorInfoW(MonitorFromWindow(m,MONITOR_DEFAULTTONEAREST),&mi)||
       !dock_geometry(s->fullscreen?mi.rcMonitor:mi.rcWork,s->content_size.width,s->content_size.height,&whole)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION,"Editor de fluxo",
             "A area util desta tela e pequena para abrir o editor lado a lado.",s->window);
        return;
    }
    scr=s;mirror=m;
    phone_repositioned=false;
    saved_phone=(WINDOWPLACEMENT){.length=sizeof(saved_phone)};
    phone_saved=GetWindowPlacement(m,&saved_phone)!=0;
    saved_style=GetWindowLongPtrW(m,GWL_STYLE);
    SDL_GetWindowMinimumSize(s->window,&old_minw,&old_minh);
    if(!open_ui(m,false)) {
        scr=NULL;mirror=NULL;phone_saved=false;
        return;
    }
    SetWindowLongPtrW(m,GWL_STYLE,saved_style|WS_CLIPCHILDREN);
    if(!s->fullscreen&&!IsZoomed(m)&&!(SDL_GetWindowFlags(s->window)&SDL_WINDOW_MAXIMIZED)){
        SDL_SetWindowMinimumSize(s->window,EW+210,EH);
        phone_repositioned=true;
        SetWindowPos(m,NULL,whole.left,whole.top,whole.right-whole.left,whole.bottom-whole.top,
                     SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    }
    sc_flow_panel_layout(s);ShowWindow(win,SW_SHOWNOACTIVATE);sc_screen_redraw(s);
    capture();state();agent_panel_open();
}
void sc_flow_close(void) {
    if(!win)return;
    cancel_drag();sc_flow_stop();if(detail)finish_detail(false);leave_capture(true);
    agenda_ui_close();
    memset(touch_bubbles,0,sizeof(touch_bubbles));touch_bubble_next=0;
    detail_enter_down=false;detail_enter_char=NULL;
    diag_maintain(true);
    agent_panel_close();
    HWND old=win;win=NULL;DestroyWindow(old);memset(item,0,sizeof(item));
    tool=0;selecting=false;started_drag=false;
    if(scr&&mirror&&IsWindow(mirror)) {
        SetWindowLongPtrW(mirror,GWL_STYLE,saved_style);
        SDL_SetWindowMinimumSize(scr->window,old_minw,old_minh);
        if(phone_saved&&phone_repositioned&&!scr->fullscreen&&!IsZoomed(mirror))
            SetWindowPlacement(mirror,&saved_phone);
        sc_screen_redraw(scr);
    }
    phone_saved=phone_repositioned=false;mirror=NULL;scr=NULL;
}
void sc_flow_messages(void) {
    if(!win)return;
    sc_screen_matrix_tick(scr);
    touch_bubble_service();
    diag_maintain(false);
    agent_service(GetTickCount64());
    agent_publish(L"status",true);
    if(selecting&&point_tool(tool)&&GetForegroundWindow()==mirror){
        bool down=(GetAsyncKeyState(VK_SPACE)&0x8000)!=0;
        bool just_pressed=down&&!point_space_down;
        point_space_down=down;
        if(just_pressed)confirm_point();
    }
    if(drag_from>=0&&(GetAsyncKeyState(VK_ESCAPE)&0x8000)){cancel_drag();note(L"Movimento cancelado.");}
    if(keycap)keyboard_poll();
    bool focused=GetForegroundWindow()==mirror&&(GetFocus()==win||IsChild(win,GetFocus()));
    bool combo_save=focused&&!detail&&!busy&&!recording&&!keycap&&!selecting&&
        (GetAsyncKeyState(VK_CONTROL)&0x8000)&&(GetAsyncKeyState('S')&0x8000);
    if(combo_save&&!save_key){save_key=true;disk(true,false);}
    if(!combo_save)save_key=false;
    MSG m;
    // SDL pumps the same Win32 thread; here explicitly dispatch editor input while idle.
    while(win&&PeekMessageW(&m,win,0,0,PM_REMOVE)) {
        if(m.message==WM_KEYDOWN&&m.wParam==VK_ESCAPE&&stamp_on){clear_stamp_overlay();continue;}
        TranslateMessage(&m);DispatchMessageW(&m);
    }
    agenda_ui_pump();
}
static void record_stop(void) {
    recording=false;
    if(record_from){if(f.n>record_from->n)remember(record_from);else undo_free(record_from);record_from=NULL;}
    if(scr&&scr->window)SDL_SetWindowTitle(scr->window,"scrcpy Matrix - Celular");
    state();note(L"Gravacao parada: somente localizacoes e delays.");
}
static void record_position(void) {
    if(!recording||cursor_x<0||cursor_y<0)return;
    int x=cursor_x,y=cursor_y;
    uint64_t now=GetTickCount64();
    int dt=last_record?(int)mn(900000,now-last_record):0;
    if(!reserve_extra(dt>=50?2:1)){record_stop();return;}
    if(dt>=50){add(DELAY);f.s[sel].ms=dt;show_fields();}
    add(POSITION);f.s[sel].xy=(Box){x,y,1,1};last_record=now;
    list();show_fields();wchar_t msg[110];
    swprintf(msg,110,L"Localização gravada: X=%d, Y=%d. Nenhum toque enviado.",x,y);result_note(msg,1);
}
void sc_flow_record_mouse(struct sc_screen *s,const SDL_MouseButtonEvent *event) {
    (void)s;(void)event;
}
static void keyboard_poll(void) {
    Step *s=current();
    if(!s||(!offline_test&&GetForegroundWindow()!=mirror)||
       (GetAsyncKeyState(VK_ESCAPE)&0x8000)) {
        keycap=false;note(L"Captura de teclas cancelada.");return;
    }
    int down=0;
    for(int k=VK_BACK;k<=VK_OEM_102;k++)if(android_vk(k)&&(GetAsyncKeyState(k)&0x8000)) {
        down++;
        if(!kwait&&kcount<8) {
            bool exists=false;for(int i=0;i<kcount;i++)if(ktemp[i]==k)exists=true;
            if(!exists)ktemp[kcount++]=k;
        }
    }
    if(kwait){if(!down)kwait=false;return;}
    if(s->type==KEY&&kcount>0)down=0;
    if(!down&&kcount){
        if(s->type==CHORD&&kcount<2){kcount=0;note(L"Segure pelo menos duas teclas juntas.");return;}
        s->nk=s->type==KEY?1:kcount;
        memcpy(s->keys,ktemp,s->nk*sizeof(int));
        keycap=false;list();show_fields();note(L"Teclas capturadas sem enviar ao celular.");
    }
}
static bool flow_loop_test(void) {
    bool ok=false;
    wchar_t dir[MAX_PATH],temp[MAX_PATH]={0},path[MAX_PATH+8]={0};
    Flow *loaded=calloc(1,sizeof(*loaded));
    if(!loaded)goto cleanup;
    DWORD plen=GetTempPathW(MAX_PATH,dir);
    if(!plen||plen>=MAX_PATH||!GetTempFileNameW(dir,L"j5l",0,temp))goto cleanup;
    if(swprintf(path,MAX_PATH+8,L"%ls.j5fluxo",temp)<0||
       !MoveFileExW(temp,path,MOVEFILE_WRITE_THROUGH))goto cleanup;
    temp[0]=0;
    flow_clear(&f);
    if(!flow_reserve(&f,4))goto cleanup;
    f.w=f.h=32;f.n=1;f.s[0]=(Step){.type=DELAY,.ms=7};
    /* Real legacy fixture: v5 step does not contain any v6 fields. */
    FILE *file=_wfopen(path,L"wb");
    if(!file)goto cleanup;
    bool written=fwrite(lastmagic,sizeof(lastmagic),1,file)==1&&
                 fwrite(&f,3*sizeof(int),1,file)==1&&
                 fwrite(f.s,offsetof(Step,jitter),1,file)==1;
    if(fclose(file)||!written)goto cleanup;
    if(!read_flow(path,loaded)||loaded->s[0].ms!=7||loaded->s[0].jitter||
       loaded->s[0].loop_first)goto cleanup;

    f.n=3;
    f.s[0]=(Step){.type=DELAY,.ms=10,.yes=2,.name=L"Início"};
    f.s[1]=(Step){.type=DELAY,.ms=2000,.name=L"Fim"};
    f.s[2]=(Step){.type=LOOP,.loop_count=2,.loop_first=1,.loop_last=2,.name=L"Repetir"};
    sel=2;
    if(!loop_shape(&f,sel,true))goto cleanup;
    loop_place();
    if(!valid(&f)||sel!=0||f.s[0].loop_first!=2||f.s[0].loop_last!=3||
       f.s[1].yes!=3)goto cleanup;

    AVFrame af={.width=32,.height=32};
    struct sc_screen mock={.frame=&af};
    scr=&mock;srcw=srch=32;
    loop_reset();pc=steps=substep=0;busy=dry=true;due=0;
    sc_flow_tick();
    if(pc!=1||loop_pass!=1)goto cleanup;
    sc_flow_tick();due=0;sc_flow_tick();
    if(!loop_finished||!busy||pc!=2||steps!=3)goto cleanup;
    sc_flow_tick();
    if(!loop_finished||!busy||loop_pass!=1)goto cleanup; /* End of iteration waits. */
    due=0;sc_flow_tick();
    if(loop_finished||pc!=1||loop_pass!=2)goto cleanup;
    sc_flow_tick();due=0;sc_flow_tick();due=0;sc_flow_tick();
    if(busy||loop_at!=-1||steps!=5)goto cleanup;

    /* An explicit result destination may leave the repeated range. */
    f.n=4;f.s[3]=(Step){.type=DELAY,.ms=7};
    loop_at=0;loop_pass=1;pc=1;branch(4);
    if(pc!=3||loop_at!=-1||loop_pass||loop_finished)goto cleanup;
    f.n=3;
    wcscpy(f.s[0].loop_file,path);
    loop_reset();pc=steps=substep=0;busy=dry=true;due=0;
    sc_flow_tick();sc_flow_tick();due=0;sc_flow_tick();due=0;sc_flow_tick();
    sc_flow_tick();due=0;sc_flow_tick();due=0;sc_flow_tick();
    if(!busy||!loop_source||f.n!=1||f.s[0].ms!=7||pc!=0||loop_hops!=1||steps!=5)goto cleanup;
    sc_flow_tick();due=0;sc_flow_tick();
    if(busy||loop_source||f.n!=3||f.s[0].type!=LOOP||sel!=0)goto cleanup;


    /* Continue only after the final repeat and keep the current flow open. */
    f.s[0].loop_file[0]=0;f.s[0].mode=LOOP_MODE_NEXT;
    f.n=4;f.s[3]=(Step){.type=DELAY,.ms=1234,.name=L"Depois do loop"};
    if(!valid(&f))goto cleanup;
    loop_reset();pc=steps=substep=0;busy=dry=true;due=0;
    sc_flow_tick();sc_flow_tick();due=0;sc_flow_tick();due=0;sc_flow_tick();
    sc_flow_tick();due=0;sc_flow_tick();
    if(!busy||!loop_finished||pc!=2||steps!=5)goto cleanup;
    due=0;sc_flow_tick();
    if(!busy||loop_finished||loop_at!=-1||loop_pass||loop_source||pc!=3||steps!=5)goto cleanup;
    sc_flow_tick();
    if(!busy||pc!=4||steps!=6||active_row!=3)goto cleanup;
    due=0;sc_flow_tick();
    if(busy)goto cleanup;

    f.s[0].loop_count=1000;
    if(valid(&f))goto cleanup;

    f.n=3;
    f.s[0]=(Step){.type=GO_TO,.yes=1,.name=L"Vá para"};
    f.s[1]=(Step){.type=DELAY,.ms=9000,.name=L"Pulada"};
    f.s[2]=(Step){.type=DELAY,.ms=180,.name=L"Destino"};
    if(valid(&f))goto cleanup;
    f.s[0].yes=3;
    if(!valid(&f))goto cleanup;
    loop_reset();pc=steps=substep=0;busy=dry=true;due=0;
    sc_flow_tick();
    if(!busy||pc!=2||steps!=1)goto cleanup;
    sc_flow_tick();
    if(!busy||pc!=3||steps!=2)goto cleanup;
    due=0;sc_flow_tick();
    if(busy)goto cleanup;

    f.s[0].yes=0;wcscpy(f.s[0].loop_file,path);
    if(!valid(&f))goto cleanup;
    loop_reset();pc=steps=substep=0;busy=dry=true;due=0;
    sc_flow_tick();
    if(!busy||pc!=0||steps!=1||!loop_source||f.n!=1||f.s[0].ms!=7)goto cleanup;
    sc_flow_tick();due=0;sc_flow_tick();
    if(busy||loop_source||f.n!=3||f.s[0].type!=GO_TO||sel!=0)goto cleanup;

    f.s[1]=f.s[0];f.s[0]=(Step){.type=LOOP,.loop_count=8,
        .loop_first=2,.loop_last=2,.name=L"Loop com saída explícita"};
    if(!valid(&f))goto cleanup;
    loop_reset();pc=steps=substep=0;busy=dry=true;due=0;
    sc_flow_tick();sc_flow_tick();
    if(!busy||loop_at!=-1||loop_pass||loop_finished||!loop_source||steps!=2)goto cleanup;
    sc_flow_tick();due=0;sc_flow_tick();
    if(busy||loop_source||f.n!=3||sel!=1)goto cleanup;
    ok=true;
cleanup:
    if(busy)sc_flow_stop();
    scr=NULL;
    flow_free(loaded);
    if(temp[0])DeleteFileW(temp);
    if(path[0])DeleteFileW(path);
    if(!ok)fputs("Falha de regressão: loop, destino ou leitura v5.\n",stderr);
    return ok;
}

/* Exercise the real runner on synthetic frames; only structural rows and
 * delays are used, so no input/controller is required even with dry=false. */
static bool unlimited_playback_test(void){
    bool ok=false;
    AVFrame af={.width=32,.height=32};
    struct sc_screen mock={.frame=&af};
    scr=&mock;srcw=srch=32;
    flow_clear(&f);
    if(!flow_reserve(&f,10))goto done;
    f.collection=true;f.w=f.h=32;f.n=10;
    for(int i=0;i<2;i++){
        int row=i*5;
        f.s[row]=(Step){.type=BLOCK,.loop_last=row+5,.name=L"Bloco"};
        f.s[row+1]=(Step){.type=LOOP,.mode=LOOP_MODE_NEXT,.loop_count=550,
            .loop_first=row+3,.loop_last=row+4,.name=L"Repetir"};
        f.s[row+2]=(Step){.type=DELAY,.ms=1,.name=L"Esperar A"};
        f.s[row+3]=(Step){.type=DELAY,.ms=1,.name=L"Esperar B"};
        f.s[row+4]=(Step){.type=BLOCK_END};
    }
    if(!valid(&f))goto done;
    loop_reset();pc=steps=substep=0;busy=true;dry=false;searching=false;
    for(int call=0;busy&&call<4000;call++){due=0;sc_flow_tick();}
    if(busy||pc!=10||steps!=2206)goto done;

    f.collection=false;f.n=2;
    f.s[0]=(Step){.type=GO_TO,.yes=2,.name=L"Avançar"};
    f.s[1]=(Step){.type=GO_TO,.yes=1,.name=L"Voltar"};
    if(!valid(&f))goto done;
    loop_reset();pc=steps=substep=0;busy=true;failed_row=-1;
    for(int call=0;busy&&call<8;call++){due=0;sc_flow_tick();}
    if(busy||failed_row<0)goto done;

    /* The same explicit back-jump is fine when there is a real wait. */
    f.s[0]=(Step){.type=DELAY,.ms=1,.name=L"Esperar"};
    loop_reset();pc=steps=substep=0;busy=true;
    for(int call=0;busy&&call<1100;call++){due=0;sc_flow_tick();}
    if(!busy||steps!=1100)goto done;
    sc_flow_stop();
    if(busy)goto done;
    ok=true;
done:
    if(busy)sc_flow_stop();
    scr=NULL;
    if(!ok)fputs("Falha de regressão: execução de blocos e coleção sem limite global.\n",stderr);
    return ok;
}

static bool blocks_test(struct sc_screen *screen){
    bool ok=false;
    Flow *source=calloc(1,sizeof(*source)),*loaded=calloc(1,sizeof(*loaded));
    wchar_t folder[MAX_PATH]=L"",path[MAX_PATH]=L"";
    if(!source||!loaded)goto done;
    clear_undo();flow_clear(&f);
    f.collection=true;sel=selected_end=-1;list();state();
    if(!flow_reserve(source,3))goto done;
    source->w=source->h=32;source->n=3;
    source->s[0]=(Step){.type=GO_TO,.yes=2,.name=L"Vai ao loop"};
    source->s[1]=(Step){.type=LOOP,.loop_first=3,.loop_last=3,.loop_count=2,.mode=1,.name=L"Repete"};
    source->s[2]=(Step){.type=DELAY,.ms=0,.name=L"Espera"};
    if(!valid(source)||!insert_block(source,L"Mapa")||visual_n!=1||
       f.s[1].yes!=3||f.s[2].loop_first!=4||!valid(&f))goto done;
    if(!insert_block(source,L"Castelo")||visual_n!=2||f.n!=10||sel!=5)goto done;
    sel=0;if(!insert_block(NULL,L"Ligação")||f.n!=12||sel!=5||visual_n!=3)goto done;
    Undo *bridge_edit=snapshot();if(!bridge_edit)goto done;
    add_here(DELAY);remember(bridge_edit);
    if(sel!=6||f.s[5].loop_last!=8||f.n!=13||visual_n!=4||!valid(&f)||
       f.s[9].yes!=11||f.s[10].loop_last!=12)goto done;
    f.s[sel].ms=0;
    sel=5;f.s[5].dir=0;list();
    if(visual_n!=3||step_rows[6]!=step_rows[5]||visual_rows[2]!=8)goto done;
    f.s[0].dir=1;list();
    if(visual_n!=7||step_rows[1]==step_rows[0])goto done;
    f.s[0].dir=0;list();
    if(!GetTempPathW(MAX_PATH,folder)||!GetTempFileNameW(folder,L"j5b",0,path)||
       !write_document(path,false)||read_flow(path,loaded)||!read_document(path,loaded,true)||
       loaded->n!=f.n||loaded->s[10].loop_first!=12||source->s[0].yes!=2)goto done;
    if(!write_document(path,false))goto done;
    loaded->s[0].loop_last=6;
    if(valid(loaded))goto done;
    loaded->s[0].loop_last=5;
    if(!valid(loaded))goto done;
    scr=screen;
    srcw=screen->frame->width;srch=screen->frame->height;
    pc=steps=0;busy=dry=true;active_row=-1;loop_reset();
    bool bridge=false,last=false;
    for(int tick=0;tick<40&&busy;tick++){
        if(pc==6)bridge=true;
        if(pc==11)last=true;
        due=0;sc_flow_tick();
    }
    if(busy||!bridge||!last)goto done;
    undo_edit();
    if(f.n!=12||!valid(&f))goto done;
    ok=true;
done:
    if(busy)sc_flow_stop();
    if(path[0])DeleteFileW(path);
    clear_undo();flow_free(source);flow_free(loaded);
    if(!ok)fputs("Falha: blocos, inserção, formato ou execução em sequência.\n",stderr);
    return ok;
}

static bool test_modifier(HWND table,int row,WPARAM modifier){
    if(!ListView_EnsureVisible(table,row,FALSE))return false;
    RECT r;
    if(!ListView_GetItemRect(table,row,&r,LVIR_BOUNDS))return false;
    SendMessageW(table,WM_LBUTTONDOWN,MK_LBUTTON|modifier,MAKELPARAM(r.left+20,(r.top+r.bottom)/2));
    return true;
}
static bool selection_history_test(void){
    bool ok=false;
    clear_undo();clear_group_clip();has_copy=false;
    flow_clear(&f);f.w=f.h=32;f.collection=true;sel=selected_end=-1;
    if(!insert_block(NULL,L"Mapa")){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
    add_here(DELAY);int first=sel;
    f.s[first].name[0]=L'A';f.s[first].name[1]=0;
    add_here(DELAY);int second=sel;
    add_here(GO_TO);int third=sel;f.s[third].yes=first+1;
    if(!valid(&f)){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
    HWND table=item[HLIST];
    sel=first;list();
    if(!test_modifier(table,step_rows[third],MK_SHIFT)||selection_count()!=3){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
    if(!test_modifier(table,step_rows[second],MK_CONTROL)||selection_count()!=2||
       row_selected(step_rows[second])||!row_selected(step_rows[third])){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
    if(!list_edit_key('C',true,true)||clip_count!=2||clip_external){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
    sel=third;list();
    if(!list_edit_key('V',true,true)||f.n!=7||f.s[5].yes!=5||!valid(&f)){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
    undo_edit();
    if(f.n!=5||!valid(&f)){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
    f.s[0].dir=0;sel=0;list();
    if(visual_n!=1||!list_edit_key('C',true,true)||clip_count!=5||
       !list_edit_key('V',true,true)||visual_n!=2||f.n!=10||
       f.s[8].yes!=7||block_end(5)!=9||!valid(&f)){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
    int initial_ms=f.s[6].ms;
    // Exercise more than the old eight edits and changing both larger/smaller histories.
    for(int i=0;i<30;i++){
        Undo *u=snapshot();if(!u){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
        f.s[6].ms=i+1;remember(u);
    }
    for(int i=30;i>=1;i--){
        if(f.s[6].ms!=i){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
        undo_edit();
    }
    if(f.s[6].ms!=initial_ms){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
    undo_edit();
    if(f.n!=5||!valid(&f)){fprintf(stderr,"Teste de seleção: linha %d, sel=%d, linhas=%d, selecionadas=%d, cópia=%d\n",__LINE__,sel,f.n,selection_count(),clip_count);goto done;}
    ok=true;
done:
    if(!ok)fputs("Falha: seleção com Shift/Ctrl, cópia do bloco ou histórico.\n",stderr);
    clear_undo();clear_group_clip();has_copy=false;
    return ok;
}
static bool document_destination_test(void){
    wchar_t caption[110];
    flow_file[0]=0;f.collection=false;show_document_name();
    GetWindowTextW(item[HDOCNAME],caption,110);
    if(wcscmp(caption,L"Fluxo sem nome"))return false;
    f.collection=true;show_document_name();
    GetWindowTextW(item[HDOCNAME],caption,110);
    if(wcscmp(caption,L"Bloco de fluxos sem nome"))return false;
    wcscpy(flow_file,L"C:\\Fluxos\\Mapa e castelo.j5bloco");show_document_name();
    GetWindowTextW(item[HDOCNAME],caption,110);
    if(wcscmp(caption,L"Mapa e castelo"))return false;
    flow_file[0]=0;f.collection=false;f.w=f.h=32;f.n=4;
    f.s[0]=(Step){.type=OCR,.text=L"Dia de sorte",.yes=-1,.no=0};
    f.s[1]=(Step){.type=DELAY,.name=L"Mapa"};
    f.s[2]=(Step){.type=DELAY,.name=L"Mapa"};
    f.s[3]=(Step){.type=DELAY,.name=L"Castélo"};
    sel=0;list();begin_detail(false);
    bool ok=typed_destination(YES)==-1&&typed_destination(NO)==0;
    SetWindowTextW(item[YES],L"Mapa");
    SetWindowTextW(item[NO],L"#003");
    ok=ok&&typed_destination(YES)==DEST_AMBIGUOUS&&typed_destination(NO)==3;
    finish_detail(true);
    ok=ok&&detail; // Refuse ambiguous text, leaving the editor open.
    SetWindowTextW(item[YES],L"  CASTÉLO ");
    SetWindowTextW(item[NO],L"99");
    ok=ok&&typed_destination(YES)==4&&typed_destination(NO)==DEST_INVALID;
    put_dest(NO,ON_MISS_NEXT);
    finish_detail(true);
    return ok&&!detail&&f.s[0].yes==4&&f.s[0].no==ON_MISS_NEXT;
}

#define CHECK_GROUP(expr) do{if(!(expr)){fprintf(stderr,"Falha no teste de blocos, linha %d.\n",__LINE__);goto done;}}while(0)
static bool large_collection_test(struct sc_screen *screen){
    bool ok=false;
    wchar_t folder[MAX_PATH]=L"",path[MAX_PATH]=L"";
    Flow data={0};
    HWND table=item[HLIST];
    clear_undo();clear_group_clip();flow_clear(&f);f.collection=true;f.w=f.h=32;
    sel=selected_end=-1;
    CHECK_GROUP(reserve_extra(4));
    f.s[0]=(Step){.type=BLOCK,.name=L"Mesmo bloco",.dir=1,.loop_last=4};
    f.s[1]=(Step){.type=DELAY,.name=L"A"};
    f.s[2]=(Step){.type=DELAY,.name=L"B"};
    f.s[3]=(Step){.type=BLOCK_END};f.n=4;
    sel=1;list();
    CHECK_GROUP(test_modifier(table,step_rows[2],MK_SHIFT)&&selection_count()==2);
    CHECK_GROUP(clipboard_group_copy()&&clip_count==2);
    for(int i=0;i<5;i++)CHECK_GROUP(clipboard_group_paste());
    CHECK_GROUP(f.n==14&&f.s[0].loop_last==14);
    for(int i=1;i<13;i++)CHECK_GROUP(f.s[i].name[0]==(i%2?L'A':L'B'));
    for(int i=0;i<5;i++)undo_edit();
    CHECK_GROUP(f.n==4&&block_end(0)==3);
    // Two block copies, with an internal jump remapped to the corresponding copy.
    f.s[1]=(Step){.type=GO_TO,.name=L"Vá para",.yes=3};f.s[0].dir=0;sel=0;list();
    CHECK_GROUP(clipboard_group_copy()&&clipboard_group_paste()&&clipboard_group_paste());
    CHECK_GROUP(f.n==12&&f.s[1].yes==3&&f.s[5].yes==7&&f.s[9].yes==11);
    f.s[4].dir=1;sel=5;list();show_fields();
    SetWindowTextW(item[YES],L"B");
    CHECK_GROUP(typed_destination(YES)==7);
    SetWindowTextW(item[YES],L"11");
    CHECK_GROUP(typed_destination(YES)==11);
    SetWindowTextW(item[NO],L"Bloco 1");
    CHECK_GROUP(typed_destination(NO)==1);
    SetWindowTextW(item[NO],L"Bloco 3 — Mesmo bloco");
    CHECK_GROUP(typed_destination(NO)==9);
    SetWindowTextW(item[NO],L"Bloco 4");
    CHECK_GROUP(typed_destination(NO)==DEST_INVALID);
    { // OCR miss uses the chosen header row, not the printed ordinal.
        Step prior=f.s[5];
        f.s[5]=(Step){.type=OCR,.no=1,.text=L"Mensagem"};
        pc=5;miss(&f.s[5]);
        CHECK_GROUP(pc==0);
        f.s[5]=prior;
    }
    HWND gd=item[GDEST];bool shown=false;
    for(int i=0;i<SendMessageW(gd,CB_GETCOUNT,0,0);i++){
        wchar_t t[128];SendMessageW(gd,CB_GETLBTEXT,i,(LPARAM)t);
        if(wcsstr(t,L"Bloco 3 — Mesmo bloco")&&SendMessageW(gd,CB_GETITEMDATA,i,0)==9)shown=true;
    }
    CHECK_GROUP(shown);
    f.s[4].dir=0;sel=0;list();
    CHECK_GROUP(test_modifier(table,step_rows[8],MK_CONTROL)&&selection_count()==2);
    CHECK_GROUP(delete_selected_group(false)&&f.n==4&&f.s[1].yes==3&&valid(&f));
    undo_edit();CHECK_GROUP(f.n==12&&f.s[9].yes==11&&valid(&f));
    // Runtime completes each block in sequence with no cross-scope named state.
    scr=screen;srcw=screen->frame->width;srch=screen->frame->height;
    loop_reset();pc=steps=substep=0;busy=dry=true;
    int mask=0;
    for(int i=0;busy&&i<30;i++){
        if(pc==2||pc==6||pc==10)mask|=1<<(pc/4);
        if(pc==4)save_pos(L"apenas no primeiro",8,9);
        due=0;sc_flow_tick();
        if(pc==5)CHECK_GROUP(find_pos(L"apenas no primeiro")<0);
    }
    CHECK_GROUP(!busy&&mask==7);
    f.s[1].yes=9; // explicitly jump to the third block's header
    loop_reset();pc=steps=substep=0;busy=dry=true;mask=0;
    for(int i=0;busy&&i<30;i++){
        if(pc==2||pc==6||pc==10)mask|=1<<(pc/4);
        due=0;sc_flow_tick();
    }
    CHECK_GROUP(!busy&&mask==4);
    sel=0;list();f.s[1].yes=3;
    CHECK_GROUP(flow_reserve(&data,1));
    data.w=data.h=32;data.n=1;data.s[0]=(Step){.type=DELAY,.name=L"Importada"};
    int reveal=-1,dest=import_destination(sel,1,&reveal);
    CHECK_GROUP(dest==3&&reveal==0&&insert_block_at(&data,L"Dentro",dest,reveal)&&
                block_owner(3)==0&&block_end(0)==6&&f.s[0].dir==1);
    sel=0;list();dest=import_destination(sel,2,&reveal);
    CHECK_GROUP(dest==7&&reveal==-1&&insert_block_at(&data,L"Depois",dest,reveal)&&
                block_owner(7)==-1&&block_end(7)==9&&valid(&f));
    // Go past both historical ceilings, and verify exact count in saved binary.
    clear_undo();clear_group_clip();flow_clear(&f);f.collection=true;f.w=f.h=32;
    CHECK_GROUP(reserve_extra(216));
    f.n=216;sel=0;
    for(int i=0;i<216;i+=3){
        f.s[i]=(Step){.type=BLOCK,.name=L"Repetido",.loop_last=i+3};
        f.s[i+1]=(Step){.type=DELAY,.name=L"Espera"};
        f.s[i+2]=(Step){.type=BLOCK_END};
    }
    list();CHECK_GROUP(visual_n==72&&valid(&f));
    CHECK_GROUP(test_modifier(table,step_rows[213],MK_SHIFT)&&selection_count()==72);
    CHECK_GROUP(clipboard_group_copy()&&clip_count==216&&clipboard_group_paste()&&f.n==432);
    CHECK_GROUP(GetTempPathW(MAX_PATH,folder)&&GetTempFileNameW(folder,L"j5g",0,path)&&write_document(path,false));
    CHECK_GROUP(read_document(path,&data,true)&&data.n==432&&data.s[429].loop_last==432&&valid(&data));
    undo_edit();CHECK_GROUP(f.n==216&&valid(&f));
    ok=true;
done:
    if(busy)sc_flow_stop();
    if(path[0])DeleteFileW(path);
    clear_undo();clear_group_clip();flow_dispose(&data);has_copy=false;
    return ok;
}
#undef CHECK_GROUP

/* Exercise the actual Ctrl+C/Ctrl+V edit entry point with no phone. */
static bool configured_stop_selection_test(void){
    bool ok,was_dry=dry,was_offline=offline_test;
    offline_test=true;dry=true;
    flow_clear(&f);f.collection=true;f.w=f.h=32;
    if(!reserve_extra(7)){offline_test=was_offline;dry=was_dry;return false;}
    f.n=7;
    f.s[0]=(Step){.type=BLOCK,.name=L"Externo",.loop_last=7};
    f.s[1]=(Step){.type=BLOCK,.name=L"Interno",.loop_last=6};
    f.s[2]=(Step){.type=LOOP,.name=L"Repetir",.loop_first=4,.loop_last=4,.loop_count=1};
    f.s[3]=(Step){.type=DELAY,.name=L"Ação configurada"};
    f.s[4]=(Step){.type=DELAY,.name=L"Não executar"};
    f.s[5]=(Step){.type=BLOCK_END};f.s[6]=(Step){.type=BLOCK_END};
    sel=pc=3;selected_end=failed_row=-1;list();
    active_row=3;busy=true;branch(0);
    ok=!busy&&pc==3&&sel==3&&active_row==-1&&failed_row<0&&f.s[0].dir&&f.s[1].dir&&
        real_row(ListView_GetNextItem(item[HLIST],-1,LVNI_SELECTED))==3;
    f.s[0].dir=f.s[1].dir=0;list();
    active_row=3;busy=true;miss(&f.s[3]);
    ok=ok&&!busy&&pc==3&&sel==3&&failed_row==3;
    failed_row=-1;loop_at=2;loop_pass=1;loop_finished=true;active_row=3;
    busy=true;due=0;sc_flow_tick();
    ok=ok&&!busy&&pc==3&&sel==2&&active_row==-1&&failed_row<0&&
        real_row(ListView_GetNextItem(item[HLIST],-1,LVNI_SELECTED))==2;
    offline_test=was_offline;dry=was_dry;
    return ok;
}
static bool reorder_whole_block_test(void){
    bool ok=false;
    clear_undo();clear_group_clip();has_copy=false;
    flow_clear(&f);f.collection=true;f.w=f.h=32;
    if(!reserve_extra(11))goto done;
    f.n=11;
    f.s[0]=(Step){.type=GO_TO,.name=L"Vai para B",.yes=9};
    f.s[1]=(Step){.type=BLOCK,.name=L"A",.loop_last=8};
    f.s[2]=(Step){.type=BLOCK,.name=L"A filho",.loop_last=7};
    f.s[3]=(Step){.type=LOOP,.name=L"Repetir",.loop_first=5,.loop_last=6,.loop_count=2,.mode=1};
    f.s[4]=(Step){.type=GO_TO,.name=L"Vai para espera",.yes=6};
    f.s[5]=(Step){.type=DELAY,.name=L"Espera"};
    f.s[6]=(Step){.type=BLOCK_END};f.s[7]=(Step){.type=BLOCK_END};
    f.s[8]=(Step){.type=BLOCK,.name=L"B",.loop_last=11};
    f.s[9]=(Step){.type=GO_TO,.name=L"Vai para A",.yes=2};
    f.s[10]=(Step){.type=BLOCK_END};
    sel=1;selected_end=failed_row=-1;list();
    RECT header={0,0,120,20};
    drag_from=1;
    int collapsed=block_drag_visual_gap(step_rows[8],header,19);
    if(collapsed!=visual_n||drag_block_target!=8||!drag_block_after)goto done;
    f.s[8].dir=1;list();
    int expanded=block_drag_visual_gap(step_rows[8],header,19);
    if(expanded!=visual_n||expanded!=collapsed+1)goto done;
    f.s[8].dir=0;list();
    drag_from=drag_block_target=-1;
    if(block_drop_gap(2,8,true)>=0||block_drop_gap(1,8,false)>=0||
       !reorder_block(1,8,true)||f.n!=11||sel!=4||!valid(&f))goto done;
    if(f.s[0].yes!=2||wcscmp(f.s[1].name,L"B")||block_end(1)!=3||
       f.s[2].yes!=5||block_end(4)!=10||block_owner(5)!=4||
       f.s[6].loop_first!=8||f.s[6].loop_last!=9||f.s[7].yes!=9||
       wcscmp(f.s[8].name,L"Espera"))goto done;
    undo_edit();
    if(sel!=1||f.s[0].yes!=9||block_end(1)!=7||f.s[9].yes!=2||!valid(&f))goto done;
    if(!reorder_block(8,1,false)||f.s[0].yes!=2||block_end(1)!=3)goto done;
    undo_edit();
    f.s[0]=(Step){.type=LOOP,.name=L"Protege A",.loop_first=2,.loop_last=8,.loop_count=2,.mode=1};
    f.s[3]=(Step){.type=DELAY,.name=L"No intervalo"};
    if(reorder_block(1,8,true)||block_end(1)!=7||f.s[0].loop_first!=2||!valid(&f))goto done;
    ok=true;
done:
    drag_from=drag_target=drag_block_target=-1;
    clear_undo();return ok;
}
static bool clipboard_scope_test(void){
    bool ok=false;
    clear_undo();clear_group_clip();has_copy=false;
    flow_clear(&f);f.collection=true;f.w=f.h=32;
    selected_end=failed_row=-1;
    if(!reserve_extra(8))goto done;
    f.n=8;
    f.s[0]=(Step){.type=BLOCK,.name=L"Fora",.dir=1,.loop_last=7};
    f.s[1]=(Step){.type=BLOCK,.name=L"Interno",.dir=1,.loop_last=5};
    f.s[2]=(Step){.type=GO_TO,.name=L"Vá para",.yes=8};
    f.s[3]=(Step){.type=DELAY,.name=L"Destino",.ms=3};
    f.s[4]=(Step){.type=BLOCK_END};
    f.s[5]=(Step){.type=DELAY,.name=L"Outro",.ms=5};
    f.s[6]=(Step){.type=BLOCK_END};
    f.s[7]=(Step){.type=DELAY,.name=L"Destino",.ms=7};

    sel=2;list();if(!list_edit_key('C',true,true))goto done;
    f.s[1].dir=0;sel=1;list();list_edit_key('V',true,true);
    if(f.n!=9||sel!=5||block_owner(sel)!=0||f.s[sel].yes!=9||block_end(1)!=4||!valid(&f))goto done;
    undo_edit();
    f.s[0].dir=0;sel=0;list();list_edit_key('V',true,true);
    if(f.n!=9||sel!=7||block_owner(sel)!=-1||f.s[sel].yes!=9||
       f.s[2].yes!=9||block_end(0)!=6||step_rows[sel]<0||!valid(&f))goto done;
    undo_edit();

    // Rebind an original local jump to an unambiguous same-name top-level row.
    f.s[0].dir=f.s[1].dir=1;f.s[2].yes=4;sel=2;list();list_edit_key('C',true,true);
    f.s[0].dir=0;sel=0;list();list_edit_key('V',true,true);
    if(f.n!=9||sel!=7||f.s[sel].yes!=9||f.s[2].yes!=4||!valid(&f))goto done;
    undo_edit();
    wcscpy(f.s[7].name,L"Sem destino equivalente");
    sel=0;list();list_edit_key('V',true,true);
    if(f.n!=8||sel!=0||f.s[2].yes!=4)goto done;

    // Ordinary multi-selection can also leave the block and preserve links.
    f.s[0].dir=f.s[1].dir=1;sel=2;list();
    if(!test_modifier(item[HLIST],step_rows[3],MK_SHIFT)||selection_count()!=2)goto done;
    list_edit_key('C',true,true);
    f.s[0].dir=0;sel=0;list();list_edit_key('V',true,true);
    if(f.n!=10||block_owner(7)!=-1||block_owner(8)!=-1||f.s[7].yes!=9||
       f.s[2].yes!=4||!valid(&f))goto done;
    ok=true;
done:
    clear_undo();clear_group_clip();has_copy=false;
    return ok;
}
static bool import_collection_test(void){
    bool ok=false;
    Flow src={.w=32,.h=32,.collection=true},again={0};
    wchar_t path[MAX_PATH]=L"",folder[MAX_PATH];
    clear_undo();clear_group_clip();has_copy=false;flow_clear(&f);
    f.collection=true;f.w=f.h=32;sel=selected_end=failed_row=-1;
    if(!flow_reserve(&src,6)||!reserve_extra(5))goto done;
    src.n=6;
    src.s[0]=(Step){.type=BLOCK,.name=L"Origem",.loop_last=6,.dir=1};
    src.s[1]=(Step){.type=BLOCK,.name=L"Aninhado",.loop_last=5};
    src.s[2]=(Step){.type=GO_TO,.name=L"Destino interno",.yes=4};
    src.s[3]=(Step){.type=DELAY,.name=L"Alvo"};
    src.s[4]=(Step){.type=BLOCK_END};src.s[5]=(Step){.type=BLOCK_END};
    f.n=5;
    f.s[0]=(Step){.type=GO_TO,.name=L"Destino existente",.yes=5};
    f.s[1]=(Step){.type=LOOP,.name=L"Loop existente",.loop_first=3,.loop_last=4,.loop_count=2,.mode=1};
    f.s[2]=(Step){.type=DELAY,.name=L"A"};
    f.s[3]=(Step){.type=DELAY,.name=L"B"};
    f.s[4]=(Step){.type=DELAY,.name=L"Próximo"};
    sel=2;list();
    if(collection_import_at(sel)!=4)goto done;
    if(!insert_collection(&src)||f.n!=11||sel!=4||block_owner(4)>=0||block_end(4)!=9||
       block_owner(5)!=4||block_end(5)!=8||f.s[6].yes!=8||f.s[0].yes!=11||
       f.s[1].loop_first!=3||f.s[1].loop_last!=4||src.s[0].dir!=1||src.s[2].yes!=4||
       !valid(&f))goto done;
    sel=6;list();
    if(collection_import_at(sel)!=10||!insert_collection(&src)||f.n!=17||
       block_owner(10)>=0||f.s[0].yes!=17||f.s[12].yes!=14)goto done;
    undo_edit();undo_edit();
    if(f.n!=5||f.s[0].yes!=5||!valid(&f))goto done;
    src.w=33;if(insert_collection(&src)||f.n!=5)goto done;
    src.w=32;src.s[0].loop_last=5;
    if(insert_collection(&src)||f.n!=5)goto done;
    src.s[0].loop_last=6;flow_clear(&f);sel=selected_end=-1;list();state();
    if(f.collection||!IsWindowEnabled(item[HBLOCK])||!IsWindowEnabled(item[HADD_FLOW]))goto done;
    Step simple_steps[]={ {.type=GO_TO,.name=L"Destino",.yes=2}, {.type=DELAY,.ms=20} };
    /* The synthetic stack buffer holds exactly two steps. */
    Flow simple={.w=32,.h=32,.n=2,.allocated=2,.s=simple_steps};
    if(!insert_saved_rows(&simple)||f.collection||f.n!=2||f.s[0].yes!=2||!valid(&f))goto done;
    undo_edit();
    if(f.collection||f.n)goto done;
    if(!insert_block_transaction(NULL,L"Ligação",0,-1,&edit_from))goto done;
    begin_detail(true);finish_detail(false);
    if(detail||f.collection||f.n)goto done;
    src.w=33;f.w=f.h=32;
    if(insert_collection(&src)||f.collection||f.n)goto done;
    src.w=32;flow_clear(&f);
    if(!insert_collection(&src)||!f.collection||f.w!=32||f.h!=32||f.n!=6||!valid(&f))goto done;
    undo_edit();
    if(f.collection||f.n||!insert_collection(&src))goto done;
    if(!GetTempPathW(MAX_PATH,folder)||!GetTempFileNameW(folder,L"j5i",0,path)||
       !write_document(path,false)||!read_document(path,&again,true)||again.n!=6||again.s[2].yes!=4)goto done;
    ok=true;
done:
    if(path[0])DeleteFileW(path);
    clear_undo();flow_dispose(&src);flow_dispose(&again);
    return ok;
}
static bool delete_selection_test(void){
    bool ok=false;
    clear_undo();clear_group_clip();has_copy=false;
    flow_clear(&f);f.collection=true;f.w=f.h=32;
    if(!reserve_extra(7))goto done;
    f.n=7;
    f.s[0]=(Step){.type=BLOCK,.name=L"Bloco 1",.dir=1,.loop_last=3};
    f.s[1]=(Step){.type=DELAY,.name=L"Única no bloco"};
    f.s[2]=(Step){.type=BLOCK_END};
    f.s[3]=(Step){.type=DELAY,.name=L"Primeira fora"};
    f.s[4]=(Step){.type=BLOCK,.name=L"Bloco 2",.loop_last=7};
    f.s[5]=(Step){.type=DELAY,.name=L"Oculta"};
    f.s[6]=(Step){.type=BLOCK_END};
    sel=1;selected_end=failed_row=-1;list();
    HWND t=item[HLIST];
    SendMessageW(t,WM_KEYDOWN,VK_DELETE,0);
    if(f.n!=6||!valid_blocks(&f)||sel!=2||real_row(ListView_GetNextItem(t,-1,LVNI_FOCUSED))!=sel)goto done;
    SendMessageW(t,WM_KEYDOWN,VK_DELETE,0);
    if(f.n!=5||sel!=2||f.s[sel].type!=BLOCK||real_row(ListView_GetNextItem(t,-1,LVNI_FOCUSED))!=sel)goto done;
    // The real deletion after a confirmation, without an automated dialog click.
    if(!remove_confirmed_span(sel,block_end(sel))||f.n!=2||sel!=0||!valid_blocks(&f))goto done;
    undo_edit();
    if(f.n!=5||sel!=2||f.s[sel].type!=BLOCK||!valid_blocks(&f))goto done;
    undo_edit();undo_edit();
    if(f.n!=7||sel!=1||!valid_blocks(&f))goto done;
    // A detail edit keeps its own Delete rather than deleting an action.
    begin_detail(false);
    if(!detail)goto done;
    SendMessageW(item[NAME],WM_KEYDOWN,VK_DELETE,0);
    if(f.n!=7||!detail)goto done;
    finish_detail(false);
    ok=true;
done:
    if(detail)finish_detail(false);
    clear_undo();clear_group_clip();has_copy=false;
    return ok;
}
static bool agent_bridge_test(void){
    bool ok=false;
    wchar_t folder[MAX_PATH],base[MAX_PATH]=L"",path[1024]=L"",out[1024]=L"",p[1024];
    Flow loaded={0};
    AgentSession saved[AG_COUNT];memcpy(saved,agents,sizeof(saved));
    if(!GetTempPathW(MAX_PATH,folder)||!GetTempFileNameW(folder,L"j5c",0,base)||
       !DeleteFileW(base)||!CreateDirectoryW(base,NULL))return false;
    if(!agent_layout(base))goto cleanup;
    agents[AG_C].connected=true;
    if(!flow_reserve(&f,8))goto cleanup;
    flow_clear(&f);f.n=6;f.collection=true;f.w=f.h=32;
    f.s[0]=(Step){.type=BLOCK,.name=L"A",.loop_last=3};
    f.s[1]=(Step){.type=DELAY,.name=L"Espera ‘C’",.ms=345};
    f.s[2]=(Step){.type=BLOCK_END};
    f.s[3]=(Step){.type=BLOCK,.name=L"B",.loop_last=6};
    f.s[4]=(Step){.type=DELAY,.name=L"Voltar"};
    f.s[5]=(Step){.type=BLOCK_END};
    sel=1;selected_end=failed_row=-1;list();show_fields();
    agent_publish(L"conectado",false);
    if(!agent_path(p,1024,L"Socrates C\\estado.json"))goto cleanup;
    FILE *status=_wfopen(p,L"rb");
    char bytes[2048]={0};
    if(!status)goto cleanup;
    fread(bytes,1,sizeof(bytes)-1,status);fclose(status);
    if(!strstr(bytes,"\"conectado\":true")||!strstr(bytes,"\"etapa\":2"))goto cleanup;
    list_edit_key('C',true,true);f.s[3].dir=1;sel=3;list();
    list_edit_key('V',true,true);
    if(f.n!=7||f.s[5].ms!=345||f.s[1].ms!=345||
       !agent_copy_path(AG_C,path,1024)||!write_document(path,true)||
       !read_document(path,&loaded,true)||loaded.n!=7||loaded.s[5].ms!=345||
       agent_inside_corrections(AG_C,path))goto cleanup;
    if(!agent_path(out,1024,L"Socrates C\\Corrigidos\\Verificado.j5bloco")||
       !write_document(out,true)||!agent_inside_corrections(AG_C,out)||agent_inside_corrections(AG_M,out)||!load_document_path(out,true)||
       busy||!valid(&f))goto cleanup;
    sel=1;list();list_edit_key('C',true,true);
    int reveal=-1,dest=import_destination(3,1,&reveal);
    if(!insert_block_at(NULL,L"Interno",dest,reveal))goto cleanup;
    f.s[dest].dir=1;list();list_edit_key('V',true,true);
    if(!current()||current()->ms!=345||block_owner(sel)!=dest||block_owner(dest)!=3)goto cleanup;
    clear_undo();document_id++;flow_clear(&f);f.collection=true;sel=selected_end=-1;list();
    if(!insert_block(NULL,L"Novo"))goto cleanup;
    f.s[sel].dir=1;list();list_edit_key('V',true,true);
    if(!current()||current()->ms!=345||block_owner(sel)!=0||f.w!=32)goto cleanup;
    agent_disconnect_session(AG_C,true);
    status=_wfopen(p,L"rb");if(!status)goto cleanup;
    memset(bytes,0,sizeof(bytes));fread(bytes,1,sizeof(bytes)-1,status);fclose(status);
    ok=strstr(bytes,"\"conectado\":false")!=NULL;
cleanup:
    memcpy(agents,saved,sizeof(saved));
    if(path[0])DeleteFileW(path);
    if(out[0])DeleteFileW(out);
    const wchar_t *parts[]={L"Socrates C\\estado.json",L"Socrates C\\eventos.jsonl",L"Socrates C\\eventos-anteriores.jsonl"};
    for(size_t i=0;i<sizeof(parts)/sizeof(*parts);i++)if(agent_path(p,1024,parts[i]))DeleteFileW(p);
    const wchar_t *dirs[]={L"Socrates C\\Copias",L"Socrates C\\Corrigidos",L"Socrates M\\Copias",
        L"Socrates M\\Corrigidos",L"Socrates C",L"Socrates M"};
    for(size_t i=0;i<sizeof(dirs)/sizeof(*dirs);i++)if(agent_path(p,1024,dirs[i]))RemoveDirectoryW(p);
    if(agent_root[0])RemoveDirectoryW(agent_root);
    RemoveDirectoryW(base);agent_root[0]=0;flow_dispose(&loaded);
    return ok;
}
static bool muse_bridge_test(void){
    bool ok=false;
    wchar_t temp[MAX_PATH],base[MAX_PATH]=L"",p[1024],cp[1024]=L"",mp[1024]=L"",corr[1024]=L"";
    char raw[2500];FILE *in;
    if(!GetTempPathW(MAX_PATH,temp)||!GetTempFileNameW(temp,L"j5m",0,base)||
       !DeleteFileW(base)||!CreateDirectoryW(base,NULL))return false;
    if(!agent_layout(base))goto end;
    agents[AG_C].connected=false;agents[AG_M].connected=true;
    agent_publish(L"teste_muse",false);
    if(!agent_path(p,1024,L"Socrates C\\estado.json")||GetFileAttributesW(p)!=INVALID_FILE_ATTRIBUTES)goto end;
    if(!agent_path(p,1024,L"Socrates M\\estado.json"))goto end;
    in=_wfopen(p,L"rb");if(!in)goto end;
    memset(raw,0,sizeof(raw));fread(raw,1,sizeof(raw)-1,in);fclose(in);
    if(!strstr(raw,"\"agente\":\"M\"")||!strstr(raw,"\"conectado\":true"))goto end;
    agents[AG_C].connected=true;agent_publish(L"teste_duplo",false);
    if(!agent_copy_path(AG_C,cp,1024)||!agent_copy_path(AG_M,mp,1024)||
       !wcsstr(cp,L"\\Socrates C\\Copias\\")||!wcsstr(mp,L"\\Socrates M\\Copias\\")||
       !write_document(cp,true)||!write_document(mp,true))goto end;
    if(!agent_path(corr,1024,L"Socrates M\\Corrigidos\\Revisao.j5bloco")||
       !write_document(corr,true)||!agent_inside_corrections(AG_M,corr)||agent_inside_corrections(AG_C,corr))goto end;
    agent_disconnect_session(AG_M,true);
    if(!agents[AG_C].connected||agents[AG_M].connected)goto end;
    agent_publish(L"somente_c",false);
    if(!agent_path(p,1024,L"Socrates M\\estado.json"))goto end;
    in=_wfopen(p,L"rb");if(!in)goto end;
    memset(raw,0,sizeof(raw));fread(raw,1,sizeof(raw)-1,in);fclose(in);
    if(!strstr(raw,"\"conectado\":false")||strstr(raw,"somente_c"))goto end;
    ok=true;
end:
    agents[AG_C].connected=agents[AG_M].connected=false;
    if(cp[0])DeleteFileW(cp);
    if(mp[0])DeleteFileW(mp);
    if(corr[0])DeleteFileW(corr);
    for(int who=0;who<AG_COUNT;who++){
        wchar_t hint[110];
        const wchar_t *files[]={L"estado.json",L"eventos.jsonl",L"eventos-anteriores.jsonl"};
        for(size_t i=0;i<sizeof(files)/sizeof(*files);i++){
            swprintf(hint,110,L"%ls\\%ls",agent_folder[who],files[i]);
            if(agent_path(p,1024,hint))DeleteFileW(p);
        }
        if(agent_subdir(who,L"Copias",p))RemoveDirectoryW(p);
        if(agent_subdir(who,L"Corrigidos",p))RemoveDirectoryW(p);
        if(agent_path(p,1024,agent_folder[who]))RemoveDirectoryW(p);
    }
    if(agent_root[0])RemoveDirectoryW(agent_root);
    RemoveDirectoryW(base);agent_root[0]=0;
    return ok;
}
static bool agent_reconnection_test(void){
    bool ok=false;
    wchar_t temp[MAX_PATH],base[MAX_PATH]=L"",path[1100]=L"",status_c[1100]=L"";
    if(!GetTempPathW(MAX_PATH,temp)||!GetTempFileNameW(temp,L"j5a",0,base)||
       !DeleteFileW(base)||!CreateDirectoryW(base,NULL))return false;
    memset(agents,0,sizeof(agents));
    agent_base[0]=agent_root[0]=0;
    uint64_t now=GetTickCount64();
    agent_panel_start(base,now);
    if(agents[AG_C].enabled||agents[AG_M].enabled||agent_root[0])goto cleanup;
    agent_connection(AG_C,true);agent_connection(AG_M,true);
    if(!agents[AG_C].connected||!agents[AG_M].connected||
       agents[AG_C].pref_dirty||agents[AG_M].pref_dirty||
       !agent_path(status_c,1100,L"Socrates C\\estado.json")||
       !DeleteFileW(status_c)||!CreateDirectoryW(status_c,NULL))goto cleanup;

    agent_publish_one(AG_C,L"teste_falha_temporária",false);
    if(!agents[AG_C].enabled||agents[AG_C].connected||!agents[AG_M].connected||
       !RemoveDirectoryW(status_c))goto cleanup;
    uint64_t retry=agents[AG_C].retry_at;
    agent_service(retry-1);
    if(agents[AG_C].connected)goto cleanup;
    agent_service(retry);
    if(!agents[AG_C].connected)goto cleanup;

    agent_panel_close();
    uint64_t offline_id=agents[AG_C].event_id;
    agent_service(retry+AG_RETRY_MS);
    if(agents[AG_C].connected||agents[AG_M].connected||!agents[AG_C].enabled||
       !agents[AG_M].enabled||agents[AG_C].event_id!=offline_id)goto cleanup;
    agent_panel_start(base,GetTickCount64());
    if(!agents[AG_C].connected||!agents[AG_M].connected)goto cleanup;

    agent_connection(AG_M,false);
    if(agents[AG_M].enabled||agents[AG_M].connected||agents[AG_M].pref_dirty||
       !agents[AG_C].connected)goto cleanup;
    agent_panel_close();
    memset(agents,0,sizeof(agents)); /* Restart with stored preferences only. */
    agent_panel_start(base,GetTickCount64());
    if(!agents[AG_C].connected||agents[AG_M].enabled||agents[AG_M].connected)goto cleanup;

    if(!DeleteFileW(status_c)||!CreateDirectoryW(status_c,NULL))goto cleanup;
    agent_publish_one(AG_C,L"teste_desativação_pendente",false);
    if(!agent_pending(AG_C))goto cleanup;
    agent_connection(AG_C,false);
    if(agents[AG_C].pref_dirty||!RemoveDirectoryW(status_c))goto cleanup;
    agent_service(GetTickCount64()+2*AG_RETRY_MS);
    if(agents[AG_C].enabled||agents[AG_C].connected||
       GetFileAttributesW(status_c)!=INVALID_FILE_ATTRIBUTES)goto cleanup;
    agent_panel_close();memset(agents,0,sizeof(agents));
    agent_panel_start(base,GetTickCount64());
    ok=!agents[AG_C].enabled&&!agents[AG_M].enabled&&
       !agents[AG_C].connected&&!agents[AG_M].connected;
cleanup:
    agent_panel_close();
    if(status_c[0])RemoveDirectoryW(status_c); /* Optional test blocker. */
    for(int who=0;who<AG_COUNT;who++){
        if(agent_pref_path(who,path,1100))DeleteFileW(path);
        const wchar_t *files[]={L"estado.json",L"eventos.jsonl",L"eventos-anteriores.jsonl"};
        for(size_t i=0;i<sizeof(files)/sizeof(*files);i++){
            wchar_t rel[110];
            swprintf(rel,110,L"%ls\\%ls",agent_folder[who],files[i]);
            if(agent_path(path,1100,rel))DeleteFileW(path);
        }
        if(agent_subdir(who,L"Copias",path))RemoveDirectoryW(path);
        if(agent_subdir(who,L"Corrigidos",path))RemoveDirectoryW(path);
        if(agent_path(path,1100,agent_folder[who]))RemoveDirectoryW(path);
    }
    if(agent_root[0])RemoveDirectoryW(agent_root);
    RemoveDirectoryW(base);
    agent_base[0]=agent_root[0]=0;memset(agents,0,sizeof(agents));
    return ok;
}
static bool test_notes_and_capture(void){
    clear_undo();clear_group_clip();has_copy=false;flow_clear(&f);
    f.collection=true;f.w=f.h=w=h=32;
    sel=selected_end=failed_row=-1;
    if(!reserve_extra(4))return false;
    f.n=4;
    f.s[0]=(Step){.type=BLOCK,.name=L"Caça",.loop_last=4,.dir=1};
    f.s[1]=(Step){.type=OCR,.name=L"Texto",.text=L"Marcha",.yes=-1,.no=ON_MISS_NEXT};
    f.s[2]=(Step){.type=PATH,.name=L"Percurso",.ms=500};
    f.s[3]=(Step){.type=BLOCK_END};
    const wchar_t *msg=L"Ligar bloco de caça.\r\nFalta ajustar vitória.";
    sel=1;list();begin_detail(false);
    SetWindowTextW(item[OBSERVATION],msg);finish_detail(false);
    if(f.s[1].observation[0]||detail)return false;
    sel=1;list();begin_detail(false);SetWindowTextW(item[OBSERVATION],msg);finish_detail(true);
    if(detail||wcscmp(f.s[1].observation,msg)||wcscmp(f.s[1].text,L"Marcha")||
       f.s[1].yes!=-1||f.s[1].no!=ON_MISS_NEXT)return false;
    begin_detail(false);
    wchar_t reopened[OBS_CAP];GetWindowTextW(item[OBSERVATION],reopened,OBS_CAP);
    finish_detail(false);
    if(wcscmp(reopened,msg))return false;
    sel=2;list();begin_detail(false);
    if(selecting||!IsWindowEnabled(item[PRESS_A])||!IsWindowEnabled(item[PRESS_B])){
        leave_capture(true);finish_detail(false);return false;
    }
    tool=PRESS_A;apply_live((Box){3,4,1,1});tool=PRESS_B;apply_live((Box){15,22,1,1});tool=0;
    if(!path_touch_flags(f.s[2].drag_flags)||f.s[2].drag_flags!=DRAG_BOTH||
       f.s[2].xy.x!=3||f.s[2].other.y!=22){finish_detail(false);return false;}
    finish_detail(true);
    if(detail)return false;
    Flow exported={0};
    bool ok=export_block_flow(&f,0,3,&exported)==EXPORT_OK&&
        !wcscmp(exported.s[0].observation,msg)&&exported.s[1].drag_flags==DRAG_BOTH;
    flow_dispose(&exported);
    if(!ok)return false;
    sel=1;list();list_edit_key('C',true,true);
    sel=0;f.s[0].dir=0;list();list_edit_key('V',true,true);
    return sel==4&&block_owner(4)<0&&!wcscmp(f.s[4].observation,msg)&&
        wcscmp(f.s[4].text,L"Marcha")==0&&f.s[4].no==ON_MISS_NEXT;
}

bool sc_flow_test(void) {
    if(!flow_reserve(&f,8))return false;
    w=32;h=32;
    Step s={.type=IMAGE,.tol=4,.tpl={0,0,4,4},.roi={14,14,9,9}};
    for(int j=0;j<4;j++)for(int i=0;i<4;i++) s.pixels[j*4+i]=0x00aabb;
    for(int j=0;j<4;j++)for(int i=0;i<4;i++) pixels[(17+j)*w+16+i]=0x00aabb;
    int x,y;
    if(!scan(&s,&x,&y)||x!=18||y!=19){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    s.align=1;if(!scan(&s,&x,&y)||x!=16||y!=17){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    s.roi=(Box){0,0,10,10};if(scan(&s,&x,&y)){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    s.roi=(Box){0};s.align=0;
    f.w=w;f.h=h;f.n=2;f.s[0]=s;f.s[0].yes=2;f.s[1]=(Step){.type=DELAY,.ms=800};
    if(!valid(&f)){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    f.s[0].yes=3;if(valid(&f)){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    f.s[0].yes=2;pc=0;searching=true;branch(f.s[0].yes);
    if(pc!=1||searching){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    nvars=0;var_set(L"alvo_x",17);if(var_get(L"alvo_x")!=17||var_get(L"sem")!=-1){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    uint8_t Y[32*32], U[16*16], V[16*16];
    memset(Y,16,sizeof(Y));memset(U,128,sizeof(U));memset(V,128,sizeof(V));
    for(int j=16;j<20;j++)memset(Y+j*32+15,235,4);
    AVFrame a={.width=32,.height=32,.format=AV_PIX_FMT_YUV420P,
        .data={Y,U,V},.linesize={32,16,16}};
    struct sc_screen screen={.frame=&a,.frame_size={32,32}};
    struct sc_screen mapped={.rect={211,17,200,100}};
    SDL_Point cross;
    const SDL_Point expected_cross[]={{253,59},{295,95},{368,74},{326,38}};
    for(unsigned rotation=0;rotation<4;rotation++){
        mapped.rotation=rotation;
        if(!fixed_cross_position(&mapped,(Box){10,20,1,1},48,48,96,96,&cross)||
           cross.x!=expected_cross[rotation].x||cross.y!=expected_cross[rotation].y){
            fputs("Projeção da cruz no ponto fixo falhou.\n",stderr);return false;
        }
    }
    scr=&screen;
    if(!frame(true)){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    Step *a0=&f.s[0];
    *a0=(Step){.type=IMAGE,.tpl={15,16,4,4},.roi={10,10,16,16},.yes=2,.no=0};
    for(int j=0;j<4;j++)memcpy(a0->pixels+j*4,&preview[(16+j)*32+15],4*sizeof(uint32_t));
    wcscpy(a0->vx,L"lupa");wcscpy(a0->vy,L"lupa");npos=0;
    busy=dry=true;searching=false;steps=pc=0;due=0;
    sc_flow_tick();
    if(!busy||pc!=1||matchx!=17||matchy!=18||find_pos(L"lupa")!=0||pos[0].x!=17||pos[0].y!=18){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    due=0;sc_flow_tick();
    if(!busy||pc!=2||active_row!=1||sel!=1||due<=GetTickCount64()){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    sc_flow_tick();
    if(!busy){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;} // final delay must still be honored
    due=0;sc_flow_tick();
    if(busy){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    memset(Y,16,sizeof(Y));
    a0->ms=5000;pc=steps=0;due=0;busy=true;sc_flow_tick();
    if(!busy||!searching||pc!=0){fputs("Busca avançou sem imagem.\n",stderr);return false;}
    for(int row=16;row<20;row++)memset(Y+row*32+15,235,4);
    due=0;sc_flow_tick();
    if(!busy||searching||pc!=1){fputs("Busca não avançou após confirmação.\n",stderr);return false;}
    sc_flow_stop();
    a0->yes=0;failed_row=-1;
    pc=steps=0;due=0;busy=true;sc_flow_tick();sc_flow_tick();
    if(busy||pc!=0||steps!=1||sel!=0||failed_row>=0){
        fputs("Parar após encontrar avançou ou perdeu a seleção.\n",stderr);return false;
    }
    a0->yes=2;
    memset(Y,16,sizeof(Y));a0->ms=0;
    pc=steps=0;due=0;busy=true;sc_flow_tick();
    if(busy||pc!=0||matchx!=-1||sel!=0||failed_row!=0||pos[0].x!=-1){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    a0->no=ON_MISS_NEXT;pc=steps=0;due=0;busy=true;
    sc_flow_tick();
    if(!busy||pc!=1){fputs("Aviso opcional não passou à próxima linha.\n",stderr);return false;}
    sc_flow_stop();a0->no=0;
    struct sc_controller queue;
    if(!sc_controller_init(&queue,SC_SOCKET_NONE,NULL)){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    screen.im.controller=&queue;
    dry=false;
    struct sc_control_msg msg;
    for(int row=16;row<20;row++)memset(Y+row*32+15,235,4);
    a0->act=1;a0->before_click_ms=900;
    busy=true;pc=steps=0;due=0;sc_flow_tick();
    bool delay_ok=waiting_click.w&&pc==0&&due>GetTickCount64()&&cbuf_is_empty(&queue.queue);
    sc_flow_tick();
    delay_ok=delay_ok&&cbuf_is_empty(&queue.queue)&&pc==0;
    due=0;sc_flow_tick();
    delay_ok=delay_ok&&pc==1&&cbuf_take(&queue.queue,&msg)&&
        msg.inject_touch_event.action==AMOTION_EVENT_ACTION_DOWN&&
        msg.inject_touch_event.position.point.x==17&&msg.inject_touch_event.position.point.y==18&&
        cbuf_take(&queue.queue,&msg)&&msg.inject_touch_event.action==AMOTION_EVENT_ACTION_UP;
    sc_flow_stop();
    busy=true;pc=steps=0;due=0;sc_flow_tick();
    delay_ok=delay_ok&&waiting_click.w;
    sc_flow_stop();due=0;sc_flow_tick();
    delay_ok=delay_ok&&!waiting_click.w&&cbuf_is_empty(&queue.queue);
    busy=true;pc=steps=0;due=0;sc_flow_tick();
    delay_ok=delay_ok&&waiting_click.w;
    a.width++;sc_flow_tick();a.width--;
    delay_ok=delay_ok&&!busy&&!waiting_click.w&&cbuf_is_empty(&queue.queue);
    a0->act=0;a0->before_click_ms=0;
    if(!delay_ok){fputs("Atraso antes do clique falhou.\n",stderr);sc_controller_destroy(&queue);return false;}

    unsigned visual_presses=touch_bubble_next;
    bool pair=emit(10,13)&&cbuf_take(&queue.queue,&msg)&&
       msg.inject_touch_event.action==AMOTION_EVENT_ACTION_DOWN&&
       msg.inject_touch_event.position.point.x==10&&
       msg.inject_touch_event.position.point.y==13&&
       cbuf_take(&queue.queue,&msg)&&msg.inject_touch_event.action==AMOTION_EVENT_ACTION_UP&&
       cbuf_is_empty(&queue.queue);
    const TouchBubble *hit=&touch_bubbles[visual_presses%TOUCH_BUBBLES];
    pair=pair&&touch_bubble_next==visual_presses+1&&!hit->preview&&hit->x==10&&hit->y==13;
    visual_presses=touch_bubble_next;
    uint32_t rng_before_preview=rng;
    touch_bubble_preview(11,14);
    const TouchBubble *visual=&touch_bubbles[visual_presses%TOUCH_BUBBLES];
    pair=pair&&touch_bubble_next==visual_presses+1&&visual->preview&&visual->x==11&&visual->y==14&&
        rng==rng_before_preview&&cbuf_is_empty(&queue.queue);
    visual_presses=touch_bubble_next;
    dry=true;emit(10,13);dry=false;
    pair=pair&&touch_bubble_next==visual_presses&&cbuf_is_empty(&queue.queue);
    Step chord={.nk=2,.keys={'A',VK_LCONTROL}};
    bool keys_ok=send_keys(&chord)&&
        cbuf_take(&queue.queue,&msg)&&msg.inject_keycode.keycode==AKEYCODE_CTRL_LEFT&&
        msg.inject_keycode.action==AKEY_EVENT_ACTION_DOWN&&
        cbuf_take(&queue.queue,&msg)&&msg.inject_keycode.keycode==AKEYCODE_A&&
        (msg.inject_keycode.metastate&AMETA_CTRL_ON)&&
        cbuf_take(&queue.queue,&msg)&&msg.inject_keycode.action==AKEY_EVENT_ACTION_UP&&
        cbuf_take(&queue.queue,&msg)&&msg.inject_keycode.keycode==AKEYCODE_CTRL_LEFT&&
        cbuf_is_empty(&queue.queue);
    bool chars_ok=send_char(L'A')&&send_char(L'B')&&cbuf_take(&queue.queue,&msg);
    if(chars_ok){chars_ok=msg.type==SC_CONTROL_MSG_TYPE_INJECT_TEXT&&!strcmp(msg.inject_text.text,"A");sc_control_msg_destroy(&msg);}
    if(chars_ok&&cbuf_take(&queue.queue,&msg)){
        chars_ok=msg.type==SC_CONTROL_MSG_TYPE_INJECT_TEXT&&!strcmp(msg.inject_text.text,"B");sc_control_msg_destroy(&msg);
    }else chars_ok=false;
    bool paste_ok=send_paste_text(L"中文玩家 Aç🙂")&&cbuf_take(&queue.queue,&msg);
    if(paste_ok){
        paste_ok=msg.type==SC_CONTROL_MSG_TYPE_SET_CLIPBOARD&&msg.set_clipboard.paste&&
            !msg.set_clipboard.sequence&&
            !strcmp(msg.set_clipboard.text,"\xe4\xb8\xad\xe6\x96\x87\xe7\x8e\xa9\xe5\xae\xb6 A\xc3\xa7\xf0\x9f\x99\x82");
        sc_control_msg_destroy(&msg);
    }
    wchar_t invalid_text[]={0xd83d,0};
    paste_ok=paste_ok&&!send_paste_text(L"")&&!send_paste_text(invalid_text)&&cbuf_is_empty(&queue.queue);
    dry=true;
    paste_ok=paste_ok&&send_paste_text(L"中文")&&cbuf_is_empty(&queue.queue);
    dry=false;
    bool nav_ok=send_phone(true)&&cbuf_take(&queue.queue,&msg)&&
        msg.inject_keycode.keycode==AKEYCODE_APP_SWITCH&&msg.inject_keycode.action==AKEY_EVENT_ACTION_DOWN&&
        cbuf_take(&queue.queue,&msg)&&msg.inject_keycode.action==AKEY_EVENT_ACTION_UP;
    bool scroll_ok=send_scroll(10,13,1)&&cbuf_take(&queue.queue,&msg)&&
        msg.type==SC_CONTROL_MSG_TYPE_INJECT_SCROLL_EVENT&&msg.inject_scroll_event.vscroll==-1.f;
    sc_controller_destroy(&queue);
    if(!pair||!keys_ok||!chars_ok||!paste_ok||!scroll_ok||!nav_ok){
        fprintf(stderr,"Fila: toque=%d teclas=%d caracteres=%d colar=%d rolagem=%d\n",pair,keys_ok,chars_ok,paste_ok,scroll_ok);
        return false;
    }
    wchar_t sentence[]=L"ELES nao\ntrouxeram nada";
    if(!text_contains(sentence,L"eles nao trouxeram")){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    Box test_box=clip_box(24,32,-4,12,20,20);
    if(test_box.x||test_box.y!=12||test_box.w!=20||test_box.h!=8){fprintf(stderr,"Teste offline falhou na linha %d.\n",__LINE__);return false;}
    for(int i=0;i<IMAGE_SLOTS;i++){
        int x=IMG_PREVIEW_X+i*(IMG_PREVIEW_W+IMG_PREVIEW_GAP);
        if(image_preview_slot(x,IMG_PREVIEW_Y)!=i||
           image_preview_slot(x+IMG_PREVIEW_W-1,IMG_PREVIEW_Y+IMG_PREVIEW_H-1)!=i||
           image_preview_slot(x+IMG_PREVIEW_W,IMG_PREVIEW_Y)!=-1||
           image_preview_slot(x,IMG_PREVIEW_Y+IMG_PREVIEW_H)!=-1)return false;
    }
    const SDL_Rect stamp_expected[]={{40,40,60,100},{24,91,70,87},{60,100,60,100},{66,62,70,87}};
    struct sc_screen stamp_screen={.rect={10,20,140,200}};
    SDL_Rect outline;
    for(unsigned rotation=0;rotation<4;rotation++){
        stamp_screen.rotation=rotation;
        SDL_Rect want=stamp_expected[rotation];
        if(!stamp_drawable_box(&stamp_screen,(Box){3,1,6,5},14,10,&outline)||
           outline.x!=want.x||outline.y!=want.y||outline.w!=want.w||outline.h!=want.h||
           stamp_drawable_box(&stamp_screen,(Box){0},14,10,&outline)||
           !stamp_drawable_box(&stamp_screen,(Box){0,0,14,10},14,10,&outline)||
           outline.x!=10||outline.y!=20||outline.w!=140||outline.h!=200||
           stamp_drawable_box(&stamp_screen,(Box){13,0,2,1},14,10,&outline)){
            fprintf(stderr,"Falha no contorno de busca rotacionado: %u.\n",rotation);return false;
        }
    }
    RECT docked;
    if(!dock_geometry((RECT){0,0,1366,728},720,1280,&docked)||
        docked.left<0||docked.right>1366||docked.bottom>728){
        fputs("Geometria 1366 falhou.\n",stderr);return false;
    }
    HWND test_host=CreateWindowExW(0,L"STATIC",L"Teste local",WS_OVERLAPPEDWINDOW,
        0,0,1000,710,NULL,NULL,GetModuleHandleW(NULL),NULL);
    if(!test_host||!open_ui(test_host,false)){fputs("Painel nao abriu.\n",stderr);return false;}
    if(GetParent(win)!=test_host||!(GetWindowLongPtrW(win,GWL_STYLE)&WS_CHILD)){
       fputs("Painel nao ficou filho da janela.\n",stderr);return false;
    }
    int expected_controls[]={HLIST,HREC,HSTOP,HTEXT,OKAY,LIVE,TEST,NAME,YES,NO,ALIGN,HSAVEAS,HREORDER,CLICKWAIT,TESTRES,TESTSTAMP,HBLOCK,HADD_FLOW};
    /* The taller pane grows the list and keeps the footer below it. */
    RECT before_list={0},after_list={0},after_footer={0};
    GetWindowRect(item[HLIST],&before_list);
    SetWindowPos(win,NULL,0,0,EW,EH+128,SWP_NOZORDER|SWP_NOACTIVATE);
    GetWindowRect(item[HLIST],&after_list);GetWindowRect(item[HEDIT],&after_footer);
    bool height_ok=after_list.top==before_list.top&&after_list.left==before_list.left&&
        after_list.right==before_list.right&&after_list.bottom==before_list.bottom+128&&
        after_footer.top>=after_list.bottom;
    SetWindowPos(win,NULL,0,0,EW,EH,SWP_NOZORDER|SWP_NOACTIVATE);
    RECT hit_box={0,20,100,40};
    bool ok=height_ok&&visual_n==2&&drop_gap(0,hit_box,29)==0&&drop_gap(0,hit_box,30)==1&&
        drop_destination(0,0)==0&&drop_destination(0,1)==0&&drop_destination(0,2)==1&&
        drop_destination(1,0)==0&&drop_destination(1,-1)==-1;
    if(ok){
        /* Simulate a synthetic end row between two actions. */
        visual_n=3;visual_rows[1]=-2;visual_rows[2]=1;
        ok=drop_gap(0,hit_box,35)==2&&drop_gap(1,hit_box,25)==2&&
           drop_gap(1,hit_box,35)==2&&drop_destination(1,2)==1;
        visual_n=2;visual_rows[1]=1;
    }
    if(!ok)fputs("Falha no cálculo da posição entre ações.\n",stderr);
    HWND table=item[HLIST];RECT row;
    HDC windowdc=GetDC(table),memdc=CreateCompatibleDC(windowdc);
    HBITMAP map=CreateCompatibleBitmap(windowdc,520,400);
    if(memdc&&map&&ListView_GetItemRect(table,0,&row,LVIR_BOUNDS)){
        HGDIOBJ prev=SelectObject(memdc,map);
        NMLVCUSTOMDRAW cd={.nmcd={.dwDrawStage=CDDS_ITEMPREPAINT,.hdc=memdc,.dwItemSpec=0}};
        busy=true;active_row=0;
        if(draw_flow_list(&cd)!=CDRF_SKIPDEFAULT||GetPixel(memdc,row.left+1,row.bottom-2)!=RGB(17,92,174))ok=false;
        busy=false;active_row=-1;failed_row=0;
        if(draw_flow_list(&cd)!=CDRF_SKIPDEFAULT||GetPixel(memdc,row.left+1,row.bottom-2)!=RGB(175,25,38))ok=false;
        failed_row=-1;sel=0;
        if(draw_flow_list(&cd)!=CDRF_SKIPDEFAULT||GetPixel(memdc,row.left+1,row.bottom-2)!=RGB(105,52,170))ok=false;
        SelectObject(memdc,prev);
    }else ok=false;
    if(map)DeleteObject(map);
    if(memdc)DeleteDC(memdc);
    if(windowdc)ReleaseDC(table,windowdc);
    if(!ok)fputs("Falha no desenho das linhas azul/vermelha.\n",stderr);
    for(size_t i=0;i<sizeof(expected_controls)/sizeof(expected_controls[0]);i++){
        if(!item[expected_controls[i]]){fprintf(stderr,"Controle ausente %d\n",expected_controls[i]);ok=false;}
    }
    if(GetWindowLongPtrW(item[HTEXT],GWL_STYLE)&WS_DISABLED){
        fputs("Teclado desativado\n",stderr);ok=false;
    }
    sel=0;begin_detail(false);
    if((GetWindowLongPtrW(item[VARPOS],GWL_STYLE)&WS_VISIBLE)||
       (GetWindowLongPtrW(item[VARX],GWL_STYLE)&WS_VISIBLE)||
       (GetWindowLongPtrW(item[VARY],GWL_STYLE)&WS_VISIBLE))ok=false;
    SetWindowTextW(item[VARPOS],L"Invisível");
    store_fields();
    if(wcscmp(current()->vx,L"lupa")||wcscmp(current()->vy,L"lupa"))ok=false;
    bool stamp_initially_hidden=!(GetWindowLongPtrW(item[TESTSTAMP],GWL_STYLE)&WS_VISIBLE);
    test_note(L"Achou no recorte.",1);
    bool stamp_during_crop=(GetWindowLongPtrW(item[TESTSTAMP],GWL_STYLE)&WS_VISIBLE)!=0;
    stamp_test_requested=true;
    test_note(L"Não encontrado.",-1);
    bool stamp_after_miss=(GetWindowLongPtrW(item[TESTSTAMP],GWL_STYLE)&WS_VISIBLE)&&stamp_test_ready();
    test_note(L"Achou.",1);toggle_test_stamp();
    bool stamp_after_hit=stamp_on&&(GetWindowLongPtrW(item[TESTSTAMP],GWL_STYLE)&WS_VISIBLE);
    SendMessageW(win,WM_COMMAND,MAKEWPARAM(CLEAR,BN_CLICKED),0);
    bool stamp_after_clear=stamp_on||(GetWindowLongPtrW(item[TESTSTAMP],GWL_STYLE)&WS_VISIBLE);
    stamp_test_requested=true;
    test_note(L"Achou.",1);
    toggle_test_stamp();
    wchar_t area_label[32];
    GetWindowTextW(item[TESTRES],area_label,32);
    bool crop_only=stamp_on||stamp_test_ready()||
        (GetWindowLongPtrW(item[TESTSTAMP],GWL_STYLE)&WS_VISIBLE)||
        wcscmp(area_label,L"✓ Encontrado");
    clear_test();
    if(!stamp_initially_hidden||stamp_during_crop||!stamp_after_miss||!stamp_after_hit||stamp_after_clear||crop_only){
        fputs("Controle da área de busca no teste de imagem falhou.\n",stderr);ok=false;
    }
    bool img_view=(GetWindowLongPtrW(item[CROP],GWL_STYLE)&WS_VISIBLE)&&
        (GetWindowLongPtrW(item[CROP2],GWL_STYLE)&WS_VISIBLE)&&
        (GetWindowLongPtrW(item[CROP3],GWL_STYLE)&WS_VISIBLE)&&
        !(GetWindowLongPtrW(item[OCRTEXT],GWL_STYLE)&WS_VISIBLE)&&
        !(GetWindowLongPtrW(item[TEST],GWL_STYLE)&WS_VISIBLE)&&
        !(GetWindowLongPtrW(item[HSAVEAS],GWL_STYLE)&WS_VISIBLE);
    if(!IsWindowEnabled(item[IMGTEST1])||IsWindowEnabled(item[IMGTEST2])||IsWindowEnabled(item[IMGTEST3]))ok=false;
    image_test_slot=0;test_badge(L"✓ Encontrado",1);
    image_test_slot=2;test_badge(L"✕ Não encontrado",-1);
    wchar_t slot1[32],slot3[32];
    GetWindowTextW(item[IMGRES1],slot1,32);GetWindowTextW(item[IMGRES3],slot3,32);
    if(wcscmp(slot1,L"✓ Encontrado")||wcscmp(slot3,L"✕ Não encontrado"))ok=false;
    finish_detail(false);
    add(OCR);begin_detail(true);
    bool ocr_view=!(GetWindowLongPtrW(item[CROP],GWL_STYLE)&WS_VISIBLE)&&
        !(GetWindowLongPtrW(item[CROP2],GWL_STYLE)&WS_VISIBLE)&&
        !(GetWindowLongPtrW(item[CROP3],GWL_STYLE)&WS_VISIBLE)&&
        (GetWindowLongPtrW(item[TEST],GWL_STYLE)&WS_VISIBLE)&&
        (GetWindowLongPtrW(item[OCRTEXT],GWL_STYLE)&WS_VISIBLE);
    stamp_test_requested=true;
    test_note(L"Não encontrado.",-1);
    bool ocr_default=(GetWindowLongPtrW(item[TESTSTAMP],GWL_STYLE)&WS_VISIBLE)!=0;
    clear_test();tool=REGION;apply_live((Box){2,3,8,9});tool=0;
    bool ocr_before_test=(GetWindowLongPtrW(item[TESTSTAMP],GWL_STYLE)&WS_VISIBLE)!=0;
    stamp_test_requested=true;
    test_note(L"Não encontrado.",-1);
    bool ocr_after_test=(GetWindowLongPtrW(item[TESTSTAMP],GWL_STYLE)&WS_VISIBLE)&&stamp_test_ready();
    finish_detail(false);
    if(ocr_default||ocr_before_test||!ocr_after_test||
        (GetWindowLongPtrW(item[TESTSTAMP],GWL_STYLE)&WS_VISIBLE)){
        fputs("Controle da área de busca no teste de OCR falhou.\n",stderr);ok=false;
    }
    sel=1;begin_detail(false);
    SendMessageW(item[UNIT],CB_SETCURSEL,1,0);
    SendMessageW(win,WM_COMMAND,MAKEWPARAM(UNIT,CBN_SELCHANGE),(LPARAM)item[UNIT]);
    if(delay_ms(1,-1)!=1000)ok=false;
    SetWindowTextW(item[WAIT],L"2,5");
    SendMessageW(item[UNIT],CB_SETCURSEL,0,0);
    SendMessageW(win,WM_COMMAND,MAKEWPARAM(UNIT,CBN_SELCHANGE),(LPARAM)item[UNIT]);
    if(delay_ms(0,-1)!=2500)ok=false;
    SendMessageW(item[UNIT],CB_SETCURSEL,2,0);
    SendMessageW(win,WM_COMMAND,MAKEWPARAM(UNIT,CBN_SELCHANGE),(LPARAM)item[UNIT]);
    if(delay_ms(2,-1)!=60000)ok=false;
    SendMessageW(item[UNIT],CB_SETCURSEL,1,0);
    SendMessageW(win,WM_COMMAND,MAKEWPARAM(UNIT,CBN_SELCHANGE),(LPARAM)item[UNIT]);
    SetWindowTextW(item[WAIT],L"inválido");
    SendMessageW(item[WAIT],WM_KEYDOWN,VK_RETURN,0);
    SendMessageW(item[WAIT],WM_CHAR,VK_RETURN,0);
    if(!detail)ok=false;
    SetWindowTextW(item[WAIT],L"1,5");
    SendMessageW(item[WAIT],WM_KEYDOWN,VK_RETURN,(LPARAM)((UINT_PTR)1<<30));
    if(!detail)ok=false; // holding Enter must not retry an invalid edit
    SendMessageW(item[WAIT],WM_KEYUP,VK_RETURN,0);
    keycap=true;
    if(detail_enter_message(item[WAIT],WM_KEYDOWN,VK_RETURN,0)||!detail)ok=false;
    keycap=false;selecting=true;
    if(detail_enter_message(item[WAIT],WM_KEYDOWN,VK_RETURN,0)||!detail)ok=false;
    selecting=false;
    if(detail_enter_message(item[OBSERVATION],WM_KEYDOWN,VK_RETURN,0)||!detail)ok=false;
    SendMessageW(item[WAIT],WM_KEYDOWN,VK_RETURN,0);
    SendMessageW(item[WAIT],WM_CHAR,VK_RETURN,0);
    if(detail||f.s[1].ms!=1500)ok=false;
    SendMessageW(item[HLIST],WM_KEYUP,VK_RETURN,0);
    begin_detail(false);
    if(delay_ms(1,-1)!=1500)ok=false;
    finish_detail(true);
    for(int radius=2;radius<=10;radius++)for(int k=0;k<32;k++){
        int jx=0,jy=0;offset_click(&jx,&jy,radius,f.w,f.h);
        if(jx<0||jy<0||jx*jx+jy*jy>radius*radius)ok=false;
    }
    for(int type=PHONE_BACK;type<=PHONE_RECENT;type++){
        add(type);
        bool edits=list_edit_key('C',true,true)&&list_edit_key('V',true,true);
        if(!edits||f.n!=4||sel!=3||f.s[2].type!=type||f.s[3].type!=type)ok=false;
        remove_step();remove_step();
    }
    sel=0;clipboard_step(false);clipboard_step(true);
    if(f.n!=3||sel!=1||f.s[1].type!=IMAGE||f.s[1].tpl.w!=f.s[0].tpl.w||f.s[0].yes!=3)ok=false;
    remove_step();if(f.n!=2||f.s[0].yes!=2)ok=false;
    if(!img_view||!ocr_view||detail||f.s[1].ms!=1500||f.n!=2||
        !(GetWindowLongPtrW(item[HSAVEAS],GWL_STYLE)&WS_VISIBLE)){
        fputs("Menus independentes ou botão OK falharam.\n",stderr);ok=false;
    }
    sel=0;add_here(DELAY);
    if(f.n!=3||sel!=1||f.s[0].yes!=3)ok=false;
    begin_detail(true);finish_detail(false);
    if(f.n!=2||f.s[0].yes!=2)ok=false;
    add(DELAY);
    wcscpy(f.s[2].name,L"Após repetição");
    if(!reorder_rows(2,0)||f.s[1].yes!=3||
        !reorder_rows(0,2)||f.s[0].yes!=2)ok=false;
    sel=2;remove_step();
    undo_edit();
    if(f.n!=3||sel!=2||wcscmp(f.s[2].name,L"Após repetição"))ok=false;
    remove_step();
    add(LOOP);f.s[sel].loop_first=1;f.s[sel].loop_last=2;loop_place();list();
    if(f.n!=3||visual_n!=4||visual_rows[3]>=0||step_rows[2]!=2||
       reorder_rows(1,2))ok=false;
    if(end_owner(3)!=0)ok=false;
    wchar_t choice_text[100];
    SendMessageW(item[YES],CB_GETLBTEXT,2,(LPARAM)choice_text);
    if(!wcsstr(choice_text,L"Início do loop"))ok=false;
    SendMessageW(item[NO],CB_GETLBTEXT,2,(LPARAM)choice_text);
    if(!wcsstr(choice_text,L"Início do loop"))ok=false;
    select_end(0);list();
    if(selected_start()!=-1||ListView_GetNextItem(item[HLIST],-1,LVNI_SELECTED)!=3)ok=false;
    edit_list_selection();
    if(!detail||current()->type!=LOOP)ok=false;
    finish_detail(false);
    if(selected_end!=0||sel!=2)ok=false;
    add_here(DELAY);
    if(selected_end!=-1||sel!=3||f.s[0].loop_last!=3||f.n!=4)ok=false;
    remove_step();sel=0;remove_step();
    add(CLICK);if(f.n!=3||!current()||current()->type!=CLICK){fprintf(stderr,"Insercao %d %d\n",f.n,sel);ok=false;}
    SDL_SetMainReady();
    if(SDL_InitSubSystem(SDL_INIT_VIDEO))ok=false;
    else {
        screen.window=SDL_CreateWindow("teste local",0,0,160,160,SDL_WINDOW_HIDDEN);
        if(!screen.window)ok=false;
        else {
            screen.rect=(SDL_Rect){16,16,128,128};
            screen.content_size=screen.frame_size;
            offline_test=true;selecting=true;tool=PICK_POINT;scr=&screen;
            SDL_Event d={.type=SDL_MOUSEBUTTONDOWN};
            d.button.button=SDL_BUTTON_LEFT;d.button.x=56;d.button.y=72;
            SDL_Event u=d;u.type=SDL_MOUSEBUTTONUP;
            bool down_ok=sc_flow_capture_event(&screen,&d);
            bool was_drag=started_drag;
            bool up_ok=sc_flow_capture_event(&screen,&u);
            if(!down_ok||!was_drag||!up_ok||selecting||current()->xy.x!=10||current()->xy.y!=14){
                 fprintf(stderr,"Captura: down=%d drag=%d up=%d ativa=%d pos=%d,%d\n",
                    down_ok,was_drag,up_ok,selecting,current()->xy.x,current()->xy.y);
                 ok=false;
            }
            offline_test=false;
            if(!ok)fprintf(stderr,"Selecao simulada %d,%d\n",current()->xy.x,current()->xy.y);
            SDL_DestroyWindow(screen.window);screen.window=NULL;
        }
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    /* Compare the editor's typed calendar against the Windows civil clock. */
    int64_t parsed_day=-2;
    int parsed_time=-1;
    SYSTEMTIME calendar={.wYear=2028,.wMonth=2,.wDay=29};
    FILETIME date_filetime;
    wchar_t rendered_date[32];
    bool date_ok=agenda_ui_parse_date(L"", &parsed_day)&&parsed_day==-1&&
        !agenda_ui_parse_date(L"29/02/2027", &parsed_day)&&
        agenda_ui_parse_date(L"29/02/2028", &parsed_day)&&
        SystemTimeToFileTime(&calendar,&date_filetime)&&
        agenda_ui_parse_time(L"08:05", &parsed_time)&&parsed_time==485;
    if(date_ok){
        ULARGE_INTEGER ft={.LowPart=date_filetime.dwLowDateTime,.HighPart=date_filetime.dwHighDateTime};
        agenda_ui_format_date(parsed_day,rendered_date,32);
        date_ok=parsed_day==(int64_t)(ft.QuadPart/(600000000ULL*J5_SCHEDULE_DAY))&&
            !wcscmp(rendered_date,L"29/02/2028")&&!agenda_is_armed();
    }
    if(!date_ok){fputs("Falha na data local da Agenda.\n",stderr);ok=false;}
    if(!blocks_test(&screen)||!selection_history_test())ok=false;
    if(!document_destination_test()){fputs("Falha no título ou no destino digitado.\n",stderr);ok=false;}
    if(!multi_image_disk_test()){fputs("Falha ao reabrir três recortes.\n",stderr);ok=false;}
    if(!export_block_logic_test()||!export_block_file_test()){fputs("Falha ao exportar bloco como fluxo.\n",stderr);ok=false;}
    if(!large_collection_test(&screen))ok=false;
    if(!clipboard_scope_test()){fputs("Falha ao colar dentro ou fora dos blocos.\n",stderr);ok=false;}
    if(!reorder_whole_block_test()){fputs("Falha ao mover bloco inteiro.\n",stderr);ok=false;}
    if(!configured_stop_selection_test()){fputs("Falha ao manter a etapa de parada selecionada.\n",stderr);ok=false;}
    if(!import_collection_test()){fputs("Falha ao importar coleção de blocos.\n",stderr);ok=false;}
    if(!test_notes_and_capture()){fputs("Falha no teste de observações e percurso A/B.\n",stderr);ok=false;}
    if(!delete_selection_test()){fputs("Falha ao excluir ações consecutivas.\n",stderr);ok=false;}
    if(!diag_test()){fputs("Falha na retenção de capturas locais.\n",stderr);ok=false;}
    if(!agent_bridge_test()||!muse_bridge_test()||!agent_reconnection_test()){fputs("Falha na integração local dos dois agentes ou na cópia entre blocos.\n",stderr);ok=false;}
    sc_flow_close();DestroyWindow(test_host);clear_undo();
    return ok&&flow_loop_test()&&unlimited_playback_test();
}


bool sc_flow_test_ocr(void) {
    w=460;h=92;
    BITMAPINFO info={.bmiHeader={.biSize=sizeof(BITMAPINFOHEADER),.biWidth=w,
        .biHeight=-h,.biPlanes=1,.biBitCount=32,.biCompression=BI_RGB}};
    void *bits=NULL;
    HDC dc=CreateCompatibleDC(NULL);
    HBITMAP bmp=dc?CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,NULL,0):NULL;
    if(!bmp||!bits){if(dc)DeleteDC(dc);return false;}
    HGDIOBJ old=SelectObject(dc,bmp);
    RECT r={0,0,w,h};FillRect(dc,&r,(HBRUSH)GetStockObject(WHITE_BRUSH));
    HFONT font=CreateFontW(-32,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
       OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Arial");
    HGDIOBJ prev=SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(0,0,0));
    TextOutW(dc,16,25,L"Pontas de Flecha 100",20);GdiFlush();
    memcpy(pixels,bits,w*h*sizeof(uint32_t));
    SelectObject(dc,prev);DeleteObject(font);SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
    if(!ocr_launch((Box){10,5,440,80},false,true))return false;
    wchar_t result[8193];int status;Box point;
    do {Sleep(35);status=ocr_collect(result,8193,L"Pontas de Flecha 100",&point);}while(!status);
    if(status<0||!text_contains(result,L"Pontas de Flecha 100")||
       point.w!=1||point.x<70||point.x>160||point.y<28||point.y>60||
       text_contains(result,L"Dia de Sorte"))return false;

    const Box roi={50,30,100,100};
    const wchar_t *target=L"Café azul";
    const char *fixture[]={
        "5\t1\t1\t1\t1\t1\t10\t10\t20\t12\t95\tcafe\n",
        "5\t1\t1\t1\t1\t2\t34\t10\t22\t12\t95\tAZUL\n",
        "5\t1\t1\t2\t1\t1\t10\t40\t20\t12\t95\tCAFE\n",
        "5\t1\t1\t2\t1\t2\t34\t40\t22\t12\t95\tazul\n",
    };
    OcrSpan span;
    if(!ocr_span_init(&span,target))return false;
    for(int i=0;i<4;i++){
        char row[100];
        strcpy(row,fixture[i]);
        if(!ocr_span_row(&span,row,roi))return false;
        if(i==1&&(span.hits!=1||span.point.x!=60||span.point.y!=38))return false;
    }
    if(span.hits!=2)return false;
    if(!ocr_span_init(&span,L"fé azul"))return false;
    for(int i=0;i<2;i++){
        char row[100];
        strcpy(row,fixture[i]);
        if(!ocr_span_row(&span,row,roi))return false;
    }
    return span.hits==0;
}
