/* ---- Unicode text. The program keeps all its text as UTF-8; these turn it into what Windows wants, and the
   translation (lang.h) is applied to menus, buttons, messages and drawn text. ---- */
typedef unsigned short WCH;
API unsigned short RegisterClassW(const WNDCLASSA_*);
API H CreateWindowExW(DW,const WCH*,const WCH*,DW,int,int,int,int,H,H,H,void*);
API I64 DefWindowProcW(H,unsigned,U64,I64); API int PeekMessageW(MSG_*,H,unsigned,unsigned,unsigned);
API I64 DispatchMessageW(const MSG_*);
API int SetWindowTextW(H,const WCH*); API int GetWindowTextW(H,WCH*,int);
API int AppendMenuW(H,unsigned,U64,const WCH*); API I64 SendMessageW(H,unsigned,U64,I64);
API int MessageBoxW(H,const WCH*,const WCH*,unsigned); API int DrawMenuBar(H);
API int TextOutW(H,int,int,const WCH*,int); API int ExtTextOutW(H,int,int,unsigned,const RECT_*,const WCH*,unsigned,const int*);
API int GetTextExtentPoint32W(H,const WCH*,int,long*);
API H CreateFontW(int,int,int,int,int,DW,DW,DW,DW,DW,DW,DW,DW,const WCH*);
API int GetOpenFileNameW(OFN_*); API int GetSaveFileNameW(OFN_*);
API H LoadImageW(H,const WCH*,unsigned,int,int,unsigned); API H CreateFileW(const WCH*,DW,DW,void*,DW,DW,H);
API unsigned short GetUserDefaultUILanguage(void);

/* UTF-8 to UTF-16; n<0 means "up to the end". Returns the number of 16-bit units (a 0 is added when there is room). */
static int u8w(const char *s,int n,WCH *o,int cap){
    int k=0; const unsigned char *p=(const unsigned char*)s; if(!p){ if(cap>0) o[0]=0; return 0; }
    for(int i=0; (n<0 ? p[i] : i<n && p[i]) && k<cap-2; ){
        unsigned c=p[i], need=0;
        if(c<0x80){ i++; }
        else if(c>=0xC2 && c<0xE0){ c&=0x1F; need=1; }
        else if(c>=0xE0 && c<0xF0){ c&=0x0F; need=2; }
        else if(c>=0xF0 && c<0xF5){ c&=0x07; need=3; }
        else { i++; o[k++]=(WCH)c; continue; }                              /* a stray byte: take it as a Latin-1 letter */
        if(need){
            if(n>=0 && i+(int)need>=n) break;                               /* cut in the middle of a letter: drop it */
            int ok=1; for(unsigned j=1;j<=need;j++){ int q= n<0 ? p[i+j] : (i+(int)j<n ? p[i+j] : 0); if((q&0xC0)!=0x80){ ok=0; break; } }
            if(!ok){ o[k++]=(WCH)p[i++]; continue; }
            for(unsigned j=1;j<=need;j++) c=(c<<6)|(p[i+j]&0x3F);
            i+=1+(int)need;
        }
        if(c>=0x10000){ c-=0x10000; o[k++]=(WCH)(0xD800+(c>>10)); o[k++]=(WCH)(0xDC00+(c&0x3FF)); }
        else o[k++]=(WCH)c;
    }
    if(k<cap) o[k]=0;
    return k;
}
/* UTF-16 to UTF-8 (only whole characters are written; a 0 is added) */
static int w8u(const WCH *w,int n,char *o,int cap){
    int k=0; if(cap<=0) return 0;
    for(int i=0; (n<0 ? w[i] : i<n); i++){
        unsigned c=w[i]; if(n>=0 && !c) break;
        if(c>=0xD800 && c<0xDC00 && (n<0 ? w[i+1] : i+1<n)){ c=0x10000+((c-0xD800)<<10)+(w[i+1]-0xDC00); i++; }
        int len= c<0x80?1: c<0x800?2: c<0x10000?3:4;
        if(k+len>=cap) break;
        if(len==1) o[k++]=(char)c;
        else if(len==2){ o[k++]=(char)(0xC0|(c>>6)); o[k++]=(char)(0x80|(c&0x3F)); }
        else if(len==3){ o[k++]=(char)(0xE0|(c>>12)); o[k++]=(char)(0x80|((c>>6)&0x3F)); o[k++]=(char)(0x80|(c&0x3F)); }
        else { o[k++]=(char)(0xF0|(c>>18)); o[k++]=(char)(0x80|((c>>12)&0x3F)); o[k++]=(char)(0x80|((c>>6)&0x3F)); o[k++]=(char)(0x80|(c&0x3F)); }
    }
    o[k]=0; return k;
}
static WCH uw_text[SRC_MAX+8], uw_small[1024], uw_cls[64];
/* the text of n bytes (or up to its end), translated when asked, as UTF-16 */
static int u8w_t(const char *s,int n,int tr,WCH *o,int cap){
    if(!s){ o[0]=0; return 0; }
    int len=0; if(n<0){ while(s[len]) len++; } else { while(len<n && s[len]) len++; }
    if(len>=699 || !tr) return u8w(s,len,o,cap);                 /* long text: no lookup */
    char tmp[700]; for(int i=0;i<len;i++) tmp[i]=s[i];
    tmp[len]=0;
    return u8w(T(tmp),-1,o,cap);
}
static unsigned short u_RegisterClass(const WNDCLASSA_ *c){
    WNDCLASSA_ w=*c; u8w(c->cls,-1,uw_cls,64); w.cls=(const char*)uw_cls; w.menu=0; return RegisterClassW(&w);
}
static H u_CreateWindowEx(DW ex,const char *cls,const char *text,DW style,int x,int y,int w,int h,H parent,H menu,H inst,void *param){
    WCH cn[40]; u8w(cls,-1,cn,40);
    u8w_t(text,-1,1,uw_small,1024);
    return CreateWindowExW(ex,cn,text?uw_small:0,style,x,y,w,h,parent,menu,inst,param);
}
static int u_SetWindowText(H w,const char *s){ u8w(s,-1,uw_text,SRC_MAX+8); return SetWindowTextW(w,uw_text); }
static int set_ui_text(H w,const char *s){ u8w_t(s,-1,1,uw_small,1024); return SetWindowTextW(w,uw_small); }     /* a label: translated */
static int u_GetWindowText(H w,char *o,int cap){
    int n=cap-1; if(n>SRC_MAX+6) n=SRC_MAX+6; if(n<0) return 0;
    int got=GetWindowTextW(w,uw_text,n+1); if(got<0) got=0; uw_text[got]=0;
    return w8u(uw_text,got,o,cap);
}
static int u_AppendMenu(H m,unsigned fl,U64 id,const char *text){
    if(fl&0x800) return AppendMenuW(m,fl,id,0);
    u8w_t(text,-1,1,uw_small,1024); return AppendMenuW(m,fl,id,uw_small);
}
static I64 u_SendMessage(H w,unsigned m,U64 wp,I64 lp){
    if(m==0x143 || m==0x180){ u8w_t((const char*)lp,-1,m==0x143,uw_small,1024); return SendMessageW(w,m,wp,(I64)uw_small); }      /* CB_ / LB_ADDSTRING */
    if(m==0x189){                                                                                                  /* LB_GETTEXT */
        I64 n=SendMessageW(w,0x18A,wp,0);                                                                          /* LB_GETTEXTLEN */
        if(n<0 || n>1000) return -1;
        SendMessageW(w,m,wp,(I64)uw_small); return w8u(uw_small,(int)n,(char*)lp,300);
    }
    return SendMessageW(w,m,wp,lp);
}
static int u_MessageBox(H o,const char *text,const char *cap,unsigned fl){
    static WCH a[4000], b[200]; u8w_t(text,-1,1,a,4000); u8w_t(cap,-1,1,b,200); return MessageBoxW(o,a,b,fl);
}
static int u_TextOut(H dc,int x,int y,const char *s,int n){ int k=u8w_t(s,n,1,uw_small,1024); return TextOutW(dc,x,y,uw_small,k); }
static int ExtTextOutRaw(H dc,int x,int y,unsigned o,const RECT_ *rc,const char *s,int n){ int k=u8w_t(s,n,0,uw_small,1024); return ExtTextOutW(dc,x,y,o,rc,uw_small,(unsigned)k,0); }
static int u_ExtTextOut(H dc,int x,int y,unsigned o,const RECT_ *rc,const char *s,unsigned n,const int *dx){
    int k=u8w_t(s,(int)n,1,uw_small,1024); return ExtTextOutW(dc,x,y,o,rc,uw_small,(unsigned)k,dx);
}
static int u_GetTextExtent(H dc,const char *s,int n,long *sz){ int k=u8w_t(s,n,1,uw_small,1024); return GetTextExtentPoint32W(dc,uw_small,k,sz); }
static H u_CreateFont(int h,int w,int e,int o,int wt,DW it,DW ul,DW so,DW cs,DW op,DW cp,DW q,DW pf,const char *face){
    WCH f[40]; u8w(face,-1,f,40); return CreateFontW(h,w,e,o,wt,it,ul,so,cs,op,cp,q,pf,f);
}
static int u_ofn(OFN_ *o,int save){
    static WCH filt[1200], file[528], capt[160], ext[16];
    int n=0; const char *p=o->filter;
    while(p && *p && n<1100){
        n+=u8w_t(p,-1,1,filt+n,1100-n)+1; while(*p) p++; p++;                 /* the words, translated */
        n+=u8w(p,-1,filt+n,1100-n)+1; while(*p) p++; p++;                     /* the pattern */
    }
    filt[n]=0;
    u8w(o->file,-1,file,520); u8w_t(o->caption,-1,1,capt,160); u8w(o->defext,-1,ext,16);
    OFN_ w=*o; w.filter=(const char*)filt; w.file=(char*)file; w.maxfile=520; w.caption=o->caption?(const char*)capt:0; w.defext=o->defext?(const char*)ext:0;
    int r= save ? GetSaveFileNameW(&w) : GetOpenFileNameW(&w);
    if(r) w8u(file,-1,o->file,(int)o->maxfile);
    return r;
}
static int u_GetOpenFileName(OFN_ *o){ return u_ofn(o,0); }
static int u_GetSaveFileName(OFN_ *o){ return u_ofn(o,1); }
static H u_CreateFile(const char *path,DW acc,DW share,void *sa,DW disp,DW fl,H tmpl){
    static WCH w[528]; u8w(path,-1,w,520); return CreateFileW(w,acc,share,sa,disp,fl,tmpl);
}
static H u_LoadImage(H inst,const char *path,unsigned type,int cx,int cy,unsigned fl){
    static WCH w[528]; u8w(path,-1,w,520); return LoadImageW(inst,w,type,cx,cy,fl);
}
#define RegisterClassA u_RegisterClass
#define CreateWindowExA u_CreateWindowEx
#define DefWindowProcA DefWindowProcW
#define PeekMessageA PeekMessageW
#define DispatchMessageA DispatchMessageW
#define SetWindowTextA u_SetWindowText
#define GetWindowTextA u_GetWindowText
#define AppendMenuA u_AppendMenu
#define SendMessageA u_SendMessage
#define MessageBoxA u_MessageBox
#define TextOutA u_TextOut
#define ExtTextOutA u_ExtTextOut
#define GetTextExtentPoint32A u_GetTextExtent
#define CreateFontA u_CreateFont
#define GetOpenFileNameA u_GetOpenFileName
#define GetSaveFileNameA u_GetSaveFileName
#define CreateFileA u_CreateFile
#define LoadImageA u_LoadImage

/* the chosen language is remembered in a small file next to the program */
#define LANG_FILE "POV-Blocks-Language.dat"
static void lang_save(void){
    H f=CreateFileA(LANG_FILE,0x40000000,0,0,2,0x80,0); if(f==(H)-1 || !f) return;
    unsigned char b[4]={'L','G',(unsigned char)lang,0}; DW n; WriteFile(f,b,4,&n,0); CloseHandle(f);
}
static void lang_load(void){
    unsigned short id=GetUserDefaultUILanguage()&0x3FF;            /* the Windows language: Russian 0x19, Ukrainian 0x22, Slovak 0x1B */
    lang= id==0x19?1: id==0x22?2: id==0x1B?3: 0;
    H f=CreateFileA(LANG_FILE,0x80000000,1,0,3,0x80,0); if(f==(H)-1 || !f) return;
    unsigned char b[4]={0}; DW n=0; ReadFile(f,b,4,&n,0); CloseHandle(f);
    if(n==4 && b[0]=='L' && b[1]=='G' && b[2]<4) lang=b[2];
}
static const char *const LANG_NAME[4]={"English","Русский","Українська","Slovenčina"};
