/* ---- the terrain generator ----
   Builds a hilly landscape out of ordinary blocks inside one Model called "Terrain": one column per
   tile, taller where the random landscape is high, coloured sand, grass, rock and snow by height.
   The size scale (1..10) sets how many tiles; the same seed always gives the same landscape. */
#define TG_TILE 4                                   /* units across one tile */
static int tg_tiles(int scale){ return 8+scale*4; }                  /* 12 .. 48 tiles on a side */
static unsigned tg_hash(int x,int y,unsigned seed){
    unsigned h=(unsigned)x*374761393u+(unsigned)y*668265263u+seed*2246822519u+1013904223u;
    h=(h^(h>>13))*1274126177u; h^=h>>16; return h;
}
static float tg_lattice(int x,int y,unsigned seed){ return (float)(tg_hash(x,y,seed)&0xFFFF)/65535.f; }
static float tg_noise(float x,float y,unsigned seed){
    int ix=ifloor(x), iy=ifloor(y); float fx=x-(float)ix, fy=y-(float)iy;
    fx=fx*fx*(3-2*fx); fy=fy*fy*(3-2*fy);
    float a=tg_lattice(ix,iy,seed), b=tg_lattice(ix+1,iy,seed), c=tg_lattice(ix,iy+1,seed), d=tg_lattice(ix+1,iy+1,seed);
    return (a+(b-a)*fx)*(1-fy)+(c+(d-c)*fx)*fy;
}
/* 0..1 height of tile (i,j) */
static float tg_height(int i,int j,unsigned seed){
    float x=(float)i, y=(float)j;
    float v=tg_noise(x/14,y/14,seed)*.62f+tg_noise(x/6.5f,y/6.5f,seed+7)*.28f+tg_noise(x/3,y/3,seed+13)*.10f;
    v=(v-.22f)/.58f; if(v<0) v=0; if(v>1) v=1;
    return v*v*(3-2*v);                                           /* flatter lowlands, clearer peaks */
}
static void tg_name(Obj *b,const char *s){ for(int i=0;i<NAME_LEN;i++) b->name[i]= i<NAME_LEN-1 && s[i] ? s[i] : 0; if(s[0]==0) return; for(int i=0;s[i] && i<NAME_LEN-1;i++) b->name[i]=s[i]; }
static int tg_named(int i,const char *s){ for(int k=0;k<NAME_LEN;k++){ if(obj[i].name[k]!=s[k]) return 0; if(!s[k]) return 1; } return 1; }
/* returns the number of blocks made, 0 if there was no room */
static int terrain_generate(int scale,int height,unsigned seed,int replace_base){
    if(scale<1) scale=1; if(scale>10) scale=10; if(height<1) height=1; if(height>10) height=10;
    int n=tg_tiles(scale);
    /* take away an earlier terrain, and the flat baseplate if asked */
    unsigned char *gone=mark_a; int any=0;
    for(int i=0;i<nobj;i++) gone[i]=0;
    for(int i=0;i<nobj;i++){
        if(obj[i].type==T_MODEL && tg_named(i,"Terrain")){ for(int k=0;k<nobj;k++) if(k==i || under(k,i)) gone[k]=1; }
        if(replace_base && obj[i].type==BLOCK && tg_named(i,"Baseplate")) gone[i]=1;
    }
    for(int i=0;i<nobj;i++) any|=gone[i];
    if(any) remove_marked(gone);
    if(!reserve(nobj+n*n+2)) return 0;
    add_object(T_MODEL,V(0,0,0),V(.5f,.5f,.5f));
    int m=nobj-1; tg_name(&obj[m],"Terrain");
    float maxh=(float)height*3.f;
    float half=(float)n*TG_TILE*.5f;
    int made=0;
    for(int j=0;j<n;j++) for(int i=0;i<n;i++){
        float v=tg_height(i,j,seed);
        int top=1+(int)(v*maxh);                                  /* whole units, at least 1 */
        float cx=((float)i+.5f)*TG_TILE-half, cz=((float)j+.5f)*TG_TILE-half;
        add_object(BLOCK,V(cx,((float)top-1)*.5f,cz),V(TG_TILE*.5f,((float)top+1)*.5f,TG_TILE*.5f));
        Obj *b=&obj[nobj-1];
        b->anchored=1; b->parent=m;
        if(v<.16f){ b->mat=STONE; b->color=24; }                  /* sand */
        else if(v<.62f){ b->mat=GRASS; b->color=0; }
        else if(v<.86f){ b->mat=STONE; b->color=11; }             /* rock */
        else { b->mat=STONE; b->color=1; }                        /* snow */
        made++;
    }
    refresh_objects(); select_only(m);
    return made;
}
