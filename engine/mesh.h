/* Triangle meshes (from .obj files): stored once in a shared pool, in a -1..1 box like every other shape;
   an object of kind Mesh says which one it shows.  Each mesh has its own bounding tree so rays stay fast. */
#define MESH_MAX 63                  /* different meshes in one map */
#define MESH_TRIS 100000             /* triangles in all meshes together */
#define MESH_VERTS 100000
#define MESH_NODES 50000
#define MESH_ONE 40000               /* triangles in one mesh */
typedef struct { v3 lo,hi; int first,count; } MNode;           /* count>0: a leaf holding triangles first..; else children first, first+1 */
typedef struct { int v0,nv,t0,nt,n0,nn,tex,uv; } Mesh;     /* tex: the decal picture that covers it (0 = none) */
static Mesh meshes[MESH_MAX+1];                                  /* 1..n_mesh */
static int n_mesh, m_nv, m_nt, m_nn;                             /* how much of the pools is used */
static v3 m_v[MESH_VERTS];
static int m_t[MESH_TRIS][3];
static unsigned char m_c[MESH_TRIS][3];
static short m_uv[MESH_TRIS][3][2];                                /* texture coordinates of each corner, 1/4096 of the picture */
static const short (*mesh_in_uv)[3][2]; static int mesh_in_tex;    /* set just before add_mesh to give the next mesh a texture */
static float mesh_u_, mesh_v_;                                     /* where in the picture the last hit landed */
static MNode m_n[MESH_NODES];
static int shape_mesh;                                           /* which mesh shape_hit looks at */
static unsigned char mesh_col_[3];                               /* colour of the triangle the last hit landed on */
static void clear_meshes(void){ n_mesh=m_nv=m_nt=m_nn=0; }
static void mesh_tri_box(int t,v3 *lo,v3 *hi){
    v3 a=m_v[m_t[t][0]], b=m_v[m_t[t][1]], c=m_v[m_t[t][2]];
    *lo=V(fmin_(a.x,fmin_(b.x,c.x)),fmin_(a.y,fmin_(b.y,c.y)),fmin_(a.z,fmin_(b.z,c.z)));
    *hi=V(fmax_(a.x,fmax_(b.x,c.x)),fmax_(a.y,fmax_(b.y,c.y)),fmax_(a.z,fmax_(b.z,c.z)));
}
static float mesh_cen(int t,int ax){
    v3 a=m_v[m_t[t][0]], b=m_v[m_t[t][1]], c=m_v[m_t[t][2]];
    return ax==0?a.x+b.x+c.x : ax==1?a.y+b.y+c.y : a.z+b.z+c.z;
}
static void mesh_swap(int a,int b){
    for(int k=0;k<3;k++){ int t=m_t[a][k]; m_t[a][k]=m_t[b][k]; m_t[b][k]=t; unsigned char c=m_c[a][k]; m_c[a][k]=m_c[b][k]; m_c[b][k]=c; }
    for(int k=0;k<6;k++){ short q=m_uv[a][k>>1][k&1]; m_uv[a][k>>1][k&1]=m_uv[b][k>>1][k&1]; m_uv[b][k>>1][k&1]=q; }
}
/* build the bounding tree of the mesh whose triangles are the last nt ones added (t0..t0+nt) */
static int mesh_build(Mesh *M){
    M->n0=m_nn; M->nn=0;
    if(m_nn+1>MESH_NODES) return 0;
    int stack[96], top=0, count=1; m_n[m_nn].first=0; m_n[m_nn].count=M->nt; stack[top++]=0;
    /* node.first of a leaf is relative to the mesh's first triangle; children are relative to the mesh's first node */
    int rng_lo[96], rng_n[96];
    rng_lo[0]=0; rng_n[0]=M->nt;
    while(top){
        int ni=stack[--top], lo=rng_lo[top], n=rng_n[top];
        MNode *nd=&m_n[M->n0+ni];
        v3 bl=V(1e9f,1e9f,1e9f), bh=V(-1e9f,-1e9f,-1e9f), cl=bl, ch=bh;
        for(int k=lo;k<lo+n;k++){
            v3 a,b; mesh_tri_box(M->t0+k,&a,&b);
            bl=V(fmin_(bl.x,a.x),fmin_(bl.y,a.y),fmin_(bl.z,a.z)); bh=V(fmax_(bh.x,b.x),fmax_(bh.y,b.y),fmax_(bh.z,b.z));
            v3 c=V((a.x+b.x)*.5f,(a.y+b.y)*.5f,(a.z+b.z)*.5f);
            cl=V(fmin_(cl.x,c.x),fmin_(cl.y,c.y),fmin_(cl.z,c.z)); ch=V(fmax_(ch.x,c.x),fmax_(ch.y,c.y),fmax_(ch.z,c.z));
        }
        nd->lo=bl; nd->hi=bh;
        v3 ex=sub(ch,cl); int ax= ex.x>=ex.y && ex.x>=ex.z ? 0 : ex.y>=ex.z ? 1 : 2;
        float span= ax==0?ex.x:ax==1?ex.y:ex.z;
        if(n<=4 || span<1e-6f || top>90){ nd->first=lo; nd->count=n; continue; }
        /* split at the middle of the centroids' span */
        float mid= (ax==0?cl.x+ch.x:ax==1?cl.y+ch.y:cl.z+ch.z);     /* twice the middle: mesh_cen sums three */
        int i=lo, j=lo+n-1;
        while(i<=j){
            if(mesh_cen(M->t0+i,ax)*2.f/3.f < mid) i++;
            else { mesh_swap(M->t0+i,M->t0+j); j--; }
        }
        int left=i-lo;
        if(left<=0 || left>=n) left=n/2;                              /* all on one side: split by count */
        if(m_nn+count+2>MESH_NODES) return 0;
        int c0=count; count+=2;
        nd->count=0; nd->first=c0;
        stack[top]=c0;   rng_lo[top]=lo;      rng_n[top]=left;   top++;
        stack[top]=c0+1; rng_lo[top]=lo+left; rng_n[top]=n-left; top++;
    }
    M->nn=count; m_nn+=count;
    return 1;
}
/* adds a mesh: vertices in -1..1, triangles by index, one colour per triangle.  Returns its number, 0 if it does not fit. */
static int add_mesh(const v3 *v,int nv,const int (*t)[3],const unsigned char (*c)[3],int nt){
    if(n_mesh>=MESH_MAX || nt<1 || nt>MESH_ONE || nv<3 || nv>65535 || nv>MESH_VERTS-m_nv || nt>MESH_TRIS-m_nt) return 0;
    Mesh *M=&meshes[n_mesh+1];
    M->v0=m_nv; M->nv=nv; M->t0=m_nt; M->nt=nt; M->tex= mesh_in_uv ? mesh_in_tex : 0; M->uv= mesh_in_uv!=0;
    for(int i=0;i<nv;i++) m_v[m_nv+i]=v[i];
    for(int i=0;i<nt;i++){
        for(int k=0;k<3;k++){ int ix=t[i][k]; if(ix<0||ix>=nv) return 0; m_t[m_nt+i][k]=m_nv+ix; m_c[m_nt+i][k]=c[i][k]; m_uv[m_nt+i][k][0]= mesh_in_uv ? mesh_in_uv[i][k][0] : 0; m_uv[m_nt+i][k][1]= mesh_in_uv ? mesh_in_uv[i][k][1] : 0; }
    }
    m_nv+=nv; m_nt+=nt; mesh_in_uv=0;
    if(!mesh_build(M)){ m_nv-=nv; m_nt-=nt; return 0; }
    return ++n_mesh;
}
/* ray (already divided by the half size, so the shape is the -1..1 box); only the nearest hit closer than tmax */
static int mesh_hit(int m,v3 q,v3 e,float tmax,float *tout,v3 *nout){
    if(m<1 || m>n_mesh) return 0;
    const Mesh *M=&meshes[m]; const MNode *nd=&m_n[M->n0];
    v3 inv=inv3(e);
    int stack[64], top=0; float best=tmax; int bt=-1; float bu=0,bv=0;
    stack[top++]=0;
    while(top){
        const MNode *n=&nd[stack[--top]];
        float x1=(n->lo.x-q.x)*inv.x, x2=(n->hi.x-q.x)*inv.x, y1=(n->lo.y-q.y)*inv.y, y2=(n->hi.y-q.y)*inv.y, z1=(n->lo.z-q.z)*inv.z, z2=(n->hi.z-q.z)*inv.z;
        float tn=fmax_(fmax_(fmin_(x1,x2),fmin_(y1,y2)),fmin_(z1,z2)), tf=fmin_(fmin_(fmax_(x1,x2),fmax_(y1,y2)),fmax_(z1,z2));
        if(tn>tf+1e-5f || tf<0 || tn>=best) continue;
        if(n->count){
            for(int k=n->first;k<n->first+n->count;k++){
                int ti=M->t0+k; v3 a=m_v[m_t[ti][0]], b=m_v[m_t[ti][1]], c=m_v[m_t[ti][2]];
                v3 e1=sub(b,a), e2=sub(c,a);
                v3 p=V(e.y*e2.z-e.z*e2.y, e.z*e2.x-e.x*e2.z, e.x*e2.y-e.y*e2.x);
                float det=dot(e1,p); if(fabs_(det)<1e-12f) continue;
                float id=1.f/det; v3 s=sub(q,a);
                float u=dot(s,p)*id; if(u<0||u>1) continue;
                v3 qv=V(s.y*e1.z-s.z*e1.y, s.z*e1.x-s.x*e1.z, s.x*e1.y-s.y*e1.x);
                float v=dot(e,qv)*id; if(v<0||u+v>1) continue;
                float t=dot(e2,qv)*id;
                if(t>.0008f && t<best){ best=t; bt=ti; bu=u; bv=v; }
            }
        } else { stack[top++]=n->first; stack[top++]=n->first+1; }
    }
    if(bt<0) return 0;
    { v3 a=m_v[m_t[bt][0]], b=m_v[m_t[bt][1]], c=m_v[m_t[bt][2]], e1=sub(b,a), e2=sub(c,a);
      v3 nn=V(e1.y*e2.z-e1.z*e2.y, e1.z*e2.x-e1.x*e2.z, e1.x*e2.y-e1.y*e2.x);
      nn=norm(nn); if(dot(nn,e)>0) nn=mul(nn,-1);
      { float w=1-bu-bv; const short (*q)[2]=m_uv[bt]; mesh_u_=(q[0][0]*w+q[1][0]*bu+q[2][0]*bv)*(1.f/4096); mesh_v_=(q[0][1]*w+q[1][1]*bu+q[2][1]*bv)*(1.f/4096); }
      *nout=nn; mesh_col_[0]=m_c[bt][0]; mesh_col_[1]=m_c[bt][1]; mesh_col_[2]=m_c[bt][2]; }
    *tout=best; return 1;
}

/* a mesh that came without texture coordinates gets them by projecting along the axis its triangle faces most (a "box" mapping) */
static void mesh_make_uv(int m){
    if(m<1 || m>n_mesh) return;
    Mesh *M=&meshes[m];
    for(int i=0;i<M->nt;i++){
        int ti=M->t0+i; v3 a=m_v[m_t[ti][0]], b=m_v[m_t[ti][1]], c=m_v[m_t[ti][2]], e1=sub(b,a), e2=sub(c,a);
        v3 n=V(e1.y*e2.z-e1.z*e2.y, e1.z*e2.x-e1.x*e2.z, e1.x*e2.y-e1.y*e2.x);
        float ax=fabs_(n.x), ay=fabs_(n.y), az=fabs_(n.z);
        for(int k=0;k<3;k++){
            v3 q=m_v[m_t[ti][k]]; float u,v;
            if(ax>=ay && ax>=az){ u=q.z; v=q.y; } else if(ay>=az){ u=q.x; v=q.z; } else { u=q.x; v=q.y; }
            m_uv[ti][k][0]=(short)((u*.5f+.5f)*4096); m_uv[ti][k][1]=(short)((v*.5f+.5f)*4096);
        }
    }
    M->uv=1;
}
