#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#define MAP_MAX (1<<22)
#include "core.h"
#include "terrain.h"
static int fails;
#define CHECK(c) do{ if(!(c)){ printf("FAIL line %d: %s\n",__LINE__,#c); fails++; } }while(0)
int main(void){
    init_world(); classic_map(); reset_view();
    int before=nobj;
    clock_t t0=clock();
    int made=terrain_generate(10,6,12345,1);
    printf("made %d in %.2fs nobj=%d\n",made,(double)(clock()-t0)/CLOCKS_PER_SEC,nobj);
    CHECK(made==48*48); CHECK(nobj>=made+1);
    int lo=1000,hi=-1000; int nb=0;
    for(int i=0;i<nobj;i++){ if(obj[i].type==BLOCK && obj[i].parent>=0){ int top=(int)(obj[i].pos.y+obj[i].half.y+.5f); if(top<lo) lo=top; if(top>hi) hi=top; } if(obj[i].name[0]=='B'&&obj[i].name[1]=='a'&&obj[i].name[2]=='s') nb++; }
    printf("heights %d..%d baseplates left %d\n",lo,hi,nb);
    CHECK(hi>lo+4); CHECK(nb==0);
    /* regenerating replaces the old terrain instead of adding to it */
    int n1=nobj; made=terrain_generate(1,3,99,1); CHECK(made==12*12); printf("nobj %d -> %d\n",n1,nobj); CHECK(nobj<n1);
    /* same seed, same landscape */
    float a=tg_height(5,7,42), b=tg_height(5,7,42), c=tg_height(5,7,43); CHECK(a==b && a!=c);
    /* save / load */
    static unsigned char buf[1<<23]; int len=save_map(buf); CHECK(len<=map_size()); CHECK(load_map(buf,len));
    /* walk on it */
    terrain_generate(5,6,777,1); G.pos=V(0,30,-8); G.yaw=0; refresh_objects(); apply_lighting();
    CHECK(play_start()<0); CHECK(player_spawn()); for(int i=0;i<60;i++) play_step(.05f); v3 f=player_feet(); printf("feet %.1f %.1f %.1f\n",f.x,f.y,f.z); CHECK(f.y>-5); play_stop();
    printf(fails?"FAILURES\n":"all ok\n"); return fails!=0;
}
