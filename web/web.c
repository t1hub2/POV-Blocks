/* POV - Blocks for the web / Android: the player as a WebAssembly module. No libc. */
#include "core.h"
#define EXPORT(n) __attribute__((export_name(n)))
__attribute__((no_builtin("memset"))) void *memset(void *d,int c,unsigned long n){ unsigned char *p=d; while(n--) *p++=(unsigned char)c; return d; }
__attribute__((no_builtin("memcpy"))) void *memcpy(void *d,const void *s,unsigned long n){ unsigned char *p=d; const unsigned char *q=s; while(n--) *p++=*q++; return d; }
__attribute__((no_builtin("memmove"))) void *memmove(void *d,const void *s,unsigned long n){
    unsigned char *p=d; const unsigned char *q=s;
    if(p<q) while(n--) *p++=*q++; else { p+=n; q+=n; while(n--) *--p=*--q; }
    return d;
}
static unsigned char *filebuf; static const unsigned long FILE_MAX=16u<<20;
static unsigned fbuf[MAXW*MAXH];
static unsigned char rgba[MAXW*MAXH*4];
static char message[700];
static int loaded_map, dirty_=1, jump_, slow_;
static float turn_x, turn_y, zoom_, move_f, move_r;

static void say_msg(const char *s){ s=T(s); int i=0; for(;s[i] && i<690;i++) message[i]=s[i]; message[i]=0; }
EXPORT("init") void web_init(void){
    filebuf=set_aside(FILE_MAX);
    init_world(); default_map(); reset_view(); loaded_map=0;
}
EXPORT("buffer") unsigned char *web_buffer(void){ return filebuf; }
EXPORT("buffer_size") int web_buffer_size(void){ return (int)FILE_MAX; }
EXPORT("message") const char *web_message(void){ return message; }
EXPORT("said") const char *web_said(void){ return playing ? said : ""; }
EXPORT("pixels") unsigned char *web_pixels(void){ return rgba; }
static int rem_first[8], rem_n;                 /* other players' bodies, made when they first appear */
static int start_game(void){
    rem_n=0;
    for(int i=0;i<256;i++) script_keys[i]=0;
    int bad=play_start();
    if(bad>=0){
        char *p=message; object_name(p,bad); while(*p) p++;
        const char *t=T(" has a mistake, so this map cannot be played.  "); while(*t) *p++=*t++;
        const char *e=script_error; while(*e && p<message+690) *p++=*e++; *p=0;
        return 0;
    }
    player_spawn(); play_step(0); dirty_=1; return 1;
}
/* 0 playing, 1 not a valid map, 2 no spawn point, 3 script mistake */
EXPORT("load") int web_load(int len){
    int had=loaded_map;
    if(had){ play_stop(); loaded_map=0; }
    if(len<=0 || !load_map(filebuf,len)){ say_msg("This is not a valid .voidmap file."); return 1; }
    if(spawn_pad()<0){ say_msg("This map has no spawn point. Open it in POV - Blocks Studio, use Insert > Spawn point, and save it."); return 2; }
    loaded_map=start_game();
    return loaded_map?0:3;
}
EXPORT("restart") int web_restart(void){ if(!loaded_map) return 0; play_stop(); loaded_map=start_game(); return loaded_map; }
EXPORT("playing") int web_playing(void){ return loaded_map; }
/* forward/back, right/left in -1..1 (only the sign counts), jump, slow, look and zoom deltas */
EXPORT("input") void web_input(float f,float r,int jump,int slow,float dyaw,float dpitch,float zoom){
    move_f=f; move_r=r; jump_=jump; slow_=slow; turn_x+=dyaw; turn_y+=dpitch; zoom_+=zoom;
}
EXPORT("frame") int web_frame(float dt,int w,int fast_){
    if(!loaded_map) return 0;
    if(dt>.1f) dt=.1f;
    fast=fast_;
    if(turn_x!=0||turn_y!=0){ G.yaw+=turn_x; G.pitch+=turn_y; G.pitch=fmin_(fmax_(G.pitch,-1.45f),1.45f); turn_x=turn_y=0; dirty_=1; }
    if(zoom_!=0){ cam_dist=fmin_(fmax_(cam_dist+zoom_,4),40); zoom_=0; dirty_=1; }
    script_keys['W']=move_f>.3f; script_keys['S']=move_f<-.3f; script_keys['D']=move_r>.3f; script_keys['A']=move_r<-.3f;
    script_keys[32]=(unsigned char)jump_; script_keys[16]=(unsigned char)slow_;
    if(play_step(dt)) dirty_=1;
    if(move_f!=0||move_r!=0||jump_) dirty_=1;
    if(!dirty_) return 0;
    dirty_=0;
    if(w>MAXW) w=MAXW; if(w<80) w=80;
    int h=w*9/16;
    setup_frame();
    render_rows(fbuf,MAXW,w,h,0,1,1,h);
    for(int y=0;y<h;y++){
        const unsigned *s=fbuf+y*MAXW; unsigned char *d=rgba+y*w*4;
        for(int x=0;x<w;x++){ unsigned p=s[x]; d[0]=(unsigned char)(p>>16); d[1]=(unsigned char)(p>>8); d[2]=(unsigned char)p; d[3]=255; d+=4; }
    }
    return h;
}
EXPORT("title") const char *web_title(float still){ return still<30 ? "POV - Blocks" : T(idle_title(still)); }
EXPORT("set_lang") void web_set_lang(int l){ lang= l>=0 && l<4 ? l : 0; dirty_=1; }
EXPORT("hud_build") int web_hud_build(int w,int h){ hud_build(w,h); return nhud; }
EXPORT("hud_ptr") const void *web_hud_ptr(void){ return hud; }
EXPORT("hud_stride") int web_hud_stride(void){ return (int)sizeof(HudCmd); }
EXPORT("hud_click") int web_hud_click(int x,int y,int w,int h){ int r=hud_click(x,y,w,h); if(r) dirty_=1; return r; }
EXPORT("hud_key") void web_hud_key(int k){ hud_key(k); dirty_=1; }
EXPORT("health") float web_health(void){ return health; }
EXPORT("sound_take") int web_sound_take(void){ return sound_take(); }
EXPORT("sound_ptr") const unsigned char *web_sound_ptr(int i){ return (i>=0 && i<n_snd) ? snd_pool+snd[i].off : 0; }
EXPORT("sound_len") int web_sound_len(int i){ return (i>=0 && i<n_snd) ? snd[i].len : 0; }
/* the character customizer */
EXPORT("av_get") int web_av_get(int part){ if(!av_set) avatar_reset(); return part<0 ? av_face : part<NPART ? (int)av_rgb[part] : 0; }
EXPORT("av_set") void web_av_set(int part,int rgb){ if(!av_set) avatar_reset(); if(part<0) av_face= rgb<0||rgb>NFACE?0:rgb; else if(part<NPART) av_rgb[part]=(unsigned)rgb&0xFFFFFF; if(playing && player>=0) avatar_apply(player_first); dirty_=1; }
EXPORT("av_reset") void web_av_reset(void){ avatar_reset(); if(playing && player>=0) avatar_apply(player_first); dirty_=1; }
EXPORT("face_ptr") const unsigned char *web_face_ptr(int f){ faces_init(); return (f>=1 && f<=NFACE) ? face_px[f-1] : 0; }
EXPORT("face_name") const char *web_face_name(int f){ return (f>=1 && f<=NFACE) ? FACE_NAME[f-1] : ""; }
EXPORT("face_count") int web_face_count(void){ return NFACE; }
EXPORT("icon_ptr") const unsigned char *web_icon_ptr(int i){ return (i>=1 && i<=n_icons) ? icon_px[i] : 0; }
EXPORT("hud_tool") int web_hud_tool(void){ return hud_tool(); }
/* ---- multiplayer: other players are copies of the human, posed from what the network tells us ---- */
static const int REM_SHIRT[8]={7,6,8,4,1,2,3,5};
static int avatar_make(void){
    if(rem_n>=7 || !playing || !reserve(nobj+NPART+2)) return 0;
    int first=nobj, i=rem_n; v3 base=obj[player_first].pos;
    for(int k=0;k<NPART;k++){
        add_object(BODY[k].ball?BALL:BLOCK,base,mul(BODY[k].size,.5f));
        Obj *b=&obj[nobj-1];
        b->mat=PLASTIC; b->color= k==2 ? REM_SHIRT[i] : BODY[k].color; b->parent=first+NPART; b->collide=0; b->anchored=1; b->trans=100;
        for(int c=0;BODY[k].name[c] && c<NAME_LEN-1;c++) b->name[c]=BODY[k].name[c];
    }
    add_object(T_MODEL,base,V(.5f,.5f,.5f));
    const char *nm="Player 2"; for(int c=0;c<8;c++) obj[nobj-1].name[c]=nm[c]; obj[nobj-1].name[7]=(char)('2'+i);
    for(int c=first;c<nobj;c++) vel[c]=roll_x[c]=roll_z[c]=0;
    select_only(-1);
    rem_first[rem_n++]=first;
    return 1;
}
/* put other player number i (0..6) at a spot; active 0 hides him */
EXPORT("remote") void web_remote(int i,float x,float y,float z,float hd,float swing,int active){
    if(!loaded_map || i<0 || i>6) return;
    while(rem_n<=i) if(!avatar_make()) return;
    int part[NPART]; for(int k=0;k<NPART;k++){ part[k]=rem_first[i]+k; obj[part[k]].trans= active?0:100; }
    if(active) pose_parts(part,V(x,y,z),hd,swing,1);
    dirty_=1;
}
/* this player: 0..2 feet, 3 heading, 4 arm and leg swing */
EXPORT("local") float web_local(int i){
    if(!loaded_map || player<0) return 0;
    v3 f=player_feet();
    return i==0?f.x : i==1?f.y : i==2?f.z : i==3?heading : fsin(phase)*swing_amp;
}
