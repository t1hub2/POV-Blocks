/* ---- pictures and sounds that travel inside a map ----
   Item icons: 64 x 64 pictures, up to MAX_ICONS. Sounds: .wav files kept whole. */
#define MAX_ICONS 63
#define ICON_PX 64
#define ICON_BYTES (ICON_PX*ICON_PX*4)
static unsigned char icon_px[MAX_ICONS+1][ICON_BYTES];      /* [0] is "no icon" */
static int n_icons;
#define MAX_SOUNDS 24
#define SOUND_POOL (10<<20)
#define SOUND_MAX (8<<20)                                    /* one sound may be at most 8 MB (mp3) */
#define WAV_MAX (1<<20)                                      /* a .wav at most 1 MB; mp3 is far smaller for the same sound */
typedef struct { char name[NAME_LEN]; int off,len; float secs; } Sound;
static Sound snd[MAX_SOUNDS];
#include "mp3hdr.h"
static int n_snd, snd_used;
static unsigned char snd_pool[SOUND_POOL];

static void clear_assets(void){ n_decals=0; n_icons=0; n_snd=0; snd_used=0; clear_meshes(); gui_clear(); }
static unsigned le32(const unsigned char *p){ return p[0]|p[1]<<8|p[2]<<16|(unsigned)p[3]<<24; }
static unsigned le16(const unsigned char *p){ return p[0]|p[1]<<8; }
/* plain PCM .wav, 8 or 16 bit, mono or stereo: the only thing the game will play */
static int wav_ok(const unsigned char *d,int n){
    if(n<44 || n>WAV_MAX || d[0]!='R'||d[1]!='I'||d[2]!='F'||d[3]!='F' || d[8]!='W'||d[9]!='A'||d[10]!='V'||d[11]!='E') return 0;
    int fmt=0, data=0, p=12;
    while(p+8<=n){
        unsigned len=le32(d+p+4);
        if(d[p]=='f'&&d[p+1]=='m'&&d[p+2]=='t'&&d[p+3]==' '){
            if(len<16 || p+8+16>n) return 0;
            unsigned tag=le16(d+p+8), ch=le16(d+p+10), rate=le32(d+p+12), bits=le16(d+p+22);
            if(tag!=1 || ch<1 || ch>2 || (bits!=8 && bits!=16) || rate<4000 || rate>48000) return 0;
            fmt=1;
        } else if(d[p]=='d'&&d[p+1]=='a'&&d[p+2]=='t'&&d[p+3]=='a'){
            if(len==0) return 0;
            data=1; break;
        }
        if(len>(unsigned)n) return 0;
        p+=8+(int)len+(int)(len&1);
    }
    return fmt && data;
}
static int same_text(const char *a,const char *b){
    for(;*a||*b;a++,b++){ char x=*a, y=*b; if(x>='A'&&x<='Z') x+=32; if(y>='A'&&y<='Z') y+=32; if(x!=y) return 0; }
    return 1;
}
static int sound_named(const char *name){ for(int i=0;i<n_snd;i++) if(same_text(snd[i].name,name)) return i; return -1; }
static void sound_remove(int i){
    int len=snd[i].len, off=snd[i].off;
    for(int k=off;k<snd_used-len;k++) snd_pool[k]=snd_pool[k+len];
    snd_used-=len;
    for(int k=i;k<n_snd-1;k++){ snd[k]=snd[k+1]; if(snd[k].off>off) snd[k].off-=len; }
    n_snd--;
}
static float wav_secs(const unsigned char *d,int n){
    unsigned rate=0, bytes=0, p=12; int ch=1, bits=8;
    while(p+8<=(unsigned)n){
        unsigned len=le32(d+p+4);
        if(d[p]=='f'&&d[p+1]=='m'&&d[p+2]=='t'){ ch=(int)le16(d+p+10); rate=le32(d+p+12); bits=(int)le16(d+p+22); }
        else if(d[p]=='d'&&d[p+1]=='a'&&d[p+2]=='t'){ bytes=len; if(p+8+bytes>(unsigned)n) bytes=(unsigned)n-p-8; break; }
        p+=8+len+(len&1);
    }
    if(!rate || !ch || !bits) return 1;
    return (float)bytes/(float)(rate*ch*(bits/8));
}
/* a sound the game can play: a plain .wav or an .mp3 (Layer III); fills in its length in seconds */
static int sound_ok(const unsigned char *d,int n,float *secs){
    if(n<4 || n>SOUND_MAX) return 0;
    if(wav_ok(d,n)){ if(secs) *secs=wav_secs(d,n); return 1; }
    float s; int r,c;
    if(mp3_check(d,n,&s,&r,&c)){ if(secs) *secs=s; return 1; }
    return 0;
}
static int is_mp3(const unsigned char *d,int n){ return !(n>=12 && d[0]=='R'&&d[1]=='I'&&d[2]=='F'&&d[3]=='F'); }
/* adds (or replaces) a sound; returns its number, -1 if it is not a good .wav or .mp3, -2 if there is no room */
static int add_sound(const char *name,const unsigned char *d,int n){
    float secs; if(!sound_ok(d,n,&secs)) return -1;
    int old=sound_named(name); if(old>=0) sound_remove(old);
    if(n_snd>=MAX_SOUNDS || snd_used+n>SOUND_POOL) return -2;
    Sound *s=&snd[n_snd]; int k=0;
    for(;name[k] && k<NAME_LEN-1;k++) s->name[k]=name[k];
    for(;k<NAME_LEN;k++) s->name[k]=0;
    s->off=snd_used; s->len=n; s->secs=secs;
    for(int i=0;i<n;i++) snd_pool[snd_used+i]=d[i];
    snd_used+=n; return n_snd++;
}
/* adds a 64x64 RGBA icon (or finds the same one); 0 if the map holds as many as it can */
static int add_icon(const unsigned char *rgba){
    for(int i=1;i<=n_icons;i++){
        int same=1; for(int k=0;k<ICON_BYTES && same;k++) same=icon_px[i][k]==rgba[k];
        if(same) return i;
    }
    if(n_icons>=MAX_ICONS) return 0;
    n_icons++; for(int k=0;k<ICON_BYTES;k++) icon_px[n_icons][k]=rgba[k];
    return n_icons;
}
/* adds a 128x128 RGBA decal picture (or finds the same one); 0 when the map is full */
static int add_decal(const unsigned char *rgba){
    for(int i=1;i<=n_decals;i++){
        int same=1; for(int k=0;k<DECAL_BYTES && same;k++) same=decal_px[i][k]==rgba[k];
        if(same) return i;
    }
    if(n_decals>=MAX_DECALS) return 0;
    n_decals++; for(int k=0;k<DECAL_BYTES;k++) decal_px[n_decals][k]=rgba[k];
    return n_decals;
}
/* sounds waiting to be played: 0 jump, 1 death, 2 fling, 3 group, 100+n a sound from the map */
enum { SND_JUMP, SND_DEATH, SND_FLING, SND_GROUP, SND_CUSTOM=100 };
static const char *const SND_NAME[4]={"jump","death","fling","group"};
static int snd_q[16], snd_qn;
static int snd_oneshot;                            /* something other than a Sound part just played */
static void sound_push(int id){ if(snd_qn<16) snd_q[snd_qn++]=id; snd_oneshot=1; }
/* the game's own sound, unless the map has one called the same */
static void sound_event(int builtin){
    int c=sound_named(SND_NAME[builtin]);
    sound_push(c>=0 ? SND_CUSTOM+c : builtin);
}
static int sound_play_named(const char *name){
    int c=sound_named(name);
    if(c>=0){ sound_push(SND_CUSTOM+c); return 1; }
    for(int i=0;i<4;i++) if(same_text(name,SND_NAME[i])){ sound_push(i); return 1; }
    return 0;
}
static int sound_take(void){                       /* the next sound to play, or -1 */
    if(!snd_qn) return -1;
    int id=snd_q[0]; for(int i=1;i<snd_qn;i++) snd_q[i-1]=snd_q[i];
    snd_qn--; return id;
}
