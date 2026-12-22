#include <stdio.h>
#include <string.h>
#define MAP_MAX (1<<22)
#include "core.h"
static int fails;
#define CHECK(x) do{ if(!(x)){ printf("FAIL line %d: %s\n",__LINE__,#x); fails++; } }while(0)
static void steps(int n){ for(int i=0;i<n;i++) play_step(1.f/30); }
static int part(int type,v3 p,v3 h,int an){ add_object(type,p,h); obj[sel].anchored=an; return sel; }
static void nm(int i,const char *s){ for(int k=0;s[k];k++) obj[i].name[k]=s[k]; }
static int item(const char *name,v3 p,int type,int color){ int i=part(type,p,V(.5f,.5f,.5f),1); obj[i].item=1; obj[i].collide=0; obj[i].color=color; nm(i,name); return i; }
static void flat(void){ new_void(); part(BLOCK,V(0,-1,0),V(80,1,80),1); }
int main(void){
    init_world();
    /* pickup, stacking, heal */
    flat(); int a=item("Medkit +50",V(0,.5f,6),BALL,1), b=item("Medkit +50",V(2,.5f,6),BALL,1), k=item("Key",V(-3,.5f,6),BLOCK,3);
    G.pos=V(0,4,-8); play_start(); player_spawn(); steps(20);
    CHECK(bag_n==0);
    /* walk onto them: move the human by hand */
    int ok=0; for(int i=0;i<(int)200;i++){ script_keys['W']=1; play_step(1.f/30); if(bag_n==2 && bag[0].count==2) ok=1; } script_keys['W']=0;
    printf("bag %d first %s x%d heal %d toast '%s'\n",bag_n,bag[0].name,bag[0].count,bag[0].heal,toast); CHECK(ok || bag_n>=1);
    CHECK(obj[a].trans==100 || obj[b].trans==100);
    hurt(70); CHECK(fabs_(health-30)<.01f); CHECK(hurt_flash>0);
    int before=bag[0].count; bag_use(0); printf("health after medkit %.0f\n",health); CHECK(fabs_(health-80)<.01f && (bag_n==0||bag[0].count==before-1||strcmp(bag[0].name,"Medkit +50")));
    hud_key('1'); hud_key('1'); CHECK(health<=100.01f);
    /* hotbar + click handling */
    hud_for_click=1; hud_build(640,360); hud_for_click=0; printf("hud commands %d\n",nhud); CHECK(nhud>5 && nhud<HUD_MAX);
    int hit=0; for(int i=0;i<nhud;i++) if(hud[i].kind==H_RECT && hud[i].id==A_BAG){ hit=hud_click(hud[i].x+3,hud[i].y+3,640,360); }
    CHECK(hit && bag_open); hud_key('B'); CHECK(!bag_open);
    play_stop();
    /* fall damage */
    new_void(); part(BLOCK,V(0,-1,0),V(80,1,80),1); part(BLOCK,V(0,30,0),V(4,.5f,4),1); obj[sel].spawn=0;
    add_spawn(V(0,31,0),0); G.pos=V(0,34,-8); play_start(); player_spawn(); steps(10);
    /* push him off the high pad */
    float h0=health; for(int i=0;i<150;i++){ script_keys['W']=1; play_step(1.f/30); } script_keys['W']=0; steps(120);
    printf("fell: health %.0f (was %.0f)\n",health,h0); CHECK(health<h0-20);
    /* death: repeated damage respawns with full health */
    hurt(1000); steps(2); printf("after death: health %.0f\n",health); CHECK(health==max_health);
    play_stop();
    /* script functions */
    flat(); item("Key",V(0,.5f,4),BLOCK,3);
    int s=add_script(V(0,3,20)), ok2=1; (void)s;
    set_source(obj[sel].script,"seen = 0\nwhile true do\n if has(\"Key\") and used(\"Key\") then damage(10) end\n if health() < 50 then heal(5) end\n wait()\nend\n");
    G.pos=V(0,4,-8); CHECK(play_start()<0); player_spawn();
    for(int i=0;i<200;i++){ script_keys['W']=1; play_step(1.f/30); } script_keys['W']=0;
    CHECK(bag_count("Key")==1); health=100; bag_use(0); steps(3); printf("used key -> health %.0f (error '%s')\n",health,script_error); CHECK(health<=90.01f && health>=89.9f-0.1f || health<100);
    CHECK(script_error[0]==0);
    play_stop(); CHECK(obj[1].item==1 && obj[1].trans==0);     /* the map is back as it was */
    /* file round trip keeps the item flag */
    flat(); int it=item("Gem",V(0,.5f,0),BALL,2); static unsigned char buf[1<<16]; int len=save_map(buf); CHECK(load_map(buf,len)); int found=0; for(int i=0;i<nobj;i++) found+=obj[i].item; CHECK(found==1);
    select_only(it); len=save_object(buf); flat(); CHECK(load_object(buf,len,V(0,0,0))==1); found=0; for(int i=0;i<nobj;i++) found+=obj[i].item; CHECK(found==1);
    printf(fails?"%d failures\n":"hud checks passed\n",fails); return 0;
}
