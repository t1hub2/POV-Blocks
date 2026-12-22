/* ---- the Toolbox: ready-made models (with a small picture) and scripts, a panel at the left of the 3D view ---- */
#include "toolbox.h"
API H BeginPaint(H,void*); API int EndPaint(H,const void*);
#define TBW 206                                     /* width of the panel */
#define TBMAXH 1600
#define TB_CW 94                                    /* a card */
#define TB_CH 122
#define TB_HEAD 30
static H tb_wnd, tb_dc, tb_font, tb_bold; static unsigned *tb_px;
static int tb_hover, tb_over=-1, tb_scroll, tb_h=400, tb_content;

static void tb_rect(int x,int y,int w,int h,unsigned c){
    for(int j=y;j<y+h;j++){ if(j<0||j>=TBMAXH) continue; for(int i=x;i<x+w;i++) if(i>=0&&i<TBW) tb_px[j*TBW+i]=c; }
}
/* the place of card number k (models first, then scripts) */
static void tb_card_pos(int k,int *x,int *y){
    int row,col;
    if(k<TB_NMODEL){ row=k/2; col=k%2; *y=TB_HEAD+26+row*(TB_CH+4); }
    else {
        int mrows=(TB_NMODEL+1)/2, kk=k-TB_NMODEL; row=kk/2; col=kk%2;
        *y=TB_HEAD+26+mrows*(TB_CH+4)+26+row*(TB_CH+4);
    }
    *x=6+col*(TB_CW+4); *y-=tb_scroll;
}
static int tb_total(void){ int mrows=(TB_NMODEL+1)/2, srows=(TB_NSCRIPT+1)/2; return TB_HEAD+26+mrows*(TB_CH+4)+26+srows*(TB_CH+4)+6; }
static void tb_clamp(void){ tb_content=tb_total(); int mx=tb_content-tb_h; if(mx<0) mx=0; if(tb_scroll>mx) tb_scroll=mx; if(tb_scroll<0) tb_scroll=0; }
static void tb_icon_script(int x,int y,int k,unsigned bg){          /* the same scroll as in the object list */
    (void)k; const int S=4;
    for(int j=0;j<LIC*S;j++) for(int i=0;i<LIC*S;i++){
        unsigned c=LISTICON[0][(j/S)*LIC+i/S], a=c>>24; if(!a) continue;
        unsigned R=(bg>>16)&255,G=(bg>>8)&255,B=bg&255, r=(c>>16)&255,g=(c>>8)&255,bl=c&255;
        int X=x+4+i, Y=y+4+j; if(X>=0&&X<TBW&&Y>=0&&Y<TBMAXH) tb_px[Y*TBW+X]=(((r*a+R*(255-a))/255)<<16)|(((g*a+G*(255-a))/255)<<8)|((bl*a+B*(255-a))/255);
    }
}
static void tb_card(int k,int x,int y,int over){
    tb_rect(x,y,TB_CW,TB_CH-4,over?0xFFFFFF:0xE4E4E4); if(over){ tb_rect(x,y,TB_CW,1,0x888888); tb_rect(x,y+TB_CH-5,TB_CW,1,0x888888); tb_rect(x,y,1,TB_CH-4,0x888888); tb_rect(x+TB_CW-1,y,1,TB_CH-4,0x888888); }
    int px=x+7, py=y+4;
    if(k<TB_NMODEL){
        for(int j=0;j<80;j++) for(int i=0;i<80;i++){
            const unsigned char *q=TB_PIC[k]+((j*TB_THUMB/80)*TB_THUMB+(i*TB_THUMB/80))*3;
            int X=px+i, Y=py+j; if(X>=0&&X<TBW&&Y>=0&&Y<TBMAXH) tb_px[Y*TBW+X]=((unsigned)q[0]<<16)|((unsigned)q[1]<<8)|q[2];
        }
    } else tb_icon_script(px,py,k-TB_NMODEL,over?0xFFFFFF:0xE4E4E4);
}
static void tb_text(const char *s,int n,int x,int y,unsigned c,int bold){
    SelectObject(tb_dc,bold?tb_bold:tb_font); SetTextColor(tb_dc,((c&255u)<<16)|(c&0xFF00u)|(c>>16));
    TextOutA(tb_dc,x,y,s,n);
}
static void tb_name(const char *s,int cx,int y){          /* up to two lines, centred on cx, in the chosen language */
    s=T(s); int n=0; while(s[n]) n++;
    SelectObject(tb_dc,tb_font); long sz[2]; GetTextExtentPoint32A(tb_dc,s,n,sz);
    if(sz[0]<=TB_CW-4 || n<4){ tb_text(s,n,cx-(int)sz[0]/2,y+8,0x202020,0); return; }
    int best=-1, bd=1<<30;                                    /* split at the space nearest the middle */
    for(int i=1;i<n-1;i++) if(s[i]==' '){ int d=i-n/2; if(d<0) d=-d; if(d<bd){ bd=d; best=i; } }
    if(best<0) best=n/2;
    long a[2],b[2]; GetTextExtentPoint32A(tb_dc,s,best,a); GetTextExtentPoint32A(tb_dc,s+best+1,n-best-1,b);
    tb_text(s,best,cx-(int)a[0]/2,y,0x202020,0); tb_text(s+best+1,n-best-1,cx-(int)b[0]/2,y+16,0x202020,0);
}
static void tb_draw(void){
    tb_clamp();
    tb_rect(0,0,TBW,tb_h,0xCFCFCF);
    for(int k=0;k<TB_NMODEL+TB_NSCRIPT;k++){ int x,y; tb_card_pos(k,&x,&y); if(y>tb_h || y+TB_CH<0) continue; tb_card(k,x,y,k==tb_over); }
    tb_rect(0,0,TBW,TB_HEAD,0x404040);
    /* scroll arrows and the close box */
    tb_rect(TBW-84,4,24,22,0x6A6A6A); tb_rect(TBW-58,4,24,22,0x6A6A6A); tb_rect(TBW-30,4,24,22,0xB04040);
    for(int j=0;j<6;j++){ tb_rect(TBW-72-j,9+j,2*j+1,1,0xFFFFFF); tb_rect(TBW-46-(5-j),9+j,2*(5-j)+1,1,0xFFFFFF); }
    for(int j=0;j<10;j++){ tb_rect(TBW-23+j,10+j,2,2,0xFFFFFF); tb_rect(TBW-14-j,10+j,2,2,0xFFFFFF); }
    GdiFlush(); SetBkMode(tb_dc,1);
    tb_text("Toolbox",7,10,5,0xFFFFFF,1);
    int x0,y0;
    tb_card_pos(0,&x0,&y0); if(y0-22>TB_HEAD-20) tb_text("Models",6,8,y0-22,0x303030,1);
    tb_card_pos(TB_NMODEL,&x0,&y0); if(y0-22>TB_HEAD-20) tb_text("Scripts",7,8,y0-22,0x303030,1);
    for(int k=0;k<TB_NMODEL+TB_NSCRIPT;k++){
        int x,y; tb_card_pos(k,&x,&y); if(y>tb_h || y+TB_CH<TB_HEAD) continue;
        tb_name(k<TB_NMODEL?TB_MODEL[k].name:TB_SCRIPT[k-TB_NMODEL].name,x+TB_CW/2,y+86);
    }
}
static int tb_hit(int mx,int my){
    if(my<TB_HEAD) return -1;
    for(int k=0;k<TB_NMODEL+TB_NSCRIPT;k++){ int x,y; tb_card_pos(k,&x,&y); if(mx>=x && mx<x+TB_CW && my>=y && my<y+TB_CH-4) return k; }
    return -1;
}
static void tb_pick(int k){
    if(k<TB_NMODEL){
        v3 at=clamp_pos(add(G.pos,mul(look_dir(),10)));
        at.y=surface_at(at.x,at.z); if(at.y<-100) at.y=G.pos.y;
        int r=load_object(TB_MODEL[k].data,TB_MODEL[k].len,at);
        if(r<=0){ warn(r<0?"Out of memory: that does not fit.":"That model could not be added."); return; }
        char s[260],*p=put(s,T("Added ")); p=put(p,TB_MODEL[k].name); *p=0; for(int i=0;i<299;i++){ note[i]=s[i]; if(!s[i]) break; }
    } else {
        k-=TB_NMODEL;
        if(sel<0){ warn("Select the object the script should go inside, then click the script again."); return; }
        int holder=sel; if(obj[holder].type==T_SCRIPT) holder=obj[holder].parent;
        if(holder<0 || !can_hold(holder,-1)){ warn("Select a part or model first: the script goes inside it."); return; }
        if(!add_script(obj[holder].pos)){ warn("Out of memory: no more scripts fit."); return; }
        int s=sel; set_source(obj[s].script,TB_SCRIPT[k].text);
        for(int i=0;i<NAME_LEN;i++) obj[s].name[i]=0;
        for(int i=0;TB_SCRIPT[k].name[i] && i<NAME_LEN-1;i++) obj[s].name[i]=TB_SCRIPT[k].name[i];
        set_parent(s,holder);
        char t[260],*p=put(t,T("Added script ")); p=put(p,TB_SCRIPT[k].name); p=put(p,T(" (Edit script... changes its settings)")); *p=0; for(int i=0;i<299;i++){ note[i]=t[i]; if(!t[i]) break; }
    }
    modified=1; lighting_open=0; fill_list(); dirty=1; still=0;
}
static void toolbox_set(int on);
static I64 tbproc(H w,unsigned m,U64 wp,I64 lp){
    int x=(short)(lp&0xffff), y=(short)((lp>>16)&0xffff);
    switch(m){
    case 0x000F: {
        char ps[80] __attribute__((aligned(8)));
        H dc=BeginPaint(w,ps);
        tb_draw();
        StretchBlt(dc,0,0,TBW,tb_h,tb_dc,0,0,TBW,tb_h,0xCC0020);
        EndPaint(w,ps); return 0; }
    case 0x0200: { tb_hover=1; int o=tb_hit(x,y); if(o!=tb_over){ tb_over=o; InvalidateRect(w,0,0); } return 0; }
    case 0x0201:
        if(y<TB_HEAD){
            if(x>=TBW-30) toolbox_set(0);
            else if(x>=TBW-58){ tb_scroll+=TB_CH; InvalidateRect(w,0,0); }
            else if(x>=TBW-84){ tb_scroll-=TB_CH; InvalidateRect(w,0,0); }
        } else { int k=tb_hit(x,y); if(k>=0) tb_pick(k); }
        SetFocus(view); return 0;
    case 0x020A: tb_scroll-=((short)(wp>>16))*(TB_CH/2)/120; InvalidateRect(w,0,0); return 0;
    }
    return DefWindowProcA(w,m,wp,lp);
}
static void toolbox_create(H inst){
    WNDCLASSA_ tc={0}; tc.style=3; tc.proc=tbproc; tc.inst=inst; tc.cls="povtoolbox"; tc.cursor=LoadCursorA(0,(const char*)32512);
    RegisterClassA(&tc);
    tb_wnd=CreateWindowExA(0x200,"povtoolbox",0,0x40000000,0,0,TBW,100,wnd,0,inst,0);          /* a child, hidden until opened */
    H wdc=GetDC(tb_wnd); tb_dc=CreateCompatibleDC(wdc);
    BMI_ bi={0}; bi.size=40; bi.w=TBW; bi.h=-TBMAXH; bi.planes=1; bi.bits=32;
    H bmp=CreateDIBSection(wdc,&bi,0,(void**)&tb_px,0,0); if(bmp) SelectObject(tb_dc,bmp);
    tb_font=CreateFontA(-14,0,0,0,400,0,0,0,1,0,0,0,0,"Segoe UI"); tb_bold=CreateFontA(-17,0,0,0,700,0,0,0,1,0,0,0,0,"Segoe UI");
}
