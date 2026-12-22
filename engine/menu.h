/* ---- the title screen of the client: a random map seen by a turning camera, with the logo on top ---- */
#include "logo.h"
#include "demomaps.h"
#define MENU_MAPS 3
#define MENU_LEN 14.f                         /* seconds a map stays */
#define MENU_FADE .9f
static int menu_last=-1, menu_world_ok;
static float menu_t;
static unsigned menu_seed=12345;
static unsigned menu_rand(void){ menu_seed=menu_seed*1664525u+1013904223u; return menu_seed>>8; }
static int menu_try(int k){
    clear_assets();
    int ok=0;
    if(k==0) ok=load_map(HOME_MAP,(int)sizeof HOME_MAP);
    else if(k==1) ok=load_map(DEMO_ITEMS,(int)sizeof DEMO_ITEMS);
    else ok=load_map(DEMO_TOOLS,(int)sizeof DEMO_TOOLS);
    if(!ok || spawn_pad()<0) return 0;
    apply_lighting();
    if(play_start()>=0){ play_stop(); return 0; }
    return 1;
}
/* load a map other than the last one and put the human on its spawn point (the caller has stopped the game) */
static void menu_start(void){
    int k=(int)(menu_rand()%MENU_MAPS); if(k==menu_last) k=(k+1)%MENU_MAPS;
    if(!menu_try(k)){ k=0; if(!menu_try(0)) classic_map(); }
    menu_last=k; menu_world_ok=1; menu_t=0;
    player_spawn(); G.yaw=(menu_rand()%628)/100.f; G.pitch=.24f; cam_dist=24;
    play_step(0);
}
static void menu_turn(float dt){
    menu_t+=dt;
    G.yaw+=dt*.28f; G.pitch=.24f+.05f*fsin(menu_t*.5f); cam_dist=24;
    for(int i=0;i<256;i++) script_keys[i]=0;
    play_step(dt);
}
/* 0..256: how bright the picture is while one map changes into the next */
static int menu_light(void){
    float f=fmin_(menu_t/MENU_FADE,(MENU_LEN-menu_t)/MENU_FADE); if(f>1) f=1; if(f<0) f=0;
    return (int)(f*f*(3-2*f)*256);
}
static void menu_dim(int f){
    if(f>=256) return;
    for(int y=0;y<cur_h;y++) for(int x=0;x<cur_w;x++){
        unsigned p=fb[y*MAXW+x];
        fb[y*MAXW+x]=((((p>>16)&255)*f>>8)<<16)|((((p>>8)&255)*f>>8)<<8)|((p&255)*f>>8);
    }
}
static void menu_logo(void){                         /* the picture, smoothly scaled, into the frame */
    int lw=cur_w*46/100, lh=lw*LOGO_H/LOGO_W, x0=(cur_w-lw)/2, y0=cur_h*155/1000;
    for(int y=0;y<lh;y++){
        int fy=(y*(LOGO_H-1)<<8)/lh, sy=fy>>8, wy=fy&255; if(y0+y<0||y0+y>=cur_h) continue;
        for(int x=0;x<lw;x++){
            int fx=(x*(LOGO_W-1)<<8)/lw, sx=fx>>8, wx=fx&255;
            const unsigned *a=LOGO_PX+sy*LOGO_W+sx, *b=a+LOGO_W;
            unsigned p00=a[0],p10=a[1],p01=b[0],p11=b[1], v=0;
            for(int sh=0;sh<32;sh+=8){
                unsigned c=((((p00>>sh)&255)*(256-wx)+((p10>>sh)&255)*wx)*(256-wy)+(((p01>>sh)&255)*(256-wx)+((p11>>sh)&255)*wx)*wy)>>16;
                v|=(c>255?255:c)<<sh;
            }
            unsigned al=v>>24; if(!al) continue;
            unsigned *d=&fb[(y0+y)*MAXW+x0+x], q=*d;
            unsigned r=((v>>16)&255)+(((q>>16)&255)*(255-al)/255), g=((v>>8)&255)+(((q>>8)&255)*(255-al)/255), bl=(v&255)+((q&255)*(255-al)/255);
            *d=((r>255?255:r)<<16)|((g>255?255:g)<<8)|(bl>255?255:bl);
        }
    }
}
