#include <stdio.h>
#include <string.h>
#define MAP_MAX (1<<22)
#include "core.h"
#include "toolbox/scripts.h"
static int fails;
#define CHECK(x) do{ if(!(x)){ printf("FAIL line %d: %s\n",__LINE__,#x); fails++; } }while(0)
static void setname(int i,const char *s){ memset(obj[i].name,0,NAME_LEN); strncpy(obj[i].name,s,NAME_LEN-1); }
int main(void){
    for(int k=0;k<TB_NSCRIPT;k++){
        init_world(); new_void(); reset_view();
        add_object(BLOCK,V(0,1,0),V(2,.5f,2)); int t=sel; setname(t,"Test"); obj[t].anchored=1;
        add_object(BLOCK,V(30,1,0),V(1,1,1)); int d=sel; setname(d,"Destination"); obj[d].anchored=1;
        add_object(BLOCK,V(0,-1,0),V(30,.5f,30)); obj[sel].anchored=1;
        add_object(T_MODEL,V(0,3,0),V(.5f,.5f,.5f)); int m=sel; if(k==TB_NSCRIPT-1){ obj[m].tool=1; setname(m,"Wand"); add_object(BLOCK,V(0,3,0),V(.2f,1,.2f)); setname(sel,"handle"); obj[sel].anchored=1; set_parent(sel,m); }
        int tgt= k==TB_NSCRIPT-1 ? m : t;
        if(!add_script(obj[tgt].pos)) { printf("no script slot\n"); return 1; }
        int s=sel; set_parent(s,tgt); set_source(obj[s].script,TB_SCRIPT[k].text);
        add_spawn(V(0,2.6f,0),0); obj[sel].collide=0;
        refresh_objects(); build_bvh();
        int bad=play_start();
        printf("%-20s start=%d",TB_SCRIPT[k].name,bad);
        if(bad>=0){ printf(" ERR: %s\n",script_error); fails++; continue; }
        player_spawn();
        for(int i=0;i<200;i++) play_step(1.f/30);
        printf(" err=[%s] hp=%d y=%.2f player=(%.1f,%.1f,%.1f) tr=%d say=[%s]\n",script_error,(int)health,obj[t].pos.y,obj[player].pos.x,obj[player].pos.y,obj[player].pos.z,obj[t].trans,said);
        if(script_error[0]) fails++;
        play_stop();
    }
    printf("%s\n",fails?"FAILED":"ok"); return fails!=0;
}
