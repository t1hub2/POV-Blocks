/* ---- the GUI system ----
   A map can carry screen elements: frames, labels, buttons, bars and pictures. They are made in
   the GUI designer (Studio: Insert > GUI designer) and shown while the game plays. Scripts reach
   them by name: gui("Score").text = "Coins: " + coins. Positions and sizes are in thousandths of
   the screen, so the picture looks the same on every window size. */
#define MAXGUI 64
#define GUI_REC 112                                   /* bytes per element in a map file */
enum { GK_FRAME, GK_LABEL, GK_BUTTON, GK_BAR, GK_IMAGE, NGK };
static const char *const GK_NAME[NGK]={"Frame","Label","Button","Bar","Image"};
typedef struct {
    char name[20], text[48];
    int kind, x, y, w, h;                             /* thousandths of the screen */
    unsigned bg, fg;                                  /* 0xRRGGBB: background and text (bar: the filled part) */
    int size, align, vis, border, value, icon;        /* text height (thousandths), 0 left 1 right 2 centre, shown, outline, bar 0..100, picture */
    int clk;                                          /* a click waiting for the script (never saved) */
} Gui;
static Gui gui[MAXGUI], gui_saved[MAXGUI];
static int ngui, gui_saved_n;

static void gui_copy_str(char *d,const char *s,int cap){ int i=0; for(;s[i] && i<cap-1;i++) d[i]=s[i]; for(;i<cap;i++) d[i]=0; }
static int gui_same(const char *a,const char *b){ for(;*a||*b;a++,b++){ int x=*a, y=*b; if(x>='A'&&x<='Z') x+=32; if(y>='A'&&y<='Z') y+=32; if(x!=y) return 0; } return 1; }
static int gui_find(const char *name){ for(int i=0;i<ngui;i++) if(gui_same(gui[i].name,name)) return i; return -1; }
static void gui_defaults(Gui *g,int kind){
    for(int i=0;i<(int)sizeof *g;i++) ((char*)g)[i]=0;
    g->kind=kind; g->vis=1; g->size=40; g->align=2; g->border=1;
    switch(kind){
    case GK_FRAME:  g->x=350; g->y=300; g->w=300; g->h=300; g->bg=0x202020; g->fg=0xFFFFFF; break;
    case GK_LABEL:  g->x=380; g->y=60;  g->w=240; g->h=70;  g->bg=0x000000; g->fg=0xFFFFFF; g->border=0; gui_copy_str(g->text,"Label",48); break;
    case GK_BUTTON: g->x=400; g->y=450; g->w=200; g->h=80;  g->bg=0x2E5E9E; g->fg=0xFFFFFF; gui_copy_str(g->text,"Button",48); break;
    case GK_BAR:    g->x=350; g->y=900; g->w=300; g->h=40;  g->bg=0x202020; g->fg=0x40C040; g->value=60; g->size=30; break;
    case GK_IMAGE:  g->x=450; g->y=400; g->w=100; g->h=178; g->bg=0x000000; g->fg=0xFFFFFF; g->border=0; g->icon=1; break;
    }
}
/* the first free name "Button1", "Button2"... */
static void gui_unique(char *out,const char *base){
    for(int n=1;n<1000;n++){
        char t[20]; int k=0; for(;base[k] && k<12;k++) t[k]=base[k];
        char d[4]; int dn=0, v=n; do{ d[dn++]=(char)('0'+v%10); v/=10; }while(v);
        while(dn) t[k++]=d[--dn]; t[k]=0;
        if(gui_find(t)<0){ gui_copy_str(out,t,20); return; }
    }
    gui_copy_str(out,base,20);
}
static int gui_add(int kind){
    if(ngui>=MAXGUI || kind<0 || kind>=NGK) return -1;
    Gui *g=&gui[ngui]; gui_defaults(g,kind); gui_unique(g->name,GK_NAME[kind]);
    return ngui++;
}
static void gui_remove(int i){
    if(i<0 || i>=ngui) return;
    for(int k=i;k<ngui-1;k++) gui[k]=gui[k+1];
    ngui--;
}
static int gui_duplicate(int i){
    if(i<0 || i>=ngui || ngui>=MAXGUI) return -1;
    Gui c=gui[i]; char base[20]; gui_copy_str(base,GK_NAME[c.kind],20);
    gui_unique(c.name,base);
    c.x+=20; c.y+=20; if(c.x+c.w>1000) c.x=1000-c.w; if(c.y+c.h>1000) c.y=1000-c.h; if(c.x<0) c.x=0; if(c.y<0) c.y=0;
    gui[ngui]=c; return ngui++;
}
static void gui_clear(void){ ngui=0; }
static void gui_play_start(void){ for(int i=0;i<ngui;i++){ gui[i].clk=0; gui_saved[i]=gui[i]; } gui_saved_n=ngui; }
static void gui_play_stop(void){ ngui=gui_saved_n; for(int i=0;i<ngui;i++){ gui[i]=gui_saved[i]; gui[i].clk=0; } }
/* topmost element under a point (thousandths), or -1; only shown ones when only_shown */
static int gui_at(int px,int py,int only_shown){
    for(int i=ngui-1;i>=0;i--){
        const Gui *g=&gui[i];
        if(only_shown && !g->vis) continue;
        if(px>=g->x && py>=g->y && px<g->x+g->w && py<g->y+g->h) return i;
    }
    return -1;
}
static int gui_clampi(int v,int lo,int hi){ return v<lo?lo:v>hi?hi:v; }
static void gui_fix(Gui *g){                             /* keep every number in range */
    g->w=gui_clampi(g->w,10,1000); g->h=gui_clampi(g->h,10,1000);
    g->x=gui_clampi(g->x,-500,1000); g->y=gui_clampi(g->y,-500,1000);
    g->size=gui_clampi(g->size,10,300); g->value=gui_clampi(g->value,0,100);
    g->align=gui_clampi(g->align,0,2); g->vis=g->vis!=0; g->border=g->border!=0;
    g->bg&=0xFFFFFF; g->fg&=0xFFFFFF;
}
/* colours: "#RRGGBB" or a name from the colour list */
static int gui_parse_colour(const char *s,unsigned *out){
    if(s[0]=='#'){
        unsigned v=0; int n=0;
        for(int i=1;s[i];i++){ int c=s[i], d= c>='0'&&c<='9' ? c-'0' : c>='a'&&c<='f' ? c-'a'+10 : c>='A'&&c<='F' ? c-'A'+10 : -1; if(d<0 || n>=6) return 0; v=v*16+(unsigned)d; n++; }
        if(n!=6) return 0; *out=v; return 1;
    }
    for(int i=0;i<NCOL;i++) if(gui_same(s,COL_NAME[i])){
        v3 c=COL_RGB[i]; if(i==0) c=V(.6f,.6f,.6f);
        *out=((unsigned)(fmin_(c.x,1)*255)<<16)|((unsigned)(fmin_(c.y,1)*255)<<8)|(unsigned)(fmin_(c.z,1)*255); return 1;
    }
    return 0;
}
