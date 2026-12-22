/* ---- health, backpack and the on-screen display ----
   Items are ordinary parts with "Item" ticked in Studio. Walking into one puts it in the
   backpack. A name ending in +N (like "Medkit +50") heals N when used; any other item
   is only used up by a script (has/take/used). The display is a list of flat rectangles
   and text, so every client can draw it with whatever it has. */
#define BAG_SLOTS 24
#define HOT_SLOTS 5
typedef struct { char name[NAME_LEN]; int count, heal, color, shape, icon, tool, mat, dmg, tobj; v3 half; } Slot;
static Slot bag[BAG_SLOTS];
static int bag_n, bag_open;
static float health=100, max_health=100, hurt_flash, toast_time;
static char toast[100];
static char used_name[NAME_LEN]; static int used_frames;
static int hud_changed;
/* Dialog: a script's dialog("text","reply",...) shows a box; the script waits until a reply is chosen.
   The word [PLAYER] in the text becomes the player's name (the window sets player_name). */
static int dlg_on, dlg_prog, dlg_n, dlg_who_n;
static char dlg_who[NAME_LEN], dlg_text[200], dlg_rep[4][28], player_name[28]="PLAYER";
static void script_resume(int i);
static int dialog_open(int owner,const char *text,const char **rep,int nrep,int prog_index){
    if(dlg_on || !playing) return 0;
    int n=0;
    for(int i=0;text[i] && n<190;){
        if(text[i]=='[' && text[i+1]=='P' && text[i+2]=='L' && text[i+3]=='A' && text[i+4]=='Y' && text[i+5]=='E' && text[i+6]=='R' && text[i+7]==']'){
            for(int k=0;player_name[k] && n<190;k++) dlg_text[n++]=player_name[k];
            i+=8;
        } else dlg_text[n++]=text[i++];
    }
    dlg_text[n]=0;
    dlg_n=0;
    for(int r=0;r<nrep && r<4;r++){ int k=0; for(;rep[r][k] && k<26;k++) dlg_rep[dlg_n][k]=rep[r][k]; dlg_rep[dlg_n][k]=0; dlg_n++; }
    if(dlg_n==0){ dlg_rep[0][0]='o'; dlg_rep[0][1]='k'; dlg_rep[0][2]=0; dlg_n=1; }
    for(int k=0;k<NAME_LEN;k++) dlg_who[k]=0;
    if(owner>=0 && owner<nobj) for(int k=0;k<NAME_LEN-1 && obj[owner].name[k];k++) dlg_who[k]=obj[owner].name[k];
    dlg_on=1; dlg_prog=prog_index; hud_changed=1; return 1;
}
static void dialog_pick(int r){ (void)r; if(!dlg_on) return; dlg_on=0; script_resume(dlg_prog); hud_changed=1; }
static struct { int o; float t; } spart[32]; static int n_spart;
/* Tools: a Model with "tool" set. Its block named "handle" is what the hand holds. */
#define MAXTOOLS 32
static struct { int o; unsigned char in, act; } tool_tab[MAXTOOLS]; static int n_tool;
static int tool_slot(int o,int make){
    for(int i=0;i<n_tool;i++) if(tool_tab[i].o==o) return i;
    if(!make || n_tool>=MAXTOOLS) return -1;
    tool_tab[n_tool].o=o; tool_tab[n_tool].in=tool_tab[n_tool].act=0; return n_tool++;
}
static int equip=-1, held=-1;                      /* the slot in the hand, and the part that shows it */
static float swing_t; static int swing_hit;
#define MAXTGT 32
static int tgt_obj[MAXTGT], tgt_n; static float tgt_hp[MAXTGT], tgt_max[MAXTGT];
static int fling_valid, fling_skip; static float fling_cool; static v3 fling_last;

static int name_heal(const char *s){            /* the +N at the end of a name */
    int n=0; while(s[n]) n++;
    int d=n; while(d>0 && s[d-1]>='0' && s[d-1]<='9') d--;
    if(d==n || d<2 || s[d-1]!='+') return 0;
    int v=0; for(int i=d;i<n && i<d+3;i++) v=v*10+s[i]-'0';
    return v>200?200:v;
}
static void set_toast(const char *a,const char *b){
    int n=0; for(;a[n] && n<60;n++) toast[n]=a[n];
    for(int i=0;b[i] && n<96;i++) toast[n++]=b[i];
    toast[n]=0; toast_time=2.2f; hud_changed=1;
}
static void hud_reset(void){
    dlg_on=0;
    n_tool=0; n_spart=0; fling_valid=0; fling_cool=0; equip=-1; held=-1; swing_t=0; swing_hit=0; tgt_n=0; bag_n=0; bag_open=0; health=max_health=100; hurt_flash=0; toast_time=0; toast[0]=0; used_name[0]=0; used_frames=0; hud_changed=1;
}
static void hurt(float n){ if(n<=0) return; health-=n; if(health<0) health=0; hurt_flash=.5f; hud_changed=1; }
static void heal_(float n){ if(n<=0) return; health+=n; if(health>max_health) health=max_health; hud_changed=1; }
static int name_dmg(const char *s){                 /* "Sword -25" hits for 25; otherwise 10 */
    int n=0; while(s[n]) n++;
    int d=n; while(d>0 && s[d-1]>='0' && s[d-1]<='9') d--;
    if(d==n || d<2 || s[d-1]!='-') return 10;
    int v=0; for(int i=d;i<n && i<d+3;i++) v=v*10+s[i]-'0';
    return v<1?1:v>500?500:v;
}
static int same_name(const char *a,const char *b){ for(;*a||*b;a++,b++) if(*a!=*b) return 0; return 1; }
static int bag_count(const char *name){ for(int i=0;i<bag_n;i++) if(same_nocase(bag[i].name,name)) return bag[i].count; return 0; }
static int bag_add(const Obj *b){
    for(int i=0;i<bag_n;i++) if(same_name(bag[i].name,b->name)){ bag[i].count++; hud_changed=1; return 1; }
    if(bag_n>=BAG_SLOTS) return 0;
    Slot *s=&bag[bag_n++];
    for(int k=0;k<NAME_LEN;k++) s->name[k]=b->name[k];
    s->count=1; s->heal=name_heal(b->name); s->color=b->color; s->shape=b->type; s->icon=b->icon;
    s->tool=b->tool; s->mat=b->mat; s->half=b->half; s->dmg=name_dmg(b->name); s->tobj=-1;
    hud_changed=1; return 1;
}
/* ---- tools ---- */
static int tool_handle(int m){                       /* the block called "handle", else the first block inside */
    int first=-1;
    for(int i=0;i<nobj;i++){
        if(!is_part(i) || !under(i,m)) continue;
        if(first<0) first=i;
        char s[NAME_LEN]; object_name(s,i);
        if(same_nocase(obj[i].name,"handle") && obj[i].name[0]) return i;
        (void)s;
    }
    return first;
}
static int is_starter_name(const char *s){           /* "StarterTools", "Starter Tools", any capitals */
    char t[16]; int n=0;
    for(;*s && n<15;s++){ if(*s==' ') continue; t[n++]=(*s>='A'&&*s<='Z')?(char)(*s+32):*s; }
    t[n]=0; return same_name(t,"startertools");
}
static int in_starter(int m){
    for(int p=obj[m].parent,k=0;p>=0 && k<nobj;p=obj[p].parent,k++) if(obj[p].type==T_MODEL && is_starter_name(obj[p].name)) return 1;
    return 0;
}
/* the tool goes into the backpack and its pieces leave the world; 1 if it went in */
static int tool_take(int m){
    int h=tool_handle(m), t=tool_slot(m,1);
    if(h<0 || t<0 || tool_tab[t].in || bag_n>=BAG_SLOTS) return 0;
    Slot *s=&bag[bag_n++];
    for(int k=0;k<NAME_LEN;k++) s->name[k]=obj[m].name[k];
    if(!s->name[0]) object_name(s->name,m);
    const Obj *b=&obj[h];
    s->count=1; s->heal=0; s->color=b->color; s->shape=b->type; s->icon=0; s->tool=1; s->mat=b->mat; s->half=b->half; s->dmg=name_dmg(s->name); s->tobj=m;
    tool_tab[t].in=1;
    for(int i=0;i<nobj;i++) if(under(i,m) && i!=m){ obj[i].trans=100; obj[i].collide=0; }
    hud_changed=1; return 1;
}
/* every tool in a folder called StarterTools is in the backpack from the start */
static void starter_give(void){
    for(int i=0;i<nobj;i++) if(obj[i].type==T_MODEL && obj[i].tool && in_starter(i)) tool_take(i);
}
/* script side: self.equipped, self.activated (true once per swing) */
static int tool_prop(int m,int which){
    int t=tool_slot(m,0); if(t<0) return 0;
    if(which==0) return equip>=0 && equip<bag_n && bag[equip].tobj==m;
    int a=tool_tab[t].act; tool_tab[t].act=0; return a;
}
static void bag_remove(int i){
    if(equip==i && bag[i].count<=1) equip=-1; else if(equip>i && bag[i].count<=1) equip--;
    if(--bag[i].count>0){ hud_changed=1; return; }
    for(int k=i;k<bag_n-1;k++) bag[k]=bag[k+1];
    bag_n--; hud_changed=1;
}
static int bag_take(const char *name){
    for(int i=0;i<bag_n;i++) if(same_nocase(bag[i].name,name)){ bag_remove(i); return 1; }
    return 0;
}
static void bag_use(int i){
    if(!playing || i<0 || i>=bag_n) return;
    Slot s=bag[i];
    if(s.tool){                                         /* tools are held, not used up */
        equip= equip==i ? -1 : i; hud_changed=1;
        if(equip==i) set_toast(T("Holding "),s.name); else set_toast(T("Put away "),s.name);
        return;
    }
    if(s.heal>0){
        if(health>=max_health){ set_toast(T("Health is already full"),""); return; }
        heal_((float)s.heal); bag_remove(i); set_toast(T("Used "),s.name);
    } else {
        int n=0; for(;n<NAME_LEN-1 && s.name[n];n++) used_name[n]=s.name[n]; used_name[n]=0; used_frames=1;
        set_toast(T("Used "),s.name);
    }
}
/* Sound parts: Playing starts the sound; Loop repeats it. Windows plays one sound at a time, so a loop
   waits a moment after any other sound and then starts over. */
static void sound_parts_step(float dt){
    snd_oneshot=0;
    for(int i=0;i<nobj;i++){
        if(obj[i].type!=T_SOUND) continue;
        int k=-1; for(int j=0;j<n_spart;j++) if(spart[j].o==i) k=j;
        if(k<0){ if(n_spart>=32) continue; k=n_spart++; spart[k].o=i; spart[k].t=0; }
        if(spart[k].t>0) spart[k].t-=dt;
        Obj *b=&obj[i];
        if(!b->playing || b->icon<1 || b->icon>n_snd) continue;
        if(b->loop){ if(spart[k].t<=0){ sound_push(SND_CUSTOM+b->icon-1); spart[k].t=snd[b->icon-1].secs+.05f; } }
        else { sound_push(SND_CUSTOM+b->icon-1); b->playing=0; }
        snd_oneshot=0;
    }
}
/* a script marks something as hittable: target(self, 100) */
static int tgt_find(int m){ for(int i=0;i<tgt_n;i++) if(tgt_obj[i]==m) return i; return -1; }
static void tgt_add(int m,float hp){
    if(tgt_find(m)>=0 || tgt_n>=MAXTGT || hp<1) return;
    tgt_obj[tgt_n]=m; tgt_hp[tgt_n]=tgt_max[tgt_n]=hp>10000?10000:hp; tgt_n++;
}
static float tgt_hp_of(int m){ int i=tgt_find(m); return i<0 ? -1 : tgt_hp[i]; }
static int tgt_dead(int m){ int i=tgt_find(m); return i>=0 && tgt_hp[i]<=0; }
static void tgt_hurt(int i,float n){
    tgt_hp[i]-=n;
    if(tgt_hp[i]>0){ sound_play_named("hit"); return; }
    tgt_hp[i]=0; sound_play_named("defeat");
    FOR_BODY(k,tgt_obj[i]){ obj[k].trans=100; obj[k].collide=0; }       /* it is gone */
    set_toast(T("Defeated "),obj[tgt_obj[i]].name);
}
static int hud_tool(void){ return playing && player>=0 && equip>=0 && equip<bag_n && bag[equip].tool; }
static void hud_swing(void){
    if(!hud_tool() || swing_t>0) return;
    swing_t=.35f; swing_hit=1; hud_changed=1; sound_play_named("swing");
    if(bag[equip].tobj>=0){ int t=tool_slot(bag[equip].tobj,0); if(t>=0) tool_tab[t].act=1; }
}
static float held_len(void){ const Slot *s=&bag[equip]; return fmax_(s->half.x,fmax_(s->half.y,s->half.z)); }
/* the swing's blow lands: everything hittable in front of the human */
static void swing_blow(v3 feet,v3 fwd){
    float reach=fmin_(2.6f+held_len()*2,9);
    for(int i=0;i<tgt_n;i++){
        if(tgt_hp[i]<=0) continue;
        v3 d=sub(obj[tgt_obj[i]].pos,feet); float fl=fsqrt(d.x*d.x+d.z*d.z);
        if(fl>reach+1.2f || fabs_(d.y)>5) continue;
        if(fl>1.2f && (d.x*fwd.x+d.z*fwd.z)/fl<.1f) continue;
        tgt_hurt(i,(float)bag[equip].dmg);
    }
}
/* put the held part in the right hand (call after the human is posed) */
static void held_update(void){
    if(player<0) return;
    if(held<0){
        if(!reserve(nobj+1)) return;
        add_object(BLOCK,obj[player_first+2].pos,V(.05f,.05f,.05f)); held=nobj-1; select_only(-1);
        Obj *b=&obj[held]; b->trans=100; b->collide=0; b->anchored=1; b->mat=PLASTIC;
        for(int i=0;i<4;i++) b->name[i]="Held"[i];
    }
    Obj *o=&obj[held];
    if(!hud_tool()){
        if(o->trans<100){ o->trans=100; o->half=V(.05f,.05f,.05f); o->pos=obj[player_first+2].pos; }
        return;
    }
    const Slot *s=&bag[equip];
    const Obj *torso=&obj[player_first+2], *hand=&obj[player_first+3];
    o->type=s->shape; o->mat=s->mat; o->color=s->color; o->half=s->half; o->trans=0;
    int L= s->half.x>=s->half.y && s->half.x>=s->half.z ? 0 : s->half.y>=s->half.z ? 1 : 2;
    float len=held_len();
    v3 f=torso->ax[0], side=torso->ax[2];
    float q= swing_t>0 ? 1-swing_t/.35f : 0, a=1.1f-2.3f*q;
    v3 dir=norm(add(mul(f,fcos(a)),V(0,fsin(a),0)));
    v3 t=norm(cross_(dir,side)), s2=cross_(t,dir);
    o->ax[L]=dir; o->ax[(L+1)%3]=s2; o->ax[(L+2)%3]=t;
    v3 grip=add(sub(hand->pos,mul(hand->ax[1],hand->half.y*.85f)),mul(f,.35f));
    o->pos=add(grip,mul(dir,len*.7f));
}
static void hud_key(int k){                       /* '1'..'9' use a slot, B opens the backpack */
    if(!playing || player<0) return;
    if(dlg_on){ if(k==13 || k=='E' || (k>='1' && k<='0'+dlg_n)) dialog_pick(k>='1'&&k<='4'?k-'1':0); return; }
    if(k>='1' && k<='9') bag_use(k-'1');
    else if(k=='F') hud_swing();
    else if(k=='B'){ bag_open=!bag_open; hud_changed=1; }
}
/* walking into a pickup */
static void item_step(float dt,v3 feet){
    /* a sudden leap of a few units in one frame is the human being thrown by the physics */
    if(fling_cool>0) fling_cool-=dt;
    if(fling_valid && !fling_skip && dt>0){ v3 d=sub(feet,fling_last); if(dot(d,d)>2.4f*2.4f && fling_cool<=0){ sound_event(SND_FLING); fling_cool=.8f; } }
    fling_last=feet; fling_valid=1; fling_skip=0;
    if(swing_t>0){
        float before=swing_t; swing_t-=dt; hud_changed=1;
        if(swing_hit && hud_tool() && before>.35f*.55f && swing_t<=.35f*.55f){ swing_hit=0; swing_blow(feet,V(fcos(heading),0,-fsin(heading))); }
        if(swing_t<=0){ swing_t=0; swing_hit=0; }
    }
    if(hurt_flash>0){ hurt_flash-=dt; if(hurt_flash<=0) hud_changed=1; }
    if(toast_time>0){ toast_time-=dt; if(toast_time<=0){ toast[0]=0; hud_changed=1; } }
    v3 c=add(feet,V(0,2.2f,0));
    for(int i=0;i<saved_n;i++){
        Obj *b=&obj[i];
        if(b->type==T_MODEL && b->tool){                           /* a tool lying in the world: touch its handle */
            int t=tool_slot(i,0); if(t>=0 && tool_tab[t].in) continue;
            int hd=tool_handle(i); if(hd<0 || obj[hd].trans>=100) continue;
            v3 e=extent(&obj[hd]), d=sub(c,obj[hd].pos);
            if(fabs_(d.x)<e.x+1.6f && fabs_(d.z)<e.z+1.6f && fabs_(d.y)<e.y+2.6f && tool_take(i)) set_toast(T("Picked up "),b->name);
            continue;
        }
        if(!b->item || !is_part(i) || b->trans>=100) continue;
        v3 e=extent(b), d=sub(c,b->pos);
        if(fabs_(d.x)<e.x+1.6f && fabs_(d.z)<e.z+1.6f && fabs_(d.y)<e.y+2.6f){
            if(bag_add(b)){ set_toast(T("Picked up "),b->name); b->item=0; b->trans=100; b->collide=0; }
        }
    }
}
/* the player's health ran out or he fell into the void */
static void hud_respawn(void){ health=max_health; hurt_flash=.5f; hud_changed=1; fling_skip=1; sound_event(SND_DEATH); }

/* ---------- the display list ---------- */
enum { H_RECT, H_GRAD, H_TEXT, H_IMAGE };
enum { A_NONE=0, A_SLOT=1, A_BAG=100, A_PANEL=101, A_DLG=110, A_GUI=1000 };     /* click targets: A_SLOT+slot */
typedef struct { int kind,x,y,w,h,size,align,id; unsigned c1,c2; char text[112]; } HudCmd;
#define HUD_MAX 900
static HudCmd hud[HUD_MAX]; static int nhud;
static void h_rect(int x,int y,int w,int h,unsigned c,int id){
    if(nhud>=HUD_MAX || w<=0 || h<=0) return;
    HudCmd *k=&hud[nhud++]; k->kind=H_RECT; k->x=x; k->y=y; k->w=w; k->h=h; k->c1=c; k->id=id; k->text[0]=0;
}
static void h_grad(int x,int y,int w,int h,unsigned a,unsigned b){
    if(nhud>=HUD_MAX || w<=0 || h<=0) return;
    HudCmd *k=&hud[nhud++]; k->kind=H_GRAD; k->x=x; k->y=y; k->w=w; k->h=h; k->c1=a; k->c2=b; k->id=0; k->text[0]=0;
}
static void h_text(int x,int y,int w,int size,int align,unsigned c,const char *s){
    if(nhud>=HUD_MAX || !*s) return;
    HudCmd *k=&hud[nhud++]; k->kind=H_TEXT; k->x=x; k->y=y; k->w=w; k->h=0; k->size=size; k->align=align; k->c1=c; k->id=0;
    s=T(s); int n=0; for(;s[n] && n<110;n++) k->text[n]=s[n]; k->text[n]=0;
}
static void h_image(int x,int y,int s,int icon){
    if(nhud>=HUD_MAX) return;
    HudCmd *k=&hud[nhud++]; k->kind=H_IMAGE; k->x=x; k->y=y; k->w=s; k->h=s; k->id=icon; k->text[0]=0; k->c1=k->c2=0;
}
static unsigned rgb_of(int color){
    v3 c= color>=NCOL ? rgb((unsigned)color&0xFFFFFF) : COL_RGB[color]; if(color==0) c=V(.6f,.6f,.6f);
    int r=(int)(fmin_(c.x,1)*255), g=(int)(fmin_(c.y,1)*255), b=(int)(fmin_(c.z,1)*255);
    return (unsigned)(r<<16|g<<8|b);
}
/* a little picture of the part: rows of rectangles */
static void h_icon(int x,int y,int s,int shape,unsigned c){
    unsigned dark=(c>>1)&0x7F7F7F;
    if(shape==BLOCK){ h_rect(x+s/8,y+s/8,s*3/4,s*3/4,c,0); h_rect(x+s/8,y+s*3/4,s*3/4,s/8,dark,0); return; }
    int rows=12;
    for(int r=0;r<rows;r++){
        int y0=y+r*s/rows, hh=(y+(r+1)*s/rows)-y0;
        float t=((float)r+.5f)/rows*2-1;                      /* -1 top .. 1 bottom */
        int wd=s;
        if(shape==BALL){ wd=(int)(s*fsqrt(fmax_(1-t*t,0))); }
        else if(shape==CONE){ wd=(int)(s*(t+1)*.5f); }
        else if(shape==WEDGE){ wd=(int)(s*(t+1)*.5f); }
        else if(shape==CYLINDER){ wd=(int)(s*.7f); }
        if(wd<2) wd=2;
        int x0= shape==WEDGE ? x : x+(s-wd)/2;
        h_rect(x0,y0,wd,hh,(shape==BALL&&t>.35f)||(shape==CYLINDER&&r>=rows-2)?dark:c,0);
    }
}
/* a slot of the backpack grid (boxed) */
static void h_item_icon(int x,int y,int s,const Slot *b){
    if(b->icon>0 && b->icon<=n_icons) h_image(x,y,s,b->icon); else h_icon(x,y,s,b->shape,rgb_of(b->color));
}
static void h_box_slot(int x,int y,int s,int slot,int u16,int id){
    h_rect(x-2,y-2,s+4,s+4,0x8C8C8C,0);
    h_rect(x,y,s,s,slot<bag_n?0x3A3A3A:0x262626,id);
    char num[4]; num[0]=(char)('1'+slot); num[1]=0;
    if(slot<9) h_text(x+4,y+2,s-10,u16,1,0xE0E0E0,num);
    if(slot<bag_n){
        const Slot *b=&bag[slot];
        h_item_icon(x+s/6,y+s/5,s*2/3-2,b);
        if(b->count>1){ char n[8]; int v=b->count,k=0; n[k++]='x'; if(v>=10) n[k++]=(char)('0'+v/10%10); n[k++]=(char)('0'+v%10); n[k]=0; h_text(x+4,y+s-u16-2,s-10,u16-2,1,0xFFFFFF,n); }
    }
}
/* GUI elements of the map (see gui.h), drawn under the health bar and the backpack */
static void gui_build(int w,int h){
    for(int i=0;i<ngui;i++){
        const Gui *g=&gui[i];
        if(!g->vis) continue;
        int x=g->x*w/1000, y=g->y*h/1000, bw=g->w*w/1000, bh=g->h*h/1000;
        int ts=g->size*h/1000; if(ts<8) ts=8;
        unsigned edge=((g->bg>>1)&0x7F7F7F)+0x303030; if(edge>0xFFFFFF) edge=0xFFFFFF;
        edge=(g->bg&0xFEFEFE)>>1|0x404040;
        int pad=bw/50+4;
        switch(g->kind){
        case GK_FRAME:
            if(g->border) h_rect(x-2,y-2,bw+4,bh+4,edge,0);
            h_rect(x,y,bw,bh,g->bg,0); break;
        case GK_LABEL:
            if(g->border) h_rect(x,y,bw,bh,g->bg,0);
            h_text(x+pad,y+(bh-ts)/2,bw-2*pad,ts,g->align,g->fg,g->text); break;
        case GK_BUTTON:
            if(g->border) h_rect(x-2,y-2,bw+4,bh+4,edge,0);
            h_rect(x,y,bw,bh,g->bg,A_GUI+i);
            h_text(x+pad,y+(bh-ts)/2,bw-2*pad,ts,g->align,g->fg,g->text); break;
        case GK_BAR:
            if(g->border) h_rect(x-2,y-2,bw+4,bh+4,edge,0);
            h_rect(x,y,bw,bh,g->bg,0);
            h_rect(x,y,bw*g->value/100,bh,g->fg,0);
            h_text(x+pad,y+(bh-ts)/2,bw-2*pad,ts,2,0xFFFFFF,g->text); break;
        case GK_IMAGE: {
            if(g->border) h_rect(x,y,bw,bh,g->bg,0);
            int s= bw<bh ? bw : bh;
            if(g->icon>0 && g->icon<=n_icons) h_image(x+(bw-s)/2,y+(bh-s)/2,s,g->icon);
            else { h_rect(x+(bw-s)/2,y+(bh-s)/2,s,s,0x606060,0); h_text(x,y+(bh-ts)/2,bw,ts,2,0xFFFFFF,"?"); }
        } break;
        }
    }
}
static int hud_for_click;                  /* clicks need invisible targets that drawing doesn't */
static void hud_build(int w,int h){
    nhud=0; if(!playing) return;
    float u0=h/720.f; (void)u0;
    gui_build(w,h);
    if(player<0) return;
    float u=h/720.f; if(u<.35f) u=.35f;                    /* measurements below are for a 1280 x 720 picture */
    #define PX(v) ((int)((v)*u+.5f))
    /* the item bar: no boxes, just the number above and the icon and name below */
    int colw=PX(170), step=PX(190), m=PX(12), ty=h-PX(180);
    for(int i=0;i<HOT_SLOTS;i++){
        int x=m+i*step;
        if(hud_for_click) h_rect(x,ty,colw,PX(110),0,A_SLOT+i);
        if(i>=bag_n) continue;
        const Slot *b=&bag[i];
        char num[2]={(char)('1'+i),0};
        h_text(x,ty,colw,PX(34),1,0xFFFFFF,num);
        int is=PX(40), iy=ty+PX(58);
        h_item_icon(x,iy,is,b);
        char lab[NAME_LEN+4]; int n=0, room=(int)((colw-is-PX(8))/(PX(26)*.55f));
        int full=0; while(b->name[full]) full++;
        { int d=full; while(d>0 && b->name[d-1]>='0' && b->name[d-1]<='9') d--; if(d<full && d>1 && (b->name[d-1]=='+' || b->name[d-1]=='-')) full=d-1; }   /* "Sword -25" shows as Sword */
        for(;n<full && n<room && n<NAME_LEN-1;n++) lab[n]=b->name[n];
        while(n>0 && (lab[n-1]=='+' || lab[n-1]==' ')) n--;
        lab[n]=0;
        if(b->count>1){ lab[n++]=' '; lab[n++]='x'; if(b->count>=10) lab[n++]=(char)('0'+b->count/10%10); lab[n++]=(char)('0'+b->count%10); lab[n]=0; }
        h_text(x+is+PX(8),iy+PX(4),colw-is-PX(8),PX(26),0,equip==i?0xFFE070:0xFFFFFF,lab);
        if(equip==i) h_rect(x,iy+PX(46),colw-PX(20),PX(3),0xFFE070,0);
    }
    { int bw2=PX(190), bx=w-m-bw2, by=PX(14);                /* the backpack: a word in the top corner */
      if(hud_for_click) h_rect(bx,by,bw2,PX(44),0,A_BAG);
      h_text(bx,by,bw2,PX(30),1,bag_open?0xFFFFFF:0xD8D8D8,"BACKPACK  [B]"); }
    /* health: a green bar in the corner, HEALTH on it */
    int bw=PX(166), bh=PX(44), hx=w-PX(17)-bw, hy=h-PX(9)-bh;
    h_rect(hx,hy,bw,bh,0x1E3A00,0);
    int fill=(int)(bw*(health/max_health)+.5f);
    h_grad(hx,hy,fill,bh,0x244800,0x55D000);
    h_text(hx+PX(7),hy+PX(5),bw,PX(32),0,0xFFFFFF,"HEALTH");
    if(hurt_flash>0){ unsigned c=0x9A1C1C; int t=PX(10); h_rect(0,0,w,t,c,0); h_rect(0,h-t,w,t,c,0); h_rect(0,0,t,h,c,0); h_rect(w-t,0,t,h,c,0); }
    if(toast[0]) h_text(0,PX(28),w,PX(32),2,0xF0F0F0,toast);
    if(dlg_on){                                           /* the dialog box, low on the screen */
        int bw=w-PX(160), bx=PX(80), bh=PX(170), by=h-bh-PX(30);
        h_rect(bx-2,by-2,bw+4,bh+4,0x8C8C8C,0); h_rect(bx,by,bw,bh,0x181818,A_PANEL);
        h_text(bx+PX(24),by+PX(14),bw,PX(28),0,0xFFE070,dlg_who);
        int len=0; while(dlg_text[len]) len++;
        int per=(bw-PX(48))/(PX(30)*.55f); if(per<10) per=10;
        if(len<=per) h_text(bx+PX(24),by+PX(60),bw-PX(48),PX(30),0,0xF0F0F0,dlg_text);
        else {                                            /* two lines, split at a space near the middle */
            int cut=len/2; while(cut>0 && dlg_text[cut]!=' ') cut--;
            if(cut==0) cut=len/2;
            char a[112],b[112]; int na=0,nb=0;
            for(int i=0;i<cut && na<110;i++) a[na++]=dlg_text[i]; a[na]=0;
            for(int i=cut+(dlg_text[cut]==' ');dlg_text[i] && nb<110;i++) b[nb++]=dlg_text[i]; b[nb]=0;
            h_text(bx+PX(24),by+PX(56),bw-PX(48),PX(30),0,0xF0F0F0,a);
            h_text(bx+PX(24),by+PX(92),bw-PX(48),PX(30),0,0xF0F0F0,b);
        }
        for(int r=0;r<dlg_n;r++){
            int rw=PX(150)+(int)0, rx=bx+bw-PX(24)-(dlg_n-r)*(rw+PX(14))+PX(14), ry=by+bh-PX(62);
            h_rect(rx-2,ry-2,rw+4,PX(50)+4,0xA0A0A0,0); h_rect(rx,ry,rw,PX(50),0x2E2E2E,A_DLG+r);
            h_text(rx,ry+PX(9),rw,PX(30),2,0xFFFFFF,dlg_rep[r]);
        }
    }
    if(bag_open){                                         /* the whole backpack */
        int cols=6, rows=(BAG_SLOTS+cols-1)/cols;
        int cs=PX(92), cg=PX(12), pw=cols*cs+(cols+1)*cg, ph=rows*cs+(rows+1)*cg+PX(60);
        int px=(w-pw)/2, py=(h-ph)/2-PX(20);
        h_rect(px-2,py-2,pw+4,ph+4,0x8C8C8C,0); h_rect(px,py,pw,ph,0x202020,A_PANEL);
        h_text(px,py+PX(12),pw,PX(36),2,0xE6E6E6,"BACKPACK");
        for(int i=0;i<BAG_SLOTS;i++){
            int x=px+cg+(i%cols)*(cs+cg), y=py+PX(60)+cg+(i/cols)*(cs+cg);
            h_box_slot(x,y,cs,i,PX(26),A_SLOT+i);
        }
        if(bag_n==0) h_text(px,py+ph-PX(50),pw,PX(26),2,0x909090,"empty - walk into items to pick them up");
    }
    #undef PX
}
/* a click or tap on the display; 1 if it was used */
static int hud_click(int x,int y,int w,int h){
    if(!playing) return 0;
    hud_for_click=1; hud_build(w,h); hud_for_click=0;
    for(int i=nhud-1;i>=0;i--){
        const HudCmd *k=&hud[i];
        if(k->id==A_NONE || k->kind!=H_RECT) continue;
        if(x<k->x || y<k->y || x>=k->x+k->w || y>=k->y+k->h) continue;
        if(dlg_on && player>=0){ if(k->id>=A_DLG && k->id<A_DLG+4) dialog_pick(k->id-A_DLG); return 1; }
        if(k->id>=A_GUI && k->id<A_GUI+MAXGUI){ gui[k->id-A_GUI].clk=1; hud_changed=1; return 1; }
        if(player<0) continue;
        if(k->id==A_BAG){ bag_open=!bag_open; hud_changed=1; }
        else if(k->id>=A_SLOT && k->id<A_SLOT+BAG_SLOTS) bag_use(k->id-A_SLOT);
        return 1;
    }
    return 0;
}

/* script helpers: the human moves, or says where he is */
static void player_teleport(float x,float y,float z){
    if(player<0) return;
    player_pose(V(x,y,z),0); refresh_objects();
    for(int i=player_first;i<=player;i++) vel[i]=roll_x[i]=roll_z[i]=0;
    fling_skip=1; hud_changed=1;
}
static float player_coord(int axis){ if(player<0) return 0; v3 f=player_feet(); return axis==0?f.x:axis==1?f.y:f.z; }
