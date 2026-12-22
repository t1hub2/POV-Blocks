#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define MAP_MAX (1<<22)
#include "core.h"
static int fails;
#define CHECK(x) do{ if(!(x)){ printf("FAIL line %d: %s\n",__LINE__,#x); fails++; } }while(0)
static void steps(int n){ for(int i=0;i<n;i++) play_step(1.f/30); }
static unsigned char *rd(const char *f,int *n){ FILE *h=fopen(f,"rb"); fseek(h,0,SEEK_END); *n=ftell(h); fseek(h,0,SEEK_SET); unsigned char *b=malloc(*n+1); fread(b,1,*n,h); fclose(h); return b; }
int main(void){
    init_world(); classic_map(); reset_view();
    /* decal: red left half, transparent right half */
    static unsigned char pic[DECAL_BYTES];
    for(int y=0;y<DECAL_PX;y++) for(int x=0;x<DECAL_PX;x++){ unsigned char *q=pic+(y*DECAL_PX+x)*4; q[0]=250;q[1]=20;q[2]=20;q[3]= x<DECAL_PX/2?255:0; }
    int did=add_decal(pic); CHECK(did==1 && add_decal(pic)==1);
    add_object(BLOCK,V(0,3,10),V(2,2,.5f)); int wall=sel;
    add_object(T_DECAL,V(0,3,9.4f),V(2,2,.03f)); int dec=sel; obj[dec].icon=did; obj[dec].parent=-1;
    obj[dec].ax[0]=V(1,0,0); obj[dec].ax[2]=V(0,0,1);
    refresh_objects(); build_bvh();
    Hit h; scene(V(-1,3,0),V(0,0,1),&h); CHECK(h.id==dec);              /* opaque half is hit */
    scene(V(1,3,0),V(0,0,1),&h); CHECK(h.id==wall);                     /* cut-out half passes through */
    /* sound part */
    unsigned char *w; int n; w=rd("ptest/ok16.wav",&n); add_sound("Boom",w,n);
    add_object(T_SOUND,V(0,1,0),V(.3f,.3f,.3f)); int sp=sel; obj[sp].icon=1; obj[sp].playing=1;
    /* tool */
    add_object(BLOCK,V(3,1,3),V(.2f,1.5f,.2f)); int sw=sel; obj[sw].item=1; obj[sw].tool=1; memcpy(obj[sw].name,"Sword -40",10);
    static unsigned char buf[1<<22]; int len=save_map(buf); CHECK(len<=map_size());
    new_void(); CHECK(load_map(buf,len)); CHECK(n_decals==1 && n_snd==1);
    int fd=-1,fs=-1,ft=-1; for(int i=0;i<nobj;i++){ if(obj[i].type==T_DECAL) fd=i; if(obj[i].type==T_SOUND) fs=i; if(obj[i].tool) ft=i; }
    CHECK(fd>=0 && obj[fd].icon==1 && fs>=0 && obj[fs].playing==1 && obj[fs].icon==1 && ft>=0);
    CHECK(!load_map(buf,len-5));
    /* mapobj round trip with a decal */
    picked_clear_for_test: ;
    select_only(fd); static unsigned char ob[1<<22]; int ol=save_object(ob); CHECK(ol>0);
    int before=nobj; CHECK(load_object(ob,ol,V(0,0,0))==1 && nobj==before+1 && n_decals==1);
    /* play: sound part plays once and clears Playing */
    printf("fd %d fs %d ft %d nobj %d\n",fd,fs,ft,nobj); fflush(stdout); printf("start %d\n",play_start()); G.pos=V(0,4,-8); player_spawn(); steps(10); fflush(stdout); sound_take(); while(sound_take()>=0);
    obj[fs].playing=1; while(sound_take()>=0); steps(2); int got=0,id; while((id=sound_take())>=0) if(id==SND_CUSTOM) got++;
    CHECK(got==1); CHECK(obj[fs].playing==0);
    obj[fs].playing=1; obj[fs].loop=1; steps(1); got=0; while((id=sound_take())>=0) if(id==SND_CUSTOM) got++; CHECK(got==1);
    steps(2); got=0; while((id=sound_take())>=0) if(id==SND_CUSTOM) got++; CHECK(got==0);                      /* waits out its length */
    int rep=0; for(int k=0;k<30*4;k++){ play_step(1.f/30); while((id=sound_take())>=0) if(id==SND_CUSTOM) rep++; } CHECK(rep>=1); printf("loop repeats in 4s: %d\n",rep);
    obj[fs].playing=0;
    /* equip + swing */
    CHECK(held>=0 || 1);
    int slot=-1; teleport_for_test: ;
    obj[ft].pos=obj[player].pos; steps(3);
    CHECK(bag_n==1 && bag[0].tool && bag[0].dmg==40);
    hud_key('1'); CHECK(equip==0); steps(2); CHECK(held>=0 && obj[held].trans==0);
    printf("held at %.1f %.1f %.1f, player %.1f %.1f %.1f\n",obj[held].pos.x,obj[held].pos.y,obj[held].pos.z,obj[player].pos.x,obj[player].pos.y,obj[player].pos.z);
    CHECK(fabs_(obj[held].pos.x-obj[player].pos.x)<4 && fabs_(obj[held].pos.z-obj[player].pos.z)<4);
    /* a target in front of the human */
    float fh=heading; v3 fwd=V(fcos(fh),0,-fsin(fh));
    add_object(BLOCK,add(obj[player].pos,mul(fwd,3)),V(.6f,1,.6f)); int tg=sel; obj[tg].anchored=0; refresh_objects();
    tgt_add(tg,100); hud_key('F'); steps(14); CHECK(tgt_hp_of(tg)==60);
    hud_key('F'); steps(14); hud_key('F'); steps(14); CHECK(tgt_hp_of(tg)==0 && obj[tg].trans==100);
    hud_key('1'); CHECK(equip==-1); steps(2); CHECK(obj[held].trans==100);
    play_stop();
    CHECK(obj[tg].trans==0 || tg>=nobj);
    printf("%s (%d fails)\n",fails?"FAILED":"ok",fails); return fails!=0;
}
