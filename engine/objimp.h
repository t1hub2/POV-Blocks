static void *obj_mem(unsigned long long n);
/* Studio only: bring a Wavefront .obj (with its .mtl colours) in as a Mesh object, and make hitboxes for meshes. */
#define OBJ_VERTS 1500000
#define OBJ_TRIS  3000000
static const char *obj_err;
static v3 *ov;  static unsigned char (*ovc)[3]; static unsigned char *ovhas;
static int (*ot)[3]; static unsigned char (*otc)[3];
static int onv, ont;
static float (*ovt)[2]; static int ovt_cap, onvt; static short (*otuv)[3][2]; static int otuv_cap, obj_uv_on;    /* texture coordinates (only when the model has them) */
static int obj_tex_id;                                                                                    /* decal picture to wrap the next import in (0 = none) */
static int obj_uv_prepare(int len){
    int vc=len/6+8, tc=len/6+8; if(vc>OBJ_VERTS) vc=OBJ_VERTS; if(tc>OBJ_TRIS) tc=OBJ_TRIS;
    if(vc>ovt_cap){ void *p=obj_mem((unsigned long long)vc*sizeof *ovt); if(!p) return 0; ovt=p; ovt_cap=vc; }
    if(tc>otuv_cap){ void *p=obj_mem((unsigned long long)tc*sizeof *otuv); if(!p) return 0; otuv=p; otuv_cap=tc; }
    return 1;
}
static short uv_q(float f){ int q=(int)(f*4096+(f<0?-.5f:.5f)); return (short)(q>32000?32000:q<-32000?-32000:q); }
static void *obj_mem(unsigned long long n){ void *p=set_aside(n); if(p && !take(p,n)) return 0; return p; }
static int obj_prepare(void){
    if(ov) return 1;
    ov=obj_mem((unsigned long long)OBJ_VERTS*sizeof *ov); ovc=obj_mem((unsigned long long)OBJ_VERTS*3); ovhas=obj_mem(OBJ_VERTS);
    ot=obj_mem((unsigned long long)OBJ_TRIS*sizeof *ot); otc=obj_mem((unsigned long long)OBJ_TRIS*3);
    return ov && ovc && ovhas && ot && otc;
}
/* ---- text reading ---- */
static const char *skip_sp(const char *s,const char *e){ while(s<e && (*s==' '||*s=='\t')) s++; return s; }
static const char *num_(const char *s,const char *e,float *out){        /* a decimal number; returns where it stopped, or 0 */
    s=skip_sp(s,e); int neg=0; if(s<e && (*s=='-'||*s=='+')){ neg=*s=='-'; s++; }
    if(s>=e || !((*s>='0'&&*s<='9')||*s=='.')) return 0;
    double v=0; while(s<e && *s>='0'&&*s<='9'){ v=v*10+(*s-'0'); s++; }
    if(s<e && *s=='.'){ s++; double f=.1; while(s<e && *s>='0'&&*s<='9'){ v+=(*s-'0')*f; f*=.1; s++; } }
    if(s<e && (*s=='e'||*s=='E')){ s++; int en=0, eg=0; if(s<e&&(*s=='-'||*s=='+')){ eg=*s=='-'; s++; } while(s<e && *s>='0'&&*s<='9'){ en=en*10+(*s-'0'); if(en>60) en=60; s++; } while(en--) v= eg? v*.1 : v*10; }
    *out=(float)(neg?-v:v); return s;
}
static const char *int_(const char *s,const char *e,int *out){ s=skip_sp(s,e); int neg=0; if(s<e&&*s=='-'){neg=1;s++;} if(s>=e||*s<'0'||*s>'9') return 0; long long v=0; while(s<e&&*s>='0'&&*s<='9'){ v=v*10+(*s-'0'); if(v>1000000000) v=1000000000; s++; } *out=(int)(neg?-v:v); return s; }
static const char *next_line(const char *s,const char *e){ while(s<e && *s!='\n') s++; return s<e?s+1:e; }
/* materials: up to 64 names with their Kd colour */
#define MTL_MAX 64
static char mtl_name[MTL_MAX][32]; static unsigned char mtl_rgb[MTL_MAX][3]; static int n_mtl;
static int word_eq(const char *a,int n,const char *b){ int i=0; for(;i<n;i++) if(b[i]!=a[i]) return 0; return b[i]==0; }
static void mtl_parse(const char *s,int len){
    const char *e=s+len; int cur=-1;
    while(s<e){
        const char *ls=skip_sp(s,e);
        if(e-ls>7 && word_eq(ls,6,"newmtl") && (ls[6]==' '||ls[6]=='\t')){
            const char *w=skip_sp(ls+6,e); int n=0; while(w+n<e && w[n]!='\n' && w[n]!='\r' && n<31) n++;
            while(n>0 && (w[n-1]==' '||w[n-1]=='\t')) n--;
            if(n_mtl<MTL_MAX){ cur=n_mtl++; for(int i=0;i<32;i++) mtl_name[cur][i]= i<n ? w[i] : 0; mtl_rgb[cur][0]=mtl_rgb[cur][1]=mtl_rgb[cur][2]=200; } else cur=-1;
        } else if(cur>=0 && e-ls>3 && ls[0]=='K' && ls[1]=='d' && (ls[2]==' '||ls[2]=='\t')){
            float c[3]; const char *q=ls+2; int ok=1;
            for(int k=0;k<3 && ok;k++){ q=num_(q,e,&c[k]); if(!q) ok=0; }
            if(ok) for(int k=0;k<3;k++){ int v=(int)(c[k]*255+.5f); mtl_rgb[cur][k]=(unsigned char)(v<0?0:v>255?255:v); }
        }
        s=next_line(s,e);
    }
}
static int mtl_find(const char *w,int n){ for(int i=0;i<n_mtl;i++) if(word_eq(w,n,mtl_name[i])) return i; return -1; }
/* the picture file named by the first map_Kd line of a .mtl (without its folder), or 0 */
static int mtl_map(const char *s,int len,char *out,int cap){
    const char *e=s+len;
    while(s<e){
        const char *ls=skip_sp(s,e);
        if(e-ls>7 && word_eq(ls,6,"map_Kd") && (ls[6]==' '||ls[6]=='\t')){
            const char *w=skip_sp(ls+6,e), *le=w; while(le<e && *le!='\n' && *le!='\r') le++;
            while(le>w && (le[-1]==' '||le[-1]=='\t')) le--;
            const char *st=le; while(st>w && st[-1]!=' ' && st[-1]!='\t' && st[-1]!='/' && st[-1]!='\\') st--;     /* the last word, without its folder */
            int n=0; while(st+n<le && n<cap-1){ out[n]=st[n]; n++; }
            out[n]=0; return n>0;
        }
        s=next_line(s,e);
    }
    return 0;
}
/* the name after "mtllib" (first file only), or 0 */
static int obj_mtllib(const char *s,int len,char *out,int cap){
    const char *e=s+len;
    while(s<e){
        const char *ls=skip_sp(s,e);
        if(e-ls>7 && word_eq(ls,6,"mtllib") && (ls[6]==' '||ls[6]=='\t')){
            const char *w=skip_sp(ls+6,e); int n=0; while(w+n<e && w[n]!='\n' && w[n]!='\r' && n<cap-1){ out[n]=w[n]; n++; }
            while(n>0 && (out[n-1]==' '||out[n-1]=='\t')) n--;
            out[n]=0; return n>0;
        }
        s=next_line(s,e);
    }
    return 0;
}
/* ---- reading the .obj: vertices (with optional colours), faces cut into triangles, material colours ---- */
static int obj_read(const char *s,int len){
    const char *e=s+len; onv=ont=0; onvt=0; obj_uv_on=0; int cur=-1;
    while(s<e){
        const char *ls=skip_sp(s,e);
        if(ls<e && ls[0]=='v' && e-ls>2 && (ls[1]==' '||ls[1]=='\t')){
            if(onv>=OBJ_VERTS){ obj_err="This model has more than 1.5 million points."; return 0; }
            float c[6]; const char *q=ls+1; int got=0;
            for(int k=0;k<6;k++){ const char *r=num_(q,e,&c[k]); if(!r) break; q=r; got++; }
            if(got<3){ obj_err="A vertex line in the .obj could not be read."; return 0; }
            ov[onv]=V(c[0],c[1],c[2]); ovhas[onv]=got>=6;
            if(got>=6) for(int k=0;k<3;k++){ int v=(int)(c[3+k]*255+.5f); ovc[onv][k]=(unsigned char)(v<0?0:v>255?255:v); }
            onv++;
        } else if(ls<e && ls[0]=='v' && e-ls>3 && ls[1]=='t' && (ls[2]==' '||ls[2]=='\t')){
            if(!obj_uv_on){ if(!obj_uv_prepare(len)){ obj_err="Out of memory."; return 0; } obj_uv_on=1; for(int i=0;i<ont;i++) for(int k=0;k<6;k++) otuv[i][k>>1][k&1]=0; }
            float c[2]; const char *q=num_(ls+2,e,&c[0]); if(q) q=num_(q,e,&c[1]);
            if(q && onvt<ovt_cap){ ovt[onvt][0]=c[0]; ovt[onvt][1]=c[1]; onvt++; }
        } else if(ls<e && ls[0]=='f' && e-ls>2 && (ls[1]==' '||ls[1]=='\t')){
            int idx[64], idt[64], n=0; const char *q=ls+1;
            for(;n<64;){
                int v; const char *r=int_(q,e,&v); if(!r) break;
                q=r; int vt=0, hv_=0;
                if(q<e && *q=='/'){ q++; if(q<e && *q!='/'){ const char *r2=int_(q,e,&vt); if(r2){ q=r2; hv_=1; } } }
                while(q<e && *q!=' ' && *q!='\t' && *q!='\n' && *q!='\r') q++;       /* skip /vn */
                idt[n]= hv_ ? (vt<0 ? onvt+vt : vt-1) : -1; if(idt[n]<0 || idt[n]>=onvt) idt[n]=-1;
                if(v<0) v=onv+v; else v=v-1;
                if(v<0 || v>=onv){ obj_err="A face in the .obj points at a vertex that does not exist."; return 0; }
                idx[n++]=v;
            }
            for(int k=1;k+1<n;k++){
                if(ont>=OBJ_TRIS){ obj_err="This model has more than 3 million triangles."; return 0; }
                ot[ont][0]=idx[0]; ot[ont][1]=idx[k]; ot[ont][2]=idx[k+1];
                if(obj_uv_on){
                    if(ont>=otuv_cap){ obj_err="This model has too many faces."; return 0; }
                    int a=idt[0], b=idt[k], c=idt[k+1], ok= a>=0 && b>=0 && c>=0, ids[3]={a,b,c};
                    for(int q2=0;q2<3;q2++){ otuv[ont][q2][0]= ok ? uv_q(ovt[ids[q2]][0]) : 0; otuv[ont][q2][1]= ok ? uv_q(ovt[ids[q2]][1]) : 0; }
                }
                int hv=ovhas[idx[0]]&&ovhas[idx[k]]&&ovhas[idx[k+1]];
                for(int c=0;c<3;c++){
                    if(hv) otc[ont][c]=(unsigned char)(((int)ovc[idx[0]][c]+ovc[idx[k]][c]+ovc[idx[k+1]][c])/3);
                    else otc[ont][c]= cur>=0 ? mtl_rgb[cur][c] : 205;
                }
                ont++;
            }
        } else if(e-ls>7 && word_eq(ls,6,"usemtl") && (ls[6]==' '||ls[6]=='\t')){
            const char *w=skip_sp(ls+6,e); int n=0; while(w+n<e && w[n]!='\n' && w[n]!='\r') n++;
            while(n>0 && (w[n-1]==' '||w[n-1]=='\t')) n--;
            cur=mtl_find(w,n);
        }
        s=next_line(s,e);
    }
    if(!ont){ obj_err="No triangles or faces were found in this .obj."; return 0; }
    return 1;
}
/* too many triangles for one mesh: merge points that fall in the same cell of a coarse 3D grid */
static int obj_reduce(int limit){
    v3 lo=V(1e30f,1e30f,1e30f), hi=V(-1e30f,-1e30f,-1e30f);
    for(int i=0;i<ont;i++) for(int k=0;k<3;k++){ v3 p=ov[ot[i][k]]; lo=V(fmin_(lo.x,p.x),fmin_(lo.y,p.y),fmin_(lo.z,p.z)); hi=V(fmax_(hi.x,p.x),fmax_(hi.y,p.y),fmax_(hi.z,p.z)); }
    float span=fmax_(fmax_(hi.x-lo.x,hi.y-lo.y),fmax_(hi.z-lo.z,1e-6f));
    int *map=(int*)tmp_a; (void)map;
    static int *remap; static unsigned long long *keys; static int *slot; static v3 *sum; static int *cnt; static int tsize;
    if(!remap){ tsize=1<<22; remap=obj_mem((unsigned long long)OBJ_VERTS*sizeof(int)); keys=obj_mem((unsigned long long)tsize*8); slot=obj_mem((unsigned long long)tsize*4); sum=obj_mem((unsigned long long)OBJ_VERTS*sizeof(v3)); cnt=obj_mem((unsigned long long)OBJ_VERTS*sizeof(int)); }
    if(!remap||!keys||!slot||!sum||!cnt){ obj_err="Out of memory."; return 0; }
    static const int GRID[]={400,300,220,160,120,90,64,48,32,24,16,12,8};
    for(int gi=0;gi<(int)(sizeof GRID/sizeof *GRID);gi++){
        int g=GRID[gi];
        for(int i=0;i<tsize;i++) slot[i]=-1;
        int nn=0;
        for(int i=0;i<onv;i++){
            v3 p=ov[i];
            long long cx=(long long)((p.x-lo.x)/span*g), cy=(long long)((p.y-lo.y)/span*g), cz=(long long)((p.z-lo.z)/span*g);
            unsigned long long key=((unsigned long long)cx<<42)|((unsigned long long)cy<<21)|(unsigned long long)cz;
            unsigned h=(unsigned)((key*0x9E3779B97F4A7C15ull)>>42)&(unsigned)(tsize-1);
            while(slot[h]>=0 && keys[h]!=key) h=(h+1)&(unsigned)(tsize-1);
            if(slot[h]<0){ slot[h]=nn; keys[h]=key; sum[nn]=V(0,0,0); cnt[nn]=0; nn++; }
            remap[i]=slot[h]; sum[slot[h]]=add(sum[slot[h]],p); cnt[slot[h]]++;
        }
        int keep=0;
        for(int i=0;i<ont;i++){ int a=remap[ot[i][0]], b=remap[ot[i][1]], c=remap[ot[i][2]]; if(a!=b && b!=c && a!=c) keep++; }
        if(keep<=limit || gi==(int)(sizeof GRID/sizeof *GRID)-1){
            int w=0;
            for(int i=0;i<ont;i++){ int a=remap[ot[i][0]], b=remap[ot[i][1]], c=remap[ot[i][2]]; if(a==b||b==c||a==c) continue;
                ot[w][0]=a; ot[w][1]=b; ot[w][2]=c; for(int k=0;k<3;k++) otc[w][k]=otc[i][k]; if(obj_uv_on) for(int k=0;k<6;k++) otuv[w][k>>1][k&1]=otuv[i][k>>1][k&1]; w++; }
            for(int i=0;i<nn;i++) ov[i]=mul(sum[i],1.f/cnt[i]);
            onv=nn; ont=w; return ont>0;
        }
    }
    return 0;
}
/* Imports the text of a .obj (and of its .mtl, if any) as a mesh object named `name`, `size` studs long on its longest side,
   standing at `at` (middle of its underside).  Returns the object, or -1 with obj_err set. */
static int import_obj(const char *text,int len,const char *mtl,int mtllen,const char *name,float size,v3 at){
    obj_err=0;
    if(!obj_prepare()){ obj_err="Out of memory."; return -1; }
    n_mtl=0; if(mtl && mtllen>0) mtl_parse(mtl,mtllen);
    if(!obj_read(text,len)) return -1;
    if(ont>MESH_ONE && !obj_reduce(MESH_ONE)){ if(!obj_err) obj_err="This model could not be simplified enough."; return -1; }
    /* only the points that are used, centred and squeezed into -1..1 */
    static int *use; if(!use){ use=obj_mem((unsigned long long)OBJ_VERTS*sizeof(int)); if(!use){ obj_err="Out of memory."; return -1; } }
    for(int i=0;i<onv;i++) use[i]=-1;
    int nu=0; v3 lo=V(1e30f,1e30f,1e30f), hi=V(-1e30f,-1e30f,-1e30f);
    for(int i=0;i<ont;i++) for(int k=0;k<3;k++){
        int v=ot[i][k]; if(use[v]<0) use[v]=nu++;
        v3 p=ov[v]; lo=V(fmin_(lo.x,p.x),fmin_(lo.y,p.y),fmin_(lo.z,p.z)); hi=V(fmax_(hi.x,p.x),fmax_(hi.y,p.y),fmax_(hi.z,p.z));
    }
    if(nu<3 || nu>65535){ obj_err= nu<3 ? "No triangles or faces were found in this .obj." : "After simplifying, this model still has too many points."; return -1; }
    v3 c=mul(add(lo,hi),.5f), e=mul(sub(hi,lo),.5f);
    float big=fmax_(fmax_(e.x,e.y),fmax_(e.z,1e-6f));
    float s=size*.5f/big;                                   /* real units per model unit */
    v3 half=V(fmax_(e.x*s,.05f),fmax_(e.y*s,.05f),fmax_(e.z*s,.05f));
    if(half.x>MAXHALF||half.y>MAXHALF||half.z>MAXHALF){ obj_err="That size is too large."; return -1; }
    static v3 *mv; static int (*mt)[3]; static unsigned char (*mc)[3];
    if(!mv){ mv=obj_mem(65536*sizeof(v3)); mt=obj_mem((unsigned long long)MESH_ONE*sizeof *mt); mc=obj_mem((unsigned long long)MESH_ONE*3); if(!mv||!mt||!mc){ obj_err="Out of memory."; return -1; } }
    for(int i=0;i<onv;i++) if(use[i]>=0){
        v3 p=ov[i];
        mv[use[i]]=V(e.x>1e-6f?(p.x-c.x)/e.x:0, e.y>1e-6f?(p.y-c.y)/e.y:0, e.z>1e-6f?(p.z-c.z)/e.z:0);
    }
    for(int i=0;i<ont;i++) for(int k=0;k<3;k++){ mt[i][k]=use[ot[i][k]]; mc[i][k]=otc[i][k]; }
    if(obj_uv_on){ mesh_in_uv=(const short (*)[3][2])otuv; mesh_in_tex=obj_tex_id; }
    int m=add_mesh(mv,nu,(const int (*)[3])mt,(const unsigned char (*)[3])mc,ont);
    mesh_in_uv=0;
    if(m && obj_tex_id>0){ meshes[m].tex=obj_tex_id; if(!meshes[m].uv) mesh_make_uv(m); }
    if(!m){ obj_err= n_mesh>=MESH_MAX ? "This map already holds 63 meshes." : "The meshes in this map are full (100000 triangles). Save the map and open it again to free unused ones, or use a smaller model."; return -1; }
    if(!add_object(T_MESH,V(at.x,at.y+half.y,at.z),half)){ obj_err="Out of memory: no more objects fit."; return -1; }
    Obj *b=&obj[sel]; b->mesh=m; b->mat=PLASTIC; b->color=0; b->anchored=1; b->collide=0;
    for(int i=0;i<NAME_LEN-1 && name[i];i++) b->name[i]=name[i];
    refresh_objects();
    return sel;
}

/* ---- hitboxes: invisible solid blocks (transparency 100) that follow a mesh's shape ---- */
#define HB_MAX 48
static unsigned char hb_mark[HB_MAX+2][HB_MAX+2][HB_MAX+2];     /* 1 = touched by the surface; later 2 = solid, 3 = used */
static unsigned char hb_out[HB_MAX+2][HB_MAX+2][HB_MAX+2];
static short hb_box[400][6];
static int hb_try(const Obj *o,int res,int cap,int *nb,float *cell3){
    const Mesh *M=&meshes[o->mesh];
    float L=2*fmax_(o->half.x,fmax_(o->half.y,o->half.z)), cell=L/res;
    int n[3]; float h[3]={o->half.x,o->half.y,o->half.z}, cs[3];
    for(int k=0;k<3;k++){ n[k]=(int)(2*h[k]/cell+.999f); if(n[k]<1) n[k]=1; if(n[k]>HB_MAX) n[k]=HB_MAX; cs[k]=2*h[k]/n[k]; cell3[k]=cs[k]; }
    for(int x=0;x<n[0]+2;x++) for(int y=0;y<n[1]+2;y++) for(int z=0;z<n[2]+2;z++){ hb_mark[x][y][z]=0; hb_out[x][y][z]=0; }
    for(int t=0;t<M->nt;t++){
        v3 p[3]; for(int k=0;k<3;k++){ v3 q=m_v[m_t[M->t0+t][k]]; p[k]=V((q.x+1)*h[0],(q.y+1)*h[1],(q.z+1)*h[2]); }
        float mx=0;
        for(int k=0;k<3;k++){ v3 d=sub(p[(k+1)%3],p[k]); mx=fmax_(mx,fmax_(fabs_(d.x)/cs[0],fmax_(fabs_(d.y)/cs[1],fabs_(d.z)/cs[2]))); }
        int steps=(int)(mx*2)+1; if(steps>60) steps=60;
        for(int i=0;i<=steps;i++) for(int j=0;j<=steps-i;j++){
            float a=(float)i/steps, b=(float)j/steps;
            v3 q=add(p[0],add(mul(sub(p[1],p[0]),a),mul(sub(p[2],p[0]),b)));
            int cx=ifloor(q.x/cs[0]), cy=ifloor(q.y/cs[1]), cz=ifloor(q.z/cs[2]);
            if(cx<0)cx=0; if(cy<0)cy=0; if(cz<0)cz=0; if(cx>=n[0])cx=n[0]-1; if(cy>=n[1])cy=n[1]-1; if(cz>=n[2])cz=n[2]-1;
            hb_mark[cx+1][cy+1][cz+1]=1;
        }
    }
    /* what the outside can reach is empty; everything else is solid */
    static int st[(HB_MAX+2)*(HB_MAX+2)*(HB_MAX+2)][3]; int top=0;
    st[top][0]=st[top][1]=st[top][2]=0; top++; hb_out[0][0][0]=1;
    while(top){
        int *c=st[--top];
        static const int D[6][3]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        for(int d=0;d<6;d++){
            int x=c[0]+D[d][0], y=c[1]+D[d][1], z=c[2]+D[d][2];
            if(x<0||y<0||z<0||x>n[0]+1||y>n[1]+1||z>n[2]+1) continue;
            if(hb_out[x][y][z]||hb_mark[x][y][z]) continue;
            hb_out[x][y][z]=1; st[top][0]=x; st[top][1]=y; st[top][2]=z; top++;
        }
    }
    for(int x=1;x<=n[0];x++) for(int y=1;y<=n[1];y++) for(int z=1;z<=n[2];z++) hb_mark[x][y][z]= hb_out[x][y][z] ? 0 : 2;
    /* merge into boxes: grow along x, then z, then y */
    int cnt=0;
    for(int y=1;y<=n[1];y++) for(int z=1;z<=n[2];z++) for(int x=1;x<=n[0];x++){
        if(hb_mark[x][y][z]!=2) continue;
        int x1=x; while(x1+1<=n[0] && hb_mark[x1+1][y][z]==2) x1++;
        int z1=z; for(;;){ if(z1+1>n[2]) break; int ok=1; for(int xx=x;xx<=x1;xx++) if(hb_mark[xx][y][z1+1]!=2){ ok=0; break; } if(!ok) break; z1++; }
        int y1=y; for(;;){ if(y1+1>n[1]) break; int ok=1; for(int zz=z;zz<=z1&&ok;zz++) for(int xx=x;xx<=x1;xx++) if(hb_mark[xx][y1+1][zz]!=2){ ok=0; break; } if(!ok) break; y1++; }
        for(int yy=y;yy<=y1;yy++) for(int zz=z;zz<=z1;zz++) for(int xx=x;xx<=x1;xx++) hb_mark[xx][yy][zz]=3;
        if(cnt<400){ hb_box[cnt][0]=(short)(x-1); hb_box[cnt][1]=(short)(y-1); hb_box[cnt][2]=(short)(z-1); hb_box[cnt][3]=(short)x1; hb_box[cnt][4]=(short)y1; hb_box[cnt][5]=(short)z1; }
        cnt++;
        if(cnt>cap) { *nb=cnt; return 0; }
    }
    *nb=cnt; return cnt>0;
}
/* removes every hitbox (invisible solid block) inside the model that holds mesh object `m`; returns how many */
static int hitboxes_remove(int m){
    int root=obj[m].parent; if(root<0) root=m;
    unsigned char *gone=mark_b; int n=0;
    for(int i=0;i<nobj;i++){ gone[i]=0; if(obj[i].type<NTYPES && obj[i].trans>=100 && i!=m && under(i,root) && obj[i].parent==obj[m].parent){ gone[i]=1; n++; } }
    if(n) remove_marked(gone);
    return n;
}
/* makes hitboxes for the mesh object `m`; returns how many boxes, or 0 */
static int hitboxes_make(int m,int cap){
    if(m<0 || m>=nobj || obj[m].type!=T_MESH || obj[m].mesh<1 || obj[m].mesh>n_mesh) return 0;
    hitboxes_remove(m);
    if(m>=nobj) return 0;
    static const int RES[]={28,22,18,14,12,10,8,6,5,4,3,2};
    Obj o=obj[m]; int nb=0, got=0; float cs[3]={0,0,0};
    for(int r=0;r<(int)(sizeof RES/sizeof *RES);r++){
        if(hb_try(&o,RES[r],cap,&nb,cs) && nb<=cap){ got=1; break; }
    }
    if(!got){ if(!hb_try(&o,2,400,&nb,cs)) return 0; }
    if(!reserve(nobj+nb+2)) return 0;
    int first=nobj;
    for(int k=0;k<nb;k++){
        v3 lo=V(hb_box[k][0]*cs[0],hb_box[k][1]*cs[1],hb_box[k][2]*cs[2]);
        v3 hi=V((hb_box[k][3]+1)*cs[0],(hb_box[k][4]+1)*cs[1],(hb_box[k][5]+1)*cs[2]);
        v3 c=V((lo.x+hi.x)*.5f-o.half.x,(lo.y+hi.y)*.5f-o.half.y,(lo.z+hi.z)*.5f-o.half.z);
        v3 hf=V(fmax_((hi.x-lo.x)*.5f,.05f),fmax_((hi.y-lo.y)*.5f,.05f),fmax_((hi.z-lo.z)*.5f,.05f));
        v3 w=add(o.pos,add(mul(o.ax[0],c.x),add(mul(o.ax[1],c.y),mul(o.ax[2],c.z))));
        if(!add_object(BLOCK,w,hf)) break;
        Obj *b=&obj[nobj-1];
        b->ax[0]=o.ax[0]; b->ax[1]=o.ax[1]; b->ax[2]=o.ax[2];
        b->trans=100; b->collide=1; b->anchored=o.anchored; b->mat=PLASTIC; b->color=0; b->parent=o.parent;
        const char *nm="hitbox"; for(int i=0;i<7;i++) b->name[i]=nm[i];
    }
    int made=nobj-first;
    if(o.parent<0 && made){                              /* a loose mesh and its boxes become one model */
        select_only(-1); picked[m]=1; sel=m;
        for(int i=first;i<nobj;i++) picked[i]=1;
        if(group_selected()){ int g=nobj-1; for(int i=0;i<NAME_LEN;i++) obj[g].name[i]=o.name[i]; select_only(g); }
    } else if(made) select_only(m);
    refresh_objects();
    return made;
}
