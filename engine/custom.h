/* ---- the character customizer (client): its own window, drawn by hand ----
   Left: the faces. Right: the character; click a part, then a colour. Saved next to the game. */
API H BeginPaint(H,void*); API int EndPaint(H,const void*);
#define CW 640
#define CH 640
static H cust_wnd, cust_dc, cust_font, cust_big; static unsigned *cust_px; static int cust_part=5;
static const unsigned CPAL[24]={0xFFF200,0xFFD54A,0xFF9F1C,0xFF5A1F,0xFF1100,0xC1121F, 0xFF8FB8,0xE63FA3,0x9B30FF,0x5B3DF5,0x1F6FFF,0x29B6F6,
    0x1ECBA1,0x2DBE4E,0x8BC34A,0xC6E03A,0x8D5524,0xC68642, 0xF1C27D,0xFFFFFF,0xBDBDBD,0x7A7A7A,0x3A3A3A,0x000000};
static const char *const PART_LABEL[NPART]={"right leg","left leg","torso","right arm","left arm","head"};
/* the picture's parts, as the player sees them (the character's right is on the left) */
static const struct { int x,y,w,h; } CRECT[NPART]={ {329,413,96,188}, {427,412,96,188}, {334,225,182,180}, {234,224,96,190}, {520,225,96,190}, {0,0,0,0} };
#define HEAD_X 428
#define HEAD_Y 126
#define HEAD_R 89
#define ROW_Y 95
#define ROW_H 50
#define PAL_Y 428
#define BTN_Y 592

static void c_rect(int x,int y,int w,int h,unsigned c){
    for(int j=y;j<y+h;j++){ if(j<0||j>=CH) continue; for(int i=x;i<x+w;i++) if(i>=0&&i<CW) cust_px[j*CW+i]=c; }
}
static void c_circle(int cx,int cy,int r,unsigned c){
    for(int j=-r;j<=r;j++){ int y=cy+j; if(y<0||y>=CH) continue; for(int i=-r;i<=r;i++){ int x=cx+i; if(x>=0&&x<CW&&i*i+j*j<=r*r) cust_px[y*CW+x]=c; } }
}
/* a face drawn into a circle: size = width of the whole 128-pixel picture on screen */
static void c_face(int cx,int cy,int size,int face){
    if(face<1 || face>NFACE) return;
    const unsigned char *px=face_px[face-1];
    for(int j=0;j<size;j++) for(int i=0;i<size;i++){
        int sx=i*DECAL_PX/size, sy=j*DECAL_PX/size; const unsigned char *q=px+(sy*DECAL_PX+sx)*4;
        if(q[3]<128) continue;
        int x=cx-size/2+i, y=cy-size/2+j; if(x>=0&&x<CW&&y>=0&&y<CH) cust_px[y*CW+x]=((unsigned)q[0]<<16)|((unsigned)q[1]<<8)|q[2];
    }
}
static int c_width(const char *s,int big){          /* how wide the (translated) text is */
    SelectObject(cust_dc,big?cust_big:cust_font); int n=0; while(s[n]) n++; long sz[2]; GetTextExtentPoint32A(cust_dc,s,n,sz); return (int)sz[0];
}
static void c_text(const char *s,int x,int y,unsigned c,int big){
    SelectObject(cust_dc,big?cust_big:cust_font);
    SetTextColor(cust_dc,((c&255u)<<16)|(c&0xFF00u)|(c>>16));
    int n=0; while(s[n]) n++;
    TextOutA(cust_dc,x,y,s,n);
}
static void cust_draw(void){
    c_rect(0,0,CW,CH,0xD3D3D3);
    /* faces */
    for(int f=0;f<NFACE;f++){
        int y=ROW_Y+f*ROW_H;
        if(av_face==f+1) c_rect(8,y-2,212,ROW_H-4,0xA8A8A8);
        c_circle(34,y+21,21,av_rgb[5]); c_face(34,y+21,34,f+1);
    }
    /* the character */
    unsigned col[NPART]; for(int k=0;k<NPART;k++) col[k]=av_rgb[k];
    for(int k=0;k<NPART;k++) if(k!=5){                           /* a dark edge behind the picked part */
        if(cust_part==k) c_rect(CRECT[k].x-4,CRECT[k].y-4,CRECT[k].w+8,CRECT[k].h+8,0x303030);
        c_rect(CRECT[k].x,CRECT[k].y,CRECT[k].w,CRECT[k].h,col[k]);
    }
    if(cust_part==5) c_circle(HEAD_X,HEAD_Y,HEAD_R+4,0x303030);
    c_circle(HEAD_X,HEAD_Y,HEAD_R,col[5]);
    c_face(HEAD_X,HEAD_Y,(int)(HEAD_R*2*.8f*1.0f),av_face);
    /* colours */
    for(int i=0;i<24;i++){
        int x=12+(i%6)*34, y=PAL_Y+(i/6)*34;
        if(av_rgb[cust_part]==CPAL[i]) c_rect(x-3,y-3,36,36,0x303030);
        c_rect(x,y,30,30,CPAL[i]);
    }
    /* buttons */
    c_rect(12,BTN_Y,94,34,0xA8A8A8); c_rect(112,BTN_Y,94,34,0xA8A8A8);
    GdiFlush();
    SetBkMode(cust_dc,1);
    c_text("Faces:",18,14,0xFFFFFF,1);
    for(int f=0;f<NFACE;f++) c_text(FACE_NAME[f],64,ROW_Y+ROW_H*f+10,0xFFFFFF,0);
    char s[100],*p=put(s,T("Color of the ")); p=put(p,T(PART_LABEL[cust_part])); p=put(p,":"); *p=0;
    c_text(s,12,PAL_Y-28,0xFFFFFF,0);
    c_text("Reset",59-c_width(T("Reset"),0)/2,BTN_Y+6,0x202020,0); c_text("Done",159-c_width(T("Done"),0)/2,BTN_Y+6,0x202020,0);
    { int w1=c_width(T("Pick a part,"),0), w2=c_width(T("then a color."),0), w=w1>w2?w1:w2, x=CW-8-w; if(x>530) x=530;
      c_text("Pick a part,",x,560,0xF0F0F0,0); c_text("then a color.",x,586,0xF0F0F0,0); }
}
/* ---- saving ---- */
#define AV_FILE "POV-Blocks-Character.dat"
static void av_save(void){
    unsigned d[8]={0x43484152u,(unsigned)av_face,av_rgb[0],av_rgb[1],av_rgb[2],av_rgb[3],av_rgb[4],av_rgb[5]};
    H f=CreateFileA(AV_FILE,0x40000000,0,0,2,0x80,0); if(f==(H)-1 || !f) return;
    DW n; WriteFile(f,d,sizeof d,&n,0); CloseHandle(f);
}
static void av_load(void){
    avatar_reset();
    H f=CreateFileA(AV_FILE,0x80000000,1,0,3,0x80,0); if(f==(H)-1 || !f) return;
    unsigned d[8]; DW n=0; int ok=ReadFile(f,d,sizeof d,&n,0); CloseHandle(f);
    if(!ok || n!=sizeof d || d[0]!=0x43484152u || d[1]>NFACE) return;
    av_face=(int)d[1]; for(int k=0;k<NPART;k++) av_rgb[k]=d[2+k]&0xFFFFFF;
}
static void cust_changed(void){
    if(player>=0 && playing) avatar_apply(player_first);
    av_save(); dirty=1; InvalidateRect(cust_wnd,0,0);
}
static void cust_click(int x,int y){
    if(x<224){                                                  /* a face */
        if(y>=ROW_Y && y<ROW_Y+ROW_H*NFACE){ av_face=(y-ROW_Y)/ROW_H+1; cust_changed(); return; }
        if(y>=PAL_Y && x>=12 && x<12+6*34 && y<PAL_Y+4*34){     /* a colour */
            int cx=(x-12)/34, cy=(y-PAL_Y)/34; if((x-12)%34<30 && (y-PAL_Y)%34<30){ av_rgb[cust_part]=CPAL[cy*6+cx]; cust_changed(); } return;
        }
        if(y>=BTN_Y && y<BTN_Y+34){
            if(x>=12 && x<106){ avatar_reset(); cust_changed(); }
            else if(x>=112 && x<206) DestroyWindow(cust_wnd);
        }
        return;
    }
    long dx=x-HEAD_X, dy=y-HEAD_Y;
    if(dx*dx+dy*dy<=HEAD_R*HEAD_R){ cust_part=5; InvalidateRect(cust_wnd,0,0); return; }
    for(int k=0;k<NPART-1;k++) if(x>=CRECT[k].x && x<CRECT[k].x+CRECT[k].w && y>=CRECT[k].y && y<CRECT[k].y+CRECT[k].h){ cust_part=k; InvalidateRect(cust_wnd,0,0); return; }
}
static I64 custproc(H w,unsigned m,U64 wp,I64 lp){
    switch(m){
    case 0x000F: {
        char ps[80] __attribute__((aligned(8)));
        H dc=BeginPaint(w,ps);
        cust_draw();
        StretchBlt(dc,0,0,CW,CH,cust_dc,0,0,CW,CH,0xCC0020);        /* SRCCOPY */
        EndPaint(w,ps); return 0; }
    case 0x0201: cust_click((int)(short)(lp&0xffff),(int)(short)((lp>>16)&0xffff)); return 0;
    case 0x0100: if(wp==27) DestroyWindow(w); return 0;
    case 0x0002: cust_wnd=0; return 0;
    }
    return DefWindowProcA(w,m,wp,lp);
}
/* opens the window (or brings it forward) */
static void open_custom(H inst,H owner){
    if(cust_wnd){ SetFocus(cust_wnd); return; }
    faces_init();
    static int registered;
    if(!registered){
        WNDCLASSA_ wc={0}; wc.style=3; wc.proc=custproc; wc.inst=inst; wc.cls="povcustom"; wc.cursor=LoadCursorA(0,(const char*)32512);
        RegisterClassA(&wc); registered=1;
    }
    DW style=0x00C80000;                                           /* a title bar and a close box, no resizing */
    RECT_ r={0,0,CW,CH}; AdjustWindowRect(&r,style,0);
    cust_wnd=CreateWindowExA(0,"povcustom","Customize character",style,140,40,r.r-r.l,r.b-r.t,owner,0,inst,0);
    if(!cust_wnd) return;
    if(!cust_dc){
        H wdc=GetDC(cust_wnd); cust_dc=CreateCompatibleDC(wdc);
        BMI_ bi={0}; bi.size=40; bi.w=CW; bi.h=-CH; bi.planes=1; bi.bits=32;
        H bmp=CreateDIBSection(wdc,&bi,0,(void**)&cust_px,0,0); if(!bmp){ DestroyWindow(cust_wnd); return; }
        SelectObject(cust_dc,bmp);
        cust_font=CreateFontA(-22,0,0,0,400,0,0,0,1,0,0,0,0,"Segoe UI"); cust_big=CreateFontA(-52,0,0,0,400,0,0,0,1,0,0,0,0,"Segoe UI");
    }
    ShowWindow(cust_wnd,1); SetFocus(cust_wnd);
}
