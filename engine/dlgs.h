/* ---- the small windows of Studio: colour picker, GUI designer, terrain generator, credits ----
   Each one is a window of its own that stops the editor until it is closed. All text goes through
   the same translation as the rest of the program (T). */
#include "logo.h"
#include "terrain.h"
API int SetScrollRange(H,int,int,int,int); API int SetScrollPos(H,int,int,int); API int GetWindowRect(H,RECT_*);
API int IntersectClipRect(H,int,int,int,int); API H BeginPaint(H,void*); API int EndPaint(H,const void*);
API int BitBlt(H,int,int,int,int,H,int,int,DW);

static H dl_font, dl_bold;
static const char *dl_reg[12]; static int dl_nreg;
static int dl_len(const char *s){ int n=0; while(s[n]) n++; return n; }
static void dl_init(void){
    if(dl_font) return;
    dl_font=GetStockObject(17);
    dl_bold=CreateFontA(-18,0,0,0,700,0,0,0,1,0,0,0,0,"Segoe UI");
    if(!dl_bold) dl_bold=dl_font;
}
static H dl_child(H parent,const char *cls,const char *text,DW style,int id,int x,int y,int w,int h,DW ex){
    H c=CreateWindowExA(ex,cls,text,0x50000000|style,x,y,w,h,parent,(H)(U64)id,GetModuleHandleA(0),0);
    SendMessageA(c,0x30,(U64)dl_font,0);                       /* the standard dialog font */
    return c;
}
/* a window with a caption, centred on the owner; client size cw x ch */
static H dl_window(H owner,const char *cls,WNDPROC proc,const char *title,int cw,int ch){
    dl_init();
    int known=0; for(int i=0;i<dl_nreg;i++) if(same(dl_reg[i],cls)) known=1;
    H inst=GetModuleHandleA(0);
    if(!known && dl_nreg<12){
        WNDCLASSA_ c={0}; c.proc=proc; c.inst=inst; c.cls=cls; c.cursor=LoadCursorA(0,(const char*)32512); c.brush=(H)16;
        c.icon=LoadIconA(inst,(const char*)1);
        RegisterClassA(&c); dl_reg[dl_nreg++]=cls;
    }
    DW st=0x80C80000;                                          /* popup, caption, close box */
    RECT_ r={0,0,cw,ch}; AdjustWindowRect(&r,st,0);
    RECT_ pr; GetWindowRect(owner,&pr);
    int x=pr.l+((pr.r-pr.l)-(r.r-r.l))/2, y=pr.t+((pr.b-pr.t)-(r.b-r.t))/2; if(x<0) x=0; if(y<0) y=0;
    return CreateWindowExA(0,cls,title,st,x,y,r.r-r.l,r.b-r.t,owner,0,inst,0);
}
static void dl_modal(H w,H owner,volatile int *done){
    *done=0; EnableWindow(owner,0); ShowWindow(w,5);
    while(!*done && running){
        MSG_ m;
        while(PeekMessageA(&m,0,0,0,1)){ if(m.message==0x0012){ running=0; *done=1; } TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(8);
    }
    EnableWindow(owner,1); DestroyWindow(w); SetFocus(owner);
}
static void dl_text(H dc,int x,int y,const char *s,unsigned c,H f){
    SelectObject(dc,f); SetBkMode(dc,1); SetTextColor(dc,bgr(c)); TextOutA(dc,x,y,s,dl_len(s));
}
static int dl_width(H dc,const char *s,H f){ long sz[2]; SelectObject(dc,f); GetTextExtentPoint32A(dc,s,dl_len(s),sz); return (int)sz[0]; }
static char *dl_num(char *p,int v){ if(v<0){ *p++='-'; v=-v; } p=num(p,v); *p=0; return p; }
static void dl_frame(H dc,int x,int y,int w,int h,int t,unsigned c){
    hud_fill(dc,x,y,w,t,c); hud_fill(dc,x,y+h-t,w,t,c); hud_fill(dc,x,y,t,h,c); hud_fill(dc,x+w-t,y,t,h,c);
}

/* ================= the colour picker: 72 colours, recent colours, red/green/blue sliders, a code ================= */
#define CP_W 440
#define CP_H 372
static unsigned cp_rgb, cp_old, cp_pal[72], cp_recent[16]; static int cp_nrecent, cp_pal_ok;
static H cp_win, cp_sb[3], cp_ed[3], cp_hex; static int cp_busy, cp_ok;
static volatile int cp_done;
static unsigned hsv_rgb(float h,float s,float v){
    float hh=h/60; int i=(int)hh; float f=hh-(float)i, p=v*(1-s), q=v*(1-s*f), t=v*(1-s*(1-f)), r,g,b;
    switch(i%6){ case 0: r=v;g=t;b=p; break; case 1: r=q;g=v;b=p; break; case 2: r=p;g=v;b=t; break;
                 case 3: r=p;g=q;b=v; break; case 4: r=t;g=p;b=v; break; default: r=v;g=p;b=q; }
    return ((unsigned)(r*255+.5f)<<16)|((unsigned)(g*255+.5f)<<8)|(unsigned)(b*255+.5f);
}
static void cp_make_pal(void){
    if(cp_pal_ok) return; cp_pal_ok=1;
    for(int i=0;i<12;i++){ unsigned v=(unsigned)(i*255/11); cp_pal[i]=v<<16|v<<8|v; }                    /* black to white */
    static const float SV[4][2]={{1,.55f},{1,1},{.55f,1},{.28f,.96f}};
    for(int r=0;r<4;r++) for(int i=0;i<12;i++) cp_pal[12+r*12+i]=hsv_rgb((float)(i*30),SV[r][0],SV[r][1]);
    static const unsigned EARTH[12]={0x8B4513,0xA0522D,0xCD853F,0xDEB887,0xF5DEB3,0xFFE4C4,0xFFDAB9,0x556B2F,0x2F4F4F,0x708090,0x800000,0x000080};
    for(int i=0;i<12;i++) cp_pal[60+i]=EARTH[i];
}
static void cp_sync(int skip){                                   /* skip: the box being typed in (0..2 numbers, 3 the code) */
    cp_busy=1;
    for(int k=0;k<3;k++){
        int v=(int)((cp_rgb>>(16-8*k))&255);
        SetScrollPos(cp_sb[k],2,v,1);
        if(skip!=k){ char s[8]; dl_num(s,v); SetWindowTextA(cp_ed[k],s); }
    }
    if(skip!=3){ char s[10]; const char *hx="0123456789ABCDEF"; s[0]='#'; for(int i=0;i<6;i++) s[1+i]=hx[(cp_rgb>>(20-4*i))&15]; s[7]=0; SetWindowTextA(cp_hex,s); }
    cp_busy=0;
    InvalidateRect(cp_win,0,1);
}
#define CP_GX 12
#define CP_GY 12
#define CP_RY 206
static I64 cp_proc(H w,unsigned m,U64 wp,I64 lp){
    int x=(short)(lp&0xffff), y=(short)((lp>>16)&0xffff);
    switch(m){
    case 0x000F: {
        char ps[80] __attribute__((aligned(8)));
        H dc=BeginPaint(w,ps);
        for(int i=0;i<72;i++){
            int sx=CP_GX+(i%12)*28, sy=CP_GY+(i/12)*28;
            hud_fill(dc,sx,sy,26,26,cp_pal[i]);
            if(cp_pal[i]==cp_rgb) dl_frame(dc,sx-2,sy-2,30,30,2,0x000000);
        }
        dl_text(dc,CP_GX,CP_RY-20,"Recent colours",0x202020,dl_font);
        for(int i=0;i<16;i++){
            int sx=CP_GX+i*22;
            hud_fill(dc,sx,CP_RY,20,20,i<cp_nrecent?cp_recent[i]:0xD0D0D0);
            if(i<cp_nrecent && cp_recent[i]==cp_rgb) dl_frame(dc,sx-1,CP_RY-1,22,22,2,0x000000);
        }
        dl_text(dc,364,6,"New",0x202020,dl_font);
        hud_fill(dc,362,24,68,44,cp_rgb); hud_fill(dc,362,68,68,44,cp_old);
        dl_frame(dc,361,23,70,90,1,0x606060);
        dl_text(dc,364,114,"Current",0x202020,dl_font);
        dl_text(dc,CP_GX,246,"Red",0xC00000,dl_font); dl_text(dc,CP_GX,272,"Green",0x008000,dl_font); dl_text(dc,CP_GX,298,"Blue",0x0000C0,dl_font);
        dl_text(dc,CP_GX,334,"Code",0x202020,dl_font);
        EndPaint(w,ps); return 0; }
    case 0x0201:
        if(x>=CP_GX && y>=CP_GY){
            int c=(x-CP_GX)/28, r=(y-CP_GY)/28;
            if(c<12 && r<6 && (x-CP_GX)%28<26 && (y-CP_GY)%28<26){ cp_rgb=cp_pal[r*12+c]; cp_sync(-1); return 0; }
        }
        if(y>=CP_RY && y<CP_RY+20 && x>=CP_GX){ int i=(x-CP_GX)/22; if(i<cp_nrecent && (x-CP_GX)%22<20){ cp_rgb=cp_recent[i]; cp_sync(-1); } }
        return 0;
    case 0x0114: {                                                   /* a slider moved */
        int k=-1; for(int i=0;i<3;i++) if(cp_sb[i]==(H)lp) k=i;
        if(k<0) return 0;
        int sh=16-8*k, cur=(int)((cp_rgb>>sh)&255), code=(int)(wp&0xffff), v=cur;
        if(code==0) v=cur-1; else if(code==1) v=cur+1; else if(code==2) v=cur-16; else if(code==3) v=cur+16;
        else if(code==4 || code==5) v=(int)((wp>>16)&0xffff); else if(code==6) v=0; else if(code==7) v=255; else return 0;
        v=v<0?0:v>255?255:v;
        cp_rgb=(cp_rgb&~(255u<<sh))|((unsigned)v<<sh); cp_sync(-1); return 0; }
    case 0x0111: {
        int id=(int)(wp&0xffff), code=(int)((wp>>16)&0xffff);
        if(id==1 && code==0){ cp_ok=1; cp_done=1; return 0; }
        if(id==2 && code==0){ cp_done=1; return 0; }
        if(code==0x300 && !cp_busy){
            char s[24]; GetWindowTextA((H)lp,s,sizeof s);
            if(id>=7011 && id<=7013){
                float v; if(parse_number(s,&v)){ int k=id-7011, sh=16-8*k, n=(int)(v<0?0:v>255?255:v+.5f); cp_rgb=(cp_rgb&~(255u<<sh))|((unsigned)n<<sh); cp_sync(k); }
            } else if(id==7020){
                char t[24]; int n=0; if(s[0]!='#') t[n++]='#'; for(int i=0;s[i] && n<20;i++) t[n++]=s[i]; t[n]=0;
                unsigned c; if(gui_parse_colour(t,&c)){ cp_rgb=c; cp_sync(3); }
            }
        }
        return 0; }
    case 0x0010: cp_done=1; return 0;
    }
    return DefWindowProcA(w,m,wp,lp);
}
/* asks for a colour (0xRRGGBB); returns 1 if the person pressed OK */
static int pick_colour(unsigned *rgb_){
    cp_make_pal(); cp_rgb=cp_old=*rgb_&0xFFFFFF; cp_ok=0;
    H owner=GetForegroundWindow(); if(!owner) owner=wnd;
    cp_win=dl_window(wnd,"povcolour",cp_proc,"Colour",CP_W,CP_H);
    for(int k=0;k<3;k++){
        cp_sb[k]=dl_child(cp_win,"SCROLLBAR","",0,7001+k,56,246+k*26,240,18,0); SetScrollRange(cp_sb[k],2,0,255,0);
        cp_ed[k]=dl_child(cp_win,"EDIT","",0x80,7011+k,308,244+k*26,48,22,0x200);
    }
    cp_hex=dl_child(cp_win,"EDIT","",0x80,7020,56,330,100,22,0x200);
    dl_child(cp_win,"BUTTON","OK",0x1,1,252,326,84,28,0);
    dl_child(cp_win,"BUTTON","Cancel",0,2,344,326,84,28,0);
    cp_sync(-1);
    dl_modal(cp_win,wnd,&cp_done);
    release_input();
    if(!cp_ok) return 0;
    *rgb_=cp_rgb;
    int at=-1; for(int i=0;i<cp_nrecent;i++) if(cp_recent[i]==cp_rgb) at=i;
    if(at<0){ if(cp_nrecent<16) cp_nrecent++; at=cp_nrecent-1; }
    for(int i=at;i>0;i--) cp_recent[i]=cp_recent[i-1];
    cp_recent[0]=cp_rgb;
    return 1;
}

/* ================= the terrain generator ================= */
static H tg_win, tg_sb[2], tg_info[2], tg_seed, tg_chk;
static volatile int tg_done; static int tg_go, tg_scale=5, tg_hgt=5, tg_replace; static unsigned tg_seedv=12345;
static void tg_labels(void){
    char s[80], *p; int n=tg_tiles(tg_scale);
    p=dl_num(s,n); p=put(p," x "); p=dl_num(p,n); p=put(p," "); p=put(p,T("tiles")); p=put(p,"  =  "); p=dl_num(p,n*TG_TILE); p=put(p," x "); p=dl_num(p,n*TG_TILE); p=put(p," "); p=put(p,T("units")); *p=0;
    SetWindowTextA(tg_info[0],s);
    p=put(s,T("up to ")); p=dl_num(p,tg_hgt*3+1); p=put(p," "); p=put(p,T("units")); *p=0;
    SetWindowTextA(tg_info[1],s);
}
static I64 tg_proc(H w,unsigned m,U64 wp,I64 lp){
    switch(m){
    case 0x0114: {
        int k= tg_sb[0]==(H)lp ? 0 : tg_sb[1]==(H)lp ? 1 : -1; if(k<0) return 0;
        int cur= k==0 ? tg_scale : tg_hgt, code=(int)(wp&0xffff), v=cur;
        if(code==0||code==2) v=cur-1; else if(code==1||code==3) v=cur+1; else if(code==4||code==5) v=(int)((wp>>16)&0xffff); else if(code==6) v=1; else if(code==7) v=10; else return 0;
        v=v<1?1:v>10?10:v; if(k==0) tg_scale=v; else tg_hgt=v;
        SetScrollPos(tg_sb[k],2,v,1); tg_labels(); return 0; }
    case 0x0111: {
        int id=(int)(wp&0xffff), code=(int)((wp>>16)&0xffff);
        if(code!=0) return 0;
        if(id==1){
            char t[24]; float v=0; GetWindowTextA(tg_seed,t,sizeof t); parse_number(t,&v); tg_seedv=(unsigned)(v<0?0:v>4e9f?4e9f:v);
            tg_replace=(int)SendMessageA(tg_chk,0xF0,0,0)==1; tg_go=1; tg_done=1;
        }
        else if(id==2) tg_done=1;
        else if(id==3){ I64 t; QueryPerformanceCounter(&t); char s[16]; dl_num(s,(int)((unsigned)(t^(t>>17))%1000000u)); SetWindowTextA(tg_seed,s); }
        return 0; }
    case 0x0010: tg_done=1; return 0;
    case 0x000F: {
        char ps[80] __attribute__((aligned(8))); H dc=BeginPaint(w,ps);
        dl_text(dc,14,16,"Size",0x202020,dl_font); dl_text(dc,14,52,"Height",0x202020,dl_font); dl_text(dc,14,90,"Seed",0x202020,dl_font);
        EndPaint(w,ps); return 0; }
    }
    return DefWindowProcA(w,m,wp,lp);
}
static void terrain_dialog(void){
    tg_go=0;
    tg_win=dl_window(wnd,"povterrain",tg_proc,"Terrain generator",420,262);
    tg_sb[0]=dl_child(tg_win,"SCROLLBAR","",0,4001,80,14,170,18,0); SetScrollRange(tg_sb[0],2,1,10,0); SetScrollPos(tg_sb[0],2,tg_scale,1);
    tg_sb[1]=dl_child(tg_win,"SCROLLBAR","",0,4002,80,50,170,18,0); SetScrollRange(tg_sb[1],2,1,10,0); SetScrollPos(tg_sb[1],2,tg_hgt,1);
    tg_info[0]=dl_child(tg_win,"STATIC","",0,0,258,16,156,34,0);
    tg_info[1]=dl_child(tg_win,"STATIC","",0,0,258,52,156,20,0);
    tg_seed=dl_child(tg_win,"EDIT","12345",0x80,4003,80,88,110,22,0x200);
    dl_child(tg_win,"BUTTON","Random",0,3,200,86,90,26,0);
    tg_chk=dl_child(tg_win,"BUTTON","Replace the baseplate",0x3,4004,14,124,300,22,0);
    SendMessageA(tg_chk,0xF1,1,0);
    dl_child(tg_win,"STATIC","The landscape is made of ordinary blocks in a model called Terrain. Generating again replaces it. A bigger size makes a bigger world.",0,0,14,154,392,44,0);
    dl_child(tg_win,"BUTTON","Generate",0x1,1,214,214,92,30,0);
    dl_child(tg_win,"BUTTON","Cancel",0,2,314,214,92,30,0);
    tg_labels();
    dl_modal(tg_win,wnd,&tg_done);
    release_input();
    if(!tg_go) return;
    int made=terrain_generate(tg_scale,tg_hgt,tg_seedv,tg_replace);
    if(!made){ warn("Out of memory: that does not fit."); fill_list(); dirty=1; return; }
    int n=tg_tiles(tg_scale); float top=(float)tg_hgt*3.f+1;
    G.pos=V(0,top+(float)n*TG_TILE*.3f+6,-(float)n*TG_TILE*.62f); G.yaw=0; G.pitch=.5f; clamp_view();
    modified=1; lighting_open=0; fill_list(); dirty=1; still=0;
}

/* ================= credits ================= */
#define CR_W 560
#define CR_H 430
static H cr_dc; static volatile int cr_done;
static void cr_pair(H dc,int y,const char *name,const char *role){
    char r[120]; char *p=put(r,"  -  "); p=put(p,T(role)); *p=0;
    int wn=dl_width(dc,name,dl_bold), wr=dl_width(dc,r,dl_font), x=(CR_W-wn-wr)/2;
    dl_text(dc,x,y,name,0xFFE070,dl_bold);
    dl_text(dc,x+wn,y+1,r,0xC8C8C8,dl_font);
}
static I64 cr_proc(H w,unsigned m,U64 wp,I64 lp){
    switch(m){
    case 0x000F: {
        char ps[80] __attribute__((aligned(8))); H dc=BeginPaint(w,ps);
        hud_fill(dc,0,0,CR_W,CR_H,0x181818);
        if(cr_dc) AlphaBlend(dc,(CR_W-LOGO_W)/2,18,LOGO_W,LOGO_H,cr_dc,0,0,LOGO_W,LOGO_H,0x01FF0000u);
        const char *t="Made with love by:";
        dl_text(dc,(CR_W-dl_width(dc,t,dl_bold))/2,250,t,0xFFFFFF,dl_bold);
        cr_pair(dc,296,"Volodimir Sholia","almost everything in the engine");
        cr_pair(dc,334,"KaprriX","3d models for the studio and client");
        EndPaint(w,ps); return 0; }
    case 0x0111: if((wp&0xffff)==2 || (wp&0xffff)==1) cr_done=1; return 0;
    case 0x0010: cr_done=1; return 0;
    }
    return DefWindowProcA(w,m,wp,lp);
}
static void credits_window(void){
    H win=dl_window(wnd,"povcredits",cr_proc,"Credits",CR_W,CR_H);
    H wdc=GetDC(win); cr_dc=CreateCompatibleDC(wdc);
    BMI_ bi={0}; bi.size=40; bi.w=LOGO_W; bi.h=-LOGO_H; bi.planes=1; bi.bits=32;
    unsigned *px=0; H bmp=CreateDIBSection(wdc,&bi,0,(void**)&px,0,0);
    if(bmp && px){ for(int i=0;i<LOGO_W*LOGO_H;i++) px[i]=LOGO_PX[i]; SelectObject(cr_dc,bmp); } else { DeleteDC(cr_dc); cr_dc=0; }
    dl_child(win,"BUTTON","Close",0x1,2,CR_W/2-50,CR_H-56,100,30,0);
    dl_modal(win,wnd,&cr_done);
    if(cr_dc){ DeleteDC(cr_dc); cr_dc=0; }
    if(bmp) DeleteObject(bmp);
    release_input();
}


/* ================= Render: one slow, realistic picture, drawn row by row ================= */
#define RV_W 800
#define RV_H 450
static H rv_win, rv_dc, rv_bmp, rv_res, rv_qual, rv_go, rv_save, rv_info;
static unsigned *rv_px; static volatile int rv_done;
static int rv_state;                       /* 0 nothing yet, 1 drawing, 2 finished or stopped */
static int rv_mask, rv_sx, rv_sy;          /* which worker threads were started; size of the preview */
static I64 rv_t0, rv_freq, rv_last;
static const int RV_SIZE[4][2]={{640,360},{960,540},{1280,720},{1920,1080}};
static const int RV_SPP[4]={16,64,256,1024};
static void rv_preview(void){              /* the picture so far, scaled to fit the window */
    if(!rv_px) return;
    int w=hq_w, h=hq_h; rv_sx=RV_W; rv_sy=w ? RV_W*h/w : RV_H; if(rv_sy>RV_H){ rv_sy=RV_H; rv_sx=h ? RV_H*w/h : RV_W; }
    for(int y=0;y<RV_H;y++) for(int x=0;x<RV_W;x++){
        unsigned c=0x181818;
        if(x<rv_sx && y<rv_sy) c=hq_img[(y*h/rv_sy)*HQ_MAXW+(x*w/rv_sx)];
        rv_px[y*RV_W+x]=c;
    }
    RECT_ r={16,12,16+RV_W,12+RV_H}; InvalidateRect(rv_win,&r,0);
}
static void rv_text(void){
    char s[160], *p=s; I64 now; QueryPerformanceCounter(&now);
    int secs=(int)((now-rv_t0)/rv_freq);
    long nx=hq_next; if(nx>hq_h) nx=hq_h; int pct= hq_h ? (int)(nx*100/hq_h) : 0;
    if(rv_state==0) p=put(p,T("Choose the size and the quality, then press Start."));
    else {
        p=put(p,T(rv_state==1?"Drawing...":hq_end<hq_h?"Stopped.":"Finished.")); p=put(p," "); p=dl_num(p,pct); p=put(p,"%   ");
        p=dl_num(p,secs/60); p=put(p,":"); if(secs%60<10) p=put(p,"0"); p=dl_num(p,secs%60);
        if(rv_state==1 && pct>2){ int left=secs*(100-pct)/pct; p=put(p,"   ("); p=dl_num(p,left/60); p=put(p,":"); if(left%60<10) p=put(p,"0"); p=dl_num(p,left%60); p=put(p," "); p=put(p,T("left")); p=put(p,")"); }
    }
    *p=0; SetWindowTextA(rv_info,s);
}
static void rv_controls(void){
    EnableWindow(rv_res,rv_state!=1); EnableWindow(rv_qual,rv_state!=1); EnableWindow(rv_save,rv_state!=1 && rv_state!=0);
    SetWindowTextA(rv_go,T(rv_state==1?"Stop":"Start"));
}
static int rv_workers_running(void){
    int n=0; for(int i=1;i<nthreads;i++) if(rv_mask&(1<<i)){ if(WaitForSingleObject(done[i],0)==0) rv_mask&=~(1<<i); else n++; }
    return n;
}
static void rv_start(void){
    int r=(int)SendMessageA(rv_res,0x147,0,0), q=(int)SendMessageA(rv_qual,0x147,0,0);
    if(r<0||r>3) r=2; if(q<0||q>3) q=1;
    int was=fast; fast=0;
    hq_begin(RV_SIZE[r][0],RV_SIZE[r][1],RV_SPP[q]);
    fast=was;
    hq_end=hq_h; hq_next=0; hq_job=1; rv_mask=0; rv_state=1;
    int use= n_mesh>0 ? 2 : nthreads;                              /* models share some variables: one worker only */
    for(int i=1;i<nthreads && i<use;i++){ rv_mask|=1<<i; SetEvent(go[i]); }
    QueryPerformanceCounter(&rv_t0); rv_last=rv_t0;
    rv_controls(); rv_preview(); rv_text();
}
static void rv_stop(void){
    hq_end=0;                                                      /* workers finish the row they are on and stop */
    while(rv_workers_running()) Sleep(5);
    hq_end= (int)hq_next<hq_h ? (int)hq_next : hq_h; hq_job=0;
    rv_state=2; rv_controls(); rv_preview(); rv_text();
}
static void rv_save_png(void){
    char name[520]; name[0]=0;
    if(!ask_path(name,1,3)) return;
    if(!make_buffer(png_size(hq_w,hq_h))){ warn("Out of memory."); return; }
    int n=png_make((unsigned char*)filebuf,hq_w,hq_h);
    write_all(name,n);
    drop_buffer();
}
static I64 rv_proc(H w,unsigned m,U64 wp,I64 lp){
    switch(m){
    case 0x0111: {
        int id=(int)(wp&0xffff), code=(int)((wp>>16)&0xffff);
        if(code!=0) return 0;
        if(id==1){ if(rv_state==1) rv_stop(); else rv_start(); }
        else if(id==3) rv_save_png();
        else if(id==2){ if(rv_state==1) rv_stop(); rv_done=1; }
        return 0; }
    case 0x0010: if(rv_state==1) rv_stop(); rv_done=1; return 0;
    case 0x000F: {
        char ps[80] __attribute__((aligned(8))); H dc=BeginPaint(w,ps);
        if(rv_dc) BitBlt(dc,16,12,RV_W,RV_H,rv_dc,0,0,0x00CC0020);
        EndPaint(w,ps); return 0; }
    }
    return DefWindowProcA(w,m,wp,lp);
}
static void render_window(void){
    int cw=RV_W+32, ch=RV_H+112;
    rv_win=dl_window(wnd,"povrender",rv_proc,"Render",cw,ch);
    H wdc=GetDC(rv_win); rv_dc=CreateCompatibleDC(wdc);
    BMI_ bi={0}; bi.size=40; bi.w=RV_W; bi.h=-RV_H; bi.planes=1; bi.bits=32;
    rv_bmp=CreateDIBSection(wdc,&bi,0,(void**)&rv_px,0,0);
    if(rv_bmp && rv_px) SelectObject(rv_dc,rv_bmp); else { rv_px=0; DeleteDC(rv_dc); rv_dc=0; }
    int y=RV_H+24;
    dl_child(rv_win,"STATIC","Size",0,0,16,y+4,40,20,0);
    rv_res=dl_child(rv_win,"COMBOBOX","",0x3|0x200000,4001,60,y,130,200,0);
    dl_child(rv_win,"STATIC","Quality",0,0,204,y+4,56,20,0);
    rv_qual=dl_child(rv_win,"COMBOBOX","",0x3|0x200000,4002,264,y,170,200,0);
    add_choice(rv_res,"640 x 360 (small)"); add_choice(rv_res,"960 x 540"); add_choice(rv_res,"1280 x 720 (HD)"); add_choice(rv_res,"1920 x 1080 (Full HD)");
    add_choice(rv_qual,"Draft (16 rays per pixel)"); add_choice(rv_qual,"Good (64)"); add_choice(rv_qual,"Excellent (256)"); add_choice(rv_qual,"Maximum (1024, very slow)");
    SendMessageA(rv_res,0x14E,2,0); SendMessageA(rv_qual,0x14E,1,0);
    rv_go=dl_child(rv_win,"BUTTON","Start",0x1,1,cw-340,y-2,100,30,0);
    rv_save=dl_child(rv_win,"BUTTON","Save picture...",0,3,cw-232,y-2,120,30,0);
    dl_child(rv_win,"BUTTON","Close",0,2,cw-104,y-2,88,30,0);
    rv_info=dl_child(rv_win,"STATIC","",0,0,16,y+42,cw-32,20,0);
    dl_child(rv_win,"STATIC","Shows every ray of light: soft shadows, reflections, glass, colour from the sky. Slow but beautiful. Close this window any time.",0,0,16,y+62,cw-32,20,0);
    QueryPerformanceFrequency(&rv_freq); QueryPerformanceCounter(&rv_t0);
    rv_state=0; hq_job=0; hq_w=RV_SIZE[2][0]; hq_h=RV_SIZE[2][1];
    for(int yy=0;yy<RV_H;yy++) for(int x=0;x<RV_W && rv_px;x++) rv_px[yy*RV_W+x]=0x181818;
    rv_controls(); rv_text();
    /* the window loop: messages, and (with one core) the rows themselves */
    rv_done=0; EnableWindow(wnd,0); ShowWindow(rv_win,5);
    while(!rv_done && running){
        MSG_ mg;
        while(PeekMessageA(&mg,0,0,0,1)){ if(mg.message==0x0012){ running=0; rv_done=1; } TranslateMessage(&mg); DispatchMessageA(&mg); }
        if(rv_state==1){
            if(nthreads<2){
                int y=(int)__atomic_fetch_add(&hq_next,1,__ATOMIC_RELAXED);
                if(y<hq_end) hq_rows(y,y+1);
            } else Sleep(20);
            I64 now; QueryPerformanceCounter(&now);
            if(now-rv_last>rv_freq/3){
                rv_last=now; rv_preview(); rv_text();
            }
            int busy= nthreads<2 ? (int)hq_next<hq_end : rv_workers_running();
            if(!busy){ hq_job=0; rv_state=2; hq_end=hq_h; rv_controls(); rv_preview(); rv_text(); }
        } else Sleep(15);
    }
    if(rv_state==1){ rv_stop(); }
    hq_job=0;
    EnableWindow(wnd,1); DestroyWindow(rv_win); SetFocus(wnd);
    if(rv_dc) DeleteDC(rv_dc); if(rv_bmp) DeleteObject(rv_bmp); rv_dc=0; rv_bmp=0; rv_px=0;
    release_input(); dirty=1; still=0;
}

/* ================= the GUI designer ================= */
#define GD_CW 640
#define GD_CH 360
enum { GD_LIST=8001, GD_NAME=8010, GD_TEXT, GD_X, GD_Y, GD_W, GD_H, GD_SIZE, GD_VAL, GD_ICON, GD_ALIGN, GD_VIS, GD_OUT, GD_BG, GD_FG,
       GD_ADD=8030, GD_COPY=8035, GD_DEL, GD_UP, GD_DOWN };
static H gd_win, gd_dc, gd_f[48]; static unsigned *gd_px; static volatile int gd_done;
static int gd_sel=-1, gd_busy, gd_mode, gd_ox, gd_oy;
static H gd_ctl(int id){ return gd_f[id-8001<48?id-8001:0]; }
static char *gd_pct(char *p,int v){                                        /* thousandths as percent with one decimal */
    if(v<0){ *p++='-'; v=-v; } p=num(p,v/10); if(v%10){ *p++='.'; *p++=(char)('0'+v%10); } *p=0; return p;
}
static void gd_list(void){
    H l=gd_f[0]; SendMessageA(l,0x184,0,0);                                   /* LB_RESETCONTENT */
    for(int i=0;i<ngui;i++){
        char s[80]; char *p=put(s,gui[i].name[0]?gui[i].name:"?"); p=put(p,"   ("); p=put(p,T(GK_NAME[gui[i].kind])); p=put(p,")"); *p=0;
        SendMessageA(l,0x180,0,(I64)s);
    }
    if(gd_sel>=0) SendMessageA(l,0x186,(U64)gd_sel,0);                        /* LB_SETCURSEL */
}
static void gd_sync(int skip){
    gd_busy=1;
    int on= gd_sel>=0 && gd_sel<ngui;
    for(int id=GD_NAME;id<=GD_FG;id++) EnableWindow(gd_ctl(id),on);
    for(int id=GD_COPY;id<=GD_DOWN;id++) EnableWindow(gd_ctl(id),on);
    if(on){
        Gui *g=&gui[gd_sel]; char s[24];
        int txt= g->kind==GK_LABEL || g->kind==GK_BUTTON || g->kind==GK_BAR;
        EnableWindow(gd_ctl(GD_TEXT),txt); EnableWindow(gd_ctl(GD_SIZE),txt); EnableWindow(gd_ctl(GD_ALIGN),txt && g->kind!=GK_BAR);
        EnableWindow(gd_ctl(GD_VAL),g->kind==GK_BAR); EnableWindow(gd_ctl(GD_ICON),g->kind==GK_IMAGE);
        if(skip!=GD_NAME) SetWindowTextA(gd_ctl(GD_NAME),g->name);
        if(skip!=GD_TEXT) SetWindowTextA(gd_ctl(GD_TEXT),g->text);
        if(skip!=GD_X){ gd_pct(s,g->x); SetWindowTextA(gd_ctl(GD_X),s); }
        if(skip!=GD_Y){ gd_pct(s,g->y); SetWindowTextA(gd_ctl(GD_Y),s); }
        if(skip!=GD_W){ gd_pct(s,g->w); SetWindowTextA(gd_ctl(GD_W),s); }
        if(skip!=GD_H){ gd_pct(s,g->h); SetWindowTextA(gd_ctl(GD_H),s); }
        if(skip!=GD_SIZE){ gd_pct(s,g->size); SetWindowTextA(gd_ctl(GD_SIZE),s); }
        if(skip!=GD_VAL){ dl_num(s,g->value); SetWindowTextA(gd_ctl(GD_VAL),s); }
        if(skip!=GD_ICON){ dl_num(s,g->icon); SetWindowTextA(gd_ctl(GD_ICON),s); }
        SendMessageA(gd_ctl(GD_ALIGN),0x14E,(U64)g->align,0);
        SendMessageA(gd_ctl(GD_VIS),0xF1,(U64)g->vis,0); SendMessageA(gd_ctl(GD_OUT),0xF1,(U64)g->border,0);
    } else {
        for(int id=GD_NAME;id<=GD_ICON;id++) SetWindowTextA(gd_ctl(id),"");
    }
    gd_busy=0;
    InvalidateRect(gd_win,0,0);
}
static void gd_select(int i){ gd_sel= i>=0 && i<ngui ? i : -1; if(gd_sel>=0) SendMessageA(gd_f[0],0x186,(U64)gd_sel,0); else SendMessageA(gd_f[0],0x186,(U64)-1,0); gd_sync(-1); }
static void gd_draw(void){
    hud_fill(gd_dc,0,0,GD_CW,GD_CH,0x2A3140);
    for(int i=1;i<10;i++){ hud_fill(gd_dc,i*GD_CW/10,0,1,GD_CH,0x343C4E); hud_fill(gd_dc,0,i*GD_CH/10,GD_CW,1,0x343C4E); }
    unsigned char was[MAXGUI]; for(int i=0;i<ngui;i++){ was[i]=(unsigned char)gui[i].vis; gui[i].vis=1; }
    nhud=0; gui_build(GD_CW,GD_CH);
    for(int i=0;i<ngui;i++) gui[i].vis=was[i];
    SetBkMode(gd_dc,1);
    for(int i=0;i<nhud;i++){
        const HudCmd *k=&hud[i];
        if(k->kind==H_RECT) hud_fill(gd_dc,k->x,k->y,k->w,k->h,k->c1);
        else if(k->kind==H_IMAGE){ if(k->id>0 && k->id<=n_icons){ H m=icon_get(gd_dc,k->id); if(m) AlphaBlend(gd_dc,k->x,k->y,k->w,k->h,m,0,0,ICON_PX,ICON_PX,0x01FF0000u); } }
        else if(k->kind==H_TEXT){
            int n=dl_len(k->text); SelectObject(gd_dc,hud_font(k->size));
            long sz[2]; GetTextExtentPoint32A(gd_dc,k->text,n,sz);
            int x=k->x; if(k->align==1) x=k->x+k->w-(int)sz[0]; else if(k->align==2) x=k->x+(k->w-(int)sz[0])/2;
            SetTextColor(gd_dc,0); ExtTextOutA(gd_dc,x+1,k->y+1,0,0,k->text,(unsigned)n,0);
            SetTextColor(gd_dc,bgr(k->c1)); ExtTextOutA(gd_dc,x,k->y,0,0,k->text,(unsigned)n,0);
        }
    }
    if(gd_sel>=0 && gd_sel<ngui){
        const Gui *g=&gui[gd_sel];
        int x=g->x*GD_CW/1000, y=g->y*GD_CH/1000, w=g->w*GD_CW/1000, h=g->h*GD_CH/1000;
        dl_frame(gd_dc,x-2,y-2,w+4,h+4,2,0xFFE070);
        hud_fill(gd_dc,x+w-6,y+h-6,12,12,0xFFE070);
    }
    dl_frame(gd_dc,0,0,GD_CW,GD_CH,1,0x000000);
}
static void gd_swatch(H dc,int x,int y,unsigned c){ dl_frame(dc,x-1,y-1,26,24,1,0x404040); hud_fill(dc,x,y,24,22,c); }
static void gd_apply(int id){
    if(gd_busy || gd_sel<0 || gd_sel>=ngui) return;
    Gui *g=&gui[gd_sel]; char s[64]; float v;
    GetWindowTextA(gd_ctl(id),s,sizeof s);
    switch(id){
    case GD_NAME: { int n=0; for(;s[n] && n<19;n++) g->name[n]=s[n]; for(int i=n;i<20;i++) g->name[i]=0; gd_list(); return; }
    case GD_TEXT: gui_copy_str(g->text,s,48); break;
    case GD_X: if(!parse_number(s,&v)) return; g->x=(int)(v*10+(v<0?-.5f:.5f)); break;
    case GD_Y: if(!parse_number(s,&v)) return; g->y=(int)(v*10+(v<0?-.5f:.5f)); break;
    case GD_W: if(!parse_number(s,&v)) return; g->w=(int)(v*10+.5f); break;
    case GD_H: if(!parse_number(s,&v)) return; g->h=(int)(v*10+.5f); break;
    case GD_SIZE: if(!parse_number(s,&v)) return; g->size=(int)(v*10+.5f); break;
    case GD_VAL: if(!parse_number(s,&v)) return; g->value=(int)(v+.5f); break;
    case GD_ICON: if(!parse_number(s,&v)) return; g->icon=(int)(v+.5f); if(g->icon<0 || g->icon>n_icons) g->icon=0; break;
    }
    gui_fix(g); InvalidateRect(gd_win,0,0);
}
static void gd_colour(int fg){
    if(gd_sel<0) return;
    Gui *g=&gui[gd_sel]; unsigned c= fg ? g->fg : g->bg;
    if(pick_colour(&c)){ if(fg) g->fg=c; else g->bg=c; }
    InvalidateRect(gd_win,0,0);
}
static int gd_near_handle(int px,int py){
    if(gd_sel<0 || gd_sel>=ngui) return 0;
    const Gui *g=&gui[gd_sel]; int rx=(g->x+g->w)*GD_CW/1000, by=(g->y+g->h)*GD_CH/1000;
    return px>=rx-12 && px<=rx+8 && py>=by-12 && py<=by+8;
}
static int gd_snap(int v){ return (v+(v<0?-2:2))/5*5; }
static I64 gd_proc(H w,unsigned m,U64 wp,I64 lp){
    int x=(short)(lp&0xffff), y=(short)((lp>>16)&0xffff), px=x-8, py=y-8;
    switch(m){
    case 0x000F: {
        char ps[80] __attribute__((aligned(8))); H dc=BeginPaint(w,ps);
        gd_draw(); GdiFlush(); BitBlt(dc,8,8,GD_CW,GD_CH,gd_dc,0,0,0xCC0020);
        dl_text(dc,8,GD_CH+14,"Drag an element to move it. Drag the small square to resize it.",0x303030,dl_font);
        dl_text(dc,8,GD_CH+34,"In a script: gui(\"Name\").text = \"Coins: \" + coins",0x303030,dl_font);
        dl_text(dc,8,GD_CH+54,"A button is clicked when gui(\"Name\").clicked is true.",0x303030,dl_font);
        const char *L[10]={"Name","Text","X (%)","Y (%)","Width (%)","Height (%)","Text size (%)","Bar value","Picture no.","Align"};
        static const int LX[10]={672,672,672,812,672,812,672,812,672,812}, LY[10]={206,234,262,262,290,290,318,318,346,346};
        for(int i=0;i<10;i++) dl_text(dc,LX[i],LY[i],L[i],0x202020,dl_font);
        dl_text(dc,672,142,"Add:",0x202020,dl_font);
        if(gd_sel>=0 && gd_sel<ngui){ gd_swatch(dc,848,402,gui[gd_sel].bg); gd_swatch(dc,848,436,gui[gd_sel].fg); }
        EndPaint(w,ps); return 0; }
    case 0x0201:
        if(px>=0 && py>=0 && px<GD_CW && py<GD_CH){
            SetCapture(w);
            if(gd_near_handle(px,py)){ gd_mode=2; return 0; }
            int hit=gui_at(px*1000/GD_CW,py*1000/GD_CH,0);
            gd_select(hit);
            if(hit>=0){ gd_mode=1; gd_ox=px*1000/GD_CW-gui[hit].x; gd_oy=py*1000/GD_CH-gui[hit].y; }
        }
        return 0;
    case 0x0200:
        if(gd_mode && gd_sel>=0 && gd_sel<ngui){
            Gui *g=&gui[gd_sel]; int mx=px*1000/GD_CW, my=py*1000/GD_CH;
            if(gd_mode==1){ g->x=gd_snap(mx-gd_ox); g->y=gd_snap(my-gd_oy); }
            else { g->w=gd_snap(mx-g->x); g->h=gd_snap(my-g->y); }
            gui_fix(g); gd_sync(-1);
        }
        return 0;
    case 0x0202: if(gd_mode){ gd_mode=0; ReleaseCapture(); } return 0;
    case 0x0111: {
        int id=(int)(wp&0xffff), code=(int)((wp>>16)&0xffff);
        if(id==GD_LIST && code==1){ int i=(int)SendMessageA(gd_f[0],0x188,0,0); gd_select(i); return 0; }
        if(id>=GD_NAME && id<=GD_ICON && code==0x300){ gd_apply(id); return 0; }
        if(id==GD_ALIGN && code==1 && gd_sel>=0){ int a=(int)SendMessageA(gd_ctl(GD_ALIGN),0x147,0,0); if(a>=0 && a<3) gui[gd_sel].align=a; InvalidateRect(w,0,0); return 0; }
        if(code!=0) return 0;
        if(id==GD_VIS && gd_sel>=0){ gui[gd_sel].vis=(int)SendMessageA(gd_ctl(GD_VIS),0xF0,0,0)==1; InvalidateRect(w,0,0); }
        else if(id==GD_OUT && gd_sel>=0){ gui[gd_sel].border=(int)SendMessageA(gd_ctl(GD_OUT),0xF0,0,0)==1; InvalidateRect(w,0,0); }
        else if(id==GD_BG) gd_colour(0);
        else if(id==GD_FG) gd_colour(1);
        else if(id>=GD_ADD && id<GD_ADD+NGK){
            int i=gui_add(id-GD_ADD);
            if(i<0) warn("There is room for 64 GUI elements."); else { gd_list(); gd_select(i); }
        }
        else if(id==GD_COPY){ int i=gui_duplicate(gd_sel); if(i>=0){ gd_list(); gd_select(i); } }
        else if(id==GD_DEL && gd_sel>=0){ gui_remove(gd_sel); if(gd_sel>=ngui) gd_sel=ngui-1; gd_list(); gd_select(gd_sel); }
        else if(id==GD_UP && gd_sel>0){ Gui t=gui[gd_sel]; gui[gd_sel]=gui[gd_sel-1]; gui[gd_sel-1]=t; gd_sel--; gd_list(); gd_select(gd_sel); }
        else if(id==GD_DOWN && gd_sel>=0 && gd_sel<ngui-1){ Gui t=gui[gd_sel]; gui[gd_sel]=gui[gd_sel+1]; gui[gd_sel+1]=t; gd_sel++; gd_list(); gd_select(gd_sel); }
        else if(id==1 || id==2) gd_done=1;
        return 0; }
    case 0x0010: gd_done=1; return 0;
    }
    return DefWindowProcA(w,m,wp,lp);
}
static void gui_designer(void){
    gd_win=dl_window(wnd,"povguidesign",gd_proc,"GUI designer",992,612);
    H wdc=GetDC(gd_win); gd_dc=CreateCompatibleDC(wdc);
    BMI_ bi={0}; bi.size=40; bi.w=GD_CW; bi.h=-GD_CH; bi.planes=1; bi.bits=32;
    H bmp=CreateDIBSection(wdc,&bi,0,(void**)&gd_px,0,0); if(bmp) SelectObject(gd_dc,bmp);
    for(int i=0;i<48;i++) gd_f[i]=0;
    gd_f[0]=dl_child(gd_win,"LISTBOX","",0x00200001,GD_LIST,672,8,300,124,0x200);
    for(int k=0;k<NGK;k++) dl_child(gd_win,"BUTTON",GK_NAME[k],0,GD_ADD+k,712+k*52,138,50,24,0);
    static const char *const BT[4]={"Copy","Delete","Up","Down"};
    for(int i=0;i<4;i++) gd_f[GD_COPY+i-8001]=dl_child(gd_win,"BUTTON",BT[i],0,GD_COPY+i,672+i*76,170,72,24,0);
    #define GDE(id,x,y,w) gd_f[id-8001]=dl_child(gd_win,"EDIT","",0x80,id,x,y,w,22,0x200)
    GDE(GD_NAME,746,202,226); GDE(GD_TEXT,746,230,226);
    GDE(GD_X,746,258,56); GDE(GD_Y,892,258,56); GDE(GD_W,746,286,56); GDE(GD_H,892,286,56);
    GDE(GD_SIZE,746,314,56); GDE(GD_VAL,892,314,56); GDE(GD_ICON,746,342,56);
    gd_f[GD_ALIGN-8001]=dl_child(gd_win,"COMBOBOX","",0x00200003,GD_ALIGN,892,340,80,100,0);
    SendMessageA(gd_ctl(GD_ALIGN),0x143,0,(I64)"Left"); SendMessageA(gd_ctl(GD_ALIGN),0x143,0,(I64)"Right"); SendMessageA(gd_ctl(GD_ALIGN),0x143,0,(I64)"Centre");
    gd_f[GD_VIS-8001]=dl_child(gd_win,"BUTTON","Shown",0x3,GD_VIS,672,372,120,22,0);
    gd_f[GD_OUT-8001]=dl_child(gd_win,"BUTTON","Outline / background",0x3,GD_OUT,800,372,172,22,0);
    gd_f[GD_BG-8001]=dl_child(gd_win,"BUTTON","Colour...",0,GD_BG,672,400,170,26,0);
    gd_f[GD_FG-8001]=dl_child(gd_win,"BUTTON","Text colour...",0,GD_FG,672,434,170,26,0);
    dl_child(gd_win,"BUTTON","Done",0x1,1,872,568,100,30,0);
    gd_sel= ngui>0 ? 0 : -1; gd_mode=0;
    gd_list(); gd_sync(-1);
    dl_modal(gd_win,wnd,&gd_done);
    DeleteDC(gd_dc); if(bmp) DeleteObject(bmp);
    modified=1; dirty=1; release_input();
}
