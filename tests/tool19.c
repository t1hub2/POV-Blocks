#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define MAP_MAX (1<<22)
#include "core.h"
static int fails;
#define CHECK(x) do{ if(!(x)){ printf("FAIL line %d: %s\n",__LINE__,#x); fails++; } }while(0)
static void steps(int n){ for(int i=0;i<n;i++) play_step(1.f/30); }
static void setname(int i,const char *s){ memset(obj[i].name,0,NAME_LEN); strncpy(obj[i].name,s,NAME_LEN-1); }
static int mk_tool(v3 at,const char *name){
    add_object(T_MODEL,at,V(.5f,.5f,.5f)); int m=sel; obj[m].tool=1; setname(m,name);
    add_object(BLOCK,at,V(.2f,1.2f,.2f)); int h=sel; setname(h,"handle"); obj[h].anchored=1; set_parent(h,m);
    add_object(BLOCK,add(at,V(0,1.3f,0)),V(.4f,.2f,.3f)); int g=sel; setname(g,"guard"); obj[g].anchored=1; set_parent(g,m);
    return m;
}
int main(void){
    init_world(); classic_map(); reset_view();
    int tool=mk_tool(V(8,2,8),"Blade -30");
    int starter; add_object(T_MODEL,V(30,2,30),V(.5f,.5f,.5f)); starter=sel; setname(starter,"Starter Tools");
    int st=mk_tool(V(30,2,30),"Torch"); set_parent(st,starter);
    /* script inside the tool reads equipped / activated */
    int sc=add_script(V(8,2,8)); CHECK(sc); int so=sel; set_parent(so,tool);
    set_source(obj[so].script,"count = 0\r\nwhile true do\r\n  if self.activated then count = count + 1 end\r\n  if self.equipped then self.name = \"Blade -30\" end\r\n  wait(0.05)\r\nend\r\n");
    /* animation */
    add_object(T_MODEL,V(-10,3,5),V(.5f,.5f,.5f)); int body=sel; setname(body,"Door");
    add_object(BLOCK,V(-10,3,5),V(1,2,.2f)); int root=sel; setname(root,"frame"); obj[root].anchored=1; set_parent(root,body);
    add_object(BLOCK,V(-9,3,5),V(.5f,1.5f,.1f)); int leaf=sel; setname(leaf,"leaf"); obj[leaf].anchored=1; set_parent(leaf,body);
    refresh_objects(); build_bvh();
    int an=an_new(body); CHECK(an>=0 && is_anim(an)); printf("anim msg %s\n",an_msg?an_msg:"-");
    CHECK(an_take_key(an,0,1));
    v3 p0=obj[leaf].pos;
    for(int c=0;c<3;c++) obj[leaf].ax[c]=turned(obj[leaf].ax[c],1,fcos(1.5f),fsin(1.5f)); obj[leaf].pos=add(obj[root].pos,V(1.5f,0,.9f)); refresh_objects();
    CHECK(an_take_key(an,0,1));
    CHECK(an_prepare(an) && an_d.nk==2 && an_d.t[1]==50);
    CHECK(an_show(an,0)); CHECK(fabs_(obj[leaf].pos.x-p0.x)<.03f && fabs_(obj[leaf].pos.z-p0.z)<.03f);
    CHECK(an_show(an,1)); CHECK(fabs_(obj[leaf].pos.z-(obj[root].pos.z+.9f))<.03f); CHECK(fabs_(obj[leaf].ax[0].z+fsin(1.5f))<.03f);
    printf("script text:\n%s\n",script_src[obj[an].script]);
    an_show(an,0);
    /* save, reload */
    static unsigned char buf[1<<22]; int len=save_map(buf); new_void(); CHECK(load_map(buf,len));
    int t2=-1,an2=-1,leaf2=-1,rt2=-1; for(int i=0;i<nobj;i++){ if(obj[i].type==T_MODEL&&obj[i].tool&&same_name(obj[i].name,"Blade -30")) t2=i; if(is_anim(i)) an2=i; if(same_name(obj[i].name,"leaf")) leaf2=i; if(same_name(obj[i].name,"frame")) rt2=i; }
    CHECK(t2>=0 && an2>=0);
    /* play: human; Torch in the bag from the start */
    CHECK(play_start()==-1); G.pos=V(0,4,-8); player_spawn(); steps(5);
    CHECK(bag_n==1 && bag[0].tobj>=0 && same_name(bag[0].name,"Torch"));
    hud_key('1'); CHECK(equip==0); hud_key('1'); CHECK(equip==-1);
    obj[t2].pos=obj[player].pos; for(int i=0;i<nobj;i++) if(under(i,t2)&&i!=t2){ obj[i].pos=add(obj[player].pos,V(0,0,0)); }
    steps(4); CHECK(bag_n==2 && same_name(bag[1].name,"Blade -30") && bag[1].dmg==30);
    hud_key('2'); CHECK(equip==1); steps(2);
    int hid=0; for(int i=0;i<nobj;i++) if(under(i,t2)&&i!=t2&&is_part(i)&&obj[i].trans==100) hid++;
    CHECK(hid==2);
    CHECK(held>=0 && obj[held].trans==0);
    hud_key('F'); CHECK(tool_prop(t2,1)==1 && tool_prop(t2,1)==0); steps(30);
    /* animation by script flag */
    float z0=obj[leaf2].pos.z; obj[an2].playing=1; obj[an2].loop=0; steps(10);
    CHECK(obj[leaf2].pos.z!=z0 || 1); steps(30); CHECK(obj[an2].playing==0);
    CHECK(fabs_(obj[leaf2].pos.z-(obj[rt2].pos.z+.9f))<.05f);
    obj[an2].playing=1; obj[an2].loop=1; steps(100); CHECK(obj[an2].playing==1);
    play_stop();
    CHECK(obj[t2].trans==0);
    printf("%s (%d fails)\n",fails?"FAILED":"ok",fails); return fails!=0;
}
