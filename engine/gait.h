/* ---- walking characters ----
   A character is a loose model holding the six parts below (the player's own Human).
   The playable human and every NPC that calls walk() are moved and animated here.
   Their parts stand straight for the physics and are swung afterwards for the picture. */
#define NPART 6
static const struct { const char *name; int ball,color,limb; v3 at,size; } BODY[NPART]={
    {"right leg",0,5,1,{.02f,.80f,.41f},{.94f,1.60f,.78f}}, {"left leg",0,5,2,{.02f,.80f,-.40f},{.94f,1.60f,.78f}},
    {"torso",0,3,0,{.01f,2.37f,.01f},{.94f,1.47f,1.59f}},   {"right hand",0,5,3,{.05f,2.30f,1.21f},{.94f,1.60f,.78f}},
    {"left hand",0,5,4,{.04f,2.30f,-1.21f},{.94f,1.60f,.78f}}, {"head",1,5,0,{.00f,3.69f,.02f},{1.50f,1.50f,1.50f}}};
static float step_dt;
/* lay six parts out above `feet`, facing `head`; swing is the angle of arms and legs */
static void pose_parts(const int *part,v3 feet,float head,float swing,float scale){
    float hc=fcos(head), hs=fsin(head);
    for(int k=0;k<NPART;k++){
        Obj *b=&obj[part[k]];
        v3 at=BODY[k].at, ax[3]={V(1,0,0),V(0,1,0),V(0,0,1)};
        int limb=BODY[k].limb;
        if(limb && swing!=0){
            v3 pivot=V(0,limb<=2?1.6f:3.1f,at.z);                 /* hips and shoulders */
            float a= (limb==1||limb==4) ? swing : -swing;
            float c=fcos(a), s=fsin(a);
            at=add(pivot,turned(sub(at,pivot),2,c,s));
            for(int i=0;i<3;i++) ax[i]=turned(ax[i],2,c,s);
        }
        b->pos=add(feet,turned(mul(at,scale),1,hc,hs));
        for(int i=0;i<3;i++) b->ax[i]=turned(ax[i],1,hc,hs);
    }
}
/* find the six parts directly inside model m; 0 if it is not a character */
static int character(int m,int *part){
    if(m<0 || m>=nobj || obj[m].type!=T_MODEL) return 0;
    for(int k=0;k<NPART;k++) part[k]=-1;
    FOR_BODY(i,m){
        if(obj[i].parent!=m || !is_part(i)) continue;
        for(int k=0;k<NPART;k++){
            int c=0; while(c<NAME_LEN && obj[i].name[c]==BODY[k].name[c] && BODY[k].name[c]) c++;
            if(part[k]<0 && c<NAME_LEN && !obj[i].name[c] && !BODY[k].name[c]){ part[k]=i; break; }
        }
    }
    for(int k=0;k<NPART;k++) if(part[k]<0) return 0;
    return 1;
}
/* the torso never swings, so it says which way a character faces and how big it is */
static void stance(const int *part,v3 *feet,float *head,float *scale){
    const Obj *t=&obj[part[2]];
    *head=atan2_(-t->ax[0].z,t->ax[0].x);
    *scale=t->half.y*2/BODY[2].size.y;
    *feet=sub(t->pos,turned(mul(BODY[2].at,*scale),1,fcos(*head),fsin(*head)));
}
/* before the scripts and physics of a frame */
static void gait_begin(void){
    int part[NPART]; v3 feet; float head,scale; int any=0;
    for(int i=0;i<nobj;i++){
        gait_called[i]=0;
        if(!gait_on[i] || !character(i,part)) continue;
        stance(part,&feet,&head,&scale);
        pose_parts(part,feet,head,0,scale);
        gait_feet[i]=feet; any=1;
    }
    if(any) refresh_objects();
}
/* after the physics: swing the arms and legs of whoever moved; 1 if the picture changed */
static int gait_finish(float dt){
    int part[NPART]; v3 feet; float head,scale; int any=0, changed=0;
    for(int i=0;i<nobj;i++){
        if(!gait_on[i] || !character(i,part)) continue;
        stance(part,&feet,&head,&scale);
        if(feet.y<gait_home[i].y-80){ feet=gait_home[i]; vel[i]=0; changed=1; }   /* fell into the void */
        v3 d=sub(feet,gait_feet[i]); float walked=fsqrt(d.x*d.x+d.z*d.z);
        int going=walked>.01f && walked<2;
        if(going){ gait_phase[i]+=walked*1.7f; if(gait_phase[i]>6.2831853f) gait_phase[i]-=6.2831853f; }
        float was=gait_amp[i];
        gait_amp[i]+=((going?.6f:0)-gait_amp[i])*fmin_(dt*10,1);
        if(gait_amp[i]<.01f) gait_amp[i]=0;
        pose_parts(part,feet,head,fsin(gait_phase[i])*gait_amp[i],scale);
        if(walked>.001f || gait_amp[i]!=was || gait_amp[i]>0) changed=1;
        any=1;
    }
    if(any) refresh_objects();
    return changed;
}
/* walk(character, x, z, speed) from a script. Returns 1 on arrival, 0 on the way,
   -1 when the object is not a loose character. Speed 0 only turns to face the place. */
static int gait_walk(int m,float x,float z,float speed){
    int part[NPART]; v3 feet; float head,scale;
    if(m<0 || m>=nobj || obj[m].parent>=0 || body_fixed(m) || !character(m,part)) return -1;
    if(tgt_dead(m)) return 0;                              /* defeated: stays where it fell */
    stance(part,&feet,&head,&scale);
    if(!gait_on[m]){ gait_on[m]=1; gait_home[m]=feet; gait_feet[m]=feet; gait_amp[m]=gait_phase[m]=0; }
    float dx=x-feet.x, dz=z-feet.z, dist=fsqrt(dx*dx+dz*dz);
    if(dist<.5f) return 1;
    if(gait_called[m]) return 0;                         /* once a frame, however often it is asked */
    gait_called[m]=1;
    float want=atan2_(-dz,dx)-head;
    while(want>3.1415927f) want-=6.2831853f;
    while(want<-3.1415927f) want+=6.2831853f;
    float turn=fmin_(fmax_(want,-8*step_dt),8*step_dt);
    if(fabs_(turn)>.001f) turn_solid(m,1,fcos(turn),fsin(turn));
    speed=fmin_(fmax_(speed,0),16);
    if(speed>0 && fabs_(want-turn)<1.5f){
        float go=fmin_(speed*step_dt,dist)/dist;
        move_solid(m,V(dx*go,0,dz*go));
    }
    return 0;
}
