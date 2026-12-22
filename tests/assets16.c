#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define MAP_MAX (1<<22)
#include "core.h"
#include "png.h"
static int fails;
#define CHECK(x) do{ if(!(x)){ printf("FAIL line %d: %s\n",__LINE__,#x); fails++; } }while(0)
static unsigned char *rd(const char *f,int *n){ FILE *h=fopen(f,"rb"); if(!h){ *n=-1; return 0; } fseek(h,0,SEEK_END); *n=ftell(h); fseek(h,0,SEEK_SET); unsigned char *b=malloc(*n+1); fread(b,1,*n,h); fclose(h); return b; }
static int icon_from(const char *f,unsigned char *out){ int n; unsigned char *d=rd(f,&n); if(!d) return -1; PngInfo pi; int bad=png_info(d,n,&pi); if(bad) return 100+bad; unsigned char *w=malloc(n+pi.raw+16); int r=png_icon(d,n,&pi,w,out); free(w); free(d); return r; }
static void steps(int n){ for(int i=0;i<n;i++) play_step(1.f/30); }
static int ids(int *got,int max){ int c=0,id; while((id=sound_take())>=0 && c<max) got[c++]=id; return c; }
int main(void){
    init_world();
    static unsigned char ic[ICON_BYTES];
    const char *names[]={"rgba","rgb","pal","gray","graya"};
    for(int i=0;i<5;i++){ char f[64]; sprintf(f,"ptest/%s.png",names[i]); int r=icon_from(f,ic); int cx=ic[(32*64+32)*4+0],cy=ic[(32*64+32)*4+1]; int corner=ic[3];
        printf("%s: rc %d centre rgb(%d,%d) alpha corner %d centre %d\n",names[i],r,cx,cy,corner,ic[(32*64+32)*4+3]); CHECK(r==0); CHECK(ic[(32*64+32)*4+3]>200); }
    CHECK(icon_from("ptest/small.png",ic)==102);
    CHECK(icon_from("ptest/fake.wav",ic)==101);
    { /* the colours made it through */ icon_from("ptest/rgba.png",ic); CHECK(ic[(14*64+32)*4]>180 && ic[(14*64+32)*4+1]<80); CHECK(ic[0+3]==0); }
    { int r=icon_from("ptest/g16.png",ic); printf("g16 rc %d\n",r); }
    /* wav */
    int n; unsigned char *w=rd("ptest/ok16.wav",&n); CHECK(wav_ok(w,n));
    unsigned char *f=rd("ptest/fake.wav",&n); CHECK(!wav_ok(f,n));
    unsigned char *r=rd("ptest/rbs.wav",&n); CHECK(!wav_ok(r,n));          /* float wav is not plain PCM */
    unsigned char *b2=rd("/mnt/user-data/attachments/e9f2b9dc-565e-52cb-bf5f-81217ca44c20/e33bf0b2-jump.wav",&n); CHECK(wav_ok(b2,n));
    unsigned char *b3=rd("/mnt/user-data/attachments/e9f2b9dc-565e-52cb-bf5f-81217ca44c20/bca19e01-fling.wav",&n); CHECK(wav_ok(b3,n));
    /* map round trip */
    classic_map(); reset_view();
    int id=add_icon(ic); CHECK(id==1); icon_from("ptest/gray.png",ic); CHECK(add_icon(ic)==2); CHECK(add_icon(ic)==2);
    unsigned char *w2=rd("ptest/ok16.wav",&n); int s=add_sound("Boing",w2,n); CHECK(s==0); CHECK(add_sound("boing",w2,n)==0 && n_snd==1); CHECK(add_sound("x",f,10)==-1);
    add_object(BALL,V(3,1,3),V(.5f,.5f,.5f)); int it=sel; obj[it].item=1; obj[it].icon=2; memcpy(obj[it].name,"Gem",4);
    static unsigned char buf[1<<22]; int len=save_map(buf); CHECK(len<=map_size()); printf("map bytes %d\n",len);
    new_void(); CHECK(n_icons==0 && n_snd==0);
    CHECK(load_map(buf,len)); CHECK(n_icons==2 && n_snd==1 && !strcmp(snd[0].name,"boing") && snd[0].len==n); int found=0; for(int i=0;i<nobj;i++) if(obj[i].item && obj[i].icon==2) found=1; CHECK(found);
    CHECK(!load_map(buf,len-1)); CHECK(!load_map(buf,len+3));
    unsigned char bad[1<<16]; /* corrupt the asset tag */
    memcpy(buf+len-4-snd[0].len-4-NAME_LEN-12-2*ICON_BYTES-4,"XXXX",4); CHECK(!load_map(buf,len));
    /* old v5 files still load and clear assets */
    /* mapobj */
    new_void(); add_icon(ic); add_object(BALL,V(0,1,0),V(.5f,.5f,.5f)); obj[sel].item=1; obj[sel].icon=1; select_only(sel);
    len=save_object(buf); CHECK(len>0);
    new_void(); add_object(BLOCK,V(0,-1,0),V(10,1,10)); CHECK(n_icons==0); CHECK(load_object(buf,len,V(0,0,0))==1); CHECK(n_icons==1);
    found=0; for(int i=0;i<nobj;i++) if(obj[i].item && obj[i].icon==1) found++; CHECK(found==1);
    CHECK(load_object(buf,len,V(5,0,0))==1); CHECK(n_icons==1);             /* the same icon is not stored twice */
    CHECK(load_object(buf,len-4,V(5,0,0))==0);
    /* sound events */
    new_void(); add_object(BLOCK,V(0,-1,0),V(80,1,80)); obj[sel].anchored=1; add_spawn(V(0,.2f,0),0);
    G.pos=V(0,5,-8); play_start(); player_spawn(); steps(20); int got[16]; ids(got,16);
    script_keys[32]=1; steps(2); script_keys[32]=0; int c=ids(got,16); printf("jump sounds %d first %d\n",c,got[0]); CHECK(c>=1 && got[0]==SND_JUMP);
    steps(60); ids(got,16);
    hurt(500); steps(2); c=ids(got,16); printf("death sounds %d first %d\n",c,c?got[0]:-1); CHECK(c>=1 && got[0]==SND_DEATH);
    /* a jump with a custom sound named jump replaces the built-in one */
    add_sound("Jump",w2,n); steps(30); ids(got,16); script_keys[32]=1; steps(2); script_keys[32]=0; c=ids(got,16); CHECK(c>=1 && got[0]==SND_CUSTOM);
    /* fling: teleport the human by a script-less nudge */
    steps(40); ids(got,16); { int p=player_first+2; obj[p].pos.x+=6; for(int k=0;k<6;k++) obj[player_first+k].pos.x+=(k==2?0:6); } steps(2); c=ids(got,16); printf("fling sounds %d (ids %d)\n",c,c?got[0]:-1); CHECK(c>=1);
    play_stop();
    /* play() from a script */
    new_void(); add_object(BLOCK,V(0,-1,0),V(80,1,80)); obj[sel].anchored=1; add_sound("Ding",w2,n); add_script(V(0,3,10));
    set_source(obj[sel].script,"played = false\nwhile true do\n if not played then played = play(\"Ding\") end\n if play(\"nothing\") then say(\"bad\") end\n wait()\nend\n");
    CHECK(play_start()<0); steps(3); c=ids(got,16); printf("script play ids %d first %d error '%s'\n",c,c?got[0]:-1,script_error); CHECK(c==1 && got[0]==SND_CUSTOM); play_stop();
    printf(fails?"%d failures\n":"asset checks passed\n",fails); return 0;
}
