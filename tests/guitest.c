#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define MAP_MAX (1<<22)
#include "core.h"
static int fails;
#define CHECK(c) do{ if(!(c)){ printf("FAIL line %d: %s\n",__LINE__,#c); fails++; } }while(0)
static void setname(int i,const char *s){ for(int k=0;k<NAME_LEN;k++) obj[i].name[k]= k<(int)strlen(s)?s[k]:0; }
int main(void){
    init_world(); classic_map(); reset_view();
    int a=gui_add(GK_LABEL), b=gui_add(GK_BUTTON), c=gui_add(GK_BAR), d=gui_add(GK_FRAME);
    CHECK(a==0 && b==1 && c==2 && d==3);
    gui_copy_str(gui[a].name,"Score",20); gui_copy_str(gui[b].name,"Go",20); gui_copy_str(gui[c].name,"Power",20);
    gui[b].x=100; gui[b].y=100; gui[b].w=200; gui[b].h=100;
    int sc=add_script(V(0,2,0)); CHECK(sc); int so=sel;
    set_source(obj[so].script,
      "coins = 0\r\nwhile true do\r\n  if gui(\"Go\").clicked then coins = coins + 5 end\r\n"
      "  gui(\"Score\").text = \"Coins: \" + coins\r\n  gui(\"Power\").value = coins\r\n  gui(\"Power\").fillcolor = \"#FF8800\"\r\n"
      "  if coins >= 10 and not made then made = newgui(\"label\",\"Extra\") made.text = \"hi\" made.x = 5 end\r\n"
      "  wait(0.05)\r\nend\r\n");
    refresh_objects();
    /* save / load round trip */
    static unsigned char buf[1<<22]; int len=save_map(buf);
    CHECK(len<=map_size());
    int nb=ngui; gui_clear(); CHECK(load_map(buf,len)); CHECK(ngui==nb && gui_find("Power")==2 && gui[1].x==100 && gui[0].kind==GK_LABEL && gui[2].value==60);
    CHECK(!load_map(buf,len-5));
    /* custom colour survives */
    add_object(BLOCK,V(5,2,5),V(1,1,1)); obj[sel].color=COL_CUSTOM|0x336699; int cc=sel;
    len=save_map(buf); CHECK(load_map(buf,len)); CHECK(obj[cc].color==(COL_CUSTOM|0x336699));
    /* play */
    CHECK(play_start()<0);
    CHECK(playing);
    play_step(.1f);
    CHECK(same(gui[0].text,"Coins: 0"));
    /* a click on the button: rectangle (100..300, 100..200 thousandths) of a 1280x720 picture */
    nhud=0; hud_build(1280,720); CHECK(nhud>0);
    CHECK(hud_click(1280*200/1000,720*150/1000,1280,720));
    play_step(.1f); play_step(.1f);
    CHECK(same(gui[0].text,"Coins: 5"));
    CHECK(gui[2].value==5 && gui[2].fg==0xFF8800);
    CHECK(hud_click(1280*200/1000,720*150/1000,1280,720)); play_step(.1f); play_step(.1f);
    CHECK(same(gui[0].text,"Coins: 10"));
    int e=gui_find("Extra"); CHECK(e>=0 && gui[e].x==50 && same(gui[e].text,"hi"));
    CHECK(ngui==nb+1);
    play_stop();
    CHECK(ngui==nb && same(gui[0].text,"Label") && gui[2].value==60);
    /* teleport, destroy, player position */
    int blk=-1; add_object(BLOCK,V(20,1,20),V(1,1,1)); blk=sel; setname(blk,"Wall");
    int s2=add_script(V(0,2,0)); CHECK(s2); int so2=sel;
    set_source(obj[so2].script,"destroy(find(\"Wall\"))\r\nteleport(30, 8, 30)\r\nx = playerx()\r\nsay(x)\r\n");
    CHECK(play_start()<0); CHECK(player_spawn()); 
    play_step(.05f); play_step(.05f);
    v3 f=player_feet(); printf("feet %.1f %.1f %.1f said=%s err=%s\n",f.x,f.y,f.z,said,script_error);
    CHECK(fabsf(f.x-30)<1.f && fabsf(f.z-30)<1.f);
    CHECK(obj[blk].trans==100);
    play_stop();
    CHECK(obj[blk].trans==0);
    printf(fails?"FAILURES %d\n":"all ok\n",fails);
    return fails!=0;
}
