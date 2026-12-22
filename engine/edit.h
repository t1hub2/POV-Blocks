/* Editor logic: the object tree, models, the gizmo, play physics and files.
   Included by core.h; has no operating system calls, so it can be tested anywhere. */

static int playing;
static int playing_view(void){ return playing; }
/* ---- the tree ---- */
/* picked objects that are not inside another picked object */
static int is_root_pick(int i){ return picked[i] && !(obj[i].parent>=0 && glow_chain(obj[i].parent)); }
static int count_roots(void){ int n=0; for(int i=0;i<nobj;i++) n+=is_root_pick(i); return n; }
/* display order: every object followed by what is inside it */
static int *order, *depth_of, *kid_first, *kid_next;
static int build_order(void){
    int top=-1, n=0, depth=0;
    for(int i=0;i<nobj;i++) kid_first[i]=-1;
    for(int i=nobj-1;i>=0;i--){
        int p=obj[i].parent;
        if(p<0){ kid_next[i]=top; top=i; } else { kid_next[i]=kid_first[p]; kid_first[p]=i; }
    }
    for(int i=top;i>=0 && n<nobj;){
        order[n]=i; depth_of[n]=depth; n++;
        if(kid_first[i]>=0){ i=kid_first[i]; depth++; continue; }
        while(i>=0 && kid_next[i]<0){ i=obj[i].parent; depth--; }
        if(i>=0) i=kid_next[i];
    }
    return n;
}
static int depth_in_tree(int i){ int n=0; for(;i>=0 && n<nobj;i=obj[i].parent) n++; return n; }
/* may i be placed inside p? */
static int can_hold(int p,int i){
    if(p<0) return 1;
    if(p>=nobj || obj[p].type==T_LIGHT || obj[p].type==T_SCRIPT || obj[p].type==T_SOUND || obj[p].type==T_DECAL || depth_in_tree(p)>=500) return 0;
    return !under(p,i);
}
static int set_parent(int i,int p){
    if(i<0 || i>=nobj || !can_hold(p,i)) return 0;
    obj[i].parent=p; refresh_objects(); return 1;
}
/* delete the marked objects; whatever is inside them must be marked too */
static void remove_marked(const unsigned char *gone){
    int *to=tmp_a, n=0;
    for(int i=0;i<nobj;i++) to[i]= gone[i] ? -1 : n++;
    for(int i=0;i<nobj;i++) if(!gone[i]){
        Obj o=obj[i]; if(o.parent>=0) o.parent=to[o.parent];
        obj[to[i]]=o;
    }
    nobj=n; select_only(-1); refresh_objects();
}
static int delete_selected(void){
    unsigned char *gone=mark_a; int any=0;
    for(int i=0;i<nobj;i++){ gone[i]=(unsigned char)glow_chain(i); any|=gone[i]; }
    if(any) remove_marked(gone);
    return any;
}
/* an unused slot for a script's text, or -1 */
static int free_script(void){
    for(int s=0;s<nobj+1;s++) slot_used[s]=0;
    for(int i=0;i<nobj;i++) if(obj[i].script>=0 && obj[i].script<=nobj) slot_used[obj[i].script]=1;
    int s=0; while(slot_used[s]) s++;
    return s<MAXSCRIPT && reserve_scripts(s+1) ? s : -1;
}
static int free_scripts(void){ int n=MAXSCRIPT; for(int i=0;i<nobj;i++) n-=obj[i].script>=0; return n; }
static const char NEW_SCRIPT[]="-- Runs when you press Play.\r\n-- self is the object this script is inside.\r\nwhile true do\r\n    turn(self, \"y\", 3)\r\n    wait()\r\nend\r\n";
static void set_source(int slot,const char *text){
    int i=0; for(;text[i] && i<SRC_MAX-1;i++) script_src[slot][i]=text[i];
    while(i<SRC_MAX) script_src[slot][i++]=0;
}
/* a new Script object gets a slot and a small example; 0 if there is no room */
static int add_script(v3 pos){
    int s=free_script();
    if(s<0 || !add_object(T_SCRIPT,pos,V(.3f,.3f,.3f))) return 0;
    obj[sel].script=s; set_source(s,NEW_SCRIPT);
    return 1;
}
/* copies every selected object with its contents; the copies become the selection */
static int duplicate_selected(void){
    int need=0, old=nobj, main_=-1, scripts=0, top=0;
    for(int i=0;i<old;i++) need+=glow_chain(i);
    if(!need || !reserve(old+need)) return 0;
    int *to=tmp_a; unsigned char *mark=mark_a, *root=mark_b;
    for(int i=0;i<old;i++){
        mark[i]=(unsigned char)glow_chain(i); root[i]=(unsigned char)is_root_pick(i);
        scripts+=mark[i] && obj[i].script>=0;
        if(obj[i].script+1>top) top=obj[i].script+1;
    }
    if(top+scripts>MAXSCRIPT || !reserve_scripts(top+scripts)) return 0;
    int n=old;
    for(int i=0;i<old;i++) if(mark[i]) to[i]=n++;
    for(int i=0;i<old;i++) if(mark[i]){
        Obj o=obj[i];
        o.id=++next_id[o.type];
        if(o.parent>=0 && mark[o.parent]) o.parent=to[o.parent];
        o.pos=add(o.pos,V(1.5f,0,0));
        if(o.script>=0){ set_source(top,script_src[o.script]); o.script=top++; }   /* copies get slots of their own */
        obj[to[i]]=o;
    }
    nobj=n; select_only(-1);
    for(int i=0;i<old;i++) if(root[i]){ picked[to[i]]=1; if(main_<0) main_=to[i]; }
    sel=main_; refresh_objects();
    return 1;
}
/* Ctrl+G: put the selection into a new model */
static int group_selected(void){
    int n=0, parent=-2;
    if(!reserve(nobj+1)) return 0;
    unsigned char *root=mark_a;
    for(int i=0;i<nobj;i++){
        root[i]=(unsigned char)is_root_pick(i);
        if(!root[i]) continue;
        n++;
        if(parent==-2) parent=obj[i].parent; else if(parent!=obj[i].parent) parent=-1;
    }
    if(!n) return 0;
    int m=nobj;
    add_object(T_MODEL,V(0,0,0),V(.5f,.5f,.5f));
    obj[m].parent=parent;
    for(int i=0;i<m;i++) if(root[i]) obj[i].parent=m;
    refresh_objects();
    return 1;
}
/* Ctrl+U: selected models are opened up and removed */
static int ungroup_selected(void){
    unsigned char *gone=mark_a, *freed=mark_b; int any=0;
    for(int i=0;i<nobj;i++){ gone[i]=(unsigned char)(picked[i] && obj[i].type==T_MODEL); any|=gone[i]; freed[i]=0; }
    if(!any) return 0;
    for(int i=0;i<nobj;i++){
        int p=obj[i].parent;
        for(int n=0;p>=0 && gone[p] && n<nobj;n++){ p=obj[p].parent; freed[i]=1; }
        if(!gone[i]) obj[i].parent=p;
    }
    int to=0, first=-1; unsigned char *keep=mark_c;
    for(int i=0;i<nobj;i++) if(!gone[i]) keep[to++]=freed[i];
    remove_marked(gone);
    for(int i=0;i<nobj;i++) if(keep[i]){ picked[i]=1; if(first<0) first=i; }
    sel=first;
    return 1;
}
/* A click on part i. The first click picks the outermost model around it; clicking
   again steps one level inside, so the contents of a model can be edited. */
static void click_object(int i,int toggle){
    if(i<0){ if(!toggle) select_only(-1); return; }
    int *chain=tmp_a, n=0;                      /* i, then the models around it, inner to outer */
    chain[n++]=i;
    for(int p=obj[i].parent,k=0;p>=0 && k<nobj && n<nobj;p=obj[p].parent,k++) if(obj[p].type==T_MODEL) chain[n++]=p;
    int at=n-1;                                  /* outermost */
    for(int k=n-1;k>0;k--) if(sel>=0 && under(sel,chain[k])) at=k-1;   /* already working inside it */
    int to=chain[at];
    if(!toggle){ select_only(to); return; }
    /* Ctrl+click adds or removes at the level you are working on */
    for(int k=0;k<n;k++) if(picked[chain[k]]){ picked[chain[k]]=0; if(sel==chain[k]){ sel=-1; for(int j=0;j<nobj;j++) if(picked[j]) sel=j; } return; }
    picked[to]=1; sel=to;
}
/* a loose light has no surface; this finds it under the mouse (960x540) */
static int pick(float sx,float sy){
    setup_frame();
    for(int i=0;i<nobj;i++) if(obj[i].type==T_LIGHT && obj[i].parent<0){
        float x,y;
        if(project(obj[i].pos,&x,&y) && fabs_(x-sx*960)<14 && fabs_(y-sy*540)<14) return i;
    }
    float u=(sx-.5f)*1.15f, v=(.5f-sy)*1.15f*9.f/16.f;
    v3 d=norm(add(cam_f,add(mul(cam_r,u),mul(cam_u,v))));
    Hit h; scene(cam_o,d,&h); float mt;
    if((world&P_HILLS) && h.id>=0 && mountain(cam_o,d,h.t,&mt)) return -1;
    return h.id;
}

/* ---- gizmo ---- */
/* the box the handles sit on: one part uses its own axes, anything larger uses world axes */
static struct { v3 pos,half,ax[3]; int single; } fr;
static int *target;
static v3 axis_vec(int a){ return V(a==0,a==1,a==2); }
static void frame_update(void){
    if(sel<0) return;
    int parts=0, only=-1;
    v3 a=V(1e9f,1e9f,1e9f), z=V(-1e9f,-1e9f,-1e9f);
    for(int i=0;i<nobj;i++){
        target[i]=glow_chain(i);
        if(!target[i] || !is_part(i)) continue;
        parts++; only=i;
        v3 c=obj[i].pos, e=extent(&obj[i]);
        a=V(fmin_(a.x,c.x-e.x),fmin_(a.y,c.y-e.y),fmin_(a.z,c.z-e.z));
        z=V(fmax_(z.x,c.x+e.x),fmax_(z.y,c.y+e.y),fmax_(z.z,c.z+e.z));
    }
    fr.single = parts==1 && only==sel && count_roots()==1;
    if(fr.single){
        fr.pos=obj[sel].pos; fr.half=obj[sel].half;
        for(int k=0;k<3;k++) fr.ax[k]=obj[sel].ax[k];
        return;
    }
    for(int k=0;k<3;k++) fr.ax[k]=axis_vec(k);
    if(parts){ fr.pos=mul(add(a,z),.5f); fr.half=mul(sub(z,a),.5f); }
    else { fr.pos=obj[sel].pos; fr.half=V(.3f,.3f,.3f); }
}
static float gizmo_size(void){ v3 q=sub(fr.pos,cam_o); return fmax_(fsqrt(dot(q,q))*.17f,.6f); }
static v3 ring_point(int axis,int k,float r){
    float a=k*(6.2831853f/48), c=fcos(a)*r, s=fsin(a)*r;
    return add(fr.pos, axis==0?V(0,c,s):axis==1?V(c,0,s):V(c,s,0));
}
static float seg_dist(float px,float py,float ax,float ay,float bx,float by){
    float dx=bx-ax, dy=by-ay, t=((px-ax)*dx+(py-ay)*dy)/(dx*dx+dy*dy+1e-6f);
    t=fmin_(fmax_(t,0),1);
    float u=ax+dx*t-px, v=ay+dy*t-py; return fsqrt(u*u+v*v);
}
/* scale handles: one per side. face 0..5 = +x -x +y -y +z -z */
static float half_of(v3 h,int a){ return a==0?h.x:a==1?h.y:h.z; }
static v3 face_dir(int f){ return mul(fr.ax[f/2],(f&1)?-1.f:1.f); }
static v3 face_point(int f){ return add(fr.pos,mul(face_dir(f),half_of(fr.half,f/2))); }
static v3 knob_point(int f){ return add(face_point(f),mul(face_dir(f),gizmo_size()*.45f)); }
static int scale_hit(float mx,float my){
    float best=16; int found=-1;
    for(int f=0;f<6;f++){
        float x0,y0,x1,y1;
        if(!project(face_point(f),&x0,&y0) || !project(knob_point(f),&x1,&y1)) continue;
        float knob=fsqrt((mx-x1)*(mx-x1)+(my-y1)*(my-y1))-5;            /* the knob wins over the stalk */
        float d=fmin_(knob,seg_dist(mx,my,x0,y0,x1,y1)+4);
        if(d<best){ best=d; found=f; }
    }
    return found;
}
/* which axis (or side, when scaling) is under the mouse (960x540 coordinates), or -1 */
static int gizmo_hit(float mx,float my){
    if(sel<0) return -1;
    setup_frame(); frame_update();
    if(tool_mode==2) return scale_hit(mx,my);
    float len=gizmo_size(), best=14; int found=-1;
    for(int a=0;a<3;a++){
        float x0,y0,x1,y1;
        if(!tool_mode){
            if(!project(add(fr.pos,mul(axis_vec(a),len*.2f)),&x0,&y0) || !project(add(fr.pos,mul(axis_vec(a),len*1.1f)),&x1,&y1)) continue;
            float d=seg_dist(mx,my,x0,y0,x1,y1); if(d<best){ best=d; found=a; }
        } else for(int k=0;k<48;k++){
            if(!project(ring_point(a,k,len),&x0,&y0) || !project(ring_point(a,k+1,len),&x1,&y1)) continue;
            float d=seg_dist(mx,my,x0,y0,x1,y1); if(d<best){ best=d; found=a; }
        }
    }
    return found;
}
static struct { int axis,single; float mx,my,sx,sy,ang,total; v3 pos,half,ax[3]; } grab={-1};
static Obj *grabbed;                             /* everything as it was when the drag began */
static int gizmo_begin(float mx,float my){
    int a=gizmo_hit(mx,my);
    grab.axis=a;
    if(a<0) return 0;
    grab.mx=mx; grab.my=my; grab.pos=fr.pos; grab.half=fr.half; grab.single=fr.single; grab.total=0;
    for(int i=0;i<3;i++) grab.ax[i]=fr.ax[i];
    for(int i=0;i<nobj;i++) grabbed[i]=obj[i];
    float x0=0,y0=0,x1=0,y1=0;
    if(tool_mode==2){ project(face_point(a),&x0,&y0); project(add(face_point(a),face_dir(a)),&x1,&y1); }
    else { project(fr.pos,&x0,&y0); project(add(fr.pos,axis_vec(a)),&x1,&y1); }
    grab.sx=x1-x0; grab.sy=y1-y0;                          /* screen pixels per world unit */
    grab.ang=atan2_(my-y0,mx-x0);
    return 1;
}
static int in_bounds(v3 p){ return fabs_(p.x)<=MAXPOS && fabs_(p.y)<=MAXPOS && fabs_(p.z)<=MAXPOS; }
static void gizmo_drag(float mx,float my,int both_sides){
    if(grab.axis<0 || sel<0) return;
    float len2=grab.sx*grab.sx+grab.sy*grab.sy;
    if(tool_mode==2){
        if(len2<25) return;                                /* side faces straight at the camera */
        float pull=((mx-grab.mx)*grab.sx+(my-grab.my)*grab.sy)/len2;     /* how far the side moved */
        int a=grab.axis/2;
        v3 dir=mul(grab.ax[a],(grab.axis&1)?-1.f:1.f);
        float old=half_of(grab.half,a);
        float want=old+(both_sides?pull:pull*.5f);
        if(grab.single){                                   /* one part: stretch along its own axis */
            float now=fmin_(fmax_(want,.1f),MAXHALF);
            float h[3]={grab.half.x,grab.half.y,grab.half.z}; h[a]=now;
            obj[sel].half=V(h[0],h[1],h[2]);
            obj[sel].pos= both_sides ? grabbed[sel].pos : add(grabbed[sel].pos,mul(dir,now-old));   /* opposite side stays put */
        } else {                                           /* several: grow or shrink them all alike */
            float s=fmax_(want,.05f)/fmax_(old,.05f), lo=0, hi=1e9f;
            for(int i=0;i<nobj;i++) if(target[i] && is_part(i)){
                v3 h=grabbed[i].half;
                lo=fmax_(lo,.1f/fmin_(h.x,fmin_(h.y,h.z))); hi=fmin_(hi,MAXHALF/fmax_(h.x,fmax_(h.y,h.z)));
            }
            s=fmin_(fmax_(s,lo),hi);
            v3 anchor= both_sides ? grab.pos : sub(grab.pos,mul(dir,old));
            for(int i=0;i<nobj;i++) if(target[i] && !in_bounds(add(anchor,mul(sub(grabbed[i].pos,anchor),s)))) return;
            for(int i=0;i<nobj;i++) if(target[i]){
                obj[i].pos=add(anchor,mul(sub(grabbed[i].pos,anchor),s));
                if(is_part(i)) obj[i].half=mul(grabbed[i].half,s);
            }
        }
    } else if(!tool_mode){
        if(len2<25) return;                                /* axis points straight at the camera */
        float by=((mx-grab.mx)*grab.sx+(my-grab.my)*grab.sy)/len2;
        v3 delta=sub(clamp_pos(add(grab.pos,mul(axis_vec(grab.axis),by))),grab.pos);
        if(!by) delta=V(0,0,0);
        delta=mul(axis_vec(grab.axis),dot(delta,axis_vec(grab.axis)));     /* never drift sideways */
        for(int i=0;i<nobj;i++) if(target[i] && !in_bounds(add(grabbed[i].pos,delta))) return;
        for(int i=0;i<nobj;i++) if(target[i]) obj[i].pos=add(grabbed[i].pos,delta);
    } else {
        float x0=0,y0=0; project(grab.pos,&x0,&y0);
        float a=atan2_(my-y0,mx-x0), step=a-grab.ang;
        if(step>3.1415927f) step-=6.2831853f;
        if(step<-3.1415927f) step+=6.2831853f;
        grab.ang=a; grab.total+=step;
        float toward=dot(axis_vec(grab.axis),sub(cam_o,grab.pos));
        float turn= toward>0 ? grab.total : -grab.total;
        float c=fcos(turn), s=fsin(turn);
        for(int i=0;i<nobj;i++) if(target[i] && !in_bounds(add(grab.pos,turned(sub(grabbed[i].pos,grab.pos),grab.axis,c,s)))) return;
        for(int i=0;i<nobj;i++) if(target[i]){
            obj[i].pos=add(grab.pos,turned(sub(grabbed[i].pos,grab.pos),grab.axis,c,s));
            for(int k=0;k<3;k++) obj[i].ax[k]=turned(grabbed[i].ax[k],grab.axis,c,s);
        }
    }
    refresh_objects();
}
static void line2d(unsigned *fb,int stride,int w,int h,float x0,float y0,float x1,float y1,unsigned col,float thick){
    float k=w/960.f; x0*=k; y0*=k; x1*=k; y1*=k;
    float r=fmax_(thick*k*.5f,.7f);
    int minx=ifloor(fmax_(fmin_(x0,x1)-r,0)), maxx=ifloor(fmin_(fmax_(x0,x1)+r,w-1.f));
    int miny=ifloor(fmax_(fmin_(y0,y1)-r,0)), maxy=ifloor(fmin_(fmax_(y0,y1)+r,h-1.f));
    if(maxx-minx>w || maxy-miny>h) return;
    for(int y=miny;y<=maxy;y++) for(int x=minx;x<=maxx;x++)
        if(seg_dist(x+.5f,y+.5f,x0,y0,x1,y1)<=r) fb[y*stride+x]=col;
}
static void line3d(unsigned *fb,int stride,int w,int h,v3 a,v3 b,unsigned col,float thick){
    float za=dot(sub(a,cam_o),cam_f), zb=dot(sub(b,cam_o),cam_f), near=.35f, x0,y0,x1,y1;
    if(za<near && zb<near) return;
    if(za<near) a=add(a,mul(sub(b,a),(near-za)/(zb-za)));
    else if(zb<near) b=add(b,mul(sub(a,b),(near-zb)/(za-zb)));
    if(project(a,&x0,&y0) && project(b,&x1,&y1)) line2d(fb,stride,w,h,x0,y0,x1,y1,col,thick);
}
/* the first spawn point is the one that counts, or -1 */
static int spawn_pad(void){ for(int i=0;i<nobj;i++) if(obj[i].spawn && is_part(i)) return i; return -1; }
/* the level direction a spawn point faces (its own x axis) */
static v3 pad_facing(const Obj *b){
    v3 a=b->ax[0]; a.y=0;
    if(dot(a,a)<.01f){ a=b->ax[1]; a.y=0; }          /* tipped on its side */
    return norm(a);
}
static void draw_gizmo(unsigned *fb,int stride,int w,int h){
    /* an arrow on each spawn point shows which way the human will face */
    for(int i=0;i<nobj;i++) if(obj[i].spawn && is_part(i)){
        const Obj *b=&obj[i];
        v3 f=pad_facing(b), s=V(-f.z,0,f.x), c=add(b->pos,V(0,extent(b).y+.03f,0));
        float len=fmin_(fmin_(b->half.x,b->half.z),4)*.8f;
        v3 tip=add(c,mul(f,len)), neck=add(c,mul(f,len*.2f));
        line3d(fb,stride,w,h,sub(c,mul(f,len*.8f)),tip,0xF4F4F4,3);
        line3d(fb,stride,w,h,add(neck,mul(s,len*.5f)),tip,0xF4F4F4,3);
        line3d(fb,stride,w,h,sub(neck,mul(s,len*.5f)),tip,0xF4F4F4,3);
    }
    /* lights that are not inside a part do nothing; show where they are */
    for(int i=0;i<nobj;i++) if(obj[i].type==T_LIGHT && (obj[i].parent<0 || !is_part(obj[i].parent))){
        float x,y;
        if(!project(obj[i].pos,&x,&y)) continue;
        unsigned col= picked[i] ? 0xFFE020 : 0xB0B0B0;
        for(int k=0;k<8;k++){ float a=k*.7853982f; line2d(fb,stride,w,h,x+fcos(a)*7,y+fsin(a)*7,x+fcos(a)*13,y+fsin(a)*13,col,2.5f); }
        line2d(fb,stride,w,h,x,y,x,y,col,9);
    }
    if(sel<0) return;
    int shown=0; for(int i=0;i<nobj;i++) shown|=picked[i] && obj[i].type!=T_SCRIPT;
    if(!shown) return;                                /* a script has no place of its own */
    frame_update();
    /* outline of the selection's box */
    for(int e=0;e<12;e++){
        int a=e/4, u=(a+1)%3, v=(a+2)%3;
        float half[3]={fr.half.x,fr.half.y,fr.half.z};
        v3 c=add(fr.pos,add(mul(fr.ax[u],(e&1)?half[u]:-half[u]),mul(fr.ax[v],(e&2)?half[v]:-half[v])));
        line3d(fb,stride,w,h,sub(c,mul(fr.ax[a],half[a])),add(c,mul(fr.ax[a],half[a])),0xFFFFFF,1.4f);
    }
    float len=gizmo_size();
    static const unsigned COL[3]={0xF03030,0x30D040,0x3070FF};
    if(tool_mode==2){
        for(int f=0;f<6;f++){
            unsigned col= grab.axis==f ? 0xFFE020 : COL[f/2];
            line3d(fb,stride,w,h,face_point(f),knob_point(f),col,4);
            float x,y;
            if(project(knob_point(f),&x,&y)) line2d(fb,stride,w,h,x,y,x,y,col,18);     /* round knob */
        }
        return;
    }
    for(int a=0;a<3;a++){
        unsigned col= grab.axis==a ? 0xFFE020 : COL[a];
        if(tool_mode) for(int k=0;k<48;k++) line3d(fb,stride,w,h,ring_point(a,k,len),ring_point(a,k+1,len),col,3.5f);
        else {
            v3 d=axis_vec(a), tip=add(fr.pos,mul(d,len*1.15f)), base=add(fr.pos,mul(d,len*.88f));
            line3d(fb,stride,w,h,fr.pos,base,col,4);
            v3 s1=axis_vec((a+1)%3), s2=axis_vec((a+2)%3);
            for(int k=0;k<8;k++){                          /* arrow head: a small cone of lines */
                float an=k*.7853982f;
                v3 rim=add(base,add(mul(s1,fcos(an)*len*.09f),mul(s2,fsin(an)*len*.09f)));
                line3d(fb,stride,w,h,rim,tip,col,3);
                line3d(fb,stride,w,h,base,rim,col,3);
            }
        }
    }
}

/* ---- play mode ----
   Each top-level object and everything inside it moves as one rigid piece. A piece
   with any anchored part stays put. Parts with CanCollide off pass through everything.
   Loose pieces fall, are stopped by solid things and can be pushed. Nothing tips over
   or rolls. */
static Obj *saved;
static Lighting saved_lit;
static int playing_view(void);
/* ---- solid collisions ----
   Blocks (and, near enough, balls, cylinders and cones) collide as boxes turned any
   way; wedges collide with their real slope, so they work as ramps. */
#define TOUCH .006f             /* overlap that still counts as just touching */
#define STEP .55f               /* how high a walking thing can step up */
static int root_of(int i){ for(int n=0;obj[i].parent>=0 && n<nobj;n++) i=obj[i].parent; return i; }
/* every member of the top-level piece r (nothing when r is not top-level) */
#define FOR_BODY(i,r) for(int i=body_first[r];i>=0;i=body_next[i])
/* a piece with any anchored part never moves by itself */
static int body_fixed(int r){
    FOR_BODY(i,r) if(is_part(i) && obj[i].anchored) return 1;
    return 0;
}
typedef struct { v3 v[8],fn[4],ed[4],c,half,ax[3]; int nv,nf,ne; float r; } Hull;
/* a ball that is about as wide as it is tall collides as a true sphere */
static int is_round(const Obj *b){
    v3 h=b->half;
    return b->type==BALL && fmax_(h.x,fmax_(h.y,h.z))<=fmin_(h.x,fmin_(h.y,h.z))*1.15f;
}
static void hull_of(const Obj *b,Hull *h){
    v3 x=mul(b->ax[0],b->half.x), y=mul(b->ax[1],b->half.y), z=mul(b->ax[2],b->half.z);
    h->nv=0; h->r=0; h->c=b->pos; h->half=b->half;
    for(int k=0;k<3;k++) h->ax[k]=b->ax[k];
    if(is_round(b)){
        h->r=(b->half.x+b->half.y+b->half.z)/3; h->v[0]=b->pos; h->nv=1; h->nf=h->ne=0;
        return;
    }
    for(int i=0;i<8;i++){
        if(b->type==WEDGE && (i&2) && !(i&4)) continue;          /* the missing top edge */
        h->v[h->nv++]=add(b->pos,add((i&1)?x:mul(x,-1),add((i&2)?y:mul(y,-1),(i&4)?z:mul(z,-1))));
    }
    for(int k=0;k<3;k++) h->fn[k]=h->ed[k]=b->ax[k];
    h->nf=h->ne=3;
    if(b->type==WEDGE){
        h->fn[3]=norm(sub(mul(b->ax[1],1/b->half.y),mul(b->ax[2],1/b->half.z))); h->nf=4;
        h->ed[3]=norm(add(y,z)); h->ne=4;
    }
}
static v3 cross_(v3 a,v3 b){ return V(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x); }
/* the point of a box (or of a sphere's centre) closest to p */
static v3 closest(const Hull *o,v3 p){
    if(o->r>0) return o->c;
    v3 q=o->c, d=sub(p,o->c);
    float h[3]={o->half.x,o->half.y,o->half.z};
    for(int k=0;k<3;k++) q=add(q,mul(o->ax[k],fmin_(fmax_(dot(d,o->ax[k]),-h[k]),h[k])));
    return q;
}
/* How far a (shifted by `by`) reaches into b: 0 or less means apart. When they do
   overlap, *normal is the shortest way out, pointing from b towards a. */
static float depth_into(const Hull *a,v3 by,const Hull *b,v3 *normal){
    float least=1e9f;
    int faces=a->nf+b->nf, edges=a->ne*b->ne;
    int axes=faces+edges+(a->r>0 || b->r>0);
    for(int k=0;k<axes;k++){
        v3 n;
        if(k<a->nf) n=a->fn[k];
        else if(k<faces) n=b->fn[k-a->nf];
        else if(k<faces+edges){
            int e=k-faces;
            n=cross_(a->ed[e/b->ne],b->ed[e%b->ne]);
            if(dot(n,n)<1e-4f) continue;                          /* parallel edges */
            n=norm(n);
        } else {                                                   /* from a ball to the nearest point */
            n= a->r>0 ? sub(add(a->c,by),closest(b,add(a->c,by))) : sub(closest(a,sub(b->c,by)),sub(b->c,by));
            if(dot(n,n)<1e-8f) continue;
            n=norm(n);
        }
        float amin=1e9f, amax=-1e9f, bmin=1e9f, bmax_=-1e9f, off=dot(by,n);
        for(int i=0;i<a->nv;i++){ float d=dot(a->v[i],n); amin=fmin_(amin,d); amax=fmax_(amax,d); }
        for(int i=0;i<b->nv;i++){ float d=dot(b->v[i],n); bmin=fmin_(bmin,d); bmax_=fmax_(bmax_,d); }
        amin-=a->r; amax+=a->r; bmin-=b->r; bmax_+=b->r;
        float below=amax+off-bmin, above=bmax_-(amin+off);
        float over=fmin_(below,above);
        if(over<=0) return over;
        if(over<least){ least=over; if(normal) *normal= below<above ? mul(n,-1) : n; }
    }
    return least;
}
/* top of the ground or water under a part's footprint, -1000 over the void */
static float floor_under(v3 c,v3 e){
    float best=-1000;
    for(int k=0;k<5;k++){
        float x=c.x+(k==0?0:(k&1)?e.x*.9f:-e.x*.9f), z=c.z+(k==0?0:k<3?e.z*.9f:-e.z*.9f);
        if(fabs_(x)>MX || z<Z0 || z>Z1) continue;
        best=fmax_(best,ground_at(x,z));
    }
    return best;
}
static int *near_ids, nnear;
/* the box around the solid parts of piece r, stretched to cover it shifted by `by` */
static int body_box(int r,v3 by,v3 *lo,v3 *hi){
    int any=0;
    *lo=V(1e9f,1e9f,1e9f); *hi=V(-1e9f,-1e9f,-1e9f);
    FOR_BODY(m,r){
        if(!is_part(m) || !obj[m].collide) continue;
        v3 e=extent(&obj[m]), c=obj[m].pos; any=1;
        *lo=V(fmin_(lo->x,c.x-e.x),fmin_(lo->y,c.y-e.y),fmin_(lo->z,c.z-e.z)); *hi=V(fmax_(hi->x,c.x+e.x),fmax_(hi->y,c.y+e.y),fmax_(hi->z,c.z+e.z));
    }
    *lo=add(*lo,V(fmin_(by.x,0)-.05f,fmin_(by.y,0)-.05f,fmin_(by.z,0)-.05f));
    *hi=add(*hi,V(fmax_(by.x,0)+.05f,fmax_(by.y,0)+.05f,fmax_(by.z,0)+.05f));
    return any;
}
/* the solid parts of other pieces that piece r could touch while moving by `by` */
static void gather(int r,v3 by){
    v3 lo,hi;
    nnear=0;
    if(!body_box(r,by,&lo,&hi)) return;
    for(int k=0;k<ngeo;k++){
        int o=geo[k]; const Obj *b=&obj[o];
        if(!b->collide) continue;
        v3 q=b->pos; float s=b->bound*1.01f;
        if(q.x+s<lo.x || q.x-s>hi.x || q.y+s<lo.y || q.y-s>hi.y || q.z+s<lo.z || q.z-s>hi.z) continue;
        v3 f=extent(b);
        if(q.x+f.x<lo.x || q.x-f.x>hi.x || q.y+f.y<lo.y || q.y-f.y>hi.y || q.z+f.z<lo.z || q.z-f.z>hi.z) continue;
        if(root_of(o)!=r) near_ids[nnear++]=o;
    }
}
/* Would piece r, now shifted by `from`, be pushing further into something if it were
   shifted by `to` instead? Returns the part in the way, -2 for the ground, -1 if free.
   Things that already overlap may still move apart or slide. */
static int in_near(int r,v3 from,v3 to){
    FOR_BODY(m,r){
        if(!is_part(m) || !obj[m].collide) continue;
        v3 e=extent(&obj[m]), c=add(obj[m].pos,to), was=add(obj[m].pos,from);
        float g=floor_under(c,e);
        if(g>-100 && was.y>g){
            float now=g-(c.y-e.y);
            if(now>TOUCH && now>fmax_(floor_under(was,e),g-1000)-(was.y-e.y)+1e-4f) return -2;
        }
        Hull a; int made=0;
        for(int k=0;k<nnear;k++){
            int o=near_ids[k];
            v3 f=extent(&obj[o]), q=obj[o].pos;
            if(fabs_(q.x-c.x)>=e.x+f.x || fabs_(q.y-c.y)>=e.y+f.y || fabs_(q.z-c.z)>=e.z+f.z) continue;
            if(!made){ hull_of(&obj[m],&a); made=1; }
            Hull b; hull_of(&obj[o],&b);
            float now=depth_into(&a,to,&b,0);
            if(now>TOUCH && now>depth_into(&a,from,&b,0)+1e-4f) return o;
        }
    }
    return -1;
}
static int in_way(int r,v3 from,v3 to){
    v3 span=V(fabs_(to.x)>fabs_(from.x)?to.x:from.x, fabs_(to.y)>fabs_(from.y)?to.y:from.y, fabs_(to.z)>fabs_(from.z)?to.z:from.z);
    gather(r,span);
    return in_near(r,from,to);
}
static float *vel, *roll_x, *roll_z;            /* falling speed; rolling speed of loose balls */
static int lone_ball(int r){
    if(!is_part(r) || !is_round(&obj[r]) || !obj[r].collide) return 0;
    FOR_BODY(i,r) if(i!=r && is_part(i)) return 0;
    return 1;
}
static void shift_body(int r,v3 by){
    FOR_BODY(i,r){
        v3 p=add(obj[i].pos,by);
        obj[i].pos=V(fmin_(fmax_(p.x,-8000),8000),fmin_(fmax_(p.y,-8000),8000),fmin_(fmax_(p.z,-8000),8000));
    }
}
/* the deepest overlap piece r has with anything else */
static float overlap_sum(int r){
    float most=0;
    gather(r,V(0,0,0));
    FOR_BODY(m,r){
        if(!is_part(m) || !obj[m].collide) continue;
        v3 e=extent(&obj[m]), c=obj[m].pos;
        Hull a; int made=0;
        for(int k=0;k<nnear;k++){
            int o=near_ids[k];
            v3 f=extent(&obj[o]), q=obj[o].pos;
            if(fabs_(q.x-c.x)>=e.x+f.x || fabs_(q.y-c.y)>=e.y+f.y || fabs_(q.z-c.z)>=e.z+f.z) continue;
            if(!made){ hull_of(&obj[m],&a); made=1; }
            Hull b; hull_of(&obj[o],&b);
            most=fmax_(most,depth_into(&a,V(0,0,0),&b,0));
        }
    }
    return most;
}
static void square_up(Obj *b){                    /* keep the axes square however long it spins */
    v3 x=norm(b->ax[0]), y=norm(sub(b->ax[1],mul(x,dot(x,b->ax[1]))));
    b->ax[0]=x; b->ax[1]=y; b->ax[2]=cross_(x,y);
}
static Obj *unturned;
/* turn piece r about its own middle; if that would push it into something it is
   nudged clear, and if there is no clear spot it does not turn. Returns 1 if turned. */
static int turn_solid(int r,int axis,float c,float s){
    float before=overlap_sum(r);
    refresh_objects();
    v3 mid=obj[r].pos;
    FOR_BODY(i,r){
        Obj *b=&obj[i]; unturned[i]=*b;
        b->pos=add(mid,turned(sub(b->pos,mid),axis,c,s));
        for(int k=0;k<3;k++) b->ax[k]=turned(b->ax[k],axis,c,s);
        square_up(b);
    }
    if(overlap_sum(r)<=before+TOUCH) return 1;
    static const float D[8][2]={{1,0},{-1,0},{0,1},{0,-1},{.7f,.7f},{-.7f,.7f},{.7f,-.7f},{-.7f,-.7f}};
    for(int far_=1;far_<=4;far_++) for(int k=0;k<8;k++){
        v3 by=V(D[k][0]*far_*.15f,0,D[k][1]*far_*.15f);
        shift_body(r,by);
        if(overlap_sum(r)<=before+TOUCH) return 1;
        shift_body(r,mul(by,-1));
    }
    FOR_BODY(i,r) obj[i]=unturned[i];
    return 0;
}
static void jump_body(int r,float speed){
    if(!body_fixed(r) && vel[r]<.5f && vel[r]>-1.5f && in_way(r,V(0,0,0),V(0,-.07f,0))!=-1) vel[r]=fmin_(fmax_(speed,0),30);
}
/* Move piece r by `by` in small steps, stopping at the first thing in the way.
   Returns the share of the move that was made (0 to 1); *hit says what stopped it. */
static float sweep(int r,v3 by,int *hit){
    float len=fsqrt(dot(by,by));
    *hit=-1;
    if(len<1e-6f) return 1;
    int n=(int)(len/.12f)+1; if(n>160) n=160;
    float done=0;
    gather(r,by);                                 /* only this piece moves during the sweep */
    for(int s=1;s<=n;s++){
        float t=(float)s/n;
        int o=in_near(r,V(0,0,0),mul(by,t-done));
        if(o!=-1){
            float lo=done, hi=t;
            for(int i=0;i<7;i++){
                float mid=(lo+hi)*.5f;
                if(in_near(r,V(0,0,0),mul(by,mid-done))==-1) lo=mid; else hi=mid;
            }
            if(lo>done){ shift_body(r,mul(by,lo-done)); done=lo; }
            *hit=o; return done;
        }
        shift_body(r,mul(by,t-done)); done=t;
    }
    return 1;
}
/* sideways movement: push loose things, step up small ledges */
static float walk(int r,v3 by,int depth){
    int hit;
    float done=sweep(r,by,&hit);
    if(hit==-1) return 1;
    v3 rest=mul(by,1-done);
    if(hit>=0 && depth<3){
        int other=root_of(hit);
        if(!body_fixed(other) && walk(other,rest,depth+1)>0){
            if(lone_ball(other)){ v3 d=norm(rest); roll_x[other]=d.x*5; roll_z[other]=d.z*5; }
            int h2; float more=sweep(r,rest,&h2);
            done+=(1-done)*more; rest=mul(rest,1-more);
            if(h2==-1) return 1;
        }
    }
    int below;
    float down=sweep(r,V(0,-.06f,0),&below);
    shift_body(r,V(0,.06f*down,0));
    /* only low things can be stepped onto (slopes can be walked up); without this
       a round head would let him climb walls */
    if(hit>=0 && obj[hit].type!=WEDGE && obj[hit].ax[1].y>.98f){
        float low=1e9f;
        FOR_BODY(i,r) if(is_part(i) && obj[i].collide) low=fmin_(low,obj[i].pos.y-extent(&obj[i]).y);
        if(obj[hit].pos.y+extent(&obj[hit]).y>low+STEP+.05f) return done;
    }
    if(below!=-1){                                    /* only something standing can step up */
        v3 up=V(0,STEP,0);
        if(in_way(r,V(0,0,0),up)==-1){
            shift_body(r,up);
            int h3; float more=sweep(r,rest,&h3);
            int h4; sweep(r,mul(up,-1),&h4);
            done+=(1-done)*more;
        }
    }
    return done;
}
/* what a script's move() does to a loose piece: solid things stop it */
static void move_solid(int r,v3 by){
    float len=fsqrt(dot(by,by));
    if(len>30) by=mul(by,30/len);
    int hit;
    if(by.y) sweep(r,V(0,by.y,0),&hit);
    v3 flat=V(by.x,0,by.z);
    if(dot(flat,flat)>1e-10f){
        float done=walk(r,flat,0);
        if(done<.999f){                               /* slide along the wall */
            v3 rest=mul(flat,1-done);
            walk(r,V(rest.x,0,0),0);
            walk(r,V(0,0,rest.z),0);
        }
    }
    refresh_objects();
}

static int is_anim(int i){ const char *s; return i>=0 && obj[i].type==T_SCRIPT && obj[i].script>=0 && (s=script_src[obj[i].script])[0]=='-' && s[1]=='-' && s[2]=='A' && s[3]=='N' && s[4]=='I' && s[5]=='M'; }
static int tool_prop(int m,int which); static void starter_give(void); static void an_reset_runs(void); static void tgt_add(int m,float hp); static float tgt_hp_of(int m); static int tgt_dead(int m);
#include "gait.h"
/* used by script functions, defined in player.h and hud.h */
static int player; static float health; static void hurt(float n); static void heal_(float n);
static void player_teleport(float x,float y,float z); static float player_coord(int axis); static int hud_changed;
static void hud_reset(void); static int dialog_open(int owner,const char *text,const char **rep,int nrep,int prog_index); static int bag_count(const char *name); static int bag_take(const char *name); static char used_name[NAME_LEN]; static int used_frames;
#include "script.h"
static int saved_n, saved_id[NKIND];
static v3 saved_pos; static float saved_yaw, saved_pitch;
/* returns -1 when playing, otherwise the Script object that has a mistake */
static int play_start(void){
    if(playing) return -1;
    hud_reset(); an_reset_runs();
    for(int k=0;k<obj_cap;k++) gait_on[k]=0;
    int bad=scripts_start();
    if(bad>=0) return bad;
    for(int i=0;i<nobj;i++) saved[i]=obj[i];
    for(int i=0;i<obj_cap;i++) vel[i]=roll_x[i]=roll_z[i]=0;
    saved_n=nobj; saved_lit=lit; saved_pos=G.pos; saved_yaw=G.yaw; saved_pitch=G.pitch;
    for(int i=0;i<NKIND;i++) saved_id[i]=next_id[i];
    gui_play_start();
    playing=1; grab.axis=-1;
    starter_give();
    return -1;
}
#include "player.h"
#include "hud.h"
#include "anim.h"
static void play_stop(void){
    if(!playing) return;
    held=-1;
    if(player>=0){                              /* remove the human and give the editor camera back */
        G.pos=saved_pos; G.yaw=saved_yaw; G.pitch=saved_pitch; player=-1; select_only(-1);
    }
    nobj=saved_n;
    for(int i=0;i<nobj;i++) obj[i]=saved[i];
    for(int i=0;i<NKIND;i++) next_id[i]=saved_id[i];
    playing=0; preview_anim=-1; an_reset_runs(); refresh_objects();
    lit=saved_lit; apply_lighting(); nprog=0; gui_play_stop();
}
/* a loose ball runs downhill, keeps rolling and turns as it goes */
static int roll_ball(int r,int resting_on,float dt){
    float R=(obj[r].half.x+obj[r].half.y+obj[r].half.z)/3;
    v3 n=V(0,1,0);
    if(resting_on>=0){
        Hull a,b; hull_of(&obj[r],&a); hull_of(&obj[resting_on],&b);
        v3 out=V(0,1,0);
        if(depth_into(&a,V(0,-.04f,0),&b,&out)>0) n=out;
    } else if(resting_on==-2){
        v3 p=obj[r].pos;
        float x0=ground_at(p.x-.4f,p.z), x1=ground_at(p.x+.4f,p.z), z0=ground_at(p.x,p.z-.4f), z1=ground_at(p.x,p.z+.4f);
        if(x0>-100 && x1>-100 && z0>-100 && z1>-100) n=norm(V((x0-x1)/.8f,1,(z0-z1)/.8f));
    }
    if(resting_on!=-1){
        float ax=24*n.x*n.y*(5.f/7), az=24*n.z*n.y*(5.f/7);
        if(ax*ax+az*az>.3f){ roll_x[r]+=ax*dt; roll_z[r]+=az*dt; }
        float keep=fmax_(1-.6f*dt,0); roll_x[r]*=keep; roll_z[r]*=keep;
    }
    float sp=fsqrt(roll_x[r]*roll_x[r]+roll_z[r]*roll_z[r]);
    if(sp<.06f){ roll_x[r]=roll_z[r]=0; return 0; }
    if(sp>25){ roll_x[r]*=25/sp; roll_z[r]*=25/sp; sp=25; }
    int hit;
    float done=sweep(r,V(roll_x[r]*dt,0,roll_z[r]*dt),&hit);
    if(done>0){
        v3 k=V(roll_z[r]/sp,0,-roll_x[r]/sp);               /* the axle it turns about */
        float a=sp*dt*done/R, c=fcos(a), s=fsin(a);
        for(int i=0;i<3;i++){
            v3 v=obj[r].ax[i];
            obj[r].ax[i]=add(add(mul(v,c),mul(cross_(k,v),s)),mul(k,dot(k,v)*(1-c)));
        }
        square_up(&obj[r]);
    }
    if(hit!=-1){
        if(hit>=0 && lone_ball(root_of(hit)) && !body_fixed(root_of(hit))){      /* knock the other ball on */
            int o=root_of(hit); roll_x[o]=roll_x[r]*.8f; roll_z[o]=roll_z[r]*.8f; roll_x[r]*=.2f; roll_z[r]*=.2f;
        } else { roll_x[r]*=-.35f; roll_z[r]*=-.35f; }
    }
    return done*sp*dt>.0005f;
}
/* advances time; returns 1 while anything is still moving */
static int play_step(float dt){
    if(!playing) return 0;
    v3 old_cam=G.pos, old_feet=V(0,0,0); float old_amp=swing_amp;
    step_dt=dt;
    gait_begin();
    if(player>=0){
        old_feet=player_feet();
        player_pose(old_feet,0); refresh_objects();          /* stand straight for the physics */
        player_control(dt);
    }
    int scripted=scripts_step(dt);
    sound_parts_step(dt);
    if(used_frames>0 && --used_frames==0) used_name[0]=0;
    int *root=tmp_b, *list=tmp_c, n=0, moving=0;
    unsigned char *fixed=mark_d; float *low=low_y;
    for(int i=0;i<nobj;i++){ root[i]=root_of(i); fixed[i]=0; low[i]=1e9f; }
    for(int k=0;k<ngeo;k++){
        int i=geo[k], r=root[i];
        if(obj[i].anchored) fixed[r]=1;
        low[r]=fmin_(low[r],obj[i].pos.y-extent(&obj[i]).y);
    }
    for(int r=0;r<nobj;r++) if(root[r]==r && low[r]<1e8f && !fixed[r]) list[n++]=r;
    for(int gap=n/2;gap>0;gap/=2) for(int i=gap;i<n;i++){          /* lowest pieces first */
        int r=list[i], j=i;
        while(j>=gap && (low[list[j-gap]]>low[r] || (low[list[j-gap]]==low[r] && list[j-gap]>r))){ list[j]=list[j-gap]; j-=gap; }
        list[j]=r;
    }
    float fall_v= player>=0 ? vel[player] : 0;
    for(int q=0;q<n;q++){
        int r=list[q];
        if(low[r]<-120 && r!=player && !gait_on[r]){ vel[r]=0; continue; }              /* gone into the void */
        float v=fmax_(vel[r]-24*dt,-40);
        int hit;
        float done=sweep(r,V(0,v*dt,0),&hit);
        /* landing: take the speed of whatever is underneath */
        vel[r]= hit==-1 ? v : hit>=0 && !fixed[root_of(hit)] ? vel[root_of(hit)] : 0;
        if(fabs_(v*dt*done)>.0005f) moving=1;
        if(lone_ball(r)) moving|=roll_ball(r,v<=0?hit:-1,dt);
    }
    if(player>=0 && fall_v<-20 && vel[player]>fall_v*.2f) hurt((-fall_v-20)*4);     /* landed hard */
    if(moving || player>=0) refresh_objects();
    int walkers=gait_finish(dt); walkers|=anim_step(dt);
    if(player>=0){
        v3 feet=player_feet();
        if(feet.y<void_y || health<=0){ feet=spawn_at; vel[player]=0; hud_respawn(); }       /* fell into the void or ran out of health: start again */
        item_step(dt,feet);
        v3 d=sub(feet,old_feet); float walked=fsqrt(d.x*d.x+d.z*d.z);
        int going=walked>.01f && walked<2;
        if(going) phase=phase+walked*1.7f; 
        if(phase>6.2831853f) phase-=6.2831853f;
        swing_amp+=((going?.6f:0)-swing_amp)*fmin_(dt*10,1);
        if(swing_amp<.01f) swing_amp=0;
        player_pose(feet,fsin(phase)*swing_amp); refresh_objects();
        held_update(); refresh_objects();
        player_camera();
        v3 c=sub(G.pos,old_cam), m=sub(feet,old_feet);
        moving= dot(c,c)>1e-6f || dot(m,m)>1e-6f || fabs_(swing_amp-old_amp)>.001f;
        for(int i=0;i<saved_n;i++){ v3 q=sub(obj[i].pos,saved[i].pos); if(dot(q,q)>0 && (vel[root_of(i)]!=0 || roll_x[root_of(i)]!=0 || roll_z[root_of(i)]!=0)) moving=1; }
    }
    if(hud_changed){ hud_changed=0; moving=1; }
    return moving|scripted|walkers;
}

/* ---- .voidmap and .mapobj files ----
   .voidmap: "VMAP", version, world, object count, camera (x y z yaw pitch)
     version 3+: lighting (time brightness fog sky clouds stars top horizon has-picture)
     then the objects, then (version 3+) the 512x256 RGB sky picture if there is one
   .mapobj: "VOBJ", 1, object count, then the objects
   object: type id material colour transparency, position, half size, 9 axis values
     version 3+: parent+1, anchored, collide, light power
     version 4+: 16 bytes of name, script length, script text
     version 8+: mesh number in bits 19..24 of the flags word; after the decal pictures: the meshes
       (count; each: vertices, triangles, then 3 x int16 per vertex, 3 x uint16 per triangle, 3 colour bytes per triangle) */
#define MAP_HEAD 36
#define MAP_LIT 36
#define MAP_OBJ 80
#define MAP_OBJ3 96
#define MAP_OBJ4 116
#define PIC_BYTES (PIC_W*PIC_H*3)
typedef union { float f; unsigned u; } Word;
static void put_u(unsigned char **p,unsigned v){ for(int i=0;i<4;i++) *(*p)++=(unsigned char)(v>>(8*i)); }
static void put_f(unsigned char **p,float f){ Word w; w.f=f; put_u(p,w.u); }
static void put_v(unsigned char **p,v3 v){ put_f(p,v.x); put_f(p,v.y); put_f(p,v.z); }
static unsigned get_u(const unsigned char **p){ unsigned v=0; for(int i=0;i<4;i++) v|=(unsigned)*(*p)++<<(8*i); return v; }
/* reads a number and rejects infinities, NaN and anything out of range */
static float get_f(const unsigned char **p,float lo,float hi,int *ok){
    Word w; w.u=get_u(p);
    if((w.u&0x7f800000u)==0x7f800000u || !(w.f>=lo && w.f<=hi)){ *ok=0; return 0; }
    return w.f;
}
static v3 get_v(const unsigned char **p,float lo,float hi,int *ok){
    float x=get_f(p,lo,hi,ok), y=get_f(p,lo,hi,ok), z=get_f(p,lo,hi,ok); return V(x,y,z);
}
static void put_obj(unsigned char **out,const Obj *b,int parent){
    unsigned char *p=*out;
    put_u(&p,b->type); put_u(&p,b->id); put_u(&p,b->mat); put_u(&p,b->color); put_u(&p,b->trans);
    put_v(&p,b->pos); put_v(&p,b->half);
    for(int k=0;k<3;k++) put_v(&p,b->ax[k]);
    put_u(&p,(unsigned)(parent+1)); put_u(&p,b->anchored); put_u(&p,b->collide); put_u(&p,b->power|(b->spawn<<8)|(b->item<<9)|(b->icon<<10)|(b->tool<<16)|(b->playing<<17)|(b->loop<<18)|((unsigned)b->mesh<<19));
    for(int i=0;i<NAME_LEN;i++) *p++=(unsigned char)b->name[i];
    int len=0; if(b->script>=0) while(len<SRC_MAX-1 && script_src[b->script][len]) len++;
    put_u(&p,(unsigned)len);
    for(int i=0;i<len;i++) *p++=(unsigned char)script_src[b->script][i];
    *out=p;
}
/* ---- the meshes inside a file ---- */
static unsigned mesh_bytes(int m){ return 8u+(unsigned)meshes[m].nv*6u+(unsigned)meshes[m].nt*9u; }
static void put_mesh(unsigned char **pp,int m){
    unsigned char *p=*pp; const Mesh *M=&meshes[m];
    put_u(&p,(unsigned)M->nv); put_u(&p,(unsigned)M->nt);
    for(int i=0;i<M->nv;i++){ const v3 v=m_v[M->v0+i]; float c[3]={v.x,v.y,v.z};
        for(int k=0;k<3;k++){ int q=(int)(c[k]*32767.f+(c[k]<0?-.5f:.5f)); if(q>32767)q=32767; if(q<-32767)q=-32767; *p++=(unsigned char)(q&255); *p++=(unsigned char)((q>>8)&255); } }
    for(int i=0;i<M->nt;i++) for(int k=0;k<3;k++){ int ix=m_t[M->t0+i][k]-M->v0; *p++=(unsigned char)(ix&255); *p++=(unsigned char)(ix>>8); }
    for(int i=0;i<M->nt;i++) for(int k=0;k<3;k++) *p++=m_c[M->t0+i][k];
    *pp=p;
}
/* which meshes are used by the objects chosen by to[] (or all, when to is 0); map[old]=new number; returns how many */
static int mesh_used(int *map,const int *to){
    int n=0; for(int i=0;i<=MESH_MAX;i++) map[i]=0;
    for(int i=0;i<nobj;i++) if((!to || to[i]>=0) && obj[i].type==T_MESH && obj[i].mesh>0 && obj[i].mesh<=n_mesh && !map[obj[i].mesh]) map[obj[i].mesh]=++n;
    return n;
}
static void put_meshes(unsigned char **pp,const int *map,int n){
    put_u(pp,(unsigned)n);
    for(int k=1;k<=n_mesh;k++) if(map[k]) { /* written in new-number order below */ }
    for(int want=1;want<=n;want++) for(int k=1;k<=n_mesh;k++) if(map[k]==want) put_mesh(pp,k);
}
/* checks a mesh section (and steps over it); the vertex and triangle numbers must be consistent */
static int mv_nt[MESH_MAX+2];                       /* triangles of each mesh in the section just checked */
static int meshes_valid(const unsigned char **pp,const unsigned char *end,unsigned *count){
    const unsigned char *p=*pp;
    if(end-p<4) return 0;
    unsigned n=get_u(&p); if(n>MESH_MAX) return 0;
    long long tv=0, tt=0;
    for(unsigned m=0;m<n;m++){
        if(end-p<8) return 0;
        unsigned nv=get_u(&p), nt=get_u(&p);
        if(nv<3 || nv>65535 || nt<1 || nt>MESH_ONE) return 0;
        tv+=nv; tt+=nt; if(tv>MESH_VERTS || tt>MESH_TRIS) return 0;
        mv_nt[m+1]=(int)nt;
        long long need=(long long)nv*6+(long long)nt*9;
        if(end-p<need) return 0;
        const unsigned char *ix=p+(long long)nv*6;
        for(unsigned t=0;t<nt*3;t++){ unsigned v=ix[t*2]|((unsigned)ix[t*2+1]<<8); if(v>=nv) return 0; }
        p+=need;
    }
    *count=n; *pp=p; return 1;
}
/* adds the meshes of a valid section; first[m] = the number each got here */
static int meshes_read(const unsigned char **pp,int *first){
    const unsigned char *p=*pp; unsigned n=get_u(&p);
    static v3 v[65536]; static int t[MESH_ONE][3]; static unsigned char c[MESH_ONE][3];
    for(unsigned m=0;m<n;m++){
        unsigned nv=get_u(&p), nt=get_u(&p);
        for(unsigned i=0;i<nv;i++){ float f[3]; for(int k=0;k<3;k++){ int q=(short)(p[0]|(p[1]<<8)); p+=2; f[k]=q*(1.f/32767.f); } v[i]=V(f[0],f[1],f[2]); }
        for(unsigned i=0;i<nt;i++) for(int k=0;k<3;k++){ t[i][k]=p[0]|(p[1]<<8); p+=2; }
        for(unsigned i=0;i<nt;i++) for(int k=0;k<3;k++) c[i][k]=*p++;
        first[m+1]=add_mesh(v,(int)nv,(const int (*)[3])t,(const unsigned char (*)[3])c,(int)nt);
        if(!first[m+1]) return 0;
    }
    *pp=p; return 1;
}
/* ---- the pictures wrapped round meshes (version 10): per mesh its decal number, and if it has one the texture coordinates ---- */
static void put_meshtex(unsigned char **pp,const int *map,int n){
    unsigned char *p=*pp; put_u(&p,(unsigned)n);
    for(int want=1;want<=n;want++) for(int k=1;k<=n_mesh;k++) if(map[k]==want){
        const Mesh *M=&meshes[k]; int tex= M->tex>0 && M->tex<=n_decals ? M->tex : 0;
        put_u(&p,(unsigned)tex|(M->uv?256u:0u));
        if(M->uv) for(int i=0;i<M->nt;i++) for(int c=0;c<3;c++) for(int a=0;a<2;a++){ unsigned short q=(unsigned short)m_uv[M->t0+i][c][a]; *p++=(unsigned char)(q&255); *p++=(unsigned char)(q>>8); }
    }
    *pp=p;
}
static int meshtex_valid(const unsigned char **pp,const unsigned char *end,unsigned nm,unsigned nd){
    const unsigned char *p=*pp;
    if(end-p<4) return 0;
    if(get_u(&p)!=nm) return 0;
    for(unsigned m=0;m<nm;m++){
        if(end-p<4) return 0;
        unsigned tv_=get_u(&p), tex=tv_&255; if(tex>nd || (tv_>>9)) return 0;
        if(tv_&256){ long long need=(long long)mv_nt[m+1]*12; if(end-p<need) return 0; p+=need; }
    }
    *pp=p; return 1;
}
static void meshtex_read(const unsigned char **pp,const int *first){
    const unsigned char *p=*pp; unsigned nm=get_u(&p);
    static short uv[MESH_ONE][3][2];
    for(unsigned m=0;m<nm;m++){
        unsigned tv_=get_u(&p), tex=tv_&255; if(!(tv_&256)) continue;
        int mm=first[m+1]; int nt= mm>0 ? meshes[mm].nt : 0;
        for(int i=0;i<nt;i++) for(int c=0;c<3;c++) for(int a=0;a<2;a++){ uv[i][c][a]=(short)(p[0]|(p[1]<<8)); p+=2; }
        if(mm>0){ meshes[mm].tex=(int)tex; meshes[mm].uv=1; for(int i=0;i<nt;i++) for(int c=0;c<3;c++) for(int a=0;a<2;a++) m_uv[meshes[mm].t0+i][c][a]=uv[i][c][a]; }
    }
    *pp=p;
}
/* ---- the GUI elements inside a file (version 9) ---- */
static void put_gui(unsigned char **pp){
    unsigned char *p=*pp;
    put_u(&p,(unsigned)ngui);
    for(int i=0;i<ngui;i++){
        const Gui *g=&gui[i];
        for(int k=0;k<20;k++) *p++=(unsigned char)g->name[k];
        for(int k=0;k<48;k++) *p++=(unsigned char)g->text[k];
        put_u(&p,(unsigned)g->kind); put_u(&p,(unsigned)(g->x+500)); put_u(&p,(unsigned)(g->y+500)); put_u(&p,(unsigned)g->w); put_u(&p,(unsigned)g->h);
        put_u(&p,g->bg); put_u(&p,g->fg); put_u(&p,(unsigned)g->size); put_u(&p,(unsigned)g->align);
        put_u(&p,(unsigned)(g->vis|(g->border<<1)|(g->value<<2)|(g->icon<<9))); put_u(&p,0);
    }
    *pp=p;
}
static int gui_valid(const unsigned char **pp,const unsigned char *end){
    const unsigned char *p=*pp;
    if(end-p<4) return 0;
    unsigned n=get_u(&p); if(n>MAXGUI || (long long)(end-p)<(long long)n*GUI_REC) return 0;
    for(unsigned i=0;i<n;i++){
        const unsigned char *q=p+68;
        unsigned k=get_u(&q), x=get_u(&q), y=get_u(&q), w=get_u(&q), h=get_u(&q), bg=get_u(&q), fg=get_u(&q), sz=get_u(&q), al=get_u(&q), fl=get_u(&q);
        if(k>=NGK || x>1500 || y>1500 || w<10 || w>1000 || h<10 || h>1000 || bg>0xFFFFFF || fg>0xFFFFFF || sz<10 || sz>300 || al>2) return 0;
        if((fl>>2&127)>100 || (fl>>9)>MAX_ICONS || (fl>>16)) return 0;
        p+=GUI_REC;
    }
    *pp=p; return 1;
}
static void gui_read(const unsigned char **pp){
    const unsigned char *p=*pp; unsigned n=get_u(&p);
    ngui=0;
    for(unsigned i=0;i<n;i++){
        Gui *g=&gui[ngui++]; gui_defaults(g,0);
        for(int k=0;k<20;k++) g->name[k]=(char)*p++;
        for(int k=0;k<48;k++) g->text[k]=(char)*p++;
        g->name[19]=0; g->text[47]=0;
        g->kind=(int)get_u(&p); g->x=(int)get_u(&p)-500; g->y=(int)get_u(&p)-500; g->w=(int)get_u(&p); g->h=(int)get_u(&p);
        g->bg=get_u(&p); g->fg=get_u(&p); g->size=(int)get_u(&p); g->align=(int)get_u(&p);
        unsigned fl=get_u(&p); get_u(&p);
        g->vis=(int)(fl&1); g->border=(int)(fl>>1&1); g->value=(int)(fl>>2&127); g->icon=(int)(fl>>9); g->clk=0;
    }
    *pp=p;
}
/* an upper bound on what save_map or save_object will write */
static int map_size(void){
    int n=MAP_HEAD+MAP_LIT+(has_pic?PIC_BYTES:0)+12+n_icons*ICON_BYTES+n_snd*(NAME_LEN+4)+snd_used+4+n_decals*DECAL_BYTES+4+4+ngui*GUI_REC+4;
    for(int k=1;k<=n_mesh;k++) n+=(int)mesh_bytes(k)+4+meshes[k].nt*12;
    if(n<MAP_HEAD+MAP_LIT+MAP_OBJ4) n=MAP_HEAD+MAP_LIT+MAP_OBJ4;
    for(int i=0;i<nobj;i++){
        n+=MAP_OBJ4;
        if(obj[i].script>=0){ int len=0; while(len<SRC_MAX-1 && script_src[obj[i].script][len]) len++; n+=len; }
    }
    return n;
}
static int save_map(unsigned char *buf){
    unsigned char *p=buf;
    int pic=has_pic;                        /* keep the player's sky even while another is showing */
    put_u(&p,0x50414D56u); put_u(&p,10); put_u(&p,(unsigned)world); put_u(&p,(unsigned)nobj);
    put_v(&p,G.pos); put_f(&p,G.yaw); put_f(&p,G.pitch);
    put_u(&p,lit.time); put_u(&p,lit.bright); put_u(&p,lit.fog); put_u(&p,lit.sky);
    put_u(&p,lit.clouds); put_u(&p,lit.stars); put_u(&p,lit.top); put_u(&p,lit.horizon); put_u(&p,pic);
    int mmap[MESH_MAX+1], nm=mesh_used(mmap,0);
    for(int i=0;i<nobj;i++){ Obj o=obj[i]; o.mesh= o.type==T_MESH && o.mesh>0 && o.mesh<=n_mesh ? mmap[o.mesh] : 0; put_obj(&p,&o,obj[i].parent); }
    if(pic){ const unsigned char *s=&sky_pic[0][0][0]; for(int i=0;i<PIC_BYTES;i++) *p++=s[i]; }
    put_u(&p,0x31545341u); put_u(&p,(unsigned)n_icons); put_u(&p,(unsigned)n_snd);        /* "AST1": icons, then sounds */
    for(int i=1;i<=n_icons;i++) for(int k=0;k<ICON_BYTES;k++) *p++=icon_px[i][k];
    for(int i=0;i<n_snd;i++){
        for(int k=0;k<NAME_LEN;k++) *p++=(unsigned char)snd[i].name[k];
        put_u(&p,(unsigned)snd[i].len);
        for(int k=0;k<snd[i].len;k++) *p++=snd_pool[snd[i].off+k];
    }
    put_u(&p,(unsigned)n_decals);                                                       /* version 7: decal pictures */
    for(int i=1;i<=n_decals;i++) for(int k=0;k<DECAL_BYTES;k++) *p++=decal_px[i][k];
    put_meshes(&p,mmap,nm);                                                             /* version 8: meshes */
    put_gui(&p);                                                                        /* version 9: GUI elements */
    put_meshtex(&p,mmap,nm);                                                            /* version 10: textures on meshes */
    return (int)(p-buf);
}
static Obj *loaded;
static const unsigned char **loaded_src;     /* where each script's text is in the file */
static int *loaded_len;
/* reads n objects into loaded[]; returns 0 if anything about them is wrong */
static int get_objects(const unsigned char **at,const unsigned char *end,unsigned n,unsigned ver){
    const unsigned char *p=*at; int ok=1, scripts=0;
    int fixed= ver<3 ? MAP_OBJ : ver==3 ? MAP_OBJ3 : MAP_OBJ4;
    if(n>MAXOBJ || (long long)n*fixed>end-p || !reserve((int)n)) return 0;
    for(unsigned i=0;i<n;i++){
        Obj *b=&loaded[i];
        if(end-p<fixed) return 0;
        unsigned type=get_u(&p), id=get_u(&p), mat=get_u(&p), color=get_u(&p), trans=get_u(&p);
        unsigned kinds= ver<3 ? NTYPES : ver==3 ? T_SCRIPT : ver<7 ? T_SOUND : ver<8 ? T_MESH : NKIND;
        if(type>=kinds || id>1000000 || mat>=NMAT || (color>=NCOL && !(ver>=8 && color>=COL_CUSTOM && color<2*COL_CUSTOM)) || (trans>90 && !(ver>=8 && trans==100 && type<NTYPES)) || trans%10) return 0;
        b->type=(int)type; b->id=(int)id; b->mat=(int)mat; b->color=(int)color; b->trans=(int)trans;
        b->pos=get_v(&p,-9000,9000,&ok); b->half=get_v(&p,.02f,MAXHALF+1,&ok);
        for(int k=0;k<3;k++) b->ax[k]=get_v(&p,-1.01f,1.01f,&ok);
        if(!ok) return 0;
        v3 x=b->ax[0], y=b->ax[1];                       /* make the axes exactly square again */
        if(dot(x,x)<.5f) return 0;
        x=norm(x); y=sub(y,mul(x,dot(x,y)));
        if(dot(y,y)<.25f) return 0;
        y=norm(y);
        b->ax[0]=x; b->ax[1]=y;
        b->ax[2]=V(x.y*y.z-x.z*y.y, x.z*y.x-x.x*y.z, x.x*y.y-x.y*y.x);
        b->parent=-1; b->anchored=1; b->collide=1; b->power=2; b->bound=0; b->script=-1; b->spawn=0; b->item=0; b->icon=0; b->tool=0; b->playing=0; b->loop=0; b->mesh=0; b->face=0;    /* old files: things stay put */
        for(int k=0;k<NAME_LEN;k++) b->name[k]=0;
        loaded_len[i]=0; loaded_src[i]=p;
        if(ver>=3){
            unsigned pa=get_u(&p), an=get_u(&p), co=get_u(&p), pw=get_u(&p);
            unsigned sp=0, it=0;
            unsigned ic=0, tl=0, pl=0, lp=0, ms=0;
            if(ver>=5){
                sp=(pw>>8)&1; it=(pw>>9)&1;
                if(ver>=7){ ic=(pw>>10)&63; tl=(pw>>16)&1; pl=(pw>>17)&1; lp=(pw>>18)&1; if(ver>=8){ ms=(pw>>19)&63; if(pw>>25) return 0; } else if(pw>>19) return 0; }
                else { ic=pw>>10; if(ic>MAX_ICONS || (ver<6 && ic)) return 0; }
                pw&=255;
            }
            if(pa>n || an>1 || co>1 || pw>4 || (sp && type>=NTYPES) || (it && type>=NTYPES) || (tl && !it && type!=T_MODEL) || ((pl||lp) && type!=T_SOUND && type!=T_SCRIPT) || (ms && type!=T_MESH)) return 0;
            if(ic>MAX_ICONS) return 0;
            b->spawn=(int)sp; b->item=(int)it; b->icon=(int)ic; b->tool=(int)tl; b->playing=(int)pl; b->loop=(int)lp;
            b->mesh=(int)ms; b->parent=(int)pa-1; b->anchored=(int)an; b->collide=(int)co; b->power=(int)pw;
        }
        if(ver>=4){
            for(int k=0;k<NAME_LEN;k++){ int c=*p++; if(k<NAME_LEN-1 && (!k || b->name[k-1]) && c>=32) b->name[k]=(char)c; }
            unsigned len=get_u(&p);
            if(len>=SRC_MAX || end-p<(long long)len || (len && type!=T_SCRIPT)) return 0;
            loaded_src[i]=p; loaded_len[i]=(int)len; p+=len;
        }
        if(type==T_SCRIPT && ++scripts>MAXSCRIPT) return 0;
    }
    /* the tree must be a tree: no loops, nothing inside a light or script, not absurdly deep.
       tmp_a holds each object's depth once known, so every one is visited once */
    for(unsigned i=0;i<n;i++) tmp_a[i]=0;
    for(unsigned i=0;i<n;i++){
        int pa=loaded[i].parent;
        if(pa>=0 && (loaded[pa].type==T_LIGHT || loaded[pa].type==T_SCRIPT || loaded[pa].type==T_SOUND || loaded[pa].type==T_DECAL)) return 0;
        int k=(int)i, len=0;
        while(k>=0 && !tmp_a[k]){ tmp_a[k]=-1; tmp_c[len++]=k; k=loaded[k].parent; }
        if(k>=0 && tmp_a[k]<0) return 0;                /* came back to itself */
        int depth= k>=0 ? tmp_a[k] : 0;
        while(len){ tmp_a[tmp_c[--len]]=++depth; if(depth>1000) return 0; }
    }
    *at=p; return 1;
}
static void keep_source(int slot,int from){
    for(int k=0;k<SRC_MAX;k++) script_src[slot][k]= k<loaded_len[from] ? (char)loaded_src[from][k] : 0;
}
/* returns 0 and changes nothing if the file is not a valid map */
/* checks the pictures and sounds that follow a v6 map; the end of the file must come right after them */
static int assets_valid(const unsigned char *p,const unsigned char *end,unsigned nobjects,unsigned ver){
    if(end-p<12 || get_u(&p)!=0x31545341u) return 0;
    unsigned ni=get_u(&p), ns=get_u(&p);
    if(ni>MAX_ICONS || ns>MAX_SOUNDS || (long long)(end-p)<(long long)ni*ICON_BYTES) return 0;
    p+=ni*ICON_BYTES; long long total=0;
    for(unsigned i=0;i<ns;i++){
        if(end-p<NAME_LEN+4) return 0;
        p+=NAME_LEN; unsigned l=get_u(&p);
        total+=l; if(l>SOUND_MAX || total>SOUND_POOL || (long long)(end-p)<(long long)l) return 0;
        if(!sound_ok(p,(int)l,0)) return 0;
        p+=l;
    }
    unsigned nd=0;
    if(ver>=7){
        if(end-p<4) return 0;
        nd=get_u(&p); if(nd>MAX_DECALS || (long long)(end-p)<(long long)nd*DECAL_BYTES) return 0;
        p+=nd*DECAL_BYTES;
    }
    unsigned nm=0;
    if(ver>=8 && !meshes_valid(&p,end,&nm)) return 0;
    if(ver>=9 && !gui_valid(&p,end)) return 0;
    if(ver>=10 && !meshtex_valid(&p,end,nm,nd)) return 0;
    for(unsigned i=0;i<nobjects;i++){
        if((unsigned)loaded[i].mesh>nm) return 0;
        unsigned lim= loaded[i].type==T_DECAL ? nd : loaded[i].type==T_SOUND ? ns : ni;
        if((unsigned)loaded[i].icon>lim) return 0;
        if(ver>=7 && loaded[i].icon && loaded[i].type<NTYPES && loaded[i].icon>MAX_ICONS) return 0;
    }
    return p==end;
}
static void assets_read(const unsigned char *p,unsigned ver){
    p+=4; unsigned ni=get_u(&p), ns=get_u(&p);
    clear_assets();
    for(unsigned i=0;i<ni;i++){ for(int k=0;k<ICON_BYTES;k++) icon_px[i+1][k]=*p++; }
    n_icons=(int)ni;
    for(unsigned i=0;i<ns;i++){
        char name[NAME_LEN]; for(int k=0;k<NAME_LEN;k++) name[k]=(char)*p++;
        name[NAME_LEN-1]=0; unsigned l=get_u(&p);
        add_sound(name,p,(int)l); p+=l;
    }
    if(ver>=7){
        unsigned nd=get_u(&p);
        for(unsigned i=0;i<nd;i++){ for(int k=0;k<DECAL_BYTES;k++) decal_px[i+1][k]=*p++; }
        n_decals=(int)nd;
    }
    int first[MESH_MAX+2]; for(int i=0;i<MESH_MAX+2;i++) first[i]=0;
    if(ver>=8) meshes_read(&p,first);
    if(ver>=9) gui_read(&p);
    if(ver>=10) meshtex_read(&p,first);
}
static int load_map(const unsigned char *buf,int len){
    const unsigned char *p=buf, *end=buf+len; int ok=1;
    if(len<MAP_HEAD) return 0;
    if(get_u(&p)!=0x50414D56u) return 0;
    unsigned ver=get_u(&p);
    if(ver<1 || ver>10) return 0;
    unsigned w=get_u(&p), n=get_u(&p);
    if(w>(ver==1?1u:7u) || n>(ver<3?32u:(unsigned)MAXOBJ)) return 0;
    v3 cam=get_v(&p,-9000,9000,&ok);
    float yaw=get_f(&p,-1e5f,1e5f,&ok), pitch=get_f(&p,-1.6f,1.6f,&ok);
    Lighting l=LIT_DEFAULT; unsigned pic=0;
    if(ver>=3){
        if(len<MAP_HEAD+MAP_LIT) return 0;
        unsigned t=get_u(&p), br=get_u(&p), fg=get_u(&p), sk=get_u(&p), cl=get_u(&p), st=get_u(&p), top=get_u(&p), hor=get_u(&p);
        pic=get_u(&p);
        if(t>24 || br<10 || br>300 || fg>300 || sk>=NSKY || cl>1 || st>1 || top>0xFFFFFF || hor>0xFFFFFF || pic>1) return 0;
        l.time=(int)t; l.bright=(int)br; l.fog=(int)fg; l.sky=(int)sk; l.clouds=(int)cl; l.stars=(int)st; l.top=top; l.horizon=hor;
    }
    if(!ok || !get_objects(&p,end,n,ver)) return 0;
    const unsigned char *ap=p+pic*PIC_BYTES;
    if(ap>end) return 0;
    if(ver>=6){ if(!assets_valid(ap,end,n,ver)) return 0; } else if(ap!=end) return 0;
    { int s=0; for(unsigned i=0;i<n;i++) s+=loaded[i].type==T_SCRIPT; if(!reserve_scripts(s)) return 0; }
    world= ver==1 ? (w?P_ALL:0) : (int)w; nobj=(int)n; select_only(-1); playing=0;
    for(int i=0;i<NKIND;i++) next_id[i]=0;
    int slot=0;
    for(int i=0;i<nobj;i++){
        obj[i]=loaded[i];
        if(obj[i].type==T_SCRIPT){ obj[i].script=slot; keep_source(slot,i); slot++; }
        if(obj[i].id>next_id[obj[i].type]) next_id[obj[i].type]=obj[i].id;
    }
    if(world&P_GROUND){ world&=~P_GROUND; add_baseplate(); select_only(-1); }   /* older maps: the ground becomes a Grass block */
    G.pos=cam; G.yaw=yaw; G.pitch=pitch;
    lit=l; has_pic=(int)pic;
    if(pic){ unsigned char *d=&sky_pic[0][0][0]; for(int i=0;i<PIC_BYTES;i++) d[i]=*p++; }
    if(ver>=6) assets_read(ap,ver); else clear_assets();
    refresh_objects(); apply_lighting();
    return 1;
}
/* write the selected objects, with everything inside them; returns 0 if nothing is selected */
static int save_object(unsigned char *buf){
    int *to=tmp_a, n=0;
    for(int i=0;i<nobj;i++) to[i]= glow_chain(i) ? n++ : -1;
    if(!n) return 0;
    unsigned char *p=buf;
    put_u(&p,0x4A424F56u); put_u(&p,4); put_u(&p,(unsigned)n);
    int remap[MAX_ICONS+1], dmap[MAX_DECALS+1], used=0, dused=0; for(int i=0;i<=MAX_ICONS;i++) remap[i]=0; for(int i=0;i<=MAX_DECALS;i++) dmap[i]=0;
    for(int i=0;i<nobj;i++) if(to[i]>=0){
        if(obj[i].type==T_DECAL){ if(obj[i].icon>0 && obj[i].icon<=n_decals && !dmap[obj[i].icon]) dmap[obj[i].icon]=++dused; }
        else if(obj[i].type<NTYPES && obj[i].icon>0 && obj[i].icon<=n_icons && !remap[obj[i].icon]) remap[obj[i].icon]=++used;
    }
    int mmap[MESH_MAX+1], nm=mesh_used(mmap,to);
    for(int i=0;i<nobj;i++) if(to[i]>=0){
        Obj o=obj[i];
        o.mesh= o.type==T_MESH && o.mesh>0 && o.mesh<=n_mesh ? mmap[o.mesh] : 0;
        if(o.type==T_DECAL) o.icon= o.icon>0 && o.icon<=n_decals ? dmap[o.icon] : 0;
        else if(o.type==T_SOUND) o.icon=0, o.playing=0;               /* sounds belong to the map, not to the file */
        else o.icon= o.icon>0 && o.icon<=n_icons ? remap[o.icon] : 0;
        put_obj(&p,&o,obj[i].parent>=0?to[obj[i].parent]:-1);
    }
    put_u(&p,(unsigned)used);
    for(int k=1;k<=MAX_ICONS;k++) if(remap[k]) for(int j=0;j<ICON_BYTES;j++) *p++=icon_px[k][j];
    put_u(&p,(unsigned)dused);
    for(int k=1;k<=MAX_DECALS;k++) if(dmap[k]) for(int j=0;j<DECAL_BYTES;j++) *p++=decal_px[k][j];
    put_meshes(&p,mmap,nm);
    return (int)(p-buf);
}
/* add a .mapobj to the map, standing at `at` (the middle of its underside).
   1 = added, 0 = not a valid file, -1 = no room for it */
static int load_object(const unsigned char *buf,int len,v3 at){
    const unsigned char *p=buf, *end=buf+len;
    if(len<12 || get_u(&p)!=0x4A424F56u) return 0;
    unsigned fver=get_u(&p);
    if(fver<1 || fver>4) return 0;
    unsigned n=get_u(&p);
    if(n<1 || n>MAXOBJ || !get_objects(&p,end,n,fver==4?8:fver==3?7:fver==2?6:5)) return 0;
    unsigned fi=0, fd=0, fm=0; const unsigned char *icons=0, *decals=0, *meshp=0;
    if(fver>=2){
        if(end-p<4) return 0;
        fi=get_u(&p); if(fi>MAX_ICONS || end-p<(long long)fi*ICON_BYTES) return 0;
        icons=p; p+=fi*ICON_BYTES;
        if(fver>=3){
            if(end-p<4) return 0;
            fd=get_u(&p); if(fd>MAX_DECALS || end-p<(long long)fd*DECAL_BYTES) return 0;
            decals=p; p+=fd*DECAL_BYTES;
        }
        if(fver==4){ meshp=p; if(!meshes_valid(&p,end,&fm)) return 0; }
        if(p!=end) return 0;
        for(unsigned i=0;i<n;i++){
            if((unsigned)loaded[i].mesh>fm) return 0;
            unsigned lim= loaded[i].type==T_DECAL ? fd : loaded[i].type==T_SOUND ? 0 : fi;
            if((unsigned)loaded[i].icon>lim) return 0;
        }
    } else if(p!=end) return 0;
    int scripts=0, roots=0, parts=0;
    v3 lo=V(1e9f,1e9f,1e9f), hi=V(-1e9f,-1e9f,-1e9f);
    for(unsigned i=0;i<n;i++){
        scripts+=loaded[i].type==T_SCRIPT; roots+=loaded[i].parent<0;
        if(!is_geo(loaded[i].type)) continue;
        v3 c=loaded[i].pos, e=extent(&loaded[i]); parts++;
        lo=V(fmin_(lo.x,c.x-e.x),fmin_(lo.y,c.y-e.y),fmin_(lo.z,c.z-e.z)); hi=V(fmax_(hi.x,c.x+e.x),fmax_(hi.y,c.y+e.y),fmax_(hi.z,c.z+e.z));
    }
    int wrap=roots>1;                                   /* several loose things arrive as one model */
    if(!reserve(nobj+(int)n+wrap)) return -1;
    { int top=0; for(int i=0;i<nobj;i++) if(obj[i].script+1>top) top=obj[i].script+1;
      if(scripts>free_scripts() || !reserve_scripts(top+scripts<MAXSCRIPT?top+scripts:MAXSCRIPT)) return -1; }
    if(!parts){ lo=hi=loaded[0].pos; }
    v3 shift=sub(at,V((lo.x+hi.x)*.5f,lo.y,(lo.z+hi.z)*.5f));
    int mfirst[MESH_MAX+2]; for(int i=0;i<MESH_MAX+2;i++) mfirst[i]=0;
    if(meshp){ const unsigned char *mp=meshp; if(!meshes_read(&mp,mfirst)) return -1; }
    int first=nobj;
    for(unsigned i=0;i<n;i++){
        Obj o=loaded[i];
        if(o.type==T_MESH) o.mesh= o.mesh>0 ? mfirst[o.mesh] : 0;
        if(o.icon>0) o.icon= o.type==T_DECAL ? add_decal(decals+(o.icon-1)*DECAL_BYTES) : add_icon(icons+(o.icon-1)*ICON_BYTES);
        o.pos=add(o.pos,shift);
        o.pos=V(fmin_(fmax_(o.pos.x,-8000),8000),fmin_(fmax_(o.pos.y,-8000),8000),fmin_(fmax_(o.pos.z,-8000),8000));
        if(o.parent>=0) o.parent+=first;
        o.id=++next_id[o.type];
        if(o.type==T_SCRIPT){ int s=free_script(); keep_source(s,(int)i); o.script=s; }
        obj[nobj++]=o;
    }
    select_only(-1);
    for(int i=first;i<nobj;i++) if(obj[i].parent<0){ picked[i]=1; sel=i; }
    refresh_objects();
    if(wrap) group_selected();
    return 1;
}
static int add_mirror_ball(v3 pos){
    if(!add_object(BALL,pos,V(3,3,3))) return 0;
    obj[sel].mat=MIRROR; return 1;
}
/* a flat pad the human starts on, facing the way `yaw` looks */
static int add_spawn(v3 pos,float yaw){
    if(!add_object(BLOCK,pos,V(2,.2f,2))) return 0;
    Obj *b=&obj[sel]; v3 f=V(fsin(yaw),0,fcos(yaw));
    b->ax[0]=f; b->ax[2]=V(-f.z,0,f.x);
    b->spawn=1; b->anchored=1; b->mat=PLASTIC; b->color=6;
    for(int i=0;i<10;i++) b->name[i]="SpawnPoint"[i];
    refresh_objects(); return 1;
}
#include "homemap.h"
/* the map Studio starts with: POVBLocksHome.voidmap; if it ever cannot load, the old blocks and the baseplate */
static void default_map(void){
    clear_assets();
    if(load_map(HOME_MAP,(int)sizeof HOME_MAP)){ playing=0; select_only(-1); apply_lighting(); return; }
    classic_map();
}
static void new_void(void){
    clear_assets(); world=0; clear_objects(); playing=0; lit=LIT_DEFAULT; has_pic=0; apply_lighting();
    G.pos=V(0,0,-8); G.yaw=0; G.pitch=0;
}
