/* Studio: a small 3D editor with a CPU ray tracer. No libc. */
#include "lang.h"
#define MAXW 960
#define MAXH 540
typedef struct { float x,y,z; } v3;
static struct { float yaw,pitch,time; v3 pos; } G;   /* pos = camera */
static v3 SUN={0.3906f,0.6509f,-0.6509f};
static const v3 LIGHT2={-0.3071f,0.2457f,0.9214f};
static v3 cam_o,cam_f,cam_r,cam_u;
static int dither=1;
/* ---- math ---- */
static inline float fsqrt(float x){ return __builtin_sqrtf(x); }
static inline float fabs_(float x){ return __builtin_fabsf(x); }
static inline float fmin_(float a,float b){ return a<b?a:b; }
static inline float fmax_(float a,float b){ return a>b?a:b; }
static inline int ifloor(float x){ int i=(int)x; return i-(x<i); }
static float fsin(float x){
    float k=(float)ifloor(x*0.15915494f+0.5f); x-=k*6.2831853f;
    if(x>1.5707963f) x=3.1415927f-x; else if(x<-1.5707963f) x=-3.1415927f-x;
    float s=x*x; return x*(1+s*(-0.16666667f+s*(0.0083333f+s*(-0.000198413f+s*0.0000027557f))));
}
static float fcos(float x){ return fsin(x+1.5707963f); }
static inline v3 V(float x,float y,float z){ v3 r={x,y,z}; return r; }
static inline v3 add(v3 a,v3 b){ return V(a.x+b.x,a.y+b.y,a.z+b.z); }
static inline v3 sub(v3 a,v3 b){ return V(a.x-b.x,a.y-b.y,a.z-b.z); }
static inline v3 mul(v3 a,float s){ return V(a.x*s,a.y*s,a.z*s); }
static inline float dot(v3 a,v3 b){ return a.x*b.x+a.y*b.y+a.z*b.z; }
static inline v3 norm(v3 a){ return mul(a,1.0f/fsqrt(dot(a,a)+1e-12f)); }
static inline v3 mix(v3 a,v3 b,float t){ return add(mul(a,1-t),mul(b,t)); }

typedef struct { float t; v3 n,col; float refl,spec; int mat,id; } Hit;
/* slab test; returns entry distance or -1 */
static inline float rbox(v3 o,v3 inv,v3 mn,v3 mx,float tmax,int *axis){
    float x1=(mn.x-o.x)*inv.x, x2=(mx.x-o.x)*inv.x;
    float y1=(mn.y-o.y)*inv.y, y2=(mx.y-o.y)*inv.y;
    float z1=(mn.z-o.z)*inv.z, z2=(mx.z-o.z)*inv.z;
    float nx=fmin_(x1,x2), ny=fmin_(y1,y2), nz=fmin_(z1,z2);
    float tn=fmax_(fmax_(nx,ny),nz), tf=fmin_(fmin_(fmax_(x1,x2),fmax_(y1,y2)),fmax_(z1,z2));
    if(tn>tf || tn<.001f || tn>=tmax) return -1;
    if(axis) *axis = tn==nx?0 : tn==ny?1 : 2;
    return tn;
}
static inline float rsph(v3 o,v3 d,v3 c,float r,float tmax){
    v3 q=sub(o,c); float b=dot(q,d), h=b*b-dot(q,q)+r*r;
    if(h<0) return -1;
    float t=-b-fsqrt(h);
    return (t>.001f && t<tmax)?t:-1;
}
static inline v3 inv3(v3 d){
    return V(1/(fabs_(d.x)<1e-6f?1e-6f:d.x), 1/(fabs_(d.y)<1e-6f?1e-6f:d.y), 1/(fabs_(d.z)<1e-6f?1e-6f:d.z));
}
static inline v3 face(int ax,v3 d){
    return V(ax==0?(d.x>0?-1.f:1.f):0, ax==1?(d.y>0?-1.f:1.f):0, ax==2?(d.z>0?-1.f:1.f):0);
}


static int near_(v3 o,v3 d,v3 c,float r){
    v3 q=sub(o,c); float b=dot(q,d), k=dot(q,q)-r*r;
    return k<0 || (b<0 && b*b-k>0);
}
static inline v3 vm(v3 a,v3 b){ return V(a.x*b.x,a.y*b.y,a.z*b.z); }
/* Address space set aside, not memory used: pages are only taken as objects are added.
   It is far more than a computer can draw, so in practice there is no limit. */
static int MAXOBJ=1<<20;                      /* halved at start-up only if the system refuses that much */
#define MAXHALF 1024.f          /* parts can be up to 2048 units across */
#define MAXPOS 4096.f
#define MAXSCRIPT (1<<14)
#define SRC_MAX 4000
#define NAME_LEN 16
/* the first NTYPES kinds are solid shapes; models and lights have no surface of their own */
enum { BLOCK, BALL, CYLINDER, CONE, WEDGE, NTYPES, T_MODEL=NTYPES, T_LIGHT, T_SCRIPT, T_SOUND, T_DECAL, T_MESH, NKIND };   /* T_MESH comes last so old files keep their numbers */
enum { STONE, PLASTIC, METAL, MIRROR, GLASS, WOOD, NEON, GRASS, NMAT };
#define NCOL 36
#define COL_CUSTOM 0x1000000          /* colour = COL_CUSTOM | 0xRRGGBB: any colour, not from the list */
static const char *const TYPE_NAME[NKIND]={"Block","Ball","Cylinder","Cone","Wedge","Model","Light","Script","Sound","Decal","Mesh"};
static const char *const MAT_NAME[NMAT]={"Stone","Plastic","Metal","Mirror","Glass","Wood","Neon","Grass"};
static const char *const COL_NAME[NCOL]={"Natural","White","Black","Red","Orange","Yellow","Green","Blue","Purple",
    "Pink","Brown","Grey","Dark grey","Light grey","Cyan","Teal","Lime","Olive","Navy","Sky blue","Magenta","Maroon","Gold","Beige","Sand","Mint","Salmon","Lavender","Peach","Dark green","Dark red","Dark blue","Indigo","Violet","Coral","Turquoise"};
static const v3 COL_RGB[NCOL]={{.76f,.74f,.71f},{.95f,.95f,.95f},{.05f,.05f,.06f},{.9f,.08f,.06f},{1,.45f,.02f},
    {1,.85f,.05f},{.08f,.7f,.14f},{.07f,.3f,.95f},{.55f,.1f,.8f},
    {1,.55f,.75f},{.4f,.24f,.1f},{.5f,.5f,.5f},{.22f,.22f,.24f},{.75f,.75f,.77f},{.05f,.85f,.9f},{.04f,.5f,.5f},{.6f,.95f,.1f},{.45f,.5f,.1f},
    {.03f,.08f,.35f},{.45f,.75f,1},{.95f,.1f,.7f},{.45f,.05f,.1f},{.95f,.7f,.1f},{.9f,.85f,.7f},{.85f,.75f,.5f},{.6f,.95f,.75f},{.98f,.5f,.45f},
    {.72f,.65f,.95f},{1,.75f,.55f},{.03f,.3f,.08f},{.5f,.03f,.03f},{.04f,.12f,.55f},{.25f,.08f,.55f},{.7f,.3f,.95f},{1,.4f,.3f},{.2f,.85f,.7f}};
/* ax = the object's own x,y,z directions in the world; parent = index of the holder or -1 */
typedef struct { int type,id,mat,color,trans,parent,anchored,collide,power,script,spawn,item,icon,tool,playing,loop,mesh; char name[NAME_LEN]; v3 pos,half,ax[3]; float bound; int face; } Obj;
static v3 obj_rgb(const Obj *b);
static char (*script_src)[SRC_MAX];            /* the text of each Script object */
static Obj *obj;
static int obj_cap;                             /* how many objects there is memory for now */
static int reserve(int n);                      /* make room for n objects; 0 if memory ran out */
static int reserve_scripts(int n);
static void init_store(void);
static int nobj, sel=-1, next_id[NKIND], tool_mode;   /* 0 move, 1 rotate, 2 scale */
static unsigned char *picked, *glow_;    /* selected; tinted while drawing */
static int *geo, ngeo, *lamp_of;
static int *body_first, *body_next;             /* the members of each top-level piece */
static v3 *model_lo, *model_hi;
static int *tmp_a, *tmp_b, *tmp_c;                     /* working space */
static unsigned char *mark_a, *mark_b, *mark_c, *mark_d, *slot_used;
static float *low_y;
static unsigned char *gait_on, *gait_called;     /* characters that walk() has taken charge of */
static float *gait_phase, *gait_amp;
static v3 *gait_feet, *gait_home;
static int *parent_map;                         /* what each line of the Parent box means */
static v3 group_c; static float group_r;
#define MAXLAMP 8
typedef struct { v3 pos,col; float power,r2; int host; } Lamp;
static Lamp lamps[MAXLAMP]; static int nlamp;
static const float LAMP_POW[5]={.8f,1.4f,2.2f,3.2f,4.8f}, LAMP_R[5]={6,8.5f,11,14,19};
enum { P_GROUND=1, P_LAKE=2, P_HILLS=4, P_ALL=7 };
static int fast=1;       /* cheaper effects, on by default */
static int world=P_ALL;  /* which pieces of scenery exist; 0 = empty void */
/* map: meadow, then a lake, then mountains rising out of it */
#define MX 60.f
#define Z0 -40.f
#define Z1 105.f
#define SHORE 22.f
#define TZ 38.f
#define NX 121
#define NZ 68
#define HMAX 22.f
static float hmap[NZ][NX], lmap[NZ][NX];   /* height and baked light */
#define BW ((NX-1)/4)
#define BD ((NZ-1)/4+1)
static float bmax[BD][BW];          /* tallest point in each 4x4 block */
static float grid(float (*m)[NX],float x,float z){
    float gx=x+MX, gz=z-TZ; int ix=ifloor(gx), iz=ifloor(gz);
    if(!(ix>=0 && iz>=0 && ix<NX-1 && iz<NZ-1)) return 0;
    float fx=gx-ix, fz=gz-iz;
    float a=m[iz][ix]+(m[iz][ix+1]-m[iz][ix])*fx, b=m[iz+1][ix]+(m[iz+1][ix+1]-m[iz+1][ix])*fx;
    return a+(b-a)*fz;
}
/* height the player stands on */
static float ground_at(float x,float z){
    if(z<SHORE) return (world&P_GROUND) ? 0 : -1000;      /* P_GROUND only in very old maps, which are converted on load */
    if(world&P_HILLS){ float h=grid(hmap,x,z); if(h>.02f) return h; }
    return (world&P_LAKE) ? -.45f : -1000;
}
/* window title while the player stands still: 30 s, then every 15 s */
static const char *idle_title(float still){
    if(still<30) return "POV - Blocks Studio";
    if(still<45) return "it's your world";
    if(still<60) return "are you proud of yourself?";
    if(still<75) return "did you regret something?";
    return "i hope you are not.";
}
#include "mesh.h"
static int show_hit;                              /* Studio: draw the invisible hitboxes (transparency 100) */
/* ---- shapes: convex solids in a -1..1 box; only rays entering from outside hit ---- */
static int shape_hit(int type,v3 o,v3 d,v3 half,float tmax,float *tout,v3 *nout){
    if(type==T_MESH){
        v3 q=V(o.x/half.x,o.y/half.y,o.z/half.z), e=V(d.x/half.x,d.y/half.y,d.z/half.z); float t; v3 n;
        if(!mesh_hit(shape_mesh,q,e,tmax,&t,&n)) return 0;
        *tout=t; *nout=norm(V(n.x/half.x,n.y/half.y,n.z/half.z)); return 1;
    }
    if(type>=NTYPES) type=BLOCK;                 /* a decal is a thin plate */
    if(type==BALL || type==CYLINDER || type==CONE){
        v3 q=V(o.x/half.x,o.y/half.y,o.z/half.z), e=V(d.x/half.x,d.y/half.y,d.z/half.z);
        float best=tmax; v3 n=V(0,0,0); int found=0;
        float A,B,C;
        if(type==BALL){ A=dot(e,e); B=dot(q,e); C=dot(q,q)-1; }
        else if(type==CYLINDER){ A=e.x*e.x+e.z*e.z; B=q.x*e.x+q.z*e.z; C=q.x*q.x+q.z*q.z-1; }
        else { float k=(1-q.y)*.5f, m=-e.y*.5f; A=e.x*e.x+e.z*e.z-m*m; B=q.x*e.x+q.z*e.z-k*m; C=q.x*q.x+q.z*q.z-k*k; }
        float disc=B*B-A*C;
        if(disc>0 && fabs_(A)>1e-7f){
            float root=fsqrt(disc);
            for(int i=0;i<2;i++){
                float t=(-B+(i?root:-root))/A;
                if(!(t>.001f && t<best)) continue;
                v3 p=add(q,mul(e,t));
                if(type!=BALL && fabs_(p.y)>1) continue;
                v3 g= type==BALL ? p : type==CYLINDER ? V(p.x,0,p.z) : V(p.x,(1-p.y)*.25f,p.z);
                if(dot(g,e)>=0) continue;                      /* leaving, not entering */
                best=t; n=g; found=1;
            }
        }
        if(type!=BALL) for(int cap=-1;cap<=1;cap+=2){
            if(type==CONE && cap>0) break;
            if(!(e.y*cap<0)) continue;
            float t=(cap-q.y)/e.y;
            if(!(t>.001f && t<best)) continue;
            float x=q.x+e.x*t, z=q.z+e.z*t;
            if(x*x+z*z>1) continue;
            best=t; n=V(0,(float)cap,0); found=1;
        }
        if(!found) return 0;
        *tout=best; *nout=norm(V(n.x/half.x,n.y/half.y,n.z/half.z));
        return 1;
    }
    v3 inv=inv3(d);
    float x1=(-half.x-o.x)*inv.x, x2=(half.x-o.x)*inv.x, y1=(-half.y-o.y)*inv.y, y2=(half.y-o.y)*inv.y;
    float z1=(-half.z-o.z)*inv.z, z2=(half.z-o.z)*inv.z;
    float nx=fmin_(x1,x2), ny=fmin_(y1,y2), nz=fmin_(z1,z2);
    float tn=fmax_(fmax_(nx,ny),nz), tf=fmin_(fmin_(fmax_(x1,x2),fmax_(y1,y2)),fmax_(z1,z2));
    v3 n=face(tn==nx?0:tn==ny?1:2,d);
    if(type==WEDGE){                                    /* cut away everything above the slope */
        v3 pn=norm(V(0,1/half.y,-1/half.z));
        float den=dot(d,pn), dist=dot(o,pn);
        if(den<0){ float t=-dist/den; if(t>tn){ tn=t; n=pn; } }
        else if(den>0){ tf=fmin_(tf,-dist/den); }
        else if(dist>0) return 0;
    }
    if(!(tn<=tf && tn>.001f && tn<tmax)) return 0;
    *tout=tn; *nout=n; return 1;
}

/* ---- lighting and sky ---- */
enum { SKY_GREY, SKY_BLUE, SKY_SUNSET, SKY_NIGHT, SKY_CUSTOM, SKY_PICTURE, NSKY };
#define PIC_W 512
#define PIC_H 256
typedef struct { int time,bright,fog,sky,clouds,stars; unsigned top,horizon; } Lighting;
/* time: 0 = the original light, 1..24 = 0:00..23:00 */
static const Lighting LIT_DEFAULT={0,100,100,SKY_GREY,0,0,0x2050C0,0xC0D8F0};
static Lighting lit={0,100,100,SKY_GREY,0,0,0x2050C0,0xC0D8F0};
static unsigned char sky_pic[PIC_H][PIC_W][3];
static int has_pic;
static v3 sunc={1,1,1}, ambc={1,1,1}, skyk={1,1,1}, sky_top, sky_hor, fog_a, fog_b;
static float fogk=1;
static void bake_light(void);
/* decal pictures (kept in the map): square RGBA, stretched to the decal when drawn */
#define MAX_DECALS 16
#define DECAL_PX 128
#define DECAL_BYTES (DECAL_PX*DECAL_PX*4)
static unsigned char decal_px[MAX_DECALS+1][DECAL_BYTES];
static int n_decals;
static v3 rgb(unsigned c){ return mul(V((float)((c>>16)&255),(float)((c>>8)&255),(float)(c&255)),1.f/255); }
static float clamp01(float x){ return fmin_(fmax_(x,0),1); }
static void apply_lighting(void){
    v3 tint=V(1,1,1);
    if(!lit.time){ SUN=V(.3906f,.6509f,-.6509f); sunc=ambc=V(1,1,1); }
    else {
        float a=(lit.time-1-6)*(3.1415927f/12), e=fsin(a), up=clamp01(e*3+.12f);
        if(up>0){
            float warm=1-clamp01(e*2.2f);
            SUN=norm(V(fcos(a)*.8f,fmax_(e,.12f),-.55f));
            sunc=mul(mix(V(1.05f,1.03f,1),V(1.15f,.6f,.32f),warm),up);
            ambc=mix(V(.2f,.24f,.38f),mix(V(1,1,1),V(.95f,.75f,.7f),warm),up);
            tint=mix(V(.09f,.11f,.2f),mix(V(1,1,1),V(1,.68f,.52f),warm),up);
        } else {                                             /* moonlight */
            SUN=norm(V(.3f,.8f,-.5f));
            sunc=V(.13f,.17f,.3f); ambc=V(.2f,.24f,.38f); tint=V(.09f,.11f,.2f);
        }
    }
    float b=lit.bright*.01f;
    sunc=mul(sunc,b); ambc=mul(ambc,b);
    skyk=mul(lit.sky<=SKY_BLUE ? tint : V(1,1,1),b);
    fogk=lit.fog*.01f;
    switch(lit.sky){
    case SKY_BLUE: sky_top=V(.18f,.38f,.82f); sky_hor=V(.68f,.8f,.95f); break;
    case SKY_SUNSET: sky_top=V(.2f,.17f,.42f); sky_hor=V(1,.56f,.28f); break;
    case SKY_NIGHT: sky_top=V(.008f,.01f,.03f); sky_hor=V(.07f,.09f,.17f); break;
    default: sky_top=rgb(lit.top); sky_hor=rgb(lit.horizon); break;
    }
    if(lit.sky==SKY_GREY){ fog_a=V(.47f,.465f,.46f); fog_b=V(.67f,.66f,.65f); }
    else if(lit.sky==SKY_PICTURE && has_pic){
        v3 s=V(0,0,0);
        for(int i=0;i<PIC_W;i+=8) s=add(s,V(sky_pic[PIC_H/2-8][i][0],sky_pic[PIC_H/2-8][i][1],sky_pic[PIC_H/2-8][i][2]));
        fog_b=mul(s,1.f/(255*(PIC_W/8))); fog_a=mul(fog_b,.8f);
    } else { fog_b=sky_hor; fog_a=mul(sky_hor,.8f); }
    fog_a=vm(fog_a,skyk); fog_b=vm(fog_b,skyk);
    bake_light();
}
/* ---- objects ---- */
/* is i the object a, or somewhere inside it? */
static int under(int i,int a){ for(int n=0;i>=0 && n<=nobj;n++){ if(i==a) return 1; i=obj[i].parent; } return 0; }
static int is_part(int i){ return obj[i].type<NTYPES || obj[i].type==T_MESH; }
static int is_geo(int t){ return t<NTYPES || t==T_DECAL || t==T_MESH; }      /* has a surface to see */
/* is i picked, or inside something picked? */
static int glow_chain(int i){ for(int n=0;i>=0 && n<=nobj;n++){ if(picked[i]) return 1; i=obj[i].parent; } return 0; }
static void refresh_objects(void){
    v3 mn=V(1e9f,1e9f,1e9f), mx=V(-1e9f,-1e9f,-1e9f);
    ngeo=0; nlamp=0;
    for(int i=0;i<nobj;i++){
        Obj *b=&obj[i]; lamp_of[i]=-1;
        if(!is_geo(b->type)) continue;
        geo[ngeo++]=i;
        v3 c=b->pos;
        b->bound=fsqrt(dot(b->half,b->half));
        mn=V(fmin_(mn.x,c.x-b->bound),fmin_(mn.y,c.y-b->bound),fmin_(mn.z,c.z-b->bound));
        mx=V(fmax_(mx.x,c.x+b->bound),fmax_(mx.y,c.y+b->bound),fmax_(mx.z,c.z+b->bound));
    }
    group_c=mul(add(mn,mx),.5f);
    v3 e=mul(sub(mx,mn),.5f); group_r=fsqrt(dot(e,e))+.01f;
    /* who belongs to which piece, and the box around the contents of each model */
    for(int i=0;i<nobj;i++){ body_first[i]=-1; model_lo[i]=V(1e9f,1e9f,1e9f); model_hi[i]=V(-1e9f,-1e9f,-1e9f); }
    for(int i=nobj-1;i>=0;i--){
        int r=i; for(int n=0;obj[r].parent>=0 && n<nobj;n++) r=obj[r].parent;
        body_next[i]=body_first[r]; body_first[r]=i;
    }
    for(int k=0;k<ngeo;k++){
        v3 c=obj[geo[k]].pos;
        for(int p=obj[geo[k]].parent,n=0;p>=0 && n<nobj;p=obj[p].parent,n++){
            v3 *a=&model_lo[p], *z=&model_hi[p];
            *a=V(fmin_(a->x,c.x),fmin_(a->y,c.y),fmin_(a->z,c.z)); *z=V(fmax_(z->x,c.x),fmax_(z->y,c.y),fmax_(z->z,c.z));
        }
    }
    for(int i=0;i<nobj;i++){
        Obj *b=&obj[i];
        if(b->type==T_SCRIPT || b->type==T_SOUND){
            if(b->parent>=0) b->pos=obj[b->parent].pos;
        } else if(b->type==T_LIGHT){           /* works only inside a solid part */
            int p=b->parent;
            if(p<0 || !is_part(p)) continue;
            b->pos=obj[p].pos;
            if(nlamp<MAXLAMP){
                Lamp *l=&lamps[nlamp];
                l->pos=b->pos; l->host=p; l->power=LAMP_POW[b->power]; l->r2=LAMP_R[b->power]*LAMP_R[b->power];
                l->col= b->color ? obj_rgb(b) : V(1,.84f,.58f);
                lamp_of[p]=nlamp++;
            }
        } else if(b->type==T_MODEL){            /* a model sits in the middle of its contents */
            if(model_lo[i].x<1e8f) b->pos=mul(add(model_lo[i],model_hi[i]),.5f);
        }
    }
}
/* the name given by the player, or the kind and number */
static void object_name(char *out,int i){
    const Obj *b=&obj[i];
    if(b->name[0]){ for(int k=0;k<NAME_LEN;k++) out[k]=b->name[k]; out[NAME_LEN-1]=0; return; }
    const char *t=TYPE_NAME[b->type]; while(*t) *out++=*t++;
    *out++=' ';
    char d[12]; int n=0, v=b->id; do{ d[n++]=(char)('0'+v%10); v/=10; }while(v);
    while(n) *out++=d[--n];
    *out=0;
}
static void select_only(int i){ for(int k=0;k<obj_cap;k++) picked[k]=0; sel=i; if(i>=0) picked[i]=1; }
/* returns 0 when the world is full; the new object becomes the selection */
static int add_object(int type,v3 pos,v3 half){
    if(!reserve(nobj+1)) return 0;
    Obj *b=&obj[nobj];
    b->type=type; b->id=++next_id[type]; b->pos=pos; b->half=half;
    b->mat=STONE; b->color=0; b->trans=0; b->parent=-1; b->anchored=0; b->collide=1; b->power=2; b->bound=0; b->script=-1; b->spawn=0; b->item=0; b->icon=0; b->tool=0; b->playing=0; b->loop=0; b->mesh=0; b->face=0;
    if(type==T_DECAL){ b->collide=0; b->half=V(half.x,half.y,.03f); }
    for(int i=0;i<NAME_LEN;i++) b->name[i]=0;
    b->ax[0]=V(1,0,0); b->ax[1]=V(0,1,0); b->ax[2]=V(0,0,1);
    select_only(nobj++); refresh_objects(); return 1;
}
static void clear_assets(void);
static void clear_objects(void){ nobj=0; select_only(-1); for(int i=0;i<NKIND;i++) next_id[i]=0; refresh_objects(); }
/* the grass baseplate of the starting map: an ordinary block with the Grass material */
static int add_baseplate(void){
    if(!add_object(BLOCK,V(0,-.5f,(Z0+SHORE)*.5f),V(MX,.5f,(SHORE-Z0)*.5f))) return 0;
    Obj *b=&obj[nobj-1]; b->mat=GRASS; b->anchored=1;
    const char *n="Baseplate"; for(int i=0;n[i];i++) b->name[i]=n[i];
    return 1;
}
static void classic_map(void){
    static const float R[7][8]={
        {-5.2f,3.3f,8, .8f,.8f,.5f,  .6f, .5f}, {-3.4f,1.7f,7, .6f,.6f,.6f, -.4f,-.3f},
        {-1.6f,.9f,9,  .9f,.4f,.5f,  .3f, .25f}, {1.1f,.8f,10,  .35f,.9f,.4f, -.2f,.1f},
        {3.6f,1.3f,8,  .7f,.7f,.55f, .7f,-.2f}, {5.4f,2.8f,9,   1.1f,.3f,.45f,-.5f,.55f},
        {4.6f,3.6f,9.5f,.3f,1.0f,.35f,.4f,-.45f},
    };
    clear_assets(); world=P_LAKE|P_HILLS; clear_objects(); lit=LIT_DEFAULT; has_pic=0;
    for(int i=0;i<7;i++){
        add_object(BLOCK,V(R[i][0],R[i][1],R[i][2]),V(R[i][3],R[i][4],R[i][5]));
        float cy=fcos(R[i][6]), sy=fsin(R[i][6]), cr=fcos(R[i][7]), sr=fsin(R[i][7]);
        Obj *b=&obj[i];
        b->ax[0]=V(cy*cr,sr,-sy*cr); b->ax[1]=V(-cy*sr,cr,sy*sr); b->ax[2]=V(sy,0,cy);
    }
    add_object(BALL,V(10.5f,3,14),V(3,3,3)); obj[7].mat=MIRROR;
    add_baseplate();
    for(int i=0;i<nobj;i++) obj[i].anchored=1;
    select_only(-1); apply_lighting();
}
static v3 clamp_pos(v3 p){ return V(fmin_(fmax_(p.x,-MAXPOS),MAXPOS), fmin_(fmax_(p.y,world?0.f:-MAXPOS),MAXPOS), fmin_(fmax_(p.z,-MAXPOS),MAXPOS)); }
/* turn v about a world axis (0,1,2) */
static v3 turned(v3 v,int axis,float c,float s){
    if(axis==0) return V(v.x, v.y*c-v.z*s, v.y*s+v.z*c);
    if(axis==1) return V(v.z*s+v.x*c, v.y, v.z*c-v.x*s);
    return V(v.x*c-v.y*s, v.x*s+v.y*c, v.z);
}

/* half size of the world-aligned box around a part */
static v3 extent(const Obj *b){
    v3 e;
    if(b->type==BALL){
        const v3 *a=b->ax; v3 h=b->half;
        e.x=fsqrt(a[0].x*a[0].x*h.x*h.x+a[1].x*a[1].x*h.y*h.y+a[2].x*a[2].x*h.z*h.z);
        e.y=fsqrt(a[0].y*a[0].y*h.x*h.x+a[1].y*a[1].y*h.y*h.y+a[2].y*a[2].y*h.z*h.z);
        e.z=fsqrt(a[0].z*a[0].z*h.x*h.x+a[1].z*a[1].z*h.y*h.y+a[2].z*a[2].z*h.z*h.z);
        return e;
    }
    e.x=fabs_(b->ax[0].x)*b->half.x+fabs_(b->ax[1].x)*b->half.y+fabs_(b->ax[2].x)*b->half.z;
    e.y=fabs_(b->ax[0].y)*b->half.x+fabs_(b->ax[1].y)*b->half.y+fabs_(b->ax[2].y)*b->half.z;
    e.z=fabs_(b->ax[0].z)*b->half.x+fabs_(b->ax[1].z)*b->half.y+fabs_(b->ax[2].z)*b->half.z;
    return e;
}
/* count>0: a leaf holding bvh_item[first..]; otherwise two children at first and first+1 */
typedef struct { v3 lo,hi; int first,count; } Node;
static Node *bvh; static int *bvh_item; static int nnode;
static float axis_of(v3 v,int a){ return a==0?v.x:a==1?v.y:v.z; }
/* rebuilt before each picture: cheap next to drawing it, and never out of date */
static float grass_rise(const Obj *b);     /* how far blades stand above a Grass block, else 0 */
static void build_bvh(void){
    nnode=0;
    if(!ngeo) return;
    for(int k=0;k<ngeo;k++) bvh_item[k]=geo[k];
    bvh[0].first=0; bvh[0].count=ngeo; nnode=1;
    for(int n=0;n<nnode;n++){
        Node *q=&bvh[n];
        v3 lo=V(1e9f,1e9f,1e9f), hi=V(-1e9f,-1e9f,-1e9f), clo=lo, chi=hi;
        for(int k=q->first;k<q->first+q->count;k++){
            const Obj *b=&obj[bvh_item[k]]; v3 e=add(extent(b),V(.002f,.002f,.002f)), c=b->pos;
            lo=V(fmin_(lo.x,c.x-e.x),fmin_(lo.y,c.y-e.y),fmin_(lo.z,c.z-e.z)); hi=V(fmax_(hi.x,c.x+e.x),fmax_(hi.y,c.y+e.y+grass_rise(b)),fmax_(hi.z,c.z+e.z));
            clo=V(fmin_(clo.x,c.x),fmin_(clo.y,c.y),fmin_(clo.z,c.z)); chi=V(fmax_(chi.x,c.x),fmax_(chi.y,c.y),fmax_(chi.z,c.z));
        }
        q->lo=lo; q->hi=hi;
        if(q->count<=4) continue;
        v3 s=sub(chi,clo); int a= s.x>=s.y && s.x>=s.z ? 0 : s.y>=s.z ? 1 : 2;
        /* put the half with the smaller centres first (quickselect) */
        int l=q->first, r=q->first+q->count-1, mid=q->first+q->count/2;
        while(l<r){
            float pivot=axis_of(obj[bvh_item[(l+r)>>1]].pos,a);
            int lt=l, i=l, gt=r;
            while(i<=gt){
                float v=axis_of(obj[bvh_item[i]].pos,a); int t=bvh_item[i];
                if(v<pivot){ bvh_item[i]=bvh_item[lt]; bvh_item[lt]=t; lt++; i++; }
                else if(v>pivot){ bvh_item[i]=bvh_item[gt]; bvh_item[gt]=t; gt--; }
                else i++;
            }
            if(mid<lt) r=lt-1; else if(mid>gt) l=gt+1; else break;
        }
        int left=q->count/2, first=q->first, total=q->count;
        bvh[nnode].first=first; bvh[nnode].count=left;
        bvh[nnode+1].first=first+left; bvh[nnode+1].count=total-left;
        q->first=nnode; q->count=0; nnode+=2;
    }
}
static inline int box_hit(const Node *q,v3 o,v3 inv,float tmax){
    float x1=(q->lo.x-o.x)*inv.x, x2=(q->hi.x-o.x)*inv.x, y1=(q->lo.y-o.y)*inv.y, y2=(q->hi.y-o.y)*inv.y;
    float z1=(q->lo.z-o.z)*inv.z, z2=(q->hi.z-o.z)*inv.z;
    float tn=fmax_(fmax_(fmin_(x1,x2),fmin_(y1,y2)),fmin_(z1,z2)), tf=fmin_(fmin_(fmax_(x1,x2),fmax_(y1,y2)),fmax_(z1,z2));
    return tf>=fmax_(tn,0) && tn<tmax;
}
/* the picture on a decal at (u,v) in 0..1: bilinear, returns alpha 0..1 and the colour */
static float pix_at(const unsigned char *px,float u,float v,v3 *c){
    float x=fmin_(fmax_(u,0),1)*(DECAL_PX-1), y=fmin_(fmax_(v,0),1)*(DECAL_PX-1);
    int x0=(int)x, y0=(int)y, x1=x0+1<DECAL_PX?x0+1:x0, y1=y0+1<DECAL_PX?y0+1:y0;
    float fx=x-x0, fy=y-y0, a=0; v3 col=V(0,0,0);
    for(int k=0;k<4;k++){
        int xx=(k&1)?x1:x0, yy=(k&2)?y1:y0; float w=((k&1)?fx:1-fx)*((k&2)?fy:1-fy);
        const unsigned char *q=px+(yy*DECAL_PX+xx)*4; float al=q[3]*(1.f/255);
        a+=w*al; col=add(col,mul(V(q[0],q[1],q[2]),w*al*(1.f/255)));
    }
    *c= a>.001f ? mul(col,1.f/a) : V(0,0,0);
    return a;
}
static float decal_at(int id,float u,float v,v3 *c){
    if(id<1 || id>n_decals){ *c=V(.8f,.8f,.8f); return 1; }
    return pix_at(decal_px[id],u,v,c);
}
/* the faces a character can wear (see faces.h); unpacked once, before the first picture is drawn */
#include "faces.h"
static unsigned char face_px[NFACE][DECAL_BYTES]; static int faces_ready;
static void faces_init(void){
    if(faces_ready) return;
    for(int f=0;f<NFACE;f++) for(int i=0;i<DECAL_PX*DECAL_PX;i++){
        int q=(FACE_BITS[f][i>>2]>>((i&3)*2))&3; unsigned char *o=face_px[f]+i*4;
        if(q){ o[0]=FACE_PAL[f][(q-1)*3]; o[1]=FACE_PAL[f][(q-1)*3+1]; o[2]=FACE_PAL[f][(q-1)*3+2]; o[3]=255; } else o[0]=o[1]=o[2]=o[3]=0;
    }
    faces_ready=1;
}
/* a colour is a palette number, or 0x1000000+RGB for a colour of its own (the customized human) */
static v3 obj_rgb(const Obj *b){ return b->color>=NCOL ? rgb((unsigned)b->color&0xFFFFFF) : COL_RGB[b->color]; }
/* where on a decal's face a hit landed: u,v for its picture; 0 when it is an edge or the back */
static int decal_uv(const Obj *b,v3 lp,v3 ln,float *u,float *v){
    if(fabs_(ln.z)<.5f) return 0;
    float uu=(lp.x/b->half.x+1)*.5f; if(ln.z>0) uu=1-uu;       /* the back shows the picture the right way round too */
    *u=uu; *v=1-(lp.y/b->half.y+1)*.5f; return 1;
}
static void scene(v3 o,v3 d,Hit *h){
    v3 inv=inv3(d); int ax; h->t=1e9f; h->id=-1;
    float t=(world&3) ? rbox(o,inv,V(-MX,-1,(world&P_GROUND)?Z0:SHORE),V(MX,0,(world&P_LAKE)?Z1:SHORE),h->t,&ax) : -1;       /* baseplate */
    if(t>0){
        h->t=t; h->n=face(ax,d); h->refl=0; h->spec=0;
        h->mat = ax==1 && d.y<0;
        h->col = h->mat ? V(.16f,.4f,.07f) : V(.32f,.2f,.1f);
    }
    int stack[64], top=0;
    if(nnode) stack[top++]=0;
    while(top){
        const Node *q=&bvh[stack[--top]];
        if(!box_hit(q,o,inv,h->t)) continue;
        if(!q->count){                               /* look into the nearer child first */
            const Node *l=&bvh[q->first], *r=l+1;
            int flip=dot(sub(add(r->lo,r->hi),add(l->lo,l->hi)),d)<0;
            stack[top++]=q->first+!flip; stack[top++]=q->first+flip;
            continue;
        }
        for(int k=q->first;k<q->first+q->count;k++){
            int i=bvh_item[k]; const Obj *b=&obj[i];
            if(!near_(o,d,b->pos,b->bound)) continue;
            v3 p=sub(o,b->pos);
            v3 lo=V(dot(p,b->ax[0]),dot(p,b->ax[1]),dot(p,b->ax[2]));
            v3 ld=V(dot(d,b->ax[0]),dot(d,b->ax[1]),dot(d,b->ax[2]));
            float t_; v3 n;
            if(b->trans>=100 && !show_hit) continue;
            shape_mesh=b->mesh;
            if(shape_hit(b->type,lo,ld,b->half,h->t,&t_,&n)){
                if(b->type==T_DECAL){                     /* see-through where the picture is */
                    float u,vv; v3 hp=add(lo,mul(ld,t_)), c_;
                    if(decal_uv(b,hp,n,&u,&vv) && decal_at(b->icon,u,vv,&c_)<.35f) continue;
                }
                h->t=t_; h->n=add(mul(b->ax[0],n.x),add(mul(b->ax[1],n.y),mul(b->ax[2],n.z)));
                h->col= b->type==T_MESH && !b->color ? V(mesh_col_[0]/255.f,mesh_col_[1]/255.f,mesh_col_[2]/255.f) : obj_rgb(b); h->spec=.1f; h->refl=0; h->mat=3; h->id=i;
                if(b->type==T_MESH && !b->color && b->mesh>=1 && b->mesh<=n_mesh && meshes[b->mesh].tex>0 && meshes[b->mesh].tex<=n_decals){   /* a picture wraps the model */
                    float uu=mesh_u_-ifloor(mesh_u_), vv=1-(mesh_v_-ifloor(mesh_v_)); v3 tc;
                    float a=pix_at(decal_px[meshes[b->mesh].tex],uu,vv,&tc);
                    h->col=mix(h->col,tc,a);
                }
            }
        }
    }
}
static int shadowed(v3 o){ Hit h; scene(o,SUN,&h); return h.t<1e9f && !(h.id>=0 && obj[h.id].trans>=50); }
/* height of whatever stands under (x,z): terrain, water or the top of any part */
static float surface_at(float x,float z){
    float g=ground_at(x,z); if(g>-100) g=fmax_(g,0);
    v3 o=V(x,5000,z), d=V(0,-1,0); float tmax=1e9f;
    for(int i=0;i<nobj;i++){
        const Obj *b=&obj[i]; if(!is_part(i)) continue;
        v3 p=sub(o,b->pos), lo=V(dot(p,b->ax[0]),dot(p,b->ax[1]),dot(p,b->ax[2])), ld=V(dot(d,b->ax[0]),dot(d,b->ax[1]),dot(d,b->ax[2]));
        float t; v3 n;
        if(b->trans>=100) continue;
        shape_mesh=b->mesh;
        if(shape_hit(b->type,lo,ld,b->half,tmax,&t,&n)) tmax=t;
    }
    if(tmax<1e8f && 5000-tmax>g) g=5000-tmax;
    return g;
}
static float hash(int x,int y){
    unsigned h=(unsigned)x*374761393u+(unsigned)y*668265263u; h=(h^(h>>13))*1274126177u;
    return (float)(h&0xffff)/65535.f;
}
static float noise(float x,float y){
    int ix=ifloor(x),iy=ifloor(y); float fx=x-ix,fy=y-iy;
    fx=fx*fx*(3-2*fx); fy=fy*fy*(3-2*fy);
    float a=hash(ix,iy),b=hash(ix+1,iy),c=hash(ix,iy+1),d=hash(ix+1,iy+1);
    return a+(b-a)*fx+(c-a)*fy+(a-b-c+d)*fx*fy;
}
static v3 sky_cloud(void){ return lit.sky==SKY_SUNSET ? V(1,.7f,.55f) : lit.sky==SKY_NIGHT ? V(.14f,.16f,.24f) : V(.86f,.87f,.88f); }
static float atan2_(float y,float x);
/* is a solid object between a point and a lamp? */
static int blocked(v3 o,v3 d,float far_,int skip_a,int skip_b){
    v3 inv=inv3(d);
    int stack[64], top=0;
    if(nnode) stack[top++]=0;
    while(top){
        const Node *q=&bvh[stack[--top]];
        if(!box_hit(q,o,inv,far_)) continue;
        if(!q->count){ stack[top++]=q->first; stack[top++]=q->first+1; continue; }
        for(int k=q->first;k<q->first+q->count;k++){
            int i=bvh_item[k]; const Obj *b=&obj[i];
            if(i==skip_a || i==skip_b || b->trans>=50 || b->mat==GLASS || !near_(o,d,b->pos,b->bound)) continue;
            v3 p=sub(o,b->pos);
            v3 lo=V(dot(p,b->ax[0]),dot(p,b->ax[1]),dot(p,b->ax[2])), ld=V(dot(d,b->ax[0]),dot(d,b->ax[1]),dot(d,b->ax[2]));
            float t; v3 n;
            shape_mesh=b->mesh;
            if(shape_hit(b->type,lo,ld,b->half,far_,&t,&n)) return 1;
        }
    }
    return 0;
}
/* light arriving from the lamps; shadows only with Fast graphics off */
static v3 lamps_at(v3 p,v3 n,int self){
    v3 sum=V(0,0,0);
    for(int k=0;k<nlamp;k++){
        const Lamp *l=&lamps[k];
        if(l->host==self) continue;
        v3 v=sub(l->pos,p); float d2=dot(v,v);
        if(d2>=l->r2) continue;
        float dist=fsqrt(d2); v3 dir=mul(v,1/(dist+1e-6f));
        float nd=dot(n,dir);
        if(nd<=0) continue;
        if(!fast && blocked(add(p,mul(n,.01f)),dir,dist,l->host,self)) continue;
        float fall=1-d2/l->r2;
        sum=add(sum,mul(l->col,nd*l->power*fall*fall/(1+d2*.06f)*1.6f));
    }
    return sum;
}
static v3 lit_by(float amb,float diff){ return add(mul(ambc,amb),mul(sunc,diff)); }
static v3 sky(v3 d){
    v3 c;
    float y=fmax_(d.y,0);
    if(lit.sky==SKY_GREY){
        c=mix(V(.76f,.76f,.76f),V(.23f,.23f,.245f),fsqrt(fmin_(y*2.4f,1)));
        float g=fmax_(d.z*.86f-d.x*.5f,0); g*=g; g*=g; g*=g;          /* bright patch low on the left */
        float low=fmax_(1-fabs_(d.y)*5,0);
        c=add(c,mul(V(.3f,.3f,.29f),g*low*low));
    } else if(lit.sky==SKY_PICTURE && has_pic){            /* a panorama wrapped all around */
        float u=(atan2_(d.x,d.z)*.15915494f+.5f)*PIC_W-.5f;
        float v=atan2_(fsqrt(d.x*d.x+d.z*d.z),d.y)*.31830988f*PIC_H-.5f;
        v=fmin_(fmax_(v,0),PIC_H-1.001f);
        int iu=ifloor(u), iv=ifloor(v); float fu=u-iu, fv=v-iv;
        int a=iu&(PIC_W-1), b=(iu+1)&(PIC_W-1);
        const unsigned char *p=sky_pic[iv][a], *q=sky_pic[iv][b], *r=sky_pic[iv+1][a], *s=sky_pic[iv+1][b];
        float o[3];
        for(int k=0;k<3;k++){ float h=p[k]+(q[k]-p[k])*fu, g=r[k]+(s[k]-r[k])*fu; o[k]=(h+(g-h)*fv)*(1.f/255); }
        c=V(o[0],o[1],o[2]);
    } else {
        c=mix(sky_hor,sky_top,fsqrt(fmin_(y*1.8f,1)));
        if(lit.sky==SKY_BLUE || lit.sky==SKY_SUNSET){
            float s=fmax_(dot(d,SUN),0); s*=s; s*=s; s*=s; s*=s; s*=s; s*=s;
            c=add(c,mul(V(1,.9f,.65f),s*.5f)); s*=s; s*=s; s*=s; c=add(c,mul(V(1,.95f,.8f),s));
        }
    }
    if((lit.stars || lit.sky==SKY_NIGHT) && d.y>.02f){
        float h=hash(ifloor(d.x*150)+ifloor(d.y*150)*131,ifloor(d.z*150));
        if(h>.994f) c=add(c,mul(V(.8f,.82f,.9f),(h-.994f)*160*fmin_(d.y*6,1)));
    }
    if(lit.clouds && d.y>0){
        float k=1/(d.y+.12f), x=d.x*k*1.6f, z=d.z*k*1.6f;
        float n=noise(x+3,z)*.6f+noise(x*2.7f,z*2.7f+5)*.28f+noise(x*6.1f,z*6.1f)*.12f;
        float cover=clamp01((n-.48f)*3.2f)*fmin_(d.y*7,1);
        c=mix(c,mix(sky_cloud(),V(1,1,1),n*.25f),cover*.85f);
    }
    return vm(c,skyk);
}
/* Grass: a small repeating tile of curved blades, walked cell by cell. */
#define TILE 32
#define CELL .42f
#define GH .85f
#define GFAR 17.f
typedef float f4 __attribute__((vector_size(16)));
typedef int i4 __attribute__((vector_size(16)));
/* four blades per cell, tested together with SIMD */
typedef struct { f4 x,z,nx,nz,h,w,lean,shade; } Cell;
static Cell cells[TILE*TILE];
static float hash(int x,int y);
static float noise(float x,float y);
static void init_terrain(void){
    /* skyline of the original render in screen pixels (image centre 932, horizon 527) */
    static const short SKY[][2]={{478,560},{500,551},{545,530},{590,483},{625,455},{645,449},{680,468},{715,444},
        {770,420},{830,422},{875,424},{915,404},{950,418},{1005,438},{1045,412},{1082,394},{1110,408},
        {1140,436},{1175,421},{1230,413},{1300,411},{1365,415},{1440,395},{1520,412},{1620,455},{1720,520}};
    const int N=sizeof SKY/sizeof SKY[0];
    for(int i=0;i<NX;i++){
        float x=i-MX, px=932+(x*.5f)*662.7f/28.f, H=0;     /* ridge 28 units away, game is 2x */
        for(int k=0;k<N-1;k++) if(px>=SKY[k][0] && px<SKY[k+1][0]){
            float f=(px-SKY[k][0])/(SKY[k+1][0]-SKY[k][0]);
            float sy=SKY[k][1]+(SKY[k+1][1]-SKY[k][1])*f;
            H=2.f*fmax_(1.f+28.f*(527-sy)/662.7f,0);
        }
        float crest=70+6*(noise(x*.09f,3)-.5f);
        for(int j=0;j<NZ;j++){
            float z=j+TZ, w=z<crest?24.f:22.f, q=fmax_(1-fabs_(z-crest)/w,0);
            float shape=q*(1.55f-.55f*q*q);
            float rough=1+(noise(x*.22f,z*.22f)-.5f)*.22f*(1-q*q)+(noise(x*.7f,z*.7f)-.5f)*.05f;
            hmap[j][i]=(j<NZ-1 && i>0 && i<NX-1) ? fmax_(H*shape*rough-.2f,0) : 0;
        }
    }
}
/* sun and shadow on the mountains: redone only when the sun moves */
static void bake_light(void){
    for(int j=0;j<NZ;j++) for(int i=0;i<NX;i++){
        float x=i-MX, z=j+TZ, h=hmap[j][i];
        int l=i>0?i-1:i, r=i<NX-1?i+1:i, a=j>0?j-1:j, b=j<NZ-1?j+1:j;
        v3 n=norm(V((hmap[j][l]-hmap[j][r])*.5f,1,(hmap[a][i]-hmap[b][i])*.5f));
        float diff=fmax_(dot(n,SUN),0);
        for(int k=1;k<30 && diff>0;k++){
            float t=k*1.1f;
            if(grid(hmap,x+SUN.x*t,z+SUN.z*t)>h+SUN.y*t+.2f) diff*=.2f;
        }
        lmap[j][i]=.62f*diff;
    }
}
static float ridge_h[NX], ridge_z[NX], peak=HMAX;
/* walk the blocks; only march finely where the ray gets low enough to touch one */
static int mountain(v3 o,v3 d,float tmax,float *tout){
    v3 inv=inv3(d);
    float x1=(-MX-o.x)*inv.x, x2=(MX-o.x)*inv.x, y1=(-.1f-o.y)*inv.y, y2=(peak-o.y)*inv.y;
    float z1=(TZ-o.z)*inv.z, z2=(Z1-o.z)*inv.z;
    float t=fmax_(fmax_(fmin_(x1,x2),fmin_(y1,y2)),fmax_(fmin_(z1,z2),.05f));
    float end=fmin_(fmin_(fmax_(x1,x2),fmax_(y1,y2)),fmin_(fmax_(z1,z2),tmax));
    if(!(t<end)) return 0;
    float px=(o.x+d.x*t+MX)*.25f, pz=(o.z+d.z*t-TZ)*.25f;
    int ix=ifloor(px), iz=ifloor(pz), sx=d.x>0?1:-1, sz=d.z>0?1:-1;
    float dx=fabs_(inv.x)*4, dz=fabs_(inv.z)*4;
    float nx=t+(sx>0?ix+1-px:px-ix)*dx, nz=t+(sz>0?iz+1-pz:pz-iz)*dz;
    float step_=(fast?1.7f:.8f)/fmax_(fsqrt(d.x*d.x+d.z*d.z),.4f);
    for(int n=0;n<60 && t<end;n++){
        float leave=fmin_(fmin_(nx,nz),end);
        if(ix>=0 && iz>=0 && ix<BW && iz<BD){
            float top=bmax[iz][ix];
            if(top>.02f && fmin_(o.y+d.y*t,o.y+d.y*leave)<top){
                float lo=t;
                for(int i=1;i<=8;i++){
                    float m=fmin_(t+step_*i,leave);
                    float x=o.x+d.x*m, z=o.z+d.z*m, h=grid(hmap,x,z);
                    if(h>.02f && o.y+d.y*m<h){
                        float hi=m;
                        for(int k=0;k<5-2*fast;k++){
                            float c=(lo+hi)*.5f;
                            if(o.y+d.y*c<grid(hmap,o.x+d.x*c,o.z+d.z*c)) hi=c; else lo=c;
                        }
                        *tout=hi; return 1;
                    }
                    lo=m;
                    if(m>=leave) break;
                }
            }
        }
        t=leave;
        if(nx<nz){ nx+=dx; ix+=sx; } else { nz+=dz; iz+=sz; }
    }
    return 0;
}
static void init_blocks(void){
    peak=0;
    for(int i=0;i<NX;i++){
        ridge_h[i]=0; ridge_z[i]=70;
        for(int j=0;j<NZ;j++) if(hmap[j][i]>ridge_h[i]){ ridge_h[i]=hmap[j][i]; ridge_z[i]=j+TZ; }
        if(ridge_h[i]+.1f>peak) peak=ridge_h[i]+.1f;
    }
    for(int b=0;b<BD;b++) for(int a=0;a<BW;a++){
        float m=0;
        for(int j=b*4;j<=b*4+4 && j<NZ;j++) for(int i=a*4;i<=a*4+4 && i<NX;i++) if(hmap[j][i]>m) m=hmap[j][i];
        bmax[b][a]=m;
    }
}
static void init_world(void){
    init_store();
    init_terrain(); init_blocks();
    for(int j=0;j<TILE;j++) for(int i=0;i<TILE;i++) for(int k=0;k<4;k++){
        Cell *b=&cells[j*TILE+i];
        int a=i*7+k*131, c=j*11+k*57;
        float ang=hash(a,c)*6.2832f;
        b->x[k]=(.12f+.76f*hash(a+1,c))*CELL; b->z[k]=(.12f+.76f*hash(a,c+1))*CELL;
        b->nx[k]=fcos(ang); b->nz[k]=fsin(ang);
        float tall=hash(a+3,c+5);
        b->h[k]=.25f+(GH-.25f)*tall*tall+(k==0?.12f:0); if(b->h[k]>GH) b->h[k]=GH;
        b->w[k]=.03f+.04f*hash(a+9,c);
        b->lean[k]=(hash(a,c+9)-.5f)*.7f; b->shade[k]=.7f+.6f*hash(a+4,c+4);
    }
}
/* blades standing on a Grass block: the block's own footprint, set by grass_march's caller */
static int gb_on; static v3 gb_x, gb_z, gb_base; static float gb_hx, gb_hz;
static int grass_march(v3 o,v3 d,float t0,float t1,float *tout,v3 *col,v3 *nrm){
    if(t0>=t1) return 0;
    float px=o.x+d.x*t0, pz=o.z+d.z*t0;
    int ix=ifloor(px/CELL), iz=ifloor(pz/CELL);
    int sx=d.x>0?1:-1, sz=d.z>0?1:-1;
    float ax=fabs_(d.x)+1e-6f, az=fabs_(d.z)+1e-6f;
    float nextx=t0+((ix+(sx>0))*CELL-px)*sx/ax, nextz=t0+((iz+(sz>0))*CELL-pz)*sz/az;
    float dx=CELL/ax, dz=CELL/az;
    for(int n=0;n<64;n++){
        float enter=fmin_(nextx,nextz), best=fmin_(t1,enter+1e-3f);
        float cx=ix*CELL, cz=iz*CELL; int found=0;
        if(gb_on || (fabs_(cx)<MX && cz>Z0 && cz<SHORE)){
            const Cell *b=&cells[(iz&(TILE-1))*TILE+(ix&(TILE-1))];
            f4 den=d.x*b->nx+d.z*b->nz;
            f4 qx=b->x+(cx-o.x), qz=b->z+(cz-o.z);
            f4 t=(qx*b->nx+qz*b->nz)/den;
            f4 y=o.y+d.y*t;
            f4 f=y/b->h, f2=f*f;
            f4 side=(d.z*t-qz)*b->nx-(d.x*t-qx)*b->nz-b->lean*f2;
            f4 wid=b->w*(1.f-f2);
            i4 hit=(t>0.f)&(t<best)&(y>=0.f)&(f<=1.f)&(side<wid)&(side>-wid);
            if(gb_on){                                   /* only blades rooted on the block */
                f4 rx=b->x+cx, rz=b->z+cz;
                f4 lx=rx*gb_x.x+rz*gb_x.z, lz=rx*gb_z.x+rz*gb_z.z;
                hit&=(lx<gb_hx)&(lx>-gb_hx)&(lz<gb_hz)&(lz>-gb_hz);
            }
            if(hit[0]|hit[1]|hit[2]|hit[3]){
                int k=-1;
                for(int j=0;j<4;j++) if(hit[j] && t[j]<best){ best=t[j]; k=j; }
                if(k>=0){
                    found=1;
                    float sh=b->shade[k]*(.28f+.9f*f[k])*(side[k]>0?1.14f:.86f);     /* midrib */
                    *col=mul(gb_on?gb_base:V(.34f,.47f,.27f),sh);
                    float flip=den[k]>0?-1.f:1.f;
                    *nrm=norm(V(b->nx[k]*flip*.6f,.8f,b->nz[k]*flip*.6f));
                }
            }
        }
        if(found){ *tout=best; return 1; }
        if(enter>=t1) break;
        if(d.y>0 && o.y+d.y*enter>GH) break;
        if(nextx<nextz){ nextx+=dx; ix+=sx; } else { nextz+=dz; iz+=sz; }
    }
    return 0;
}
static int grass(v3 o,v3 d,float tmax,float *tout,v3 *col,v3 *nrm){
    if(d.y>-1e-3f && o.y>GH) return 0;
    float t0=0;
    if(o.y>GH) t0=(GH-o.y)/d.y;                    /* skip straight to the grass layer */
    float reach=fast?14.f:GFAR;                              /* looking down from high up, draw it farther */
    if(d.y<-.2f && t0<(fast?22:45)) reach=fmax_(reach,t0+(fast?2:4));
    gb_on=0;
    return grass_march(o,d,t0,fmin_(tmax,reach),tout,col,nrm);
}
/* a Grass block with a level top grows blades on it */
static int grass_flat(const Obj *b){ return b->mat==GRASS && b->type==BLOCK && b->ax[1].y>.985f; }
static float grass_rise(const Obj *b){ return grass_flat(b) ? GH : 0.f; }
static int ngrass;
static int grass_on_block(const Obj *b,v3 o,v3 d,float tmax,float *tout,v3 *col,v3 *nrm){
    float top=b->pos.y+b->half.y*b->ax[1].y;
    v3 e=extent(b), inv=inv3(d);
    float x1=(b->pos.x-e.x-o.x)*inv.x, x2=(b->pos.x+e.x-o.x)*inv.x, y1=(top-o.y)*inv.y, y2=(top+GH-o.y)*inv.y;
    float z1=(b->pos.z-e.z-o.z)*inv.z, z2=(b->pos.z+e.z-o.z)*inv.z;
    float tn=fmax_(fmax_(fmin_(x1,x2),fmin_(y1,y2)),fmin_(z1,z2)), tf=fmin_(fmin_(fmax_(x1,x2),fmax_(y1,y2)),fmax_(z1,z2));
    float t0=fmax_(tn,0), t1=fmin_(tf,tmax);
    float reach=fast?14.f:GFAR;
    if(d.y<-.2f && t0<(fast?22:45)) reach=fmax_(reach,t0+(fast?2:4));
    t1=fmin_(t1,reach);
    if(t0>=t1) return 0;
    v3 rel=V(o.x-b->pos.x,o.y-top,o.z-b->pos.z);        /* the blades move with the block */
    gb_on=1; gb_x=b->ax[0]; gb_z=b->ax[2]; gb_hx=b->half.x; gb_hz=b->half.z;
    gb_base= b->color ? mul(obj_rgb(b),.6f) : V(.34f,.47f,.27f);
    int r=grass_march(rel,d,t0,t1,tout,col,nrm);
    gb_on=0; return r;
}
/* the nearest blade on any Grass block along the ray, nearer than tmax */
static int grass_blocks(v3 o,v3 d,float tmax,float *tout,v3 *col,v3 *nrm){
    if(!nnode) return 0;
    v3 inv=inv3(d); int stack[64], top=0, any=0; stack[top++]=0;
    while(top){
        const Node *q=&bvh[stack[--top]];
        if(!box_hit(q,o,inv,tmax)) continue;
        if(!q->count){ stack[top++]=q->first; stack[top++]=q->first+1; continue; }
        for(int k=q->first;k<q->first+q->count;k++){
            const Obj *b=&obj[bvh_item[k]];
            if(!grass_flat(b)) continue;
            float t; v3 c,n;
            if(grass_on_block(b,o,d,tmax,&t,&c,&n)){ tmax=t; *tout=t; *col=c; *nrm=n; any=1; }
        }
    }
    return any;
}
/* the two POV-Ray fogs, at twice the scale: even haze plus low white ground fog */
static v3 fog(v3 c,float t,v3 p){
    float far_=fmax_(t-10,0);
    float k=1.f/(1.f+fmax_(p.y-.2f,0)/4.f);
    float turb=fast ? (p.z>TZ ? noise(p.x*.13f+4,p.z*.13f+p.y*.45f) : .5f)
                    : noise(p.x*.13f+4,p.z*.13f+p.y*.45f)*.7f+noise(p.x*.41f,p.y*.9f+p.z*.2f)*.3f;
    float a=far_/(far_+55.f)*fogk;                               /* even haze */
    float b=far_/(far_+40.f)*k*k*(.15f+2.2f*turb*turb)*fogk;       /* ground fog */
    c=mix(c,fog_a,fmin_(a*1.3f,.75f));
    return mix(c,fog_b,fmin_(b,.85f));
}
static v3 hill(v3 o,v3 d,float t){
    v3 p=add(o,mul(d,t));
    float m=noise(p.x*.5f,p.z*.5f+p.y*.7f)-.5f;
    float bump= (fast || t>25) ? hash(ifloor(p.x*6)+ifloor(p.y*6)*57,ifloor(p.z*6))-.5f : noise(p.x*4+p.y*3,p.z*4+p.y*2)-.5f;
    v3 col=V(.60f,.50f,.39f);                                /* from rgb <0.82,0.6,0.4> */
    return fog(mul(vm(col,add(mul(ambc,.5f),mul(sunc,grid(lmap,p.x,p.z)))),1+bump*.2f+m*.16f),t,p);
}
/* water surface height: smooth swells with smaller ripples on top */
static float wave(float x,float z){
    float w=noise(x*.55f,z*.9f);
    return w*.6f + noise(x*1.5f+w*1.3f,z*2.1f+9)*.28f + (fast?.045f:noise(x*3.9f+5,z*4.6f+w*2)*.09f);
}
/* quick reflection test: is the ray under the ridge when it reaches it? */
static int skyline(v3 o,v3 d,float tmax,float *tout){
    if(d.z<.05f) return 0;
    float gx=o.x+d.x*(72-o.z)/d.z+MX;
    int i=ifloor(gx);
    if(!(i>=0 && i<NX-1)) return 0;
    float f=gx-i, h=ridge_h[i]+(ridge_h[i+1]-ridge_h[i])*f;
    float t=(ridge_z[i]-4-o.z)/d.z;
    if(!(t>0 && t<tmax) || o.y+d.y*t>h) return 0;
    *tout=t; return 1;
}
/* value noise slope (d/dx, d/dz) computed together, from one set of corners */
static void slope(float x,float y,float *dx,float *dy){
    int ix=ifloor(x),iy=ifloor(y); float fx=x-ix,fy=y-iy;
    float ux=fx*fx*(3-2*fx), uy=fy*fy*(3-2*fy);
    float a=hash(ix,iy),b=hash(ix+1,iy),c=hash(ix,iy+1),d=hash(ix+1,iy+1), k=a-b-c+d;
    *dx=6*fx*(1-fx)*(b-a+k*uy); *dy=6*fy*(1-fy)*(c-a+k*ux);
}
static v3 water(v3 o,v3 d,float t){
    v3 p=add(o,mul(d,t));
    float flat=1/(1+t*.07f), gx, gz;                          /* calmer far away, avoids sparkle noise */
    if(fast){
        float ax,az,bx,bz;
        slope(p.x*.55f,p.z*.9f,&ax,&az); slope(p.x*1.7f+az*.6f,p.z*2.3f+ax*.5f+9,&bx,&bz);
        gx=ax*.28f+bx*.3f; gz=az*.46f+bz*.4f;
    } else {
        float e=.06f, h0=wave(p.x,p.z);
        gx=(wave(p.x+e,p.z)-h0)/e; gz=(wave(p.x,p.z+e)-h0)/e;
    }
    v3 n=norm(V(-gx*.2f*flat,1,-gz*.2f*flat));
    v3 r=sub(d,mul(n,2*dot(d,n))); if(r.y<.005f) r.y=.005f;
    v3 from=V(p.x,.01f,p.z), seen;
    Hit h; scene(from,r,&h); float mt;
    if((world&P_HILLS) && (fast ? skyline(from,r,h.t,&mt) : mountain(from,r,h.t,&mt))) seen=hill(from,r,mt);
    else if(h.t<1e9f) seen=vm(h.col,lit_by(.36f,.7f*fmax_(dot(h.n,SUN),0)));
    else seen=sky(r);
    float k=1-fmin_(fmax_(-dot(d,n),0),1), k2=k*k;
    float fres=.12f+.82f*k2*k;                               /* mirror-like at low angles, clear when looking down */
    v3 deep=vm(V(.035f,.105f,.125f),ambc);
    v3 c=mix(deep,mul(seen,V(.86f,.95f,1.f).x),fres);
    c=V(c.x*.93f,c.y,fmin_(c.z*1.06f,1));                    /* slight blue-green cast */
    float g=fmax_(dot(r,LIGHT2),0); g*=g; g*=g; g*=g; g*=g; g*=g; g*=g;
    float s=fmax_(dot(r,SUN),0); s*=s; s*=s; s*=s; s*=s; s*=s; s*=s; s*=s;
    c=add(c,vm(V(.45f,.45f,.44f),mul(sunc,g+s)));
    return fog(c,t*.7f,V(p.x,2,p.z));
}
static v3 trace_(v3 o,v3 d,int depth);
static v3 env(v3 d){                      /* what a ray sees when it hits nothing */
    if((world&P_LAKE) || d.y>=0) return sky(d);      /* otherwise it is void below */
    return mix(sky(V(d.x,0,d.z)),vm(V(.035f,.035f,.045f),skyk),fsqrt(fmin_(-d.y*2.2f,1)));
}
static v3 shine(v3 d,v3 n){ v3 r=sub(d,mul(n,2*dot(d,n))); float k=fmax_(dot(r,SUN),0); k*=k; k*=k; k*=k; k*=k; k*=k; return mul(sunc,k); }

/* shading for placed objects: material, colour, transparency */
static v3 hit_col;                                    /* colour the scene found at the last hit (a mesh's triangle colour) */
static v3 object_shade(v3 d,v3 p,v3 n,int i,int depth){
    const Obj *b=&obj[i]; v3 col= b->type==T_MESH && !b->color ? hit_col : obj_rgb(b), c;
    if(b->trans>=100){                                  /* a hitbox, shown only in Studio: a faint green glass */
        if(depth>=3) return V(.1f,.9f,.35f);
        return mix(trace_(add(p,mul(d,.01f)),d,depth+1),V(.1f,.9f,.35f),.2f);
    }
    v3 r=sub(d,mul(n,2*dot(d,n))), out=add(p,mul(n,.01f));
    if(b->type==T_DECAL){                              /* a flat picture, lit like paper */
        v3 q=sub(p,b->pos), lq=V(dot(q,b->ax[0]),dot(q,b->ax[1]),dot(q,b->ax[2])), ln=V(dot(n,b->ax[0]),dot(n,b->ax[1]),dot(n,b->ax[2]));
        float u,vv; v3 pic=col;
        if(decal_uv(b,lq,ln,&u,&vv)) decal_at(b->icon,u,vv,&pic);
        float df=fmax_(dot(n,SUN),0); if(df>0 && shadowed(out)) df=0;
        v3 lg=lit_by(.36f+.1f*n.y,df*.72f); if(nlamp) lg=add(lg,lamps_at(p,n,i));
        return vm(pic,lg);
    }
    v3 rel=sub(p,b->pos), lp=V(dot(rel,b->ax[0]),dot(rel,b->ax[1]),dot(rel,b->ax[2]));  /* texture sticks to the object */
    if(b->face>0 && b->face<=NFACE && b->type==BALL){      /* a face on the front (+x) of a ball */
        float l=fsqrt(dot(lp,lp));
        if(l>1e-4f && lp.x>.2f*l){ v3 fc; float a=pix_at(face_px[b->face-1],.5f+lp.z/l*.625f,.5f-lp.y/l*.625f,&fc); col=mix(col,fc,a); }
    }
    float diff=fmax_(dot(n,SUN),0);
    if(diff>0 && b->mat!=NEON && b->mat!=MIRROR && shadowed(out)) diff=0;
    v3 light=lit_by(.36f+.1f*n.y,diff*.72f);
    if(nlamp) light=add(light,lamps_at(p,n,i));
    if(b->mat==STONE){
        float g=hash(ifloor(lp.x*28)+ifloor(lp.y*28)*57,ifloor(lp.z*28));
        c=mul(vm(col,light),.72f+.56f*g);
    } else if(b->mat==WOOD){
        v3 tint= b->color ? col : V(.55f,.33f,.15f);
        float ring=fsqrt(lp.x*lp.x+lp.z*lp.z)*9+noise(lp.x*3,lp.y*1.5f)*2.5f;
        ring-=ifloor(ring);
        c=mul(vm(tint,light),.7f+.5f*ring);
    } else if(b->mat==GRASS){                          /* earth under the blades, green when far away */
        float m=noise(lp.x*2.3f,lp.z*2.3f);
        v3 top=mul(V(.8f,.76f,.69f),.7f+.5f*m);
        float far_=fmin_(fmax_(fsqrt(dot(sub(p,cam_o),sub(p,cam_o)))-10,0)/9,1);
        top=mix(top,V(.27f,.33f,.23f),far_);
        v3 side=mul(V(.32f,.2f,.1f),.8f+.4f*hash(ifloor(lp.x*20)+ifloor(lp.y*20)*57,ifloor(lp.z*20)));
        float up=fmin_(fmax_(n.y*4-2,0),1);              /* level surfaces are the grassy ones */
        c=mix(side,top,up);
        if(b->color) c=vm(c,mix(V(1,1,1),mul(col,1.6f),.6f));
        c=vm(c,light);
    } else if(b->mat==NEON){
        c=add(mul(col,1.15f),V(.08f,.08f,.08f));
    } else if(b->mat==PLASTIC){
        c=vm(col,light);
        if(diff>0) c=add(c,mul(shine(d,n),.6f));
    } else {
        v3 seen= depth<2-fast ? trace_(out,r,depth+1) : env(r);
        if(b->mat==MIRROR || b->mat==METAL){
            v3 tint= b->color ? col : V(1,1,1);
            c=V(seen.x*tint.x,seen.y*tint.y,seen.z*tint.z);
            c= b->mat==MIRROR ? add(mul(c,.82f),vm(V(.04f,.04f,.045f),ambc)) : add(mul(c,.5f),mul(vm(col,light),.45f));
            c=add(c,shine(d,n));
        } else {                                       /* glass: see through, reflect at the edges */
            v3 behind= depth<2-fast ? trace_(add(p,mul(d,.01f)),d,depth+1) : env(d);
            v3 tint=mix(V(1,1,1),col,b->color?.55f:.1f);
            float k=1-fmin_(fabs_(dot(d,n)),1), k2=k*k, fres=.08f+.7f*k2*k;
            c=mix(V(behind.x*tint.x,behind.y*tint.y,behind.z*tint.z),seen,fres);
            c=add(c,shine(d,n));
        }
    }
    if(b->trans>0 && depth<2-fast) c=mix(c,trace_(add(p,mul(d,.01f)),d,depth+1),b->trans*.01f);
    if(lamp_of[i]>=0) c=mix(c,add(mul(lamps[lamp_of[i]].col,1.1f),V(.12f,.12f,.12f)),.7f);   /* a part holding a light glows */
    if(glow_[i] && depth==0) c=mix(c,V(.15f,.5f,1.f),.22f);
    return c;
}
static v3 trace_(v3 o,v3 d,int depth){
    Hit h; scene(o,d,&h);
    float gt; v3 gc,gn;
    if((world&P_GROUND) && grass(o,d,h.t,&gt,&gc,&gn)){ h.id=-1; h.t=gt; h.col=gc; h.n=gn; h.spec=0; h.mat=2; }
    if(ngrass && grass_blocks(o,d,h.t,&gt,&gc,&gn)){ h.id=-1; h.t=gt; h.col=gc; h.n=gn; h.spec=0; h.mat=2; }
    float mt;
    if((world&P_HILLS) && mountain(o,d,h.t,&mt)) return hill(o,d,mt);
    if(h.t>=1e9f) return env(d);
    v3 p=add(o,mul(d,h.t)), n=h.n, col=h.col;
    if(h.id>=0){ hit_col=h.col; v3 c=object_shade(d,p,n,h.id,depth); return world && h.t>14 ? fog(c,h.t,p) : c; }
    if(h.mat==1 && p.z>SHORE) return water(o,d,h.t);
    if(h.mat==1){
        float m=noise(p.x*2.3f,p.z*2.3f);
        col=mul(V(.8f,.76f,.69f),.7f+.5f*m);
        float from=10.f;
        if(h.t>from) col=mix(col,V(.27f,.33f,.23f),fmin_((h.t-from)/9,1));
        if(h.t>GFAR) col=mul(col,.8f+.4f*noise(p.x*5,p.z*1.3f));
    }
    float diff=fmax_(dot(n,SUN),0);
    int sh = diff>0 && !(fast && h.mat==2) && shadowed(add(p,mul(n,.004f)));
    if(sh) diff=0;
    v3 light=lit_by(.36f+.1f*n.y,diff*.72f);
    if(nlamp) light=add(light,lamps_at(p,n,-1));
    v3 c=vm(col,light);
    if(!sh && h.spec>0){
        v3 r=sub(d,mul(n,2*dot(d,n)));
        float k=fmax_(dot(r,SUN),0); k*=k; k*=k; k*=k; k*=k; k*=k; c=add(c,mul(vm(V(1,.97f,.93f),sunc),k*h.spec));
    }
    return h.t>14 ? fog(c,h.t,p) : c;
}
static v3 trace(v3 o,v3 d){ return trace_(o,d,0); }
static void reset_view(void){ G.pos=V(-.7f,3.2f,-9); G.yaw=.08f; G.pitch=.09f; G.time=12; }
static v3 look_dir(void){
    float cp=fcos(G.pitch);
    return V(fsin(G.yaw)*cp,-fsin(G.pitch),fcos(G.yaw)*cp);
}
/* free camera: forward follows where you look; up is straight up */
static void fly(float f,float r,float up,float dist){
    v3 move=add(mul(look_dir(),f),add(mul(V(fcos(G.yaw),0,-fsin(G.yaw)),r),V(0,up,0)));
    v3 p=add(G.pos,mul(move,dist));
    p.x=fmin_(fmax_(p.x,-5000),5000); p.z=fmin_(fmax_(p.z,-5000),5000); p.y=fmin_(fmax_(p.y,-5000),5000);
    if(world && fabs_(p.x)<MX && p.z>Z0 && p.z<Z1){                 /* stay above ground and water */
        float g=ground_at(p.x,p.z), low=fmax_(g,0)+.4f;
        if(g>-100 && p.y<low) p.y=low;
    }
    G.pos=p;
}
static int playing_view(void);
static void setup_frame(void){
    float sp=fsin(G.pitch), cp=fcos(G.pitch);
    cam_o=G.pos; cam_f=look_dir();
    cam_r=V(fcos(G.yaw),0,-fsin(G.yaw));
    cam_u=V(fsin(G.yaw)*sp,cp,fcos(G.yaw)*sp);
    ngrass=0;
    for(int i=0;i<nobj;i++){ glow_[i]=(unsigned char)(!playing_view() && glow_chain(i)); ngrass+=grass_flat(&obj[i]); }
    build_bvh();
}
static float atan2_(float y,float x){
    float ax=fabs_(x), ay=fabs_(y), q=fmin_(ax,ay)/(fmax_(ax,ay)+1e-9f), s=q*q;
    float a=((-.0464964749f*s+.15931422f)*s-.327622764f)*s*q+q;
    if(ay>ax) a=1.5707963f-a;
    if(x<0) a=3.1415927f-a;
    return y<0?-a:a;
}
/* screen position in a 960x540 picture */
static int project(v3 p,float *x,float *y){
    v3 q=sub(p,cam_o); float z=dot(q,cam_f);
    if(z<.3f) return 0;
    *x=480+dot(q,cam_r)/z*(960/1.15f); *y=270-dot(q,cam_u)/z*(960/1.15f); return 1;
}
#include "gui.h"
#include "assets.h"
#include "edit.h"
#include "store.h"
static const unsigned char BAYER[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
static inline unsigned pack(v3 c,int x,int y){
    float grey=c.x*.3f+c.y*.55f+c.z*.15f;
    c=mix(c,V(grey,grey,grey),.22f);
    float v[3]={c.x,c.y,c.z}; int out[3];
    float th=(BAYER[(y&3)*4+(x&3)]+.5f)/16.f;
    for(int i=0;i<3;i++){
        float f=fmin_(fmax_(v[i],0),1);
        out[i]= dither ? (int)(f*28+th)*255/28 : (int)(f*255);
    }
    return (unsigned)(out[0]<<16|out[1]<<8|out[2]);
}
/* render rows y0,y0+skip,... ; aa=1 or 2 (2x2 supersampling) */
static void render_rows(unsigned *fb,int stride,int w,int h,int y0,int skip,int aa,int y1){
    float sc=1.15f/w, sub_=1.f/aa;
    for(int y=y0;y<y1;y+=skip) for(int x=0;x<w;x++){
        v3 sum=V(0,0,0);
        for(int j=0;j<aa;j++) for(int i=0;i<aa;i++){
            float u=(x+(i+.5f)*sub_-w*.5f)*sc, v=(h*.5f-y-(j+.5f)*sub_)*sc;
            v3 c=trace(cam_o,norm(add(cam_f,add(mul(cam_r,u),mul(cam_u,v)))));
            sum=add(sum,V(fmin_(c.x,1),fmin_(c.y,1),fmin_(c.z,1)));
        }
        fb[y*stride+x]=pack(mul(sum,sub_*sub_),x,y);
    }
}


#include "hq.h"
