/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
/* Draw only in the unused left and right margins, never over the phone or editor. */
enum { SC_MATRIX_PERIOD_MS=68, SC_MATRIX_CELL=11, SC_MATRIX_TRAIL=7, SC_MATRIX_COLUMNS=25 };

static unsigned
sc_matrix_regions(SDL_Rect video, SDL_Rect nav, int dw, int dh, int panel, SDL_Rect out[2]) {
    int right=nav.w>0?MIN(dw,nav.x):dw;
    if(dw<=0||dh<=0||right<=0||panel<0||video.x<panel||video.y<0||video.w<=0||video.h<=0||
       video.x>right||video.y>dh||video.w>right-video.x||video.h>dh-video.y)
        return 0;
    int edge=video.x+video.w;
    SDL_Rect candidates[]={{panel,0,video.x-panel,dh},{edge,0,right-edge,dh}};
    unsigned n=0;
    for(unsigned i=0;i<2;i++){
        if(candidates[i].w>=8&&candidates[i].h>=11)out[n++]=candidates[i];
    }
    return n;
}

static unsigned
sc_screen_matrix_regions(struct sc_screen *screen,SDL_Rect out[2]) {
    if(!screen->window)return 0;
    int w,h;
    SDL_GL_GetDrawableSize(screen->window,&w,&h);
    int ww,wh;
    SDL_GetWindowSize(screen->window,&ww,&wh);
    if(ww<=0||w<=0)return 0;
    int panel=(int)((int64_t)sc_flow_panel_width(screen)*w/ww);
    return sc_matrix_regions(screen->rect,screen->nav_rail,w,h,panel,out);
}

static uint32_t
sc_matrix_hash(uint32_t x) {
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;
    return x^(x>>16);
}

/* 3x5 glyphs: digits and compact terminal symbols, with no font dependency. */
static const uint16_t sc_matrix_glyphs[]={
    0x7b6f,0x2492,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,
    0x7bef,0x7bcf,0x2bed,0x6bae,0x7b27,0x6b6e,0x79e7,0x25a2,
    0x1c70,0x6db0,0x2a2a,0x2972
};

static unsigned
sc_matrix_glyph(SDL_Rect *pixels,SDL_Rect area,int x,int y,uint16_t glyph) {
    unsigned n=0;
    for(unsigned i=0;i<15;i++){
        if(!(glyph&(1u<<(14-i))))continue;
        int left=x+(int)(i%3)*2,top=y+(int)(i/3)*2;
        int x0=MAX(left,area.x),x1=MIN(left+2,area.x+area.w);
        int y0=MAX(top,area.y),y1=MIN(top+2,area.y+area.h);
        if(x1>x0&&y1>y0)pixels[n++]=(SDL_Rect){x0,y0,x1-x0,y1-y0};
    }
    return n;
}

static void
sc_screen_draw_matrix(struct sc_screen *screen) {
    SDL_Rect areas[2];
    unsigned n=sc_screen_matrix_regions(screen,areas);
    if(!n)return;
    SDL_Renderer *r=screen->renderer;
    uint8_t red=0,green=0,blue=0,alpha=255;
    SDL_GetRenderDrawColor(r,&red,&green,&blue,&alpha);
    uint32_t now=SDL_GetTicks();
    static const uint8_t shades[SC_MATRIX_TRAIL][3]={
        {153,251,163},{31,177,63},{19,140,47},{11,108,35},
        {6,81,23},{4,55,14},{2,32,9}
    };
    /* Batch all glyph rectangles by shade, at most seven renderer calls. */
    SDL_Rect pixels[2*SC_MATRIX_COLUMNS*15];
    for(unsigned tail=0;tail<SC_MATRIX_TRAIL;tail++){
        unsigned count=0;
        for(unsigned j=0;j<n;j++){
            SDL_Rect area=areas[j];
            int pitch=MAX(SC_MATRIX_CELL,area.w/SC_MATRIX_COLUMNS);
            for(int col=0;col<SC_MATRIX_COLUMNS;col++){
                int x=area.x+2+col*pitch;
                if(x+6>area.x+area.w)break;
                uint32_t seed=sc_matrix_hash((uint32_t)col+79*j+991);
                int period=area.h+SC_MATRIX_TRAIL*SC_MATRIX_CELL+45+(int)(seed%65);
                int phase=(int)((now/(17+(seed%29))+seed%(uint32_t)period)%(uint32_t)period);
                int y=area.y+phase-(int)tail*SC_MATRIX_CELL;
                if(y+10<=area.y||y>=area.y+area.h)continue;
                unsigned digit=sc_matrix_hash(seed+tail*47+(now/170))%(sizeof(sc_matrix_glyphs)/sizeof(*sc_matrix_glyphs));
                count+=sc_matrix_glyph(&pixels[count],area,x,y,sc_matrix_glyphs[digit]);
            }
        }
        if(count){
            SDL_SetRenderDrawColor(r,shades[tail][0],shades[tail][1],shades[tail][2],255);
            SDL_RenderFillRects(r,pixels,(int)count);
        }
    }
    SDL_SetRenderDrawColor(r,red,green,blue,alpha);
}
