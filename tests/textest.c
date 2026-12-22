#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define MAP_MAX (1<<22)
#include "core.h"
#include "objimp.h"
static int fails;
#define CHECK(c) do{ if(!(c)){ printf("FAIL line %d: %s\n",__LINE__,#c); fails++; } }while(0)
int main(void){
    init_world(); classic_map(); reset_view();
    static unsigned char pic[DECAL_BYTES];
    for(int y=0;y<128;y++) for(int x=0;x<128;x++){ unsigned char *q=pic+(y*128+x)*4; int c=((x>>4)+(y>>4))&1; q[0]=c?255:20; q[1]=c?40:20; q[2]=c?40:220; q[3]=255; }
    int id=add_decal(pic); CHECK(id==1);
    /* a unit cube with vt on one face only-ish: full cube, all faces mapped 0..1 */
    const char *o="v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\nv -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
      "f 1/1 4/4 3/3 2/2\nf 5/1 6/2 7/3 8/4\nf 1/1 2/2 6/3 5/4\nf 4/1 8/4 7/3 3/2\nf 1/1 5/2 8/3 4/4\nf 2/1 3/4 7/3 6/2\n";
    obj_tex_id=id;
    int m=import_obj(o,(int)strlen(o),0,0,"Cube",4.f,V(0,0,0)); CHECK(m>=0);
    CHECK(meshes[obj[m].mesh].tex==id && meshes[obj[m].mesh].uv);
    int mesh=obj[m].mesh;
    /* look at it from the front and see two colours (red / blue squares) */
    refresh_objects(); setup_frame();
    int red=0,blue=0;
    for(int i=0;i<40;i++) for(int j=0;j<40;j++){
        v3 o_=V(-1.9f+i*.095f,.1f+j*.095f+0.f,-10), d=V(0,0,1); Hit h; scene(o_,d,&h);
        if(h.id==m){ if(h.col.x>.6f && h.col.z<.4f) red++; if(h.col.z>.6f && h.col.x<.4f) blue++; }
    }
    printf("red %d blue %d\n",red,blue); CHECK(red>50 && blue>50);
    { int rr=0,bb=0; setup_frame(); for(int i=0;i<40;i++) for(int j=0;j<40;j++){ v3 o_=V(-1.9f+i*.095f,.1f+j*.095f+0.f,-10), d=V(0,0,1); Hit h; scene(o_,d,&h); if(h.id==m){ if(h.col.x>.6f && h.col.z<.4f) rr++; if(h.col.z>.6f && h.col.x<.4f) bb++; } } printf("again %d %d\n",rr,bb); }
    /* round trip */
    {Mesh*M=&meshes[mesh]; for(int i=0;i<3;i++){ printf("B tri %d: ",i); for(int k=0;k<3;k++) printf("v%d(%.1f,%.1f,%.1f) uv(%d,%d) ",m_t[M->t0+i][k]-M->v0,m_v[m_t[M->t0+i][k]].x,m_v[m_t[M->t0+i][k]].y,m_v[m_t[M->t0+i][k]].z,m_uv[M->t0+i][k][0],m_uv[M->t0+i][k][1]); putchar('\n'); }}
    long cs0=0; {Mesh*M=&meshes[mesh]; for(int i=0;i<M->nt;i++) for(int k=0;k<6;k++) cs0+=m_uv[M->t0+i][k>>1][k&1]; printf("nt %d uvsum %ld pos %f %f %f\n",M->nt,cs0,obj[m].pos.x,obj[m].pos.y,obj[m].pos.z);}
    static unsigned char buf[1<<22]; int len=save_map(buf); CHECK(len<=map_size());
    clear_assets(); CHECK(load_map(buf,len));
    int mm=-1; for(int i=0;i<nobj;i++) if(obj[i].type==T_MESH) mm=i;
    CHECK(mm>=0 && meshes[obj[mm].mesh].tex==1 && meshes[obj[mm].mesh].uv && n_decals==1);
    {Mesh*M=&meshes[obj[mm].mesh]; long c=0; for(int i=0;i<M->nt;i++) for(int k=0;k<6;k++) c+=m_uv[M->t0+i][k>>1][k&1]; printf("half %f %f %f / %f %f %f\n",obj[m].half.x,obj[m].half.y,obj[m].half.z,obj[mm].half.x,obj[mm].half.y,obj[mm].half.z); printf("after uvsum %ld pos %f %f %f\n",c,obj[mm].pos.x,obj[mm].pos.y,obj[mm].pos.z);}
    {Mesh*M=&meshes[obj[mm].mesh]; for(int i=0;i<3;i++){ printf("A tri %d: ",i); for(int k=0;k<3;k++) printf("v%d(%.1f,%.1f,%.1f) uv(%d,%d) ",m_t[M->t0+i][k]-M->v0,m_v[m_t[M->t0+i][k]].x,m_v[m_t[M->t0+i][k]].y,m_v[m_t[M->t0+i][k]].z,m_uv[M->t0+i][k][0],m_uv[M->t0+i][k][1]); putchar('\n'); }}
    refresh_objects(); setup_frame();
    int r2=0,b2=0;
    for(int i=0;i<40;i++) for(int j=0;j<40;j++){
        v3 o_=V(-1.9f+i*.095f,.1f+j*.095f,-10), d=V(0,0,1); Hit h; scene(o_,d,&h);
        if(h.id==mm){ if(h.col.x>.6f && h.col.z<.4f) r2++; if(h.col.z>.6f && h.col.x<.4f) b2++; }
    }
    for(int j=0;j<40;j+=5){ for(int i=0;i<40;i+=2){ v3 o_=V(-1.9f+i*.095f,.1f+j*.095f,-10), d=V(0,0,1); Hit h; scene(o_,d,&h); putchar(h.id!=mm?'.':h.col.x>.6f?'R':h.col.z>.6f?'B':'?'); } putchar('\n'); }
    printf("after %d %d\n",r2,b2); CHECK(abs(r2-red)<40 && abs(b2-blue)<40);
    CHECK(!load_map(buf,len-7));
    /* mesh without uvs: box mapping */
    meshes[obj[mm].mesh].uv=0; mesh_make_uv(obj[mm].mesh); CHECK(meshes[obj[mm].mesh].uv);
    /* no texture file loads old map too */
    printf(fails?"FAILED\n":"all ok\n"); return fails;
}
