/* ---- the "Render" picture: one slow, realistic frame ----
   A path tracer on top of the same scene as the live view. Per pixel it fires many rays that
   jitter inside the pixel (smooth edges), toward the sun's disc (soft shadows) and around
   surfaces (light bounced from the sky and from other objects, colour bleeding), follows
   mirrors, metal, glass (with refraction), and ends with a filmic tone curve.
   Colours inside are linear light; the engine's colours are treated as gamma 2. */
#define HQ_MAXW 1920
#define HQ_MAXH 1080
static unsigned hq_img[HQ_MAXW*HQ_MAXH];          /* finished pixels 0xRRGGBB */
static int hq_w=1280, hq_h=720, hq_spp=64, hq_bounces=5;
static volatile long hq_next;                     /* next row to take */
static volatile int hq_end, hq_job;
static float hq_exposure=.7f;
static float hq_sun_i=2.6f;                       /* how much brighter the sun is than the sky */

static inline unsigned hq_rnd(unsigned *s){
    *s=*s*747796405u+2891336453u;
    unsigned w=((*s>>((*s>>28)+4))^*s)*277803737u; return (w>>22)^w;
}
static inline float hq_f(unsigned *s){ return (float)(hq_rnd(s)>>8)*(1.f/16777216.f); }
static inline v3 hq_lin(v3 c){ return V(c.x*c.x,c.y*c.y,c.z*c.z); }          /* gamma 2 -> linear */
static inline v3 hq_cmul(v3 a,v3 b){ return vm(a,b); }
static void hq_basis(v3 n,v3 *t,v3 *b){
    v3 a= fabs_(n.x)>.9f ? V(0,1,0) : V(1,0,0);
    v3 tt=norm(V(a.y*n.z-a.z*n.y,a.z*n.x-a.x*n.z,a.x*n.y-a.y*n.x));
    *t=tt; *b=V(n.y*tt.z-n.z*tt.y,n.z*tt.x-n.x*tt.z,n.x*tt.y-n.y*tt.x);
}
static v3 hq_cosine(v3 n,unsigned *s){
    float r1=hq_f(s)*6.2831853f, r2=hq_f(s), r=fsqrt(r2);
    v3 t,b; hq_basis(n,&t,&b);
    return norm(add(add(mul(t,fcos(r1)*r),mul(b,fsin(r1)*r)),mul(n,fsqrt(1-r2))));
}
static v3 hq_env(v3 d,int bounced){
    v3 e=hq_lin(env(d));
    if(bounced){ float m=fmax_(e.x,fmax_(e.y,e.z)); if(m>1.6f) e=mul(e,1.6f/m); }   /* no fireflies from the sun's glow */
    return e;
}
static int hq_sun_blocked(v3 o,unsigned *s){
    v3 t,b; hq_basis(SUN,&t,&b);
    float a=hq_f(s)*6.2831853f, r=fsqrt(hq_f(s))*.032f;                   /* the sun's disc, a little larger than life */
    v3 d=norm(add(SUN,add(mul(t,fcos(a)*r),mul(b,fsin(a)*r))));
    Hit h; scene(o,d,&h);
    if(h.t>=1e9f) return 0;
    if(h.id>=0 && (obj[h.id].trans>=50)) return 0;                        /* glass lets the sun through */
    return 1;
}
enum { HQ_DIFFUSE, HQ_PLASTIC, HQ_METAL, HQ_MIRROR, HQ_GLASS, HQ_NEON };
/* the colour and kind of the thing hit (textures as in the live view) */
static v3 hq_surface(const Hit *h,v3 p,v3 n,int *kind,float *rough,v3 *emit){
    *kind=HQ_DIFFUSE; *rough=0; *emit=V(0,0,0);
    v3 col=h->col;
    if(h->id>=0 && !(obj[h->id].type==T_MESH && !obj[h->id].color)) col=obj_rgb(&obj[h->id]);
    if(h->id<0){
        if(h->mat==1){ float m=noise(p.x*2.3f,p.z*2.3f); col=mul(V(.8f,.76f,.69f),.7f+.5f*m); }
        return hq_lin(col);
    }
    const Obj *b=&obj[h->id];
    v3 rel=sub(p,b->pos), lp=V(dot(rel,b->ax[0]),dot(rel,b->ax[1]),dot(rel,b->ax[2]));
    if(b->type==T_DECAL){
        v3 q=sub(p,b->pos), lq=V(dot(q,b->ax[0]),dot(q,b->ax[1]),dot(q,b->ax[2])), ln=V(dot(n,b->ax[0]),dot(n,b->ax[1]),dot(n,b->ax[2]));
        float u,vv; v3 pic=col; if(decal_uv(b,lq,ln,&u,&vv)) decal_at(b->icon,u,vv,&pic);
        return hq_lin(pic);
    }
    if(b->face>0 && b->face<=NFACE && b->type==BALL){
        float l=fsqrt(dot(lp,lp));
        if(l>1e-4f && lp.x>.2f*l){ v3 fc; float a=pix_at(face_px[b->face-1],.5f+lp.z/l*.625f,.5f-lp.y/l*.625f,&fc); col=mix(col,fc,a); }
    }
    switch(b->mat){
    case STONE: { float g=hash(ifloor(lp.x*28)+ifloor(lp.y*28)*57,ifloor(lp.z*28)); col=mul(col,.82f+.36f*g); *rough=1; } break;
    case WOOD: {
        v3 tint= b->color ? col : V(.55f,.33f,.15f);
        float ring=fsqrt(lp.x*lp.x+lp.z*lp.z)*9+noise(lp.x*3,lp.y*1.5f)*2.5f; ring-=ifloor(ring);
        col=mul(tint,.78f+.4f*ring); } break;
    case GRASS: {
        float m=noise(lp.x*2.3f,lp.z*2.3f);
        v3 top=mul(V(.5f,.62f,.3f),.75f+.5f*m);
        v3 side=mul(V(.32f,.2f,.1f),.8f+.4f*hash(ifloor(lp.x*20)+ifloor(lp.y*20)*57,ifloor(lp.z*20)));
        float up=fmin_(fmax_(n.y*4-2,0),1); col=mix(side,top,up);
        if(b->color) col=vm(col,mix(V(1,1,1),mul(col,1.6f),.6f)); } break;
    case NEON: *kind=HQ_NEON; *emit=mul(hq_lin(col),3.2f); break;
    case PLASTIC: *kind=HQ_PLASTIC; break;
    case MIRROR: *kind=HQ_MIRROR; if(!b->color) col=V(1,1,1); break;
    case METAL: *kind=HQ_METAL; *rough=.12f; if(!b->color) col=V(.9f,.9f,.92f); break;
    default: *kind=HQ_GLASS; col= b->color ? mix(V(1,1,1),col,.7f) : V(.97f,1,.99f); break;
    }
    if(lamp_of[h->id]>=0){ *emit=add(*emit,mul(hq_lin(lamps[lamp_of[h->id]].col),1.6f)); }
    return hq_lin(col);
}
static float hq_schlick(float c){ float k=1-c; k=k*k*k*k*k; return .04f+.96f*k; }
/* light seen along a ray */
static v3 hq_radiance(v3 o,v3 d,unsigned *s){
    v3 L=V(0,0,0), T=V(1,1,1);
    int bounce=0, passes=0;
    while(bounce<=hq_bounces && passes<24){
        passes++;
        Hit h; scene(o,d,&h);
        float gt; v3 gc,gn;
        if((world&P_GROUND) && grass(o,d,h.t,&gt,&gc,&gn)){ h.id=-1; h.t=gt; h.col=gc; h.n=gn; h.spec=0; h.mat=2; }
        if(ngrass && grass_blocks(o,d,h.t,&gt,&gc,&gn)){ h.id=-1; h.t=gt; h.col=gc; h.n=gn; h.spec=0; h.mat=2; }
        float mt;
        if((world&P_HILLS) && mountain(o,d,h.t,&mt)){ L=add(L,hq_cmul(T,hq_lin(hill(o,d,mt)))); break; }
        if(h.t>=1e9f){ L=add(L,hq_cmul(T,hq_env(d,bounce>0))); break; }
        v3 p=add(o,mul(d,h.t)), n=h.n;
        if(h.id>=0 && obj[h.id].trans>=100){ o=add(p,mul(d,.01f)); continue; }          /* invisible hitbox */
        if(h.id>=0 && obj[h.id].trans>0 && hq_f(s)*100<obj[h.id].trans){ o=add(p,mul(d,.01f)); continue; }   /* part transparent */
        if(h.id<0 && h.mat==1 && p.z>SHORE){ L=add(L,hq_cmul(T,hq_lin(water(o,d,h.t)))); break; }
        int kind; float rough; v3 emit;
        v3 alb=hq_surface(&h,p,n,&kind,&rough,&emit);
        L=add(L,hq_cmul(T,emit));
        if(kind==HQ_NEON) break;
        int inside=dot(d,n)>0; v3 nn= inside ? mul(n,-1) : n;                           /* normal facing the ray */
        v3 out=add(p,mul(nn,.008f));
        float cosi=fmin_(fabs_(dot(d,nn)),1);
        v3 refl=sub(d,mul(nn,2*dot(d,nn)));
        if(kind==HQ_MIRROR){ T=mul(hq_cmul(T,alb),.94f); d=refl; o=out; bounce++; continue; }
        if(kind==HQ_METAL){
            v3 r=refl; if(rough>0){ v3 rv=hq_cosine(nn,s); r=norm(add(mul(r,1-rough),mul(rv,rough))); if(dot(r,nn)<0) r=refl; }
            T=hq_cmul(T,alb); d=r; o=out; bounce++; continue;
        }
        if(kind==HQ_GLASS){
            float F=hq_schlick(cosi); v3 tint=alb;
            float eta= inside ? 1.5f : 1/1.5f;
            float k=1-eta*eta*(1-cosi*cosi);
            if(k<0 || hq_f(s)<F){ d=refl; o=out; }
            else {
                v3 r=norm(add(mul(d,eta),mul(nn,eta*cosi-fsqrt(k))));
                d=r; o=sub(p,mul(nn,.008f));
                T=hq_cmul(T,tint);
            }
            bounce++; continue;
        }
        /* diffuse (stone, wood, grass, plastic, the ground...): sun and lamps directly, the rest by bouncing */
        if(kind==HQ_PLASTIC){ float F=hq_schlick(cosi); if(hq_f(s)<F){ d=refl; o=out; bounce++; continue; } }
        float nd=dot(nn,SUN);
        if(nd>0 && !hq_sun_blocked(out,s)) L=add(L,hq_cmul(T,hq_cmul(alb,mul(sunc,nd*hq_sun_i*(1/1.0f)))));
        if(nlamp) L=add(L,hq_cmul(T,hq_cmul(alb,mul(lamps_at(p,nn,h.id),1.5f))));
        T=hq_cmul(T,alb);
        { float m=fmax_(T.x,fmax_(T.y,T.z)); if(m<.01f) break; if(bounce>=2){ float q=fmin_(m*1.4f,1); if(hq_f(s)>q) break; T=mul(T,1/q); } }
        d=hq_cosine(nn,s); o=out; bounce++;
    }
    return L;
}
/* a filmic curve and back to display colours */
static inline float hq_tone(float x){
    x*=hq_exposure;
    float a=(x*(2.51f*x+.03f))/(x*(2.43f*x+.59f)+.14f);
    return fsqrt(fmin_(fmax_(a,0),1));
}
static void hq_rows(int y0,int y1){
    float sc=1.15f/hq_w;
    for(int y=y0;y<y1;y++) for(int x=0;x<hq_w;x++){
        unsigned s=(unsigned)x*1973u+(unsigned)y*9277u+0x9E3779B9u; hq_rnd(&s); hq_rnd(&s);
        v3 sum=V(0,0,0);
        for(int k=0;k<hq_spp;k++){
            float u=(x+hq_f(&s)-hq_w*.5f)*sc, v=(hq_h*.5f-y-hq_f(&s))*sc;
            v3 c=hq_radiance(cam_o,norm(add(cam_f,add(mul(cam_r,u),mul(cam_u,v)))),&s);
            float m=fmax_(c.x,fmax_(c.y,c.z)); if(m>10) c=mul(c,10/m);
            sum=add(sum,c);
        }
        sum=mul(sum,1.f/(float)hq_spp);
        float dx=(x+.5f)/hq_w*2-1, dy=(y+.5f)/hq_h*2-1, vig=1-.12f*(dx*dx+dy*dy)*.5f;     /* a hint of lens falloff */
        float r=hq_tone(sum.x*vig), g=hq_tone(sum.y*vig), b=hq_tone(sum.z*vig);
        hq_img[y*HQ_MAXW+x]=((unsigned)(r*255+.5f)<<16)|((unsigned)(g*255+.5f)<<8)|(unsigned)(b*255+.5f);
    }
}
/* worker threads call this to take one row at a time until hq_end */
static void hq_work(void){
    for(;;){
        int y=(int)__atomic_fetch_add(&hq_next,1,__ATOMIC_RELAXED);
        if(y>=hq_end) return;
        hq_rows(y,y+1);
    }
}
static void hq_begin(int w,int h,int spp){
    if(w>HQ_MAXW) w=HQ_MAXW; if(h>HQ_MAXH) h=HQ_MAXH;
    hq_w=w; hq_h=h; hq_spp=spp<1?1:spp;
    setup_frame();
    for(int i=0;i<nobj;i++) glow_[i]=0;
    for(int y=0;y<h;y++) for(int x=0;x<w;x++) hq_img[y*HQ_MAXW+x]=((x>>3)+(y>>3))&1 ? 0x2A2A2E : 0x242428;     /* not yet drawn */
}

/* ---- saving a picture: PNG (stored, uncompressed blocks) ---- */
static unsigned png_crc_t[256]; static int png_crc_ok;
static unsigned png_crc(unsigned c,const unsigned char *p,int n){
    if(!png_crc_ok){ for(unsigned i=0;i<256;i++){ unsigned k=i; for(int j=0;j<8;j++) k= k&1 ? 0xEDB88320u^(k>>1) : k>>1; png_crc_t[i]=k; } png_crc_ok=1; }
    c=~c; for(int i=0;i<n;i++) c=png_crc_t[(c^p[i])&255]^(c>>8); return ~c;
}
static void png_put32(unsigned char **pp,unsigned v){ unsigned char *p=*pp; p[0]=(unsigned char)(v>>24); p[1]=(unsigned char)(v>>16); p[2]=(unsigned char)(v>>8); p[3]=(unsigned char)v; *pp+=4; }
static void png_chunk(unsigned char **pp,const char *type,const unsigned char *data,int n){
    unsigned char *start=*pp; png_put32(pp,(unsigned)n);
    unsigned char *tp=*pp; for(int i=0;i<4;i++) *(*pp)++=(unsigned char)type[i];
    for(int i=0;i<n;i++) *(*pp)++=data[i];
    png_put32(pp,png_crc(0,tp,n+4)); (void)start;
}
/* size needed by png_make for a w x h picture */
static int png_size(int w,int h){ int raw=h*(1+w*3); return 8+25+12+ (raw+65534)/65535*5+raw+6 +12+12+64; }
static int png_make(unsigned char *out,int w,int h){
    unsigned char *p=out; const unsigned char SIG[8]={137,80,78,71,13,10,26,10};
    for(int i=0;i<8;i++) *p++=SIG[i];
    unsigned char ih[13]; unsigned char *q=ih; png_put32(&q,(unsigned)w); png_put32(&q,(unsigned)h); ih[8]=8; ih[9]=2; ih[10]=0; ih[11]=0; ih[12]=0;
    png_chunk(&p,"IHDR",ih,13);
    int raw=h*(1+w*3);
    /* the zlib stream: header, stored blocks, adler32 -- written straight into one IDAT */
    int nblk=(raw+65534)/65535, idat=2+nblk*5+raw+4;
    png_put32(&p,(unsigned)idat); unsigned char *tp=p; *p++='I'; *p++='D'; *p++='A'; *p++='T';
    *p++=0x78; *p++=0x01;
    unsigned a=1,b=0; int done=0, rowpos=0, y=0, x=0, stage=0;           /* stage 0 = filter byte next */
    while(done<raw){
        int n=raw-done; if(n>65535) n=65535;
        *p++=(unsigned char)(done+n>=raw); *p++=(unsigned char)n; *p++=(unsigned char)(n>>8); *p++=(unsigned char)~n; *p++=(unsigned char)(~n>>8);
        for(int i=0;i<n;i++){
            unsigned char v;
            if(stage==0){ v=0; stage=1; x=0; rowpos=0; }
            else {
                unsigned px=hq_img[y*HQ_MAXW+x]; int ch=rowpos%3;
                v=(unsigned char)(ch==0?px>>16:ch==1?px>>8:px); rowpos++;
                if(ch==2){ x++; if(x==w){ y++; stage=0; } }
            }
            *p++=v; a=(a+v)%65521u; b=(b+a)%65521u;
        }
        done+=n;
    }
    png_put32(&p,(b<<16)|a);
    png_put32(&p,png_crc(0,tp,(int)(p-tp)));
    png_chunk(&p,"IEND",0,0);
    return (int)(p-out);
}
