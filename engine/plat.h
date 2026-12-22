/* Windows code shared by Studio and the player. Built without the C runtime to keep memory small. */
#include "core.h"
typedef void *H; typedef unsigned long DW; typedef unsigned long long U64; typedef long long I64;
#define API __declspec(dllimport)
typedef I64 (*WNDPROC)(H,unsigned,U64,I64);
typedef struct { unsigned style; WNDPROC proc; int ce,we; H inst,icon,cursor,brush; const char *menu,*cls; } WNDCLASSA_;
typedef struct { H hwnd; unsigned message; U64 wp; I64 lp; DW time; long x,y; DW priv; } MSG_;
typedef struct { long l,t,r,b; } RECT_;
typedef struct { DW size; long w,h; unsigned short planes,bits; DW comp,img; long xp,yp; DW used,imp; DW colors[1]; } BMI_;
typedef struct { unsigned short arch,res; DW page; void *mn,*mx; U64 mask; DW ncpu,type,gran; unsigned short lvl,rev; } SYSINFO_;
API H GetModuleHandleA(const char*); API void ExitProcess(unsigned); API void Sleep(DW);
API int QueryPerformanceCounter(I64*); API int QueryPerformanceFrequency(I64*);
API H CreateThread(void*,U64,DW(*)(void*),void*,DW,DW*); API H CreateEventA(void*,int,int,const char*);
API int SetEvent(H); API DW WaitForSingleObject(H,DW); API void GetSystemInfo(SYSINFO_*);
API int SetProcessWorkingSetSize(H,U64,U64); API H GetCurrentProcess(void);
API unsigned short RegisterClassA(const WNDCLASSA_*);
API H LoadIconA(H,const char*);
API H CreateWindowExA(DW,const char*,const char*,DW,int,int,int,int,H,H,H,void*);
API I64 DefWindowProcA(H,unsigned,U64,I64); API int PeekMessageA(MSG_*,H,unsigned,unsigned,unsigned);
API int TranslateMessage(const MSG_*); API I64 DispatchMessageA(const MSG_*); API void PostQuitMessage(int);
API H GetDC(H); API int ShowWindow(H,int); API int GetClientRect(H,RECT_*); API int AdjustWindowRect(RECT_*,DW,int);
API H LoadCursorA(H,const char*); API H SetCapture(H); API int ReleaseCapture(void);
API H GetForegroundWindow(void); API int SetProcessDPIAware(void);
API H CreateCompatibleDC(H); API H CreateDIBSection(H,const BMI_*,unsigned,void**,H,DW);
API H SelectObject(H,H); API int StretchBlt(H,int,int,int,int,H,int,int,int,int,DW);
API int PatBlt(H,int,int,int,int,DW); API int SetStretchBltMode(H,int); API int GdiFlush(void);
API int GetTextExtentPoint32A(H,const char*,int,long*);
API int SetWindowTextA(H,const char*);
API int SetBkMode(H,int); API DW SetTextColor(H,DW); API int TextOutA(H,int,int,const char*,int);

API H CreateMenu(void); API H CreatePopupMenu(void); API int AppendMenuA(H,unsigned,U64,const char*);
API DW CheckMenuItem(H,unsigned,unsigned); API H SetFocus(H); API I64 SendMessageA(H,unsigned,U64,I64);
API int MoveWindow(H,int,int,int,int,int); API int InvalidateRect(H,const void*,int); API int MessageBoxA(H,const char*,const char*,unsigned);
API int DestroyWindow(H); API H GetStockObject(int);

typedef struct {
    DW size; H owner,inst; const char *filter; char *custom; DW maxcustom,filterindex;
    char *file; DW maxfile; char *title_; DW maxtitle; const char *dir,*caption; DW flags;
    unsigned short fileoff,extoff; const char *defext; I64 data; void *hook; const char *templ;
    void *reserved; DW reserved2,flagsex;
} OFN_;
_Static_assert(sizeof(OFN_)==152,"OPENFILENAMEA layout");
API int GetWindowTextA(H,char*,int);
API int GetOpenFileNameA(OFN_*); API int GetSaveFileNameA(OFN_*);
typedef struct { DW size; H owner,inst; DW rgb; DW *custom; DW flags; I64 data; void *hook; const char *templ; } CC_;
_Static_assert(sizeof(CC_)==72,"CHOOSECOLORA layout");
API int ChooseColorA(CC_*); API H LoadImageA(H,const char*,unsigned,int,int,unsigned);
API int GetDIBits(H,H,unsigned,unsigned,void*,BMI_*,unsigned); API int DeleteObject(H); API int DeleteDC(H);
API short GetKeyState(int); API int EnableWindow(H,int);
API H CreateFileA(const char*,DW,DW,void*,DW,DW,H); API int ReadFile(H,void*,DW,DW*,void*);
API int WriteFile(H,const void*,DW,DW*,void*); API int CloseHandle(H);

API unsigned timeBeginPeriod(unsigned);

int _fltused=1;
void *memset(void *d,int c,U64 n){ volatile unsigned char *p=d; while(n--) *p++=(unsigned char)c; return d; }
void *memcpy(void *d,const void *s,U64 n){ volatile unsigned char *p=d; const unsigned char *q=s; while(n--) *p++=*q++; return d; }
void *memmove(void *d,const void *s,U64 n){ volatile unsigned char *p=d; const unsigned char *q=s; if(p<=q) while(n--) *p++=*q++; else { p+=n; q+=n; while(n--) *--p=*--q; } return d; }

static int running=1, dirty=1, drag, lastx, lasty, keys[256];
static unsigned *fb;
static int cur_w=MAXW,cur_h=MAXH,cur_aa=2,nthreads=1,level=1;
static const int RW[6]={240,320,480,640,800,960};
static int fixed_=-1;
static H go[16],done[16];
static volatile long next_row;
static void work(void){
    if(hq_job){ hq_work(); return; }
    for(;;){
        int y=(int)__atomic_fetch_add(&next_row,4,__ATOMIC_RELAXED);
        if(y>=cur_h) return;
        render_rows(fb,MAXW,cur_w,cur_h,y,1,cur_aa,y+4<cur_h?y+4:cur_h);
    }
}
static DW worker(void *arg){
    int id=(int)(U64)arg;
    for(;;){ WaitForSingleObject(go[id],0xFFFFFFFF); work(); SetEvent(done[id]); }
}
static void render(void){
    setup_frame(); next_row=0;
    for(int i=1;i<nthreads;i++) SetEvent(go[i]);
    work();
    for(int i=1;i<nthreads;i++) WaitForSingleObject(done[i],0xFFFFFFFF);
}
static void clamp_view(void){ G.pitch=fmin_(fmax_(G.pitch,-1.45f),1.45f); }

API int SetMenu(H,H); API I64 GetWindowLongPtrA(H,int); API I64 SetWindowLongPtrA(H,int,I64);
API int SetWindowPos(H,H,int,int,int,int,unsigned);
typedef struct { unsigned length,flags,show; long pt[4]; RECT_ normal; } PLACEMENT_;
typedef struct { DW size; RECT_ mon,work_; DW flags; } MONITOR_;
#ifdef _WIN32
_Static_assert(sizeof(PLACEMENT_)==44 && sizeof(MONITOR_)==40,"window structure layout");
#endif
API int GetWindowPlacement(H,PLACEMENT_*); API int SetWindowPlacement(H,const PLACEMENT_*);
API H MonitorFromWindow(H,DW); API int GetMonitorInfoA(H,MONITOR_*);
API int ExtTextOutA(H,int,int,unsigned,const RECT_*,const char*,unsigned,const int*);
API int ExcludeClipRect(H,int,int,int,int); API int SelectClipRgn(H,H); API DW SetBkColor(H,DW);
API H CreateFontA(int,int,int,int,int,DW,DW,DW,DW,DW,DW,DW,DW,const char*);
#include "i18n.h"

static void start_threads(void){
    SYSINFO_ si; GetSystemInfo(&si);
    nthreads=(int)si.ncpu; if(nthreads>16) nthreads=16; if(nthreads<1) nthreads=1;
    for(int i=1;i<nthreads;i++){
        go[i]=CreateEventA(0,0,0,0); done[i]=CreateEventA(0,0,0,0);
        CreateThread(0,0x10000,worker,(void*)(U64)i,0x10000,0);
    }
}
/* the picture is drawn into this, then stretched onto the window */
static H make_back_buffer(H dc){
    H mem=CreateCompatibleDC(dc);
    BMI_ bi={0}; bi.size=40; bi.w=MAXW; bi.h=-MAXH; bi.planes=1; bi.bits=32;
    H bmp=CreateDIBSection(dc,&bi,0,(void**)&fb,0,0);
    if(!bmp) ExitProcess(1);
    SelectObject(mem,bmp); SetStretchBltMode(dc,3);
    return mem;
}
static int ox,oy,ow=960,oh=540;             /* where the picture sits in the window */
static char said_shown[200];                /* the script message now on screen */
/* what say() last said, in a dark box near the bottom of the picture */
static int said_box(H dc,RECT_ *box){
    static H big;
    int n=0; for(;n<199 && said[n];n++) said_shown[n]=said[n]=='\r'||said[n]=='\n'?' ':said[n];
    said_shown[n]=0;
    if(!playing || !n) return 0;
    if(!big) big=CreateFontA(-20,0,0,0,600,0,0,0,1,0,0,0,0,"Segoe UI");
    SelectObject(dc,big);
    long size[2];
    for(;;){ GetTextExtentPoint32A(dc,said_shown,n,size); if(size[0]<=ow-28 || n<=1) break; n--; }
    box->l=ox+(ow-size[0])/2-10; box->r=box->l+size[0]+20;
    box->b=oy+oh-16; box->t=box->b-size[1]-10;
    return n;
}
/* the health bar, hotbar and backpack: drawn with the system after the picture */
#include "sounds.h"
#include "mp3.h"
API int PlaySoundA(const char*,H,DW);
API int AlphaBlend(H,int,int,int,int,H,int,int,int,int,DW);
/* sounds queued by the game: the system plays them straight from memory */
/* Sound: a small mixer that feeds the sound card on its own thread, so several sounds can play at once.
   If the sound card cannot be opened, each sound goes through PlaySound instead (one at a time). */
typedef struct { unsigned short tag,ch; unsigned rate,avg; unsigned short align,bits,cb; } WFX_;
typedef struct { char *data; DW len,rec; U64 user; DW flags,loops; void *next; U64 res; } WHDR_;
API unsigned waveOutOpen(H*,unsigned,const WFX_*,U64,U64,DW);
API unsigned waveOutPrepareHeader(H,WHDR_*,unsigned); API unsigned waveOutWrite(H,WHDR_*,unsigned);
#define VOICES 16
#define MIX_N 1024
#define MIX_RATE 22050
static struct { const unsigned char *d; unsigned frames; int ch, bytes; float step, pos; volatile int on; int mp; } voice[VOICES];
#define MP3_VOICES 3
static Mp3 mp3_v[MP3_VOICES]; static volatile int mp3_busy[MP3_VOICES];
static short mix_buf[4][MIX_N]; static WHDR_ mix_hdr[4]; static H wave_out; static int audio_state;   /* 0 not tried, 1 mixer, 2 PlaySound */
static void mix_fill(short *out){
    for(int i=0;i<MIX_N;i++){
        float acc=0;
        for(int v=0;v<VOICES;v++){
            if(!voice[v].on) continue;
            if(voice[v].mp>=0){                                    /* an mp3: decoded a frame at a time */
                Mp3 *m=&mp3_v[voice[v].mp];
                while((int)voice[v].pos>=m->npcm){
                    voice[v].pos-=(float)m->npcm;
                    if(mp3_frame(m)<=0){ voice[v].on=0; mp3_busy[voice[v].mp]=0; break; }
                }
                if(!voice[v].on) continue;
                int ip=(int)voice[v].pos;
                acc+=(m->pcm[0][ip]+m->pcm[1][ip])*.5f*32767.f*.7f;
                voice[v].pos+=voice[v].step;
                continue;
            }
            unsigned ip=(unsigned)voice[v].pos;
            if(ip>=voice[v].frames){ voice[v].on=0; continue; }
            const unsigned char *q=voice[v].d+(U64)ip*voice[v].ch*voice[v].bytes;
            float s=0;
            for(int c=0;c<voice[v].ch;c++){
                if(voice[v].bytes==1) s+=((int)q[c]-128)*256.f;
                else s+=(float)(short)(q[c*2]|(q[c*2+1]<<8));
            }
            acc+=s/voice[v].ch*.7f;
            voice[v].pos+=voice[v].step;
        }
        out[i]=(short)(acc>32000?32000:acc<-32000?-32000:acc);
    }
}
static DW audio_thread(void *arg){
    for(;;){
        for(int b=0;b<4;b++) if(mix_hdr[b].flags&1){ mix_fill(mix_buf[b]); waveOutWrite(wave_out,&mix_hdr[b],sizeof(WHDR_)); }
        Sleep(6);
    }
    return 0;
}
static int audio_open(void){
    WFX_ f; f.tag=1; f.ch=1; f.rate=MIX_RATE; f.bits=16; f.align=2; f.avg=MIX_RATE*2; f.cb=0;
    if(waveOutOpen(&wave_out,0xFFFFFFFFu,&f,0,0,0)) return 0;
    for(int b=0;b<4;b++){
        mix_hdr[b].data=(char*)mix_buf[b]; mix_hdr[b].len=MIX_N*2; mix_hdr[b].flags=0; mix_hdr[b].loops=0;
        if(waveOutPrepareHeader(wave_out,&mix_hdr[b],sizeof(WHDR_))) return 0;
        for(int i=0;i<MIX_N;i++) mix_buf[b][i]=0;
        if(waveOutWrite(wave_out,&mix_hdr[b],sizeof(WHDR_))) return 0;
    }
    return CreateThread(0,0,audio_thread,0,0,0)!=0;
}
/* start one sound in the mixer; 0 if it is not a wav the mixer understands */
static int voice_start(const unsigned char *w,int n){
    if(is_mp3(w,n)){
        int slot=-1; for(int k=0;k<MP3_VOICES;k++) if(!mp3_busy[k]){ slot=k; break; }
        if(slot<0) return 1;                                       /* all busy: skip this one */
        if(!mp3_open(&mp3_v[slot],w,n)) return 0;
        for(int v=0;v<VOICES;v++) if(!voice[v].on){
            mp3_v[slot].npcm=0; mp3_busy[slot]=1;
            voice[v].mp=slot; voice[v].step=(float)mp3_v[slot].sr/MIX_RATE; voice[v].pos=0; voice[v].on=1;
            return 1;
        }
        return 1;
    }
    int ch=1,bits=8; unsigned rate=0, off=0, len=0, p=12;
    while(p+8<=(unsigned)n){
        unsigned l=le32(w+p+4);
        if(w[p]=='f'&&w[p+1]=='m'&&w[p+2]=='t'){ ch=(int)le16(w+p+10); rate=le32(w+p+12); bits=(int)le16(w+p+22); }
        else if(w[p]=='d'&&w[p+1]=='a'&&w[p+2]=='t'){ off=p+8; len=l; if(off+len>(unsigned)n) len=(unsigned)n-off; break; }
        p+=8+l+(l&1);
    }
    if(!rate || !off || (ch!=1 && ch!=2) || (bits!=8 && bits!=16)) return 0;
    for(int v=0;v<VOICES;v++) if(!voice[v].on){
        voice[v].d=w+off; voice[v].ch=ch; voice[v].bytes=bits/8; voice[v].frames=len/(unsigned)(ch*bits/8);
        voice[v].mp=-1; voice[v].step=(float)rate/MIX_RATE; voice[v].pos=0; voice[v].on=1;
        return 1;
    }
    return 1;                                                      /* all busy: skip this one */
}
static void play_sounds(void){
    int id;
    while((id=sound_take())>=0){
        const unsigned char *p=0; int n=0;
        if(id<4){ p=BUILTIN_WAV[id]; n=BUILTIN_LEN[id]; }
        else if(id-SND_CUSTOM<n_snd){ p=snd_pool+snd[id-SND_CUSTOM].off; n=snd[id-SND_CUSTOM].len; }
        if(!p) continue;
        if(!audio_state) audio_state= audio_open() ? 1 : 2;
        if(audio_state==1 && voice_start(p,n)) continue;
        if(is_mp3(p,n)) continue;                                  /* no mixer, no mp3 */
        PlaySoundA((const char*)p,0,7);                           /* SND_ASYNC | SND_NODEFAULT | SND_MEMORY */
    }
}
/* item icons: a small 32-bit picture per icon, made the first time it is drawn */
static H icon_dc[MAX_ICONS+1], icon_bmp[MAX_ICONS+1]; static unsigned icon_sum[MAX_ICONS+1];
static unsigned icon_check(int i){ unsigned s=0; for(int k=0;k<ICON_BYTES;k+=7) s=s*31+icon_px[i][k]; return s|1; }
static H icon_get(H dc,int i){
    unsigned sum=icon_check(i);
    if(icon_dc[i] && icon_sum[i]==sum) return icon_dc[i];
    if(icon_dc[i]){ DeleteDC(icon_dc[i]); DeleteObject(icon_bmp[i]); icon_dc[i]=0; }
    BMI_ bi={0}; bi.size=40; bi.w=ICON_PX; bi.h=-ICON_PX; bi.planes=1; bi.bits=32;
    unsigned char *bits=0; H bmp=CreateDIBSection(dc,&bi,0,(void**)&bits,0,0);
    if(!bmp || !bits) return 0;
    for(int k=0;k<ICON_PX*ICON_PX;k++){                         /* premultiplied B G R A */
        const unsigned char *s=&icon_px[i][k*4]; unsigned a=s[3];
        bits[k*4]=(unsigned char)(s[2]*a/255); bits[k*4+1]=(unsigned char)(s[1]*a/255); bits[k*4+2]=(unsigned char)(s[0]*a/255); bits[k*4+3]=(unsigned char)a;
    }
    H m=CreateCompatibleDC(dc); SelectObject(m,bmp);
    icon_dc[i]=m; icon_bmp[i]=bmp; icon_sum[i]=sum; return m;
}
API H CreateSolidBrush(DW);
static H hud_fonts[16]; static int hud_sizes[16];
static H hud_font(int size){
    for(int i=0;i<16;i++){ if(!hud_fonts[i]){ hud_fonts[i]=CreateFontA(-size,0,0,0,700,0,0,0,1,0,0,0,0,"Segoe UI"); hud_sizes[i]=size; return hud_fonts[i]; }
                           if(hud_sizes[i]==size) return hud_fonts[i]; }
    return hud_fonts[0];
}
static DW bgr(unsigned c){ return ((c&255u)<<16)|(c&0xFF00u)|(c>>16); }
static void hud_fill(H dc,int x,int y,int w,int h,unsigned c){
    H br=CreateSolidBrush(bgr(c)); H old=SelectObject(dc,br);
    PatBlt(dc,x,y,w,h,0xF00021);                                  /* PATCOPY */
    SelectObject(dc,old); DeleteObject(br);
}
static void hud_draw(H dc){
    hud_build(ow,oh);
    SetBkMode(dc,1);
    for(int i=0;i<nhud;i++){
        const HudCmd *k=&hud[i];
        if(k->kind==H_RECT) hud_fill(dc,ox+k->x,oy+k->y,k->w,k->h,k->c1);
        else if(k->kind==H_IMAGE){
            if(k->id>0 && k->id<=n_icons){ H m=icon_get(dc,k->id); if(m) AlphaBlend(dc,ox+k->x,oy+k->y,k->w,k->h,m,0,0,ICON_PX,ICON_PX,0x01FF0000u); }
        }
        else if(k->kind==H_GRAD){
            for(int s=0;s<k->w;s+=2){
                float t=k->w>1?(float)s/(float)(k->w-1):0; unsigned c=0;
                for(int sh=0;sh<24;sh+=8){ int a=(int)(k->c1>>sh&255), b=(int)(k->c2>>sh&255); c|=(unsigned)(a+(int)((b-a)*t))<<sh; }
                hud_fill(dc,ox+k->x+s,oy+k->y,k->w-s<2?k->w-s:2,k->h,c);
            }
        } else {
            int n=0; while(k->text[n]) n++;
            SelectObject(dc,hud_font(k->size));
            long sz[2]; GetTextExtentPoint32A(dc,k->text,n,sz);
            int x=k->x; if(k->align==1) x=k->x+k->w-sz[0]; else if(k->align==2) x=k->x+(k->w-sz[0])/2;
            SetTextColor(dc,0); ExtTextOutA(dc,ox+x+1,oy+k->y+1,0,0,k->text,(unsigned)n,0);
            SetTextColor(dc,bgr(k->c1)); ExtTextOutA(dc,ox+x,oy+k->y,0,0,k->text,(unsigned)n,0);
        }
    }
}
/* stretch the rendered picture over `area`, keeping 16:9, with black around it */
static void present(H dc,H mem,H area){
    RECT_ cr; GetClientRect(area,&cr);
    int ww=cr.r, wh=cr.b; ow=ww; oh=ww*9/16;
    if(oh>wh){ oh=wh; ow=wh*16/9; }
    ox=(ww-ow)/2; oy=(wh-oh)/2;
    if(oy>0){ PatBlt(dc,0,0,ww,oy,0x42); PatBlt(dc,0,oy+oh,ww,wh-oy-oh,0x42); }
    if(ox>0){ PatBlt(dc,0,0,ox,wh,0x42); PatBlt(dc,ox+ow,0,ww-ox-ow,wh,0x42); }
    RECT_ box; int n=said_box(dc,&box);
    if(n) ExcludeClipRect(dc,box.l,box.t,box.r,box.b);             /* no flicker under the message */
    StretchBlt(dc,ox,oy,ow,oh,mem,0,0,cur_w,cur_h,0x00CC0020);
    hud_draw(dc);
    if(n){
        SelectClipRgn(dc,0);
        SetBkColor(dc,0x202020); SetTextColor(dc,0xF0F0F0);
        ExtTextOutA(dc,box.l+10,box.t+5,2,&box,said_shown,(unsigned)n,0);
    }
}
/* has say() changed since it was drawn? */
static int said_differs(void){
    if(!playing) return 0;
    for(int i=0;i<199;i++){
        char c=said[i]=='\r'||said[i]=='\n'?' ':said[i];
        if(c!=said_shown[i]) return 1;
        if(!c) return 0;
    }
    return 0;
}
/* a borderless window covering its whole screen, and back again */
static void window_fullscreen(H w,int on,H bar){
    static PLACEMENT_ was; static I64 style;
    if(on){
        was.length=sizeof was; GetWindowPlacement(w,&was);
        style=GetWindowLongPtrA(w,-16);
        MONITOR_ m={0}; m.size=sizeof m; GetMonitorInfoA(MonitorFromWindow(w,2),&m);
        SetMenu(w,0);
        SetWindowLongPtrA(w,-16,(I64)0x92000000u);                  /* popup, visible, clip children */
        SetWindowPos(w,0,m.mon.l,m.mon.t,m.mon.r-m.mon.l,m.mon.b-m.mon.t,0x20|0x40);
    } else {
        SetWindowLongPtrA(w,-16,style);
        SetMenu(w,bar);
        SetWindowPlacement(w,&was);
        SetWindowPos(w,0,0,0,0,0,0x1|0x2|0x4|0x20);                 /* redo the frame only */
    }
}
/* a buffer the size of the file being read or written, given back straight after */
#ifndef _WIN32
void *VirtualAlloc(void*,U64,DW,DW);
#endif
API int VirtualFree(void*,U64,DW); API DW GetFileSize(H,DW*);
#define MAX_FILE (600u<<20)
static unsigned char *filebuf;
static void drop_buffer(void){ if(filebuf){ VirtualFree(filebuf,0,0x8000); filebuf=0; } }
static int make_buffer(U64 n){ drop_buffer(); filebuf=VirtualAlloc(0,n?n:1,0x3000,4); return filebuf!=0; }
/* reads a whole file into filebuf; returns its length, -1 if it cannot be opened, -2 if too big */
static int slurp(const char *name){
    H f=CreateFileA(name,0x80000000,1,0,3,0x80,0);
    if(f==(H)(I64)-1) return -1;
    DW high=0, size=GetFileSize(f,&high);
    if(high || size>MAX_FILE || !make_buffer((U64)size+1)){ CloseHandle(f); return -2; }
    DW got=0; int ok=ReadFile(f,filebuf,size,&got,0);
    CloseHandle(f);
    return ok ? (int)got : 0;
}
static char *put(char *p,const char *s){ while(*s) *p++=*s++; return p; }
