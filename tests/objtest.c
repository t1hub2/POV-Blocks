#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define MAP_MAX (1<<22)
#include "core.h"
#include "objimp.h"
static int fails;
#define CHECK(c) do{ if(!(c)){ printf("FAIL line %d: %s\n",__LINE__,#c); fails++; } }while(0)
static unsigned fb[MAXW*MAXH];
static void shot(const char *path,int w,int h){
    setup_frame(); render_rows(fb,MAXW,w,h,0,1,1,h);
    FILE *o=fopen(path,"wb"); fprintf(o,"P6\n%d %d\n255\n",w,h); for(int y=0;y<h;y++)for(int x=0;x<w;x++){unsigned c=fb[y*MAXW+x]; fputc(c>>16,o);fputc(c>>8,o);fputc(c,o);} fclose(o);
}
/* a UV sphere (red top half, blue bottom) plus a flat slab with a leg, as an .obj text */
static char *make_obj(int *len){
    static char buf[1<<20]; char *p=buf;
    p+=sprintf(p,"# test\nmtllib test.mtl\n");
    int R=16,S=24; 
    for(int i=0;i<=R;i++) for(int j=0;j<S;j++){ float a=M_PI*i/R, b=2*M_PI*j/S; p+=sprintf(p,"v %f %f %f\n",sin(a)*cos(b),cos(a),sin(a)*sin(b)); }
    p+=sprintf(p,"usemtl red\n");
    for(int i=0;i<R;i++){ if(i==R/2) p+=sprintf(p,"usemtl blue\n");
        for(int j=0;j<S;j++){ int a=i*S+j+1, b=i*S+(j+1)%S+1, c=(i+1)*S+j+1, d=(i+1)*S+(j+1)%S+1; p+=sprintf(p,"f %d/1/1 %d/2/2 %d/4/4 %d/3/3\n",a,c,d,b); } }
    *len=p-buf; return buf;
}
int main(void){
    init_world(); clear_objects(); world=0; clear_assets();
    int len; char *txt=make_obj(&len);
    const char *mtl="newmtl red\nKd 0.9 0.1 0.1\nnewmtl blue\nKd 0.1 0.2 0.9\n";
    int m=import_obj(txt,len,mtl,(int)strlen(mtl),"Ball",8.f,V(0,0,0));
    printf("import -> %d err=%s tris=%d verts=%d\n",m,obj_err?obj_err:"",m>=0?meshes[obj[m].mesh].nt:0,m>=0?meshes[obj[m].mesh].nv:0);
    CHECK(m>=0); CHECK(obj[m].type==T_MESH); CHECK(obj[m].half.x>3.9f && obj[m].half.x<4.1f);
    /* a ray from outside hits it; one that misses does not */
    float t; v3 n; shape_mesh=obj[m].mesh;
    CHECK(shape_hit(T_MESH,V(0,0,-20),V(0,0,1),obj[m].half,1e9f,&t,&n)); CHECK(fabsf(t-16)<.5f); CHECK(n.z<-.9f);
    CHECK(!shape_hit(T_MESH,V(0,6,-20),V(0,0,1),obj[m].half,1e9f,&t,&n));
    add_baseplate(); 
    obj[0].pos.y=-.5f; 
    /* view */
    G.pos=V(0,5,-18); G.yaw=0; G.pitch=.15f; refresh_objects(); apply_lighting();
    shot("/tmp/ob1.ppm",480,270);
    /* hitboxes */
    int boxes=hitboxes_make(m,32);
    printf("hitboxes: %d  nobj=%d\n",boxes,nobj);
    CHECK(boxes>=1 && boxes<=32);
    show_hit=1; refresh_objects(); shot("/tmp/ob2.ppm",480,270); show_hit=0;
    /* the player cannot walk through it */
    int g=-1; for(int i=0;i<nobj;i++) if(obj[i].type==T_MODEL) g=i;
    CHECK(g>=0);
    add_spawn(V(0,.5f,-14),0); 
    refresh_objects();
    int bad=play_start(); CHECK(bad<0); player_spawn();
    for(int i=0;i<200;i++){ script_keys['W']=1; play_step(1.f/30); }
    printf("player z after walking into the ball: %.2f (ball front at about -4)\n",obj[player].pos.z);
    CHECK(obj[player].pos.z<-2.5f);
    script_keys['W']=0; play_stop();
    /* regenerate does not stack boxes */
    int before=nobj; int mm=-1; for(int i=0;i<nobj;i++) if(obj[i].type==T_MESH) mm=i;
    hitboxes_make(mm,32); CHECK(nobj==before);
    /* save, reload */
    static unsigned char *sb; sb=malloc(map_size()); int sl=save_map(sb);
    printf("saved %d bytes (map_size %d)\n",sl,map_size()); CHECK(sl<=map_size());
    int cnt=nobj, meshes_before=n_mesh;
    clear_objects(); clear_assets(); CHECK(load_map(sb,sl)); CHECK(nobj==cnt); CHECK(n_mesh==meshes_before);
    int mi=-1,hb=0; for(int i=0;i<nobj;i++){ if(obj[i].type==T_MESH) mi=i; if(obj[i].type<NTYPES && obj[i].trans==100) hb++; }
    CHECK(mi>=0 && obj[mi].mesh==1); CHECK(hb==boxes);
    G.pos=V(0,5,-18); G.yaw=0; G.pitch=.15f; refresh_objects(); apply_lighting(); shot("/tmp/ob3.ppm",480,270);
    /* corrupt file is rejected */
    clear_objects(); CHECK(!load_map(sb,sl-10));
    /* mapobj round trip */
    clear_objects(); clear_assets(); load_map(sb,0); 
    /* .mapobj round trip: select the model, save, load into an empty world */
    clear_objects(); clear_assets(); CHECK(load_map(sb,sl));
    int top=-1; for(int i=0;i<nobj;i++) if(obj[i].type==T_MODEL) top=i; select_only(top);
    static unsigned char ob[1<<20]; int ol=save_object(ob); printf("mapobj %d bytes\n",ol); CHECK(ol>0);
    clear_objects(); clear_assets(); int r=load_object(ob,ol,V(3,0,3)); CHECK(r>0); CHECK(n_mesh==1);
    int mc=0; for(int i=0;i<nobj;i++) if(obj[i].type==T_MESH){ mc++; CHECK(obj[i].mesh==1); } CHECK(mc==1);
    printf("%s\n",fails?"FAILED":"all ok"); return fails;
}
