/* ---- the playable human ----
   A copy of the player's own Human model. It exists only while playing. Its parts
   are put in a standing pose for the physics and swung afterwards for the picture. */
static int player=-1, player_first;         /* the model, and the first of its six parts */
static float heading, phase, swing_amp, cam_dist=12;
static v3 spawn_at;
/* how the player's own human looks (the customizer sets this; BODY order: right leg, left leg, torso, right hand, left hand, head) */
static unsigned av_rgb[NPART]; static int av_face=0, av_set;       /* av_face: 0 = none, 1.. = FACE_NAME[av_face-1] */
static void avatar_reset(void){
    static const int d[NPART]={5,5,3,5,5,5};
    for(int k=0;k<NPART;k++){ v3 c=COL_RGB[BODY[k].color==5||BODY[k].color==3?d[k]:BODY[k].color]; av_rgb[k]=((unsigned)(c.x*255+.5f)<<16)|((unsigned)(c.y*255+.5f)<<8)|(unsigned)(c.z*255+.5f); }
    av_face=1; av_set=1;
}
static void avatar_apply(int first){
    if(!av_set) avatar_reset();
    faces_init();
    for(int k=0;k<NPART;k++){ obj[first+k].color=(int)(0x1000000u|av_rgb[k]); obj[first+k].face= k==5 ? av_face : 0; }
}
static float void_y;                      /* falling below this sends him back */
static int player_room(void){ return reserve(nobj+NPART+1); }
static v3 player_feet(void){
    return sub(obj[player_first+2].pos,turned(BODY[2].at,1,fcos(heading),fsin(heading)));
}
static void player_pose(v3 feet,float swing){
    int part[NPART]; for(int k=0;k<NPART;k++) part[k]=player_first+k;
    pose_parts(part,feet,heading,swing,1);
}
/* call right after play_start; Stop removes him again */
static int player_spawn(void){
    if(!playing || player>=0 || !player_room()) return 0;
    v3 fwd, base;
    int pad=spawn_pad();
    if(pad>=0){                                  /* exactly on the spawn point, facing its arrow */
        base=obj[pad].pos; base.y+=extent(&obj[pad]).y;
        fwd=pad_facing(&obj[pad]); G.yaw=atan2_(fwd.x,fwd.z);
    } else {                                     /* none: just in front of the camera */
        fwd=V(fsin(G.yaw),0,fcos(G.yaw));
        base=add(G.pos,mul(fwd,8));
        float g=surface_at(base.x,base.z);
        base.y= g>-100 ? g : G.pos.y-3;
    }
    int first=nobj;
    for(int k=0;k<NPART;k++){
        add_object(BODY[k].ball?BALL:BLOCK,base,mul(BODY[k].size,.5f));
        Obj *b=&obj[nobj-1];
        b->mat=PLASTIC; b->color=BODY[k].color; b->parent=first+NPART;
        if(k==NPART-1) b->face=0;
        for(int i=0;BODY[k].name[i] && i<NAME_LEN-1;i++) b->name[i]=BODY[k].name[i];
    }
    add_object(T_MODEL,base,V(.5f,.5f,.5f));
    player=nobj-1; player_first=first;
    avatar_apply(first);
    for(int i=0;i<6;i++) obj[player].name[i]="Player"[i];
    for(int i=first;i<nobj;i++) vel[i]=roll_x[i]=roll_z[i]=0;
    select_only(-1);
    heading=atan2_(-fwd.z,fwd.x); phase=0; swing_amp=0;
    /* stand him on top of whatever is already there */
    for(int tries=0;tries<400;tries++){
        player_pose(base,0); refresh_objects();
        if(overlap_sum(player)<=TOUCH) break;
        base.y+=.5f;
    }
    spawn_at=base;
    void_y=base.y;                               /* well below the lowest thing there is */
    for(int i=0;i<first;i++) if(is_part(i)) void_y=fmin_(void_y,obj[i].pos.y-extent(&obj[i]).y);
    void_y-=60;
    if(world) void_y=fmin_(void_y,-60);
    G.pitch=.25f; cam_dist=12;
    return 1;
}
/* the camera looks at his head from behind, coming closer if something is in the way */
static void player_camera(void){
    v3 target=add(obj[player_first+5].pos,V(0,.6f,0));
    v3 back=mul(look_dir(),-1);
    float dist=cam_dist;
    for(int k=0;k<ngeo;k++){
        int i=geo[k]; const Obj *b=&obj[i];
        if(!b->collide || (b->trans>=50 && b->trans<100) || b->mat==GLASS || under(i,player)) continue;
        v3 q=sub(target,b->pos);
        v3 lo=V(dot(q,b->ax[0]),dot(q,b->ax[1]),dot(q,b->ax[2])), ld=V(dot(back,b->ax[0]),dot(back,b->ax[1]),dot(back,b->ax[2]));
        float t; v3 n;
        if(shape_hit(b->type,lo,ld,b->half,dist,&t,&n) && t<dist) dist=t;
    }
    v3 p=add(target,mul(back,fmax_(dist-.3f,.8f)));
    float g=ground_at(p.x,p.z);
    if(g>-100 && target.y>g) p.y=fmax_(p.y,g+.3f);
    G.pos=p;
}
/* WASD relative to the camera, Space to jump */
static void player_control(float dt){
    if(body_fixed(player)) return;                    /* a script can freeze him by anchoring */
    float f=(float)(script_keys['W']-script_keys['S']), r=(float)(script_keys['D']-script_keys['A']);
    if(script_keys[32]){ float v0=vel[player]; jump_body(player,10); if(vel[player]>5 && v0<5) sound_event(SND_JUMP); }
    if(f==0 && r==0) return;
    v3 dir=norm(V(fsin(G.yaw)*f+fcos(G.yaw)*r, 0, fcos(G.yaw)*f-fsin(G.yaw)*r));
    float turn=atan2_(-dir.z,dir.x)-heading;
    while(turn>3.1415927f) turn-=6.2831853f;
    while(turn<-3.1415927f) turn+=6.2831853f;
    turn=fmin_(fmax_(turn,-10*dt),10*dt);
    if(fabs_(turn)>.001f && turn_solid(player,1,fcos(turn),fsin(turn))) heading+=turn;
    move_solid(player,mul(dir,(script_keys[16]?3.f:7.f)*dt));
}
