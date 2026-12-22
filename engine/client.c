/* Studio Player: opens a .voidmap and plays it as the human. No editor. */
#include "plat.h"
#include "custom.h"
#include "menu.h"
enum { M_OPEN=1, M_RESTART, M_FULL, M_EXIT, M_FAST, M_HELP, M_CUSTOM, M_LANG0 };       /* M_LANG0..M_LANG0+3: the languages */
static H app_inst;
static H wnd,dc,menu;
static int full, loaded_map;
static float wheel, still;

static void release_input(void){ for(int i=0;i<256;i++) keys[i]=0; drag=0; wheel=0; }
static void warn(const char *text){ MessageBoxA(wnd,text,"POV - Blocks",0x30); release_input(); dirty=1; }
static void stop_game(void){ play_stop(); for(int i=0;i<256;i++) script_keys[i]=0; }
/* start (or restart) the loaded map; 0 if it cannot be played */
static int start_game(void){
    release_input(); still=0; dirty=1;
    int bad=play_start();
    if(bad>=0){
        char s[520],*p=s; object_name(p,bad); while(*p) p++;
        p=put(p,T(" has a mistake, so this map cannot be played.\n\n")); p=put(p,script_error); *p=0;
        warn(s); return 0;
    }
    player_spawn();
    play_step(0);                              /* puts the camera behind him */
    return 1;
}
static void open_map(void){
    static char name[520];
    name[0]=0;
    OFN_ o={0};
    o.size=sizeof o; o.owner=wnd; o.filter="POV - Blocks maps (*.voidmap)\0*.voidmap\0All files (*.*)\0*.*\0";
    o.file=name; o.maxfile=sizeof name; o.title_=0; o.caption="Choose a map to play"; o.defext="voidmap";
    o.flags=0x80000|0x8|0x4|0x800|0x1000;
    int chosen=GetOpenFileNameA(&o);
    release_input(); dirty=1;
    if(!chosen) return;
    int got=slurp(name);
    if(got<0){ warn(got==-1?"Could not open the file.":"That file is too big to open."); return; }
    int had=loaded_map;
    stop_game(); menu_world_ok=0;
    int ok=load_map(filebuf,got);
    drop_buffer();
    if(!ok){                       /* nothing was changed: carry on with the old one */
        if(had) loaded_map=start_game();
        warn("This is not a valid .voidmap file."); return;
    }
    if(spawn_pad()<0){
        loaded_map=0;
        warn("This map has no spawn point.\n\nOpen it in POV - Blocks Studio, use Insert > Spawn point, and save it."); return;
    }
    loaded_map=start_game();
}
static void set_full(int on){
    if(on==full) return;
    release_input(); full=on;
    window_fullscreen(wnd,on,menu);
    dirty=1;
}
static H band_dc, txt_dc; static unsigned *band_px, *txt_px; static int band_w, band_h, band_fh;
static void build_menu(void){
    menu=CreateMenu();
    H game=CreatePopupMenu(), lg=CreatePopupMenu();
    AppendMenuA(game,0,M_OPEN,"Open map...\tCtrl+O"); AppendMenuA(game,0,M_RESTART,"Restart\tCtrl+R");
    AppendMenuA(game,0,M_CUSTOM,"Customize character...\tCtrl+K"); AppendMenuA(game,0,M_FULL,"Full screen\tF11"); AppendMenuA(game,0,M_FAST,"Fast graphics"); AppendMenuA(game,0x800,0,0);
    AppendMenuA(game,0,M_EXIT,"Exit");
    for(int i=0;i<4;i++) AppendMenuA(lg,0,M_LANG0+i,LANG_NAME[i]);
    AppendMenuA(menu,0x10,(U64)game,"File"); AppendMenuA(menu,0,M_HELP,"Controls"); AppendMenuA(menu,0x10,(U64)lg,"Language");
    CheckMenuItem(menu,M_FAST,fast?8:0); CheckMenuItem(menu,M_LANG0+lang,8);
}
static void set_language(int n){
    lang=n; lang_save(); build_menu();
    if(!full){ SetMenu(wnd,menu); DrawMenuBar(wnd); }
    band_w=0; if(cust_wnd) InvalidateRect(cust_wnd,0,0);
    dirty=1;
}
static void command(int id){
    switch(id){
    case M_OPEN: open_map(); break;
    case M_RESTART: if(loaded_map){ stop_game(); loaded_map=start_game(); } break;
    case M_FULL: set_full(!full); break;
    case M_CUSTOM: open_custom(app_inst,wnd); break;
    case M_EXIT: DestroyWindow(wnd); break;
    case M_LANG0: case M_LANG0+1: case M_LANG0+2: case M_LANG0+3: set_language(id-M_LANG0); break;
    case M_FAST: fast=!fast; CheckMenuItem(menu,M_FAST,fast?8:0); dirty=1; break;
    case M_HELP:
        MessageBoxA(wnd,"W A S D: walk     Space: jump     Shift: slow\nDrag with the mouse (or arrow keys): look around\nWheel: zoom\n\n"
            "Ctrl+O: choose a map     Ctrl+R: restart     Ctrl+K: customize your character\nF11: full screen     Esc: leave full screen","Controls",0x40);
        release_input(); break;
    }
}
static void key_down(int k){
    if(k==122){ command(M_FULL); return; }
    if(k==27){ set_full(0); return; }
    if(GetKeyState(17)<0){
        if(k=='O') command(M_OPEN);
        if(k=='R') command(M_RESTART);
        if(k=='K') command(M_CUSTOM);
        return;
    }
    if(!loaded_map && (k=='O' || k==13)){ command(M_OPEN); return; }
    if(loaded_map && ((k>='1' && k<='9') || k=='B' || k=='F')) hud_key(k);
    if(k<256) keys[k]=1;
}
static I64 mainproc(H w,unsigned m,U64 wp,I64 lp){
    int x=(short)(lp&0xffff), y=(short)((lp>>16)&0xffff);
    switch(m){
    case 0x0002: running=0; PostQuitMessage(0); return 0;
    case 0x0100: key_down((int)wp); return 0;
    case 0x0101: if(wp<256) keys[wp]=0; return 0;
    case 0x0008: release_input(); return 0;                                  /* lost the keyboard */
    case 0x0005: dirty=1; break;
    case 0x000F: dirty=1; break;
    case 0x0111: command((int)(wp&0xffff)); return 0;
    case 0x0201: case 0x0204:
        if(!loaded_map){ command(M_OPEN); return 0; }
        if(m==0x0201 && hud_click(x-ox,y-oy,ow,oh)){ dirty=1; return 0; }
        SetCapture(w); drag=1; lastx=x; lasty=y; return 0;
    case 0x0200:
        if(drag){ G.yaw+=(x-lastx)*.007f; G.pitch+=(y-lasty)*.005f; clamp_view(); lastx=x; lasty=y; dirty=1; still=0; }
        return 0;
    case 0x0202: case 0x0205: drag=0; ReleaseCapture(); return 0;
    case 0x020A: wheel+=((short)(wp>>16))/120.f; return 0;
    }
    return DefWindowProcA(w,m,wp,lp);
}
/* the two lines of text under the logo: drawn smoothly at the size of the window, over the picture */
static void menu_text(int ow,int oh){
    static const char l1[]="choose a map by pressing File > Open", l2[]="if you don't have a map file, download one!";
    int fh=oh/17; if(fh<9) fh=9;
    int bh=fh*3+fh/2;
    if(ow!=band_w || bh!=band_h){
        band_w=ow; band_h=bh; band_fh=fh;
        BMI_ bi={0}; bi.size=40; bi.w=ow; bi.h=-bh; bi.planes=1; bi.bits=32;
        if(!band_dc){ band_dc=CreateCompatibleDC(dc); txt_dc=CreateCompatibleDC(dc); }
        H b1=CreateDIBSection(dc,&bi,0,(void**)&band_px,0,0); if(b1) SelectObject(band_dc,b1);
        H b2=CreateDIBSection(dc,&bi,0,(void**)&txt_px,0,0); if(b2) SelectObject(txt_dc,b2);
        if(!b1||!b2){ band_w=0; return; }
        for(int i=0;i<ow*bh;i++) txt_px[i]=0;
        H font=CreateFontA(-fh,0,0,0,400,0,0,0,1,0,0,4,0,"Segoe UI"); SelectObject(txt_dc,font);
        SetBkMode(txt_dc,1); SetTextColor(txt_dc,0xFFFFFF);
        long sz[2];
        GetTextExtentPoint32A(txt_dc,l1,(int)sizeof l1-1,sz); TextOutA(txt_dc,(ow-sz[0])/2,fh/5,l1,(int)sizeof l1-1);
        GetTextExtentPoint32A(txt_dc,l2,(int)sizeof l2-1,sz); TextOutA(txt_dc,(ow-sz[0])/2,fh/5+fh*13/10,l2,(int)sizeof l2-1);
        GdiFlush();
    }
}
static void menu_present(H dc,H mem,H area){
    RECT_ cr; GetClientRect(area,&cr);
    int ww=cr.r, wh=cr.b; ow=ww; oh=ww*9/16;
    if(oh>wh){ oh=wh; ow=wh*16/9; }
    ox=(ww-ow)/2; oy=(wh-oh)/2;
    if(oy>0){ PatBlt(dc,0,0,ww,oy,0x42); PatBlt(dc,0,oy+oh,ww,wh-oy-oh,0x42); }
    if(ox>0){ PatBlt(dc,0,0,ox,wh,0x42); PatBlt(dc,ox+ow,0,ww-ox-ow,wh,0x42); }
    menu_text(ow,oh);
    if(!band_w || !band_px){ StretchBlt(dc,ox,oy,ow,oh,mem,0,0,cur_w,cur_h,0x00CC0020); return; }
    int top=oh*600/1000;                                  /* the band, in the picture */
    int sy=top*cur_h/oh, sh=band_h*cur_h/oh; if(sy+sh>cur_h) sh=cur_h-sy;
    ExcludeClipRect(dc,ox,oy+top,ox+ow,oy+top+band_h);
    StretchBlt(dc,ox,oy,ow,oh,mem,0,0,cur_w,cur_h,0x00CC0020);
    SelectClipRgn(dc,0);
    StretchBlt(band_dc,0,0,ow,band_h,mem,0,sy,cur_w,sh,0x00CC0020);
    GdiFlush();
    for(int y=0;y<band_h;y++) for(int x=0;x<ow;x++){
        unsigned p=band_px[y*ow+x]; int m=txt_px[y*ow+x]&255;
        int s= (x>=2&&y>=2) ? (txt_px[(y-2)*ow+x-2]&255) : 0;          /* a soft shadow */
        int k=255-s*6/10;
        int r=(((p>>16)&255)*k)/255, g=(((p>>8)&255)*k)/255, b=((p&255)*k)/255;
        r+=(255-r)*m/255; g+=(255-g)*m/255; b+=(255-b)*m/255;
        band_px[y*ow+x]=((unsigned)r<<16)|((unsigned)g<<8)|(unsigned)b;
    }
    StretchBlt(dc,ox,oy+top,ow,band_h,band_dc,0,0,ow,band_h,0x00CC0020);
}
/* nothing loaded: a black screen that says what to do */
static void draw_prompt(void){
    static const char text[]="Click, or press O, to choose a .voidmap map";
    RECT_ r; GetClientRect(wnd,&r);
    long size[2];
    SelectObject(dc,GetStockObject(17));
    GetTextExtentPoint32A(dc,text,(int)sizeof text-1,size);
    SetBkColor(dc,0); SetTextColor(dc,0xE0E0E0);
    ExtTextOutA(dc,(r.r-size[0])/2,(r.b-size[1])/2,2,&r,text,(unsigned)sizeof text-1,0);
}
void start(void){
    SetProcessDPIAware();
    H inst=GetModuleHandleA(0); app_inst=inst;
    init_world(); av_load(); lang_load(); reset_view();
    WNDCLASSA_ wc={0}; wc.style=3; wc.proc=mainproc; wc.inst=inst; wc.cls="player"; wc.cursor=LoadCursorA(0,(const char*)32512); wc.icon=LoadIconA(inst,(const char*)1);
    RegisterClassA(&wc);
    build_menu();
    DW style=0x00CF0000;
    RECT_ r={0,0,960,540};
    AdjustWindowRect(&r,style,1);
    wnd=CreateWindowExA(0,"player","POV - Blocks",style,60,60,r.r-r.l,r.b-r.t,0,menu,inst,0);
    if(!wnd) ExitProcess(1);
    ShowWindow(wnd,1); SetFocus(wnd);
    dc=GetDC(wnd);
    H mem=make_back_buffer(dc);
    start_threads();
    timeBeginPeriod(1);
    I64 freq,last,now; QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&last);
    const char *title=0;
    { I64 q0; QueryPerformanceCounter(&q0); menu_seed=(unsigned)q0; }
    while(running){
        MSG_ m;
        while(PeekMessageA(&m,0,0,0,1)){
            if(m.message==0x0012) running=0;
            TranslateMessage(&m); DispatchMessageA(&m);
        }
        if(!running) break;
        QueryPerformanceCounter(&now);
        float dt=fmin_((float)(now-last)/(float)freq,.1f); last=now;
        if(!loaded_map){                                            /* the title screen */
            if(!menu_world_ok){ stop_game(); menu_start(); }
            else if(menu_t>=MENU_LEN){ stop_game(); menu_start(); }
            menu_turn(dt);
            cur_w=RW[level]; cur_h=cur_w*9/16; cur_aa=1;
            I64 t0,t1; QueryPerformanceCounter(&t0);
            GdiFlush(); render();
            QueryPerformanceCounter(&t1);
            { float ms=(float)(t1-t0)*1000/(float)freq;
              if(ms>66 && level>1) level-=2; else if(ms>30 && level>0) level--; else if(ms<14 && level<5) level++; }
            menu_dim(menu_light()); menu_logo();
            menu_present(dc,mem,wnd);
            { const char *t="POV - Blocks"; if(t!=title){ title=t; set_ui_text(wnd,t); } }
            I64 end; QueryPerformanceCounter(&end);
            int wait=(int)(33.4f-(float)(end-now)*1000/(float)freq);
            if(wait>0) Sleep((DW)wait);
            continue;
        }
        float turn=(float)(keys[39]-keys[37]), tilt=(float)(keys[40]-keys[38]);
        if(turn!=0||tilt!=0){ G.yaw+=turn*2.f*dt; G.pitch+=tilt*1.2f*dt; clamp_view(); dirty=1; }
        if(wheel!=0){ cam_dist=fmin_(fmax_(cam_dist-wheel*1.5f,4),40); wheel=0; dirty=1; }
        for(int i=0;i<256;i++) script_keys[i]=(unsigned char)keys[i];
        if(play_step(dt)) dirty=1;
        play_sounds();
        said_changed=0;
        if(said_differs()) dirty=1;
        int busy=0; for(int i=0;i<256;i++) busy|=keys[i];
        still= busy||drag ? 0 : still+dt;
        { const char *t= still<30 ? "POV - Blocks" : idle_title(still); if(t!=title){ title=t; set_ui_text(wnd,t); } }
        if(!dirty){ Sleep(10); continue; }                          /* nothing changed: keep the picture on screen */
        cur_w=RW[level]; cur_h=cur_w*9/16; cur_aa=1; dirty=0;
        I64 t0,t1; QueryPerformanceCounter(&t0);
        GdiFlush(); render();
        QueryPerformanceCounter(&t1);
        { float ms=(float)(t1-t0)*1000/(float)freq;                  /* auto resolution */
          if(ms>66 && level>1) level-=2; else if(ms>30 && level>0) level--; else if(ms<14 && level<5) level++; }
        present(dc,mem,wnd);
        I64 end; QueryPerformanceCounter(&end);                      /* at most 30 frames per second */
        int wait=(int)(33.4f-(float)(end-now)*1000/(float)freq);
        if(wait>0) Sleep((DW)wait);
    }
    ExitProcess(0);
}
