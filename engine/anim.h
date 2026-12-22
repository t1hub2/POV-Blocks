/* ---- animations ----
   An Animation is a Script object whose text starts with --ANIM. The text only holds comments, so it
   never runs as a script; the Animator in Studio writes it and the game plays it. It sits inside a
   Model. The first block of the model is the "root"; every other block is saved relative to it,
   so the animation still works when the model is moved or turned.
     --ANIM
     --R root name|part|part|...
     --K 50 px py pz qx qy qz qw  px py pz qx qy qz qw ...     (time in 1/100 s; 1/100 units; 1/100 quaternion)
   Set  .playing = true  (and .loop) on the Animation from a script, or use Animator > Preview in Studio. */
#define AN_PARTS 24
#define AN_KEYS 24
#define MAX_ANIMS 16
typedef struct { int np,nk; char name[AN_PARTS][NAME_LEN]; int t[AN_KEYS]; short v[AN_KEYS][AN_PARTS][7]; } AnimData;   /* name[0] is the root; v[k][0] is unused */
static AnimData an_d;                                   /* the one Studio edits */
static float an_space=.5f; static int an_cur=-1, preview_anim=-1;
static const char *an_msg;

static int an_num(const char **pp,int *out){            /* a signed whole number; skips blanks */
    const char *p=*pp; while(*p==' '||*p=='\t') p++;
    int neg=0; if(*p=='-'){ neg=1; p++; }
    if(*p<'0'||*p>'9') return 0;
    int v=0; while(*p>='0'&&*p<='9'){ if(v<100000000) v=v*10+(*p-'0'); p++; }
    *out=neg?-v:v; *pp=p; return 1;
}
/* reads the text into a; 1 if it is an animation (it may hold no keys yet) */
static int an_parse(const char *s,AnimData *a){
    a->np=0; a->nk=0;
    if(!(s[0]=='-'&&s[1]=='-'&&s[2]=='A'&&s[3]=='N'&&s[4]=='I'&&s[5]=='M')) return 0;
    while(*s){
        while(*s && *s!='\n') { if(s[0]=='-'&&s[1]=='-'&&(s[2]=='R'||s[2]=='K')) break; s++; }
        if(!*s) break;
        if(*s=='\n'){ s++; continue; }
        char tag=s[2]; s+=3;
        if(tag=='R'){
            while(*s==' ') s++;
            a->np=0;
            while(*s && *s!='\r' && *s!='\n' && a->np<AN_PARTS){
                int n=0; while(*s && *s!='|' && *s!='\r' && *s!='\n'){ if(n<NAME_LEN-1) a->name[a->np][n++]=*s; s++; }
                a->name[a->np][n]=0; a->np++;
                if(*s=='|') s++;
            }
        } else if(a->np>=2 && a->nk<AN_KEYS){
            int t; if(!an_num(&s,&t)) continue;
            int k=a->nk, ok=1;
            for(int p=1;p<a->np && ok;p++) for(int c=0;c<7 && ok;c++){ int x; ok=an_num(&s,&x); a->v[k][p][c]=(short)(x<-30000?-30000:x>30000?30000:x); }
            if(!ok) return 0;
            a->t[k]=t<0?0:t; a->nk++;
        }
    }
    for(int k=1;k<a->nk;k++) if(a->t[k]<a->t[k-1]) a->t[k]=a->t[k-1];            /* times only go forward */
    return 1;
}
static char *an_put(char *p,const char *s){ while(*s) *p++=*s++; return p; }
static char *an_putn(char *p,int v){
    if(v<0){ *p++='-'; v=-v; }
    char d[12]; int n=0; do{ d[n++]=(char)('0'+v%10); v/=10; }while(v);
    while(n) *p++=d[--n];
    return p;
}
/* writes a back into the Animation's text; 0 if it does not fit */
static int an_write(int slot,const AnimData *a){
    static char buf[SRC_MAX+400]; char *p=buf;
    p=an_put(p,"--ANIM (made by the Animator: times are 1/100 s)\r\n--R ");
    for(int i=0;i<a->np;i++){ if(i) *p++='|'; p=an_put(p,a->name[i]); }
    p=an_put(p,"\r\n");
    for(int k=0;k<a->nk;k++){
        p=an_put(p,"--K "); p=an_putn(p,a->t[k]);
        for(int q=1;q<a->np;q++) for(int c=0;c<7;c++){ *p++=' '; p=an_putn(p,a->v[k][q][c]); }
        p=an_put(p,"\r\n");
        if(p-buf>SRC_MAX-1) return 0;
    }
    *p=0; if(p-buf>SRC_MAX-1) return 0;
    set_source(slot,buf); return 1;
}
/* ---- poses ---- */
static int an_find(int model,const char *name){
    for(int i=0;i<nobj;i++){
        if(!is_part(i) || !under(i,model)) continue;
        char s[NAME_LEN]; object_name(s,i);
        if(same_name(s,name)) return i;
    }
    return -1;
}
static void an_quat(float m[3][3],float *q){          /* x y z w */
    float tr=m[0][0]+m[1][1]+m[2][2], S;
    if(tr>0){ S=fsqrt(tr+1)*2; q[3]=S*.25f; q[0]=(m[2][1]-m[1][2])/S; q[1]=(m[0][2]-m[2][0])/S; q[2]=(m[1][0]-m[0][1])/S; }
    else if(m[0][0]>m[1][1] && m[0][0]>m[2][2]){ S=fsqrt(1+m[0][0]-m[1][1]-m[2][2])*2; q[3]=(m[2][1]-m[1][2])/S; q[0]=S*.25f; q[1]=(m[0][1]+m[1][0])/S; q[2]=(m[0][2]+m[2][0])/S; }
    else if(m[1][1]>m[2][2]){ S=fsqrt(1+m[1][1]-m[0][0]-m[2][2])*2; q[3]=(m[0][2]-m[2][0])/S; q[0]=(m[0][1]+m[1][0])/S; q[1]=S*.25f; q[2]=(m[1][2]+m[2][1])/S; }
    else { S=fsqrt(1+m[2][2]-m[0][0]-m[1][1])*2; q[3]=(m[1][0]-m[0][1])/S; q[0]=(m[0][2]+m[2][0])/S; q[1]=(m[1][2]+m[2][1])/S; q[2]=S*.25f; }
}
static void an_unquat(const float *q,float m[3][3]){
    float x=q[0],y=q[1],z=q[2],w=q[3];
    m[0][0]=1-2*(y*y+z*z); m[0][1]=2*(x*y-z*w);   m[0][2]=2*(x*z+y*w);
    m[1][0]=2*(x*y+z*w);   m[1][1]=1-2*(x*x+z*z); m[1][2]=2*(y*z-x*w);
    m[2][0]=2*(x*z-y*w);   m[2][1]=2*(y*z+x*w);   m[2][2]=1-2*(x*x+y*y);
}
static short an_r(float v){ v*=100; return (short)(v<0?v-.5f:v+.5f); }
/* the pose of part `i` relative to the root block `r`, as 7 numbers */
static void an_capture(int r,int i,short *out){
    const Obj *R=&obj[r], *P=&obj[i]; v3 d=sub(P->pos,R->pos);
    out[0]=an_r(dot(d,R->ax[0])); out[1]=an_r(dot(d,R->ax[1])); out[2]=an_r(dot(d,R->ax[2]));
    float m[3][3], q[4];
    for(int a=0;a<3;a++) for(int c=0;c<3;c++) m[a][c]=dot(R->ax[a],P->ax[c]);
    an_quat(m,q);
    float l=fsqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]); if(l<1e-6f){ q[0]=q[1]=q[2]=0; q[3]=1; l=1; }
    for(int c=0;c<4;c++) out[3+c]=an_r(q[c]/l);
}
static void an_place(int r,int i,const float *p,const float *q){
    const Obj *R=&obj[r]; Obj *P=&obj[i]; float m[3][3]; an_unquat(q,m);
    P->pos=add(R->pos,add(mul(R->ax[0],p[0]),add(mul(R->ax[1],p[1]),mul(R->ax[2],p[2]))));
    v3 ra[3]={R->ax[0],R->ax[1],R->ax[2]};
    for(int c=0;c<3;c++) P->ax[c]=add(mul(ra[0],m[0][c]),add(mul(ra[1],m[1][c]),mul(ra[2],m[2][c])));
}
static void an_load_key(const short *v,float *p,float *q){
    for(int c=0;c<3;c++) p[c]=v[c]/100.f;
    float l=0; for(int c=0;c<4;c++){ q[c]=v[3+c]/100.f; l+=q[c]*q[c]; }
    l=fsqrt(l); if(l<1e-4f){ q[0]=q[1]=q[2]=0; q[3]=1; } else for(int c=0;c<4;c++) q[c]/=l;
}
/* the whole model in the pose at time t (1/100 s), blending the two nearest keys */
static void an_pose(const AnimData *a,const int *ids,float t){
    int k=0; while(k+1<a->nk && a->t[k+1]<=t) k++;
    int k2= k+1<a->nk ? k+1 : k;
    float f=0; if(k2!=k && a->t[k2]>a->t[k]) f=(t-a->t[k])/(float)(a->t[k2]-a->t[k]);
    f=f<0?0:f>1?1:f; f=f*f*(3-2*f);
    int r=ids[0];
    for(int p=1;p<a->np;p++){
        if(ids[p]<0) continue;
        float p1[3],q1[4],p2[3],q2[4]; an_load_key(a->v[k][p],p1,q1); an_load_key(a->v[k2][p],p2,q2);
        float d=q1[0]*q2[0]+q1[1]*q2[1]+q1[2]*q2[2]+q1[3]*q2[3]; if(d<0) for(int c=0;c<4;c++) q2[c]=-q2[c];
        float pp[3], qq[4], l=0;
        for(int c=0;c<3;c++) pp[c]=p1[c]+(p2[c]-p1[c])*f;
        for(int c=0;c<4;c++){ qq[c]=q1[c]+(q2[c]-q1[c])*f; l+=qq[c]*qq[c]; }
        l=fsqrt(l); if(l<1e-6f) l=1; for(int c=0;c<4;c++) qq[c]/=l;
        an_place(r,ids[p],pp,qq);
    }
}
/* ---- playing ---- */
static struct { int o,on; float t; int ids[AN_PARTS]; AnimData d; } an_run[MAX_ANIMS];
static int an_start(int o,int slot){
    int k=-1; for(int j=0;j<MAX_ANIMS;j++) if(an_run[j].o==o && an_run[j].d.np){ k=j; break; }
    if(k<0) for(int j=0;j<MAX_ANIMS;j++) if(!an_run[j].on){ k=j; break; }
    if(k<0) return -1;
    an_run[k].o=o;
    int m=obj[o].parent;
    if(m<0 || !an_parse(script_src[slot],&an_run[k].d) || an_run[k].d.nk<1){ an_run[k].d.np=0; return -1; }
    for(int p=0;p<an_run[k].d.np;p++) an_run[k].ids[p]= m>=0 ? an_find(m,an_run[k].d.name[p]) : -1;
    if(an_run[k].ids[0]<0){ an_run[k].d.np=0; return -1; }
    an_run[k].t=0; an_run[k].on=1; return k;
}
static void an_reset_runs(void){ for(int j=0;j<MAX_ANIMS;j++){ an_run[j].on=0; an_run[j].o=-1; an_run[j].d.np=0; } }
/* after the physics: moves the blocks of everything that is animating; 1 if anything moved */
static int anim_step(float dt){
    int any=0;
    for(int i=0;i<nobj;i++){
        if(!is_anim(i)) continue;
        Obj *b=&obj[i]; int want=b->playing || i==preview_anim;
        int k=-1; for(int j=0;j<MAX_ANIMS;j++) if(an_run[j].on && an_run[j].o==i) k=j;
        if(!want){ if(k>=0) an_run[k].on=0; continue; }
        if(k<0){ k=an_start(i,b->script); if(k<0){ if(i==preview_anim) preview_anim=-1; b->playing=0; continue; } }
        float end=(float)an_run[k].d.t[an_run[k].d.nk-1];
        an_run[k].t+=dt*100;
        if(an_run[k].t>=end){
            if((b->loop || i==preview_anim) && end>0) an_run[k].t-=end*(float)(int)(an_run[k].t/end);
            else { an_run[k].t=end; b->playing=0; an_run[k].on=0; }
        }
        an_pose(&an_run[k].d,an_run[k].ids,an_run[k].t); any=1;
    }
    if(any) refresh_objects();
    return any;
}
/* ---- the Animator in Studio ---- */
static int an_model_of(int sel_){                       /* the model an animation would belong to */
    if(sel_<0) return -1;
    if(obj[sel_].type==T_MODEL) return sel_;
    for(int p=obj[sel_].parent,n=0;p>=0 && n<nobj;p=obj[p].parent,n++) if(obj[p].type==T_MODEL) return p;
    return -1;
}
static int an_new(int model){
    an_msg=0;
    if(model<0){ an_msg="Select a model (or a block inside one) first. Edit > Group into model makes one."; return -1; }
    int parts=0; for(int i=0;i<nobj;i++) if(is_part(i) && under(i,model)) parts++;
    if(parts<2){ an_msg="The model needs at least two blocks: the first one stays still, the others move."; return -1; }
    int n=1;
    for(;;n++){
        char want[NAME_LEN]; char *p=an_put(want,"Animation "); p=an_putn(p,n); *p=0;
        int used=0; for(int i=0;i<nobj;i++) if(is_anim(i) && same_name(obj[i].name,want)) used=1;
        if(!used) break;
    }
    v3 at=obj[model].pos;
    if(!add_script(at)){ an_msg="Out of memory: no more objects fit."; return -1; }
    int a=sel; char nm[NAME_LEN]; for(int i=0;i<NAME_LEN;i++) nm[i]=0;
    char *p=an_put(nm,"Animation "); an_putn(p,n);
    for(int i=0;i<NAME_LEN;i++) obj[a].name[i]=nm[i];
    set_source(obj[a].script,"--ANIM (made by the Animator)\r\n--R \r\n");
    set_parent(a,model); an_cur=-1;
    return a;
}
/* makes sure a.np/names are set (first block = root); 0 with an_msg on a problem */
static int an_prepare(int a){
    an_msg=0;
    if(a<0 || !is_anim(a)){ an_msg="Select an Animation object first (Animator > New animation)."; return 0; }
    int m=obj[a].parent;
    if(m<0 || obj[m].type!=T_MODEL){ an_msg="The Animation must sit inside a model."; return 0; }
    an_parse(script_src[obj[a].script],&an_d);
    if(an_d.np<2){
        an_d.np=0; an_d.nk=0;
        for(int i=0;i<nobj;i++){
            if(!is_part(i) || !under(i,m)) continue;
            if(an_d.np>=AN_PARTS){ an_msg="Too many blocks: an animation can move up to 23 blocks."; return 0; }
            char s[NAME_LEN]; object_name(s,i);
            for(int q=0;q<an_d.np;q++) if(same_name(an_d.name[q],s)){ an_msg="Give every block in the model its own name first."; return 0; }
            for(int c=0;c<NAME_LEN;c++) an_d.name[an_d.np][c]=s[c];
            an_d.np++;
        }
        if(an_d.np<2){ an_msg="The model needs at least two blocks."; return 0; }
    }
    return 1;
}
static int an_ids(int m,int *ids){
    for(int p=0;p<an_d.np;p++){ ids[p]=an_find(m,an_d.name[p]); if(ids[p]<0){ an_msg="A block of this animation is missing or was renamed."; return 0; } }
    return 1;
}
static int an_take_key(int a,int k,int add_key){        /* saves the model's present pose as key k (or a new key) */
    if(!an_prepare(a)) return 0;
    int m=obj[a].parent, ids[AN_PARTS]; if(!an_ids(m,ids)) return 0;
    if(add_key){
        if(an_d.nk>=AN_KEYS){ an_msg="An animation holds at most 24 keyframes."; return 0; }
        k=an_d.nk; an_d.t[k]= k==0 ? 0 : an_d.t[k-1]+(int)(an_space*100+.5f); an_d.nk++;
    } else if(k<0 || k>=an_d.nk){ an_msg="No keyframe is shown."; return 0; }
    for(int p=1;p<an_d.np;p++) an_capture(ids[0],ids[p],an_d.v[k][p]);
    if(!an_write(obj[a].script,&an_d)){ an_msg="The animation is full. Use fewer blocks or keyframes."; return 0; }
    an_cur=k; return 1;
}
static int an_show(int a,int k){                         /* puts the model into key k */
    if(!an_prepare(a)) return 0;
    if(an_d.nk<1){ an_msg="This animation has no keyframes yet (Animator > Record keyframe)."; return 0; }
    k=k<0?an_d.nk-1:k>=an_d.nk?0:k;
    int m=obj[a].parent, ids[AN_PARTS]; if(!an_ids(m,ids)) return 0;
    an_pose(&an_d,ids,(float)an_d.t[k]); refresh_objects(); an_cur=k; return 1;
}
static int an_drop_last(int a){
    if(!an_prepare(a)) return 0;
    if(an_d.nk<1){ an_msg="Nothing to remove."; return 0; }
    an_d.nk--; if(!an_write(obj[a].script,&an_d)) return 0;
    an_cur=an_d.nk-1; return 1;
}
