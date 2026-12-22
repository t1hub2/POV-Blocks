/* Studio: the editor. */
#include "plat.h"
#include "png.h"
#include "objimp.h"

enum { C_ADD=100, C_DUP=112, C_DEL, C_RESETCAM, C_RESETMAP, C_EXIT, C_GRAIN, C_HELP, C_LIST, C_FAST,
       C_MOVE, C_ROTATE, C_NEWVOID, C_OPEN, C_SAVE, C_SAVEAS, C_MBALL, C_GROUND, C_LAKE, C_HILLS, C_SCALE,
       C_GROUP, C_UNGROUP, C_PLAY, C_INSIDE, C_LIGHTING, C_ANCHOR, C_COLLIDE, C_SKYTOP, C_SKYHOR, C_SKYPIC,
       C_ITEM, C_ICON, C_SOUND, C_IMPORT, C_EXPORT, C_SCRIPT, C_SCRIPTHELP, C_ROW0, C_EDITOR=C_ROW0+6, C_FIELD0, C_Q0=175 };
#define C_TOOL 190
#define C_PLAYING 191
#define C_LOOP 192
#define C_NEWTOOL 193
#define C_STARTER 194
#define C_TOOLFLAG 195
#define C_ANEW 196
#define C_AREC 197
#define C_ANEXT 198
#define C_APREV 199
#define C_AUPD 200
#define C_ADEL 201
#define C_APREVIEW 202
#define C_TOOLBOX 207
#define C_OBJ 216                    /* import a .obj model */
#define C_HITBOX 217
#define C_HITRM 218
#define C_HITSHOW 219
#define C_LANG0 212                  /* 212..215: the languages */
#define C_CREDITS 220
#define C_GUIED 221
#define C_TERRAIN 222
#define C_RENDER 224
#define C_TEXTURE 225
#define C_PICKCOL 223
static int tb_open; static void toolbox_set(int on);
#define C_ASPACE 203                 /* 203..206: key spacing */
#define NFIELD 7                /* name, position x y z, size x y z */
/* what a property row in the panel is editing */
enum { R_NONE, R_MAT, R_COL, R_TRANS, R_PARENT, R_LCOL, R_POWER, R_TIME, R_BRIGHT, R_FOG, R_SKY, R_CLOUDS, R_STARS, R_SOUND };
#define PANEL 240
#define BAR 34
#define STATUS 22
#define NTOOL 9
#define C_HUMAN 170
#define C_SPAWN 171
#define C_FULL 172
_Static_assert(C_FIELD0+7<=C_HUMAN && C_Q0>C_FULL,"command numbers overlap");
#define NROW 6
static H wnd,view,viewdc,list,info,status,menu,font,viewmenu;
static H tool[NTOOL], label[NROW], combo[NROW], check[6], skybtn[3];
static int rowkind[NROW];
static int lighting_open, insert_inside;
static int gizmo_drag_on;
static float wheel, still;
static int modified, stale, shown_fps;
static char path[520];
static int downx,downy,moved;
static int full;                             /* the game fills the screen */
static DW custom_colours[16];
static H field[NFIELD], flabel[3], scriptbtn, editor;
static char shown[NFIELD][32];
static int editing_obj=-1;                  /* the Script object open in the editor, or -1 */
static int panel_x, panel_y, panel_w=PANEL-12, field_rows, combo_rows;
static void close_editor(void);
static void flush_fields(void);
static void fill_list(void);

static char *num(char *p,int v){ char t[12]; int n=0; do{ t[n++]=(char)('0'+v%10); v/=10; }while(v); while(n) *p++=t[--n]; return p; }
static char *dec(char *p,float v){          /* one decimal place */
    int t=(int)(fabs_(v)*10+.5f); if(v<0 && t) *p++='-';
    p=num(p,t/10); *p++='.'; return num(p,t%10);
}
static char *name_of(char *p,int i){ object_name(p,i); while(*p) p++; return p; }

/* is object i changed by the property controls? (the picked ones, and everything in a picked model) */
static int affected(int i){
    if(picked[i]) return 1;
    for(int k=obj[i].parent,n=0;k>=0 && n<MAXOBJ;k=obj[k].parent,n++) if(picked[k] && obj[k].type==T_MODEL) return 1;
    return 0;
}
static char note[300];
static void show_info(void){
    char s[700],*p=s;
    if(playing){
        if(said[0]) p=put(p,said);
        else p=put(p,T("Playing: physics and scripts\r\nare on. Press Stop (F5)\r\nto go back to editing."));
    }
    else if(lighting_open) p=put(p,T("Lighting\r\nTime of day, brightness,\r\nfog and your own sky."));
    else if(sel<0) p=put(p,T("Nothing selected.\r\nClick an object, or Lighting\r\nin the list."));
    else {
        Obj *b=&obj[sel];
        int n=0; for(int i=0;i<nobj;i++) n+=picked[i];
        if(n>1){ p=num(p,n); p=put(p,T(" objects selected\r\nCtrl+G: make a model")); }
        else {
            p=name_of(p,sel);
            if(b->item && is_part(sel)){
                p=put(p,T("\r\nItem: goes in the backpack.\r\nName it \"Medkit +50\" to heal 50."));
            } else if(b->spawn && is_part(sel)){
                p=put(p,T(sel==spawn_pad()?"\r\nThe human starts here,\r\nfacing the arrow.":"\r\nNot used: another spawn\r\npoint comes first."));
            } else if(b->type==T_SCRIPT){
                if(b->parent>=0){ p=put(p,T("\r\nself is ")); p=name_of(p,b->parent); }
                else p=put(p,T("\r\nNot inside an object:\r\nself is nil."));
            } else if(b->type==T_LIGHT){
                if(b->parent>=0 && is_part(b->parent)){ p=put(p,T("\r\nShining from inside\r\n")); p=name_of(p,b->parent); }
                else p=put(p,T("\r\nOFF: pick a part as its\r\nParent below."));
            } else if(b->type==T_MODEL){
                int k=0; for(int i=0;i<nobj;i++) k+=obj[i].parent==sel;
                p=put(p,"\r\n"); p=num(p,k); p=put(p,T(" inside. Click again\r\nin the view to go in."));
            } else {
                p=put(p,"\r\nX "); p=dec(p,b->pos.x); p=put(p,"   Y "); p=dec(p,b->pos.y); p=put(p,"   Z "); p=dec(p,b->pos.z);
                p=put(p,T("\r\nSize ")); p=dec(p,b->half.x*2); p=put(p," x "); p=dec(p,b->half.y*2); p=put(p," x "); p=dec(p,b->half.z*2);
            }
        }
    }
    *p=0; SetWindowTextA(info,s);
    const char *name=path;
    for(const char *c=path;*c;c++) if(*c=='\\' || *c=='/') name=c+1;
    p=s;
    if(!*name) p=put(p,T("untitled"));
    else for(int i=0;name[i] && i<40;i++) *p++=name[i];
    if(modified) *p++='*';
    p=put(p,T(world?"  |  terrain  |  ":"  |  void  |  "));
    for(int i=1;i<3;i++) CheckMenuItem(menu,C_GROUND+i,(world>>i&1)?8:0);
    p=num(p,nobj); p=put(p,T(" objects  |  ")); p=num(p,shown_fps); p=put(p,T(" fps  |  "));
    if(playing){
        p=put(p,T(player>=0?"WASD walk  |  Space jump  |  drag: look  |  wheel: zoom  |  F6 stop":"PLAYING   F5: stop"));
        if(said[0]){ p=put(p,"   |   "); for(int i=0;said[i] && i<90;i++) *p++=said[i]; }
    } else if(note[0]) p=put(p,T(note));
    else p=put(p,T("1 move  2 rotate  3 scale  |  Ctrl+click: select more  |  Ctrl+G group  |  F5 play"));
    *p=0;
    SetWindowTextA(status,s);
}
static void add_choice(H box,const char *text){ SendMessageA(box,0x143,0,(I64)text); }       /* CB_ADDSTRING */
static void fill_row(int r,int kind){
    static const char *const ROW_NAME[]={"","Material","Colour","Transparency","Parent","Light colour","Strength","Time","Brightness","Fog","Sky","Clouds","Stars","Sound"};
    static const char *const POWER[5]={"Dim","Soft","Medium","Bright","Very bright"};
    static const char *const SKY[NSKY]={"Grey (original)","Clear blue","Sunset","Night","My colours","My picture"};
    static const char *const FOG[5]={"None","Thin","Normal","Thick","Very thick"};
    static const char *const BRIGHT[8]={"25 %","50 %","75 %","100 %","125 %","150 %","175 %","200 %"};
    rowkind[r]=kind;
    ShowWindow(label[r],kind?5:0); ShowWindow(combo[r],kind?5:0);
    if(!kind) return;
    H box=combo[r];
    set_ui_text(label[r],ROW_NAME[kind]);
    SendMessageA(box,0x14B,0,0);                                    /* CB_RESETCONTENT */
    int cur=-1;
    /* the value shared by everything affected, or -1 when they differ */
    if(kind>=R_MAT && kind<=R_TRANS){
        int mixed=0;
        for(int i=0;i<nobj;i++) if(is_part(i) && affected(i)){
            int v= kind==R_MAT?obj[i].mat : kind==R_COL?obj[i].color : obj[i].trans/10;
            if(cur<0) cur=v; else if(cur!=v) mixed=1;
        }
        if(mixed) cur=-1;
        if(kind==R_COL && cur>=NCOL) cur=NCOL;
    }
    char s[48];
    switch(kind){
    case R_MAT: for(int i=0;i<NMAT;i++) add_choice(box,MAT_NAME[i]); break;
    case R_COL: for(int i=0;i<NCOL;i++) add_choice(box,COL_NAME[i]); add_choice(box,"Custom colour..."); break;
    case R_TRANS: for(int i=0;i<10;i++){ char *p=num(s,i*10); p=put(p," %"); *p=0; add_choice(box,s); } add_choice(box,"Invisible (hitbox)"); break;
    case R_PARENT: {
        int n=0; parent_map[n++]=-1; add_choice(box,"(none)"); cur=0;
        /* models first; in very big maps the list stops at 1000 so it stays quick */
        for(int pass=0;pass<2;pass++) for(int i=0;i<nobj;i++){
            if((obj[i].type==T_MODEL)!=(pass==0) || i==sel) continue;
            if((n>=1000 && obj[sel].parent!=i) || !can_hold(i,sel)) continue;
            if(obj[sel].parent==i) cur=n;
            parent_map[n++]=i; *name_of(s,i)=0; add_choice(box,s);
        }
    } break;
    case R_LCOL: add_choice(box,"Warm"); for(int i=1;i<NCOL;i++) add_choice(box,COL_NAME[i]); cur=obj[sel].color; break;
    case R_POWER: for(int i=0;i<5;i++) add_choice(box,POWER[i]); cur=obj[sel].power; break;
    case R_TIME:
        add_choice(box,"Default");
        for(int h=0;h<24;h++){ char *p=num(s,h); p=put(p,":00"); *p=0; add_choice(box,s); }
        cur=lit.time; break;
    case R_BRIGHT: for(int i=0;i<8;i++) add_choice(box,BRIGHT[i]); cur=lit.bright%25?-1:lit.bright/25-1; break;
    case R_FOG: for(int i=0;i<5;i++) add_choice(box,FOG[i]); cur=lit.fog%50?-1:lit.fog/50; break;
    case R_SKY: for(int i=0;i<NSKY;i++) add_choice(box,SKY[i]); cur=lit.sky; break;
    case R_SOUND:
        for(int k=0;k<n_snd;k++) add_choice(box,snd[k].name);
        if(!n_snd) add_choice(box,"(none: File > Add sound)");
        cur= sel>=0 && obj[sel].icon>=1 && obj[sel].icon<=n_snd ? obj[sel].icon-1 : -1; break;
    case R_CLOUDS: add_choice(box,"Off"); add_choice(box,"On"); cur=lit.clouds; break;
    case R_STARS: add_choice(box,"Off"); add_choice(box,"On"); cur=lit.stars; break;
    }
    SendMessageA(box,0x14E,(U64)(I64)cur,0);                        /* CB_SETCURSEL */
}
/* put the panel's controls where they belong for what is selected */
static void place_panel(void){
    int y=panel_y, px=panel_x, pw=panel_w;
    for(int r=0;r<3;r++) MoveWindow(flabel[r],px,y+r*27+4,82,20,1);
    MoveWindow(field[0],px+84,y,pw-84,23,1);
    int each=(pw-84)/3;
    for(int k=0;k<3;k++){ MoveWindow(field[1+k],px+84+k*each,y+27,each-2,23,1); MoveWindow(field[4+k],px+84+k*each,y+54,each-2,23,1); }
    y+=field_rows*27;
    for(int i=0;i<NROW;i++){
        MoveWindow(label[i],px,y+i*27+4,82,20,1);
        MoveWindow(combo[i],px+84,y+i*27,pw-84,240,1);          /* height includes the drop list */
    }
    y+=combo_rows*27;
    MoveWindow(check[0],px,y+3,100,22,1); MoveWindow(check[1],px+104,y+3,110,22,1); MoveWindow(check[2],px,y+28,pw,22,1);
    MoveWindow(check[3],px,y+53,pw,22,1); MoveWindow(check[4],px,y+3,100,22,1); MoveWindow(check[5],px+104,y+3,110,22,1);
    MoveWindow(scriptbtn,px,y+3,pw,26,1);
    for(int i=0;i<3;i++) MoveWindow(skybtn[i],px,y+2+i*27,pw,25,1);
    InvalidateRect(wnd,0,1);
}
static void set_field(int f,const char *text){
    int i=0; for(;text[i] && i<31;i++) shown[f][i]=text[i];
    shown[f][i]=0; SetWindowTextA(field[f],shown[f]);
}
static void show_fields(void){
    int picks=0; for(int i=0;i<nobj;i++) picks+=picked[i];
    int one= !lighting_open && sel>=0 && picks==1;
    int type= one ? obj[sel].type : -1;
    int has_pos= one && (type<NTYPES || type==T_MESH || type==T_DECAL || type==T_MODEL || (type==T_LIGHT && obj[sel].parent<0));
    int has_size= one && (type<NTYPES || type==T_MESH || type==T_DECAL);
    field_rows= has_size?3 : has_pos?2 : one?1 : 0;
    int vis[3]={one,has_pos,has_size};
    for(int r=0;r<3;r++) ShowWindow(flabel[r],vis[r]?5:0);
    for(int f=0;f<NFIELD;f++){
        ShowWindow(field[f],vis[f==0?0:f<4?1:2]?5:0); EnableWindow(field[f],!playing);
        shown[f][0]=0;
    }
    if(!one) return;
    char s[32],*p;
    object_name(s,sel); set_field(0,s);
    v3 a=obj[sel].pos, h=obj[sel].half;
    float v[6]={a.x,a.y,a.z,h.x*2,h.y*2,h.z*2};
    for(int k=0;k<6;k++){ p=dec(s,v[k]); *p=0; set_field(1+k,s); }
}
/* a box was typed into: use the value if it changed */
static void apply_field(int f){
    if(sel<0 || playing || !shown[f][0]) return;
    char s[32]; GetWindowTextA(field[f],s,sizeof s);
    if(same(s,shown[f])) return;
    set_field(f,s);                                   /* so it is only used once */
    if(f==0){
        char *name=obj[sel].name; int n=0, i=0;
        while(s[i]==' ') i++;
        for(;s[i] && n<NAME_LEN-1;i++) name[n++]=s[i];
        while(n<NAME_LEN) name[n++]=0;
        modified=1; fill_list(); return;
    }
    float v;
    if(!parse_number(s,&v)) { show_fields(); return; }
    Obj *b=&obj[sel];
    if(f<4){
        v=fmin_(fmax_(v,-MAXPOS),MAXPOS);
        v3 by=V(f==1?v-b->pos.x:0, f==2?v-b->pos.y:0, f==3?v-b->pos.z:0);
        move_tree(sel,by);
    } else {
        if(!is_geo(b->type)) return;
        float h=fmin_(fmax_(v*.5f,.1f),MAXHALF);
        if(f==4) b->half.x=h; else if(f==5) b->half.y=h; else b->half.z=h;
    }
    refresh_objects(); modified=1; dirty=1; still=0;
    show_fields(); show_info();
}
static void flush_fields(void){ for(int f=0;f<NFIELD;f++) apply_field(f); }
static void show_panel(void){
    int kinds[NROW]={0}, n=0, parts=0, lights=0, picks=0, anchored=1, collide=1, item=1, tool=1, sounds=0, soundon=1, soundloop=1;
    for(int i=0;i<nobj;i++){
        picks+=picked[i];
        if(!affected(i)) continue;
        if(is_part(i)){ parts++; anchored&=obj[i].anchored; collide&=obj[i].collide; item&=obj[i].item; tool&=obj[i].tool; }
        if(obj[i].type==T_SOUND && picked[i]){ sounds++; soundon&=obj[i].playing; soundloop&=obj[i].loop; }
        if(obj[i].type==T_LIGHT && picked[i]) lights++;
    }
    if(lighting_open){ kinds[0]=R_TIME; kinds[1]=R_BRIGHT; kinds[2]=R_FOG; kinds[3]=R_SKY; kinds[4]=R_CLOUDS; kinds[5]=R_STARS; }
    else if(sel>=0){
        if(parts){ kinds[n++]=R_MAT; kinds[n++]=R_COL; kinds[n++]=R_TRANS; }
        else if(lights && obj[sel].type==T_LIGHT){ kinds[n++]=R_LCOL; kinds[n++]=R_POWER; }
        else if(sounds && obj[sel].type==T_SOUND) kinds[n++]=R_SOUND;
        if(picks==1) kinds[n++]=R_PARENT;
    }
    show_fields();
    combo_rows= lighting_open ? 6 : n;
    for(int r=0;r<NROW;r++) fill_row(r,kinds[r]);
    for(int c=0;c<3;c++) ShowWindow(check[c],!lighting_open && parts?5:0);
    ShowWindow(check[3],!lighting_open && parts && item?5:0);
    ShowWindow(check[4],!lighting_open && sounds?5:0); ShowWindow(check[5],!lighting_open && sounds?5:0);
    SendMessageA(check[0],0xF1,anchored,0); SendMessageA(check[1],0xF1,collide,0); SendMessageA(check[2],0xF1,item,0);      /* BM_SETCHECK */
    SendMessageA(check[3],0xF1,tool,0); SendMessageA(check[4],0xF1,soundon,0); SendMessageA(check[5],0xF1,soundloop,0);
    for(int b=0;b<3;b++) ShowWindow(skybtn[b],lighting_open?5:0);
    ShowWindow(scriptbtn,!lighting_open && sel>=0 && obj[sel].type==T_SCRIPT?5:0);
    EnableWindow(scriptbtn,!playing);
    place_panel();
    for(int r=0;r<NROW;r++) EnableWindow(combo[r],!playing);
    for(int c=0;c<6;c++) EnableWindow(check[c],!playing);
    for(int b=0;b<3;b++) EnableWindow(skybtn[b],!playing);
    show_info();
}
/* rebuild the object tree */
#include "icons.h"
static H ic_dc; static unsigned *ic_px;
static int icon_of(int i){
    switch(obj[i].type){
    case T_MODEL: return is_starter_name(obj[i].name)?4:(obj[i].tool?3:2);
    case T_LIGHT: return 5; case T_SCRIPT: return 0; case T_SOUND: return 6; case T_DECAL: return 7; case T_MESH: return 2;
    } return 1;
}
static void draw_list_item(const char *ds){          /* WM_DRAWITEM of the object list */
    U64 id=*(const unsigned*)(ds+8), st=*(const unsigned*)(ds+16); H dc=*(H*)(ds+32); const RECT_ *rc=(const RECT_*)(ds+40);
    if((int)id<0) return;
    char s[300]; s[0]=0; SendMessageA(list,0x189,id,(I64)s);
    if(id==0){ const char *l=T("Lighting"); int i=0; for(;l[i] && i<298;i++) s[i]=l[i]; s[i]=0; }
    int sp=0; while(s[sp]==' ') sp++;
    int icon= id==0?5:icon_of(order[id-1]);
    unsigned bg= (st&1)?0xD77800u:0xFFFFFFu, fg=(st&1)?0xFFFFFFu:0x000000u;      /* 0xBBGGRR */
    SetBkColor(dc,bg); SetTextColor(dc,fg); SelectObject(dc,font);
    ExtTextOutRaw(dc,rc->l,rc->t,2,rc,"",0);                                    /* fills the row */
    int x=rc->l+3+sp*2;
    if(!ic_dc){
        H wdc=GetDC(list); ic_dc=CreateCompatibleDC(wdc); BMI_ bi={0}; bi.size=40; bi.w=LIC; bi.h=-LIC; bi.planes=1; bi.bits=32;
        H bmp=CreateDIBSection(wdc,&bi,0,(void**)&ic_px,0,0); if(bmp) SelectObject(ic_dc,bmp);
    }
    if(ic_px){
        unsigned bgr=((bg&255u)<<16)|(bg&0xFF00u)|(bg>>16);
        for(int k=0;k<LIC*LIC;k++){
            unsigned c=LISTICON[icon][k], a=c>>24, r=(c>>16)&255, g=(c>>8)&255, b=c&255;
            unsigned R=(bgr>>16)&255, G=(bgr>>8)&255, B=bgr&255;
            ic_px[k]=(((r*a+R*(255-a))/255)<<16)|(((g*a+G*(255-a))/255)<<8)|((b*a+B*(255-a))/255);
        }
        GdiFlush(); StretchBlt(dc,x,rc->t+(rc->b-rc->t-LIC)/2,LIC,LIC,ic_dc,0,0,LIC,LIC,0xCC0020);
    }
    int n=0; while(s[sp+n]) n++;
    ExtTextOutRaw(dc,x+LIC+4,rc->t+(rc->b-rc->t-15)/2,0,0,s+sp,n);
}
static void fill_list(void){
    I64 top=SendMessageA(list,0x18E,0,0);
    SendMessageA(list,0x0B,0,0);                                    /* no flicker while refilling */
    SendMessageA(list,0x184,0,0);                                   /* LB_RESETCONTENT */
    SendMessageA(list,0x180,0,(I64)"Lighting");
    int n=build_order(), caret=lighting_open?0:-1;
    for(int r=0;r<n;r++){
        char s[300],*p=s; int i=order[r];
        for(int d=0;d<depth_of[r] && d<12;d++) p=put(p,"      ");
        p=name_of(p,i); *p=0;
        SendMessageA(list,0x180,0,(I64)s);
        if(picked[i]) SendMessageA(list,0x185,1,r+1);               /* LB_SETSEL */
        if(i==sel) caret=r+1;
    }
    if(lighting_open) SendMessageA(list,0x185,1,0);
    SendMessageA(list,0x197,(U64)top,0);
    if(caret>=0) SendMessageA(list,0x19E,(U64)caret,0);             /* scroll it into view */
    SendMessageA(list,0x0B,1,0); InvalidateRect(list,0,1);
    show_panel();
}
/* the user clicked in the list */
static void list_changed(void){
    int caret=(int)SendMessageA(list,0x19F,0,0), count=(int)SendMessageA(list,0x18B,0,0);
    if(playing) return;
    close_editor();
    if(caret==0 && SendMessageA(list,0x187,0,0)>0){
        lighting_open=1; select_only(-1);
        SendMessageA(list,0x185,0,-1); SendMessageA(list,0x185,1,0);
    } else {
        lighting_open=0; SendMessageA(list,0x185,0,0);
        select_only(-1);
        build_order();
        for(int r=1;r<count && r<=nobj;r++) if(SendMessageA(list,0x187,(U64)r,0)>0){
            int i=order[r-1]; picked[i]=1;
            if(sel<0 || r==caret) sel=i;
        }
    }
    show_panel(); dirty=1; still=0;
}
static void set_tool(int m){
    tool_mode=m;
    SendMessageA(tool[0],0xF1,m==0,0); SendMessageA(tool[1],0xF1,m==1,0); SendMessageA(tool[2],0xF1,m==2,0);      /* BM_SETCHECK */
    dirty=1;
}
static void changed(void){ dirty=1; still=0; show_info(); }

static void release_input(void){ for(int i=0;i<256;i++) keys[i]=0; drag=0; gizmo_drag_on=0; grab.axis=-1; wheel=0; }
static void layout(void);
static void set_full(int on){
    if(on==full) return;
    release_input();
    full=on;
    for(int i=0;i<NTOOL;i++) ShowWindow(tool[i],on?0:5);
    ShowWindow(list,on?0:5); ShowWindow(info,on?0:5); ShowWindow(status,on?0:5);
    if(on){
        for(int i=0;i<3;i++){ ShowWindow(flabel[i],0); ShowWindow(skybtn[i],0); }
        for(int i=0;i<NFIELD;i++) ShowWindow(field[i],0);
        for(int i=0;i<NROW;i++){ ShowWindow(label[i],0); ShowWindow(combo[i],0); }
        for(int c=0;c<6;c++) ShowWindow(check[c],0); ShowWindow(scriptbtn,0);
    }
    window_fullscreen(wnd,on,menu);
    layout();
    if(!on) fill_list();                       /* brings the panel's controls back */
    SetFocus(view); dirty=1;
}
static void set_playing(int on,int human){
    if(on==playing) return;
    release_input();
    if(!on) set_full(0);
    if(on){
        close_editor();
        if(human && !player_room()){ MessageBoxA(wnd,"Out of memory for the human.","POV - Blocks Studio",0x30); release_input(); return; }
        int bad=play_start();
        if(bad>=0){                                          /* show which script is wrong */
            select_only(bad); lighting_open=0; fill_list();
            char s[520],*p=s; p=name_of(p,bad); p=put(p,T(" has a mistake.\n\n")); p=put(p,script_error); *p=0;
            MessageBoxA(wnd,s,"POV - Blocks Studio",0x30); release_input(); return;
        }
        if(human) player_spawn();
    } else { play_stop(); for(int i=0;i<256;i++) script_keys[i]=0; }
    set_ui_text(tool[6],on && player<0?"Stop (F5)":"Play (F5)");
    set_ui_text(tool[7],on && player>=0?"Stop (F6)":"Human (F6)");
    EnableWindow(tool[6],!on || player<0); EnableWindow(tool[7],!on || player>=0);
    for(int i=0;i<6;i++) EnableWindow(tool[i],!on);
    EnableWindow(list,!on);
    fill_list(); dirty=1; still=0;
}
static void warn(const char *text){ MessageBoxA(wnd,text,"POV - Blocks Studio",0x30); release_input(); }
static void close_editor(void){
    if(editing_obj<0) return;
    int s=obj[editing_obj].script;
    for(int i=0;i<SRC_MAX;i++) script_src[s][i]=0;
    GetWindowTextA(editor,script_src[s],SRC_MAX);
    editing_obj=-1;
    ShowWindow(editor,0); ShowWindow(view,5);
    set_ui_text(scriptbtn,"Edit script...");
    dirty=1;
}
static void open_editor(void){
    if(sel<0 || obj[sel].type!=T_SCRIPT || playing) return;
    if(obj[sel].script<0){
        int s=free_script();
        if(s<0){ warn("Out of memory for another script."); return; }
        obj[sel].script=s; set_source(s,"");
    }
    release_input();
    editing_obj=sel;
    SetWindowTextA(editor,script_src[obj[sel].script]);
    ShowWindow(view,0); ShowWindow(editor,5);
    set_ui_text(scriptbtn,"Done (back to 3D)");
    SetFocus(editor);
}
/* the Done button: point out mistakes before closing */
static void finish_editor(void){
    int who=editing_obj;
    if(who<0) return;
    static char text[SRC_MAX];
    text[0]=0; GetWindowTextA(editor,text,SRC_MAX);
    if(!compile(&prog[0],text)){
        char s[520],*p=s; p=put(p,script_error); p=put(p,T("\n\nKeep editing?")); *p=0;
        int again=MessageBoxA(wnd,s,"Script mistake",0x34)==6;
        release_input();
        if(again){ SetFocus(editor); return; }
    }
    close_editor();
}
static int may_discard(void){
    if(!modified) return 1;
    int yes=MessageBoxA(wnd,"This map has unsaved changes. Discard them?","POV - Blocks Studio",0x24)==6;
    release_input(); return yes;
}
/* kind: 0 map, 1 picture, 2 object */
static int ask_path(char *out,int saving,int kind){
    OFN_ o={0};
    o.size=sizeof o; o.owner=wnd;
    o.filter= kind==1 ? "Bitmap pictures (*.bmp)\0*.bmp\0" : kind==3 ? "PNG pictures (*.png)\0*.png\0" : kind==4 ? "Sound files (*.wav, *.mp3)\0*.wav;*.mp3\0" : kind==5 ? "3D models (*.obj)\0*.obj\0All files (*.*)\0*.*\0" : kind==2 ? "POV - Blocks objects (*.mapobj)\0*.mapobj\0All files (*.*)\0*.*\0" : "POV - Blocks maps (*.voidmap)\0*.voidmap\0All files (*.*)\0*.*\0";
    o.file=out; o.maxfile=sizeof path; o.defext= kind==1 ? "bmp" : kind==3 ? "png" : kind==4 ? "wav" : kind==5 ? "obj" : kind==2 ? "mapobj" : "voidmap";
    o.flags=0x80000|0x8|0x4|0x800|(saving?0x2:0x1000);     /* explorer, keep folder, confirm overwrite / must exist */
    int ok= saving ? GetSaveFileNameA(&o) : GetOpenFileNameA(&o);
    release_input(); return ok;
}
static void copy_path(char *to,const char *from){ int i=0; for(;from[i] && i<(int)sizeof path-1;i++) to[i]=from[i]; to[i]=0; }
static int write_all(const char *name,int len){
    H f=CreateFileA(name,0x40000000,0,0,2,0x80,0);
    if(f==(H)(I64)-1){ warn("Could not create the file."); return 0; }
    DW done_=0; int ok=WriteFile(f,filebuf,(DW)len,&done_,0) && done_==(DW)len;
    ok=CloseHandle(f) && ok;
    if(!ok) warn("Could not write the whole file.");
    return ok;
}
/* returns the length read into filebuf, or -1 */
static int read_all(const char *name){
    int got=slurp(name);
    if(got<0){ warn(got==-1?"Could not open the file.":"That file is too big to open."); return -1; }
    return got;
}
static void save_file(int ask){
    char name[520]; copy_path(name,path);
    if((ask || !*name) && !ask_path(name,1,0)) return;
    if(!make_buffer(map_size())){ warn("Out of memory."); return; }
    int ok=write_all(name,save_map(filebuf));
    drop_buffer();
    if(!ok) return;
    copy_path(path,name); modified=0;
}
static void open_file(void){
    if(!may_discard()) return;
    char name[520]; name[0]=0;
    if(!ask_path(name,0,0)) return;
    int got=read_all(name);
    if(got<0) return;
    int ok=load_map(filebuf,got);
    drop_buffer();
    if(!ok){ warn("This is not a valid .voidmap file."); return; }
    copy_path(path,name); modified=0; lighting_open=0; fill_list(); dirty=1;
}
static char *read_small(const char *name,int *len){
    H f=CreateFileA(name,0x80000000,1,0,3,0x80,0);
    if(f==(H)(I64)-1) return 0;
    DW high=0, size=GetFileSize(f,&high);
    if(high || size>(16u<<20)){ CloseHandle(f); return 0; }
    char *b=VirtualAlloc(0,size+1,0x3000,4); DW got=0;
    if(!b || !ReadFile(f,b,size,&got,0)){ CloseHandle(f); return 0; }
    CloseHandle(f); *len=(int)got; return b;
}
/* the meshes in the selection: the selected mesh, or the ones inside the selected model */
static int sel_meshes(int *ids,int cap){
    int n=0;
    if(sel<0) return 0;
    for(int i=0;i<nobj && n<cap;i++) if(obj[i].type==T_MESH && under(i,sel)) ids[n++]=obj[i].id;
    return n;
}
static int find_mesh_obj(int id){ for(int i=0;i<nobj;i++) if(obj[i].type==T_MESH && obj[i].id==id) return i; return -1; }
static int do_hitboxes(void){
    int ids[32], n=sel_meshes(ids,32), total=0;
    for(int k=0;k<n;k++){ int m=find_mesh_obj(ids[k]); if(m>=0) total+=hitboxes_make(m,32); }
    modified= modified || total>0; fill_list(); dirty=1; return n? total : -1;
}
static void hitbox_command(int remove){
    int ids[32], n=sel_meshes(ids,32);
    if(!n){ warn("Select a 3D model (a Mesh, or a model with meshes inside) first."); return; }
    if(remove){
        int total=0; for(int k=0;k<n;k++){ int m=find_mesh_obj(ids[k]); if(m>=0) total+=hitboxes_remove(m); }
        modified=1; select_only(-1); fill_list(); dirty=1;
        warn(total?"The hitboxes were removed.":"There were no hitboxes to remove."); return;
    }
    int t=do_hitboxes();
    if(t<=0) warn("Could not make hitboxes: not enough room.");
    else { char s[200],*p=s; p=put(p,"Made "); p=num(p,t); p=put(p," invisible solid blocks that follow the shape.\r\nEdit > Show hitboxes lets you see (and move) them. In the Transparency box, \"Invisible (hitbox)\" turns any block into a hitbox."); *p=0; warn(s); }
}
static int load_texture(const char *from);
static void import_model(void){
    char name[520]; name[0]=0;
    if(!ask_path(name,0,5)) return;
    int got=read_all(name);
    if(got<0) return;
    char ml[128]; char *mt=0; int mlen=0;
    if(obj_mtllib((const char*)filebuf,got,ml,128)){
        char full[700]; int n=0, slash=0;
        for(int i=0;name[i];i++) if(name[i]=='\\'||name[i]=='/') slash=i+1;
        for(int i=0;i<slash && n<520;i++) full[n++]=name[i];
        for(int i=0;ml[i] && n<690;i++) full[n++]=ml[i];
        full[n]=0; mt=read_small(full,&mlen);
    }
    char base[NAME_LEN]; { int s=0,n=0; for(int i=0;name[i];i++) if(name[i]=='\\'||name[i]=='/') s=i+1;
        for(int i=s;name[i] && name[i]!='.' && n<NAME_LEN-1;i++) base[n++]=name[i]; base[n]=0; if(!n){ base[0]='M'; base[1]='o'; base[2]='d'; base[3]='e'; base[4]='l'; base[5]=0; } }
    v3 at=clamp_pos(add(G.pos,mul(look_dir(),12)));
    at.y=surface_at(at.x,at.z); if(at.y<-100) at.y=G.pos.y;
    /* a picture to wrap it in: the one the .mtl names (next to the .obj), or one the person picks */
    obj_tex_id=0;
    if(mt){
        char pn[260];
        if(mtl_map(mt,mlen,pn,260)){
            char full[800]; int n=0, slash=0;
            for(int i=0;name[i];i++) if(name[i]=='\\'||name[i]=='/') slash=i+1;
            for(int i=0;i<slash && n<520;i++) full[n++]=name[i];
            for(int i=0;pn[i] && n<790;i++) full[n++]=pn[i];
            full[n]=0; obj_tex_id=load_texture(full);
        }
    }
    if(!obj_tex_id && MessageBoxA(wnd,"Add a texture (a .png picture) to wrap around this model?\n\nYou can also do it later with Edit > Texture of the 3D model.","POV - Blocks Studio",0x24)==6){
        release_input(); obj_tex_id=load_texture(0);
    }
    release_input();
    int m=import_obj((const char*)filebuf,got,mt,mlen,base,8.f,at);
    obj_tex_id=0;
    drop_buffer(); if(mt) VirtualFree(mt,0,0x8000);
    if(m<0){ warn(obj_err?obj_err:"This 3D model could not be imported."); return; }
    modified=1; lighting_open=0; fill_list(); dirty=1;
    if(MessageBoxA(wnd,"Make automatic hitboxes for this model?\n\nWithout hitboxes the human walks straight through it. (You can do it later with Edit > Make hitboxes.)","POV - Blocks Studio",0x24)==6){
        release_input(); do_hitboxes();
    }
    release_input();
}
/* Edit > Texture of the 3D model: wrap a picture round the selected mesh(es), or take it off again */
static void texture_meshes(void){
    int n=0; for(int i=0;i<nobj;i++) if(affected(i) && obj[i].type==T_MESH && obj[i].mesh>0 && obj[i].mesh<=n_mesh) n++;
    if(!n){ warn("Select a 3D model (a Mesh, or a model with meshes inside) first."); return; }
    int r=MessageBoxA(wnd,"Yes: choose a .png picture to wrap round the model.\nNo: take the texture off.\nCancel: change nothing.","POV - Blocks Studio",0x23);
    release_input();
    if(r==2) return;
    int id=0;
    if(r==6){ id=load_texture(0); if(!id) return; }
    for(int i=0;i<nobj;i++) if(affected(i) && obj[i].type==T_MESH && obj[i].mesh>0 && obj[i].mesh<=n_mesh){
        Mesh *M=&meshes[obj[i].mesh];
        if(id && !M->uv) mesh_make_uv(obj[i].mesh);
        M->tex=id;
        if(id) obj[i].color=0;                                  /* a colour of its own would hide the picture */
    }
    modified=1; dirty=1; still=0; show_info();
}
static void export_object(void){
    if(sel<0){ warn("Select a model or an object first."); return; }
    char name[520]; name[0]=0;
    if(!ask_path(name,1,2)) return;
    if(!make_buffer(map_size())){ warn("Out of memory."); return; }
    write_all(name,save_object(filebuf));
    drop_buffer();
}
static void import_object(void){
    char name[520]; name[0]=0;
    if(!ask_path(name,0,2)) return;
    int got=read_all(name);
    if(got<0) return;
    v3 at=clamp_pos(add(G.pos,mul(look_dir(),10)));
    at.y=surface_at(at.x,at.z); if(at.y<-100) at.y=G.pos.y;
    int r=load_object(filebuf,got,at);
    drop_buffer();
    if(r==0){ warn("This is not a valid .mapobj file."); return; }
    if(r<0){ warn("Out of memory: that object does not fit."); return; }
    modified=1; lighting_open=0; fill_list(); dirty=1;
}
/* ask for a .png (300 x 300 or more) and shrink it: 64 x 64 for an icon, 128 x 128 for a decal.
   Returns 1 with the picture in out; *aspect is width / height. */
/* decodes a .png held in memory; returns 0 when fine, otherwise 1..4 (what the message says) or 5 (could not read) */
static int png_mem(const unsigned char *d,int got,int decal,unsigned char *out,float *aspect){
    PngInfo pi; int bad=png_info(d,got,&pi);
    if(bad) return bad;
    unsigned char *work=VirtualAlloc(0,(U64)got+pi.raw+16,0x3000,4);
    int fail= !work || (decal ? png_decal(d,got,&pi,work,out) : png_icon(d,got,&pi,work,out));
    if(work) VirtualFree(work,0,0x8000);
    if(fail) return work?5:6;
    *aspect=(float)pi.w/(float)pi.h;
    return 0;
}
static void png_say(int bad){
    warn(bad==1?"This is not a valid .png file.":bad==2?"The picture must be at least 300 x 300 pixels.":bad==3?"That picture is too large. Use one up to 4096 x 4096.":bad==4?"That kind of .png is not supported (interlaced). Save it again without interlacing.":bad==5?"Could not read this .png. It may be damaged.":"Out of memory.");
}
static int load_png(int decal,unsigned char *out,float *aspect){
    char name[520]; name[0]=0;
    if(!ask_path(name,0,3)) return 0;
    int got=read_all(name);
    if(got<0) return 0;
    int bad=png_mem(filebuf,got,decal,out,aspect);
    drop_buffer();
    if(bad){ png_say(bad); return 0; }
    return 1;
}
/* a picture to wrap round a 3D model (any .png of 16 x 16 or more) -> a decal number, 0 when none was added.
   from: a path to try first (no question, no message), or 0 to ask. */
static int load_texture(const char *from){
    static unsigned char pic[DECAL_BYTES]; float asp; char name[520]; int len=0; char *d;
    if(from) copy_path(name,from); else { name[0]=0; if(!ask_path(name,0,3)) return 0; }
    d=read_small(name,&len);
    if(!d){ if(!from) warn("Could not open the file."); return 0; }
    png_min=16; int bad=png_mem((const unsigned char*)d,len,1,pic,&asp); png_min=300;
    VirtualFree(d,0,0x8000);
    if(bad){ if(!from) png_say(bad); return 0; }
    int id=add_decal(pic);
    if(!id && !from) warn("This map already holds 16 different decal pictures.");
    return id;
}
/* the picture a picked-up item shows in the backpack: any .png of 300 x 300 or more.
   With a Decal selected it changes the decal's picture instead. */
static void set_item_icon(void){
    if(sel>=0 && obj[sel].type==T_DECAL){
        static unsigned char pic[DECAL_BYTES]; float asp;
        if(!load_png(1,pic,&asp)) return;
        int id=add_decal(pic);
        if(!id){ warn("This map already holds 16 different decal pictures."); return; }
        obj[sel].icon=id; modified=1; dirty=1; still=0; return;
    }
    int parts=0; for(int i=0;i<nobj;i++) if(affected(i) && is_part(i)) parts++;
    if(!parts){ warn("Select the part (or parts) that should be items first.\r\nTo put a picture on a surface, use Insert > Decal."); return; }
    static unsigned char icon[ICON_BYTES]; float asp;
    if(!load_png(0,icon,&asp)) return;
    int id=add_icon(icon);
    if(!id){ warn("This map already holds 63 different icons."); return; }
    for(int i=0;i<nobj;i++) if(affected(i) && is_part(i)){ obj[i].icon=id; obj[i].item=1; }
    modified=1; show_info(); dirty=1;
}
/* any plain .wav; it is kept inside the map and played with play("name") */
static void add_sound_file(void){
    char name[520]; name[0]=0;
    if(!ask_path(name,0,4)) return;
    int n=0; while(name[n]) n++;
    int isw=n>=5 && name[n-4]=='.' && (name[n-3]|32)=='w' && (name[n-2]|32)=='a' && (name[n-1]|32)=='v';
    int ism=n>=5 && name[n-4]=='.' && (name[n-3]|32)=='m' && (name[n-2]|32)=='p' && name[n-1]=='3';
    if(!isw && !ism){ warn("Only .wav and .mp3 files can be added."); return; }
    int got=read_all(name);
    if(got<0) return;
    int s=n; while(s>0 && name[s-1]!='\\' && name[s-1]!='/') s--;
    char sname[NAME_LEN]; int k=0; for(int i=s;i<n-4 && k<NAME_LEN-1;i++) sname[k++]=name[i]; sname[k]=0;
    int id=add_sound(sname,filebuf,got);
    drop_buffer();
    if(id==-1){ warn("That sound cannot be played. Use an .mp3 (up to 8 MB) or a plain .wav (PCM, 8 or 16 bit, up to 1 MB)."); return; }
    if(id==-2){ warn("No room for more sounds in this map (24 sounds, 10 MB)."); return; }
    sound_push(SND_CUSTOM+id); modified=1;
    char msg[160]; char *p=put(msg,T("Added the sound \"")); p=put(p,sname); p=put(p,T("\".\r\nPlay it from a script with play(\"")); p=put(p,sname); p=put(p,T("\").\r\nNamed jump, death, fling or group, it replaces the game's own sound."));
    *p=0; MessageBoxA(wnd,msg,"POV - Blocks Studio",0x40); release_input();
}
static void new_map(int empty){
    if(!may_discard()) return;
    if(empty) new_void(); else default_map();
    path[0]=0; modified=0; lighting_open=0; fill_list();
}

/* new things appear a few units in front of the camera; special: 1 mirror ball, 2 spawn point */
static void insert(int type,int special){
    int holder=-1;
    if(sel>=0 && can_hold(sel,-1) && (insert_inside || type==T_SCRIPT || type==T_SOUND || type==T_DECAL || (type==T_LIGHT && is_part(sel)))) holder=sel;
    v3 p=clamp_pos(add(G.pos,mul(look_dir(),special==1?12.f:8.f)));
    float g=surface_at(p.x,p.z);
    v3 half= type==BALL?V(1,1,1):type==CYLINDER||type==CONE?V(.7f,1,.7f):type<NTYPES?V(.8f,.8f,.8f):V(.3f,.3f,.3f);
    int ok;
    static unsigned char dpic[DECAL_BYTES]; float asp=1; int decal_id=0;
    if(type==T_DECAL){                               /* a picture first: any .png of 300 x 300 or more */
        if(!load_png(1,dpic,&asp)) return;
        decal_id=add_decal(dpic);
        if(!decal_id){ warn("This map already holds 16 different decal pictures."); return; }
        half= asp>=1 ? V(2,2/asp,.03f) : V(2*asp,2,.03f);
    }
    if(special==2){                                  /* the pad lies on the ground, facing away from us */
        if(g>-100) p.y=g+.2f; else p.y-=2.5f;
        ok=add_spawn(p,G.yaw);
    } else {
        if(g>-100) p.y=fmax_(p.y,g+(special==1?3.f:1.2f));
        ok= special==1 ? add_mirror_ball(p) : type==T_SCRIPT ? add_script(p) : add_object(type,p,half);
    }
    if(ok && type==T_SOUND){ obj[sel].icon= n_snd?1:0; if(!n_snd) warn("There are no sounds in this map yet.\r\nUse File > Add sound from .wav or .mp3..., then pick it in the Sound box."); }
    if(ok && type==T_DECAL){
        Obj *d=&obj[sel]; d->icon=decal_id;
        if(holder>=0 && is_part(holder)){              /* stick it to the front face of the part */
            const Obj *h=&obj[holder];
            float hx=h->half.x, hy=hx/asp; if(hy>h->half.y){ hy=h->half.y; hx=hy*asp; }
            d->half=V(hx,hy,.03f);
            for(int k=0;k<3;k++) d->ax[k]=h->ax[k];
            d->pos=sub(h->pos,mul(h->ax[2],h->half.z+.035f));
        } else {                                        /* in the air, facing us */
            v3 look=norm(V(fsin(G.yaw),0,fcos(G.yaw)));
            d->ax[2]=look; d->ax[0]=V(look.z,0,-look.x); d->ax[1]=V(0,1,0);
            if(g>-100) d->pos.y=fmax_(d->pos.y,g+d->half.y+.1f);
        }
        refresh_objects();
    }
    if(!ok){ warn("Out of memory: no more objects fit."); return; }
    if(holder>=0) set_parent(sel,holder);
    modified=1; lighting_open=0;
    fill_list();
}
#include "dlgs.h"
/* the colour of the selected parts: any colour, from the RGB picker */
static void pick_object_colour(void){
    if(sel<0 || playing || !is_part(sel)) return;
    unsigned c= obj[sel].color>=NCOL ? (unsigned)obj[sel].color&0xFFFFFF : rgb_of(obj[sel].color);
    if(!pick_colour(&c)) return;
    for(int i=0;i<nobj;i++) if(is_part(i) && affected(i)) obj[i].color=(int)(COL_CUSTOM|c);
    refresh_objects(); modified=1; changed(); show_panel();
}
/* a .bmp of any size is scaled by Windows to the panorama size */
static int load_sky_picture(void){
    char name[520]; name[0]=0;
    if(!ask_path(name,0,1)) return 0;
    H bmp=LoadImageA(0,name,0,PIC_W,PIC_H,0x10|0x2000);
    if(!bmp){ warn("Could not read that picture. It has to be a .bmp file."); return 0; }
    H dc=CreateCompatibleDC(0);
    BMI_ bi={0}; bi.size=40; bi.w=PIC_W; bi.h=-PIC_H; bi.planes=1; bi.bits=32;
    GdiFlush();
    int rows=GetDIBits(dc,bmp,0,PIC_H,fb,&bi,0);          /* the screen buffer doubles as scratch space */
    DeleteDC(dc); DeleteObject(bmp);
    dirty=1;
    if(rows!=PIC_H){ warn("Could not read that picture."); return 0; }
    for(int y=0;y<PIC_H;y++) for(int x=0;x<PIC_W;x++){
        unsigned p=fb[y*PIC_W+x];
        sky_pic[y][x][0]=(unsigned char)(p>>16); sky_pic[y][x][1]=(unsigned char)(p>>8); sky_pic[y][x][2]=(unsigned char)p;
    }
    has_pic=1; lit.sky=SKY_PICTURE; modified=1;
    return 1;
}
static void lighting_changed(void){ apply_lighting(); modified=1; show_panel(); dirty=1; still=0; }
/* ---- tools and the Animator ---- */
static void name_new(int i,const char *base){          /* "Tool 1", "Tool 2" ... the first one nobody has */
    for(int n=1;;n++){
        char want[NAME_LEN]; char *p=put(want,base); *p++=' ';
        char d[12]; int k=0, v=n; do{ d[k++]=(char)('0'+v%10); v/=10; }while(v); while(k) *p++=d[--k]; *p=0;
        int used=0; for(int j=0;j<nobj;j++) if(j!=i && same_text(obj[j].name,want)) used=1;
        if(!used){ for(int c=0;c<NAME_LEN;c++) obj[i].name[c]= c<(int)(p-want+1) ? want[c] : 0; return; }
    }
}
static void insert_tool(int starter){
    v3 p=clamp_pos(add(G.pos,mul(look_dir(),8.f)));
    float g=surface_at(p.x,p.z); if(g>-100) p.y=fmax_(p.y,g+2.f);
    if(!reserve(nobj+3)){ warn("Out of memory: no more objects fit."); return; }
    add_object(T_MODEL,p,V(.5f,.5f,.5f)); int m=nobj-1;
    if(starter){ const char *s="StarterTools"; for(int c=0;c<NAME_LEN;c++) obj[m].name[c]= c<13 ? s[c] : 0; }
    else {
        obj[m].tool=1; name_new(m,"Tool");
        add_object(BLOCK,p,V(.2f,1.f,.2f)); int h=nobj-1; const char *s="handle"; for(int c=0;c<NAME_LEN;c++) obj[h].name[c]= c<7 ? s[c] : 0;
        obj[h].anchored=1; obj[h].color=3; set_parent(h,m);
    }
    select_only(m); modified=1; lighting_open=0; fill_list();
    if(starter) warn("Tools put inside this model (a model named StarterTools) are in the backpack when the human starts.\r\nInsert > Tool, then drag it into this model with the Parent box.");
    else warn("A Tool is a model the human picks up. The block called \"handle\" is what the hand holds; add more blocks as you like.\r\nPut a script inside the Tool; in it self.equipped and self.activated (true once per swing) tell what the player does.\r\nA name ending in -25 sets the damage (\"Sword -25\").");
}
static int anim_target(void){ return sel>=0 && is_anim(sel) ? sel : -1; }
static void anim_say(int ok,const char *good){
    if(!ok){ warn(an_msg?an_msg:"That did not work."); return; }
    modified=1; refresh_objects(); fill_list();
    int n=0; for(;good[n] && n<299;n++) note[n]=good[n]; note[n]=0; show_info();
}
static void animator(int id){
    int a=anim_target();
    char s[520]; char *p;
    if(id==C_ANEW){
        int n=an_new(an_model_of(sel));
        if(n<0){ warn(an_msg?an_msg:"Out of memory."); return; }
        modified=1; fill_list();
        warn("Animation made inside the model.\r\n\r\n1. Put the model's blocks in the first pose, then Animator > Record keyframe.\r\n2. Move the blocks, Record keyframe again (as many as you like).\r\n3. Animator > Preview plays it. The first block of the model stays still; the others move.\r\nScripts start it with  a = find(\"Animation 1\")  then  a.playing = true  (a.loop = true to repeat).");
        return;
    }
    if(id==C_APREVIEW){
        if(a<0 && sel>=0 && an_model_of(sel)>=0){ for(int i=0;i<nobj;i++) if(is_anim(i) && obj[i].parent==an_model_of(sel)){ a=i; break; } }
        if(a<0){ warn("Select an Animation first."); return; }
        if(!an_prepare(a) || an_d.nk<1){ warn(an_msg?an_msg:"Record some keyframes first."); return; }
        preview_anim=a; set_playing(1,0); return;
    }
    if(id>=C_ASPACE && id<=C_ASPACE+3){
        static const float sp[4]={.25f,.5f,1.f,2.f}; an_space=sp[id-C_ASPACE];
        for(int i=0;i<4;i++) CheckMenuItem(menu,C_ASPACE+i,i==id-C_ASPACE?8:0);
        return;
    }
    if(a<0){ warn("Select an Animation object first (Animator > New animation makes one)."); return; }
    int ok=0; const char *msg="";
    if(id==C_AREC){ ok=an_take_key(a,0,1); msg="Keyframe recorded"; }
    else if(id==C_AUPD){ ok=an_take_key(a,an_cur,0); msg="Keyframe replaced with the present pose"; }
    else if(id==C_ANEXT){ ok=an_show(a,an_cur+1); msg="Showing keyframe"; }
    else if(id==C_APREV){ ok=an_show(a,an_cur-1); msg="Showing keyframe"; }
    else if(id==C_ADEL){ ok=an_drop_last(a); msg="Last keyframe removed"; }
    if(!ok){ warn(an_msg?an_msg:"That did not work."); return; }
    p=put(s,msg); p=put(p," "); { char d[12]; int k=0, v=an_cur+1; do{ d[k++]=(char)('0'+v%10); v/=10; }while(v); while(k) *p++=d[--k]; }
    p=put(p," of "); { char d[12]; int k=0, v=an_d.nk; if(id==C_ANEXT||id==C_APREV){ an_prepare(a); v=an_d.nk; } do{ d[k++]=(char)('0'+v%10); v/=10; }while(v); while(k) *p++=d[--k]; }
    *p=0; { int n=0; for(;s[n] && n<299;n++) note[n]=s[n]; note[n]=0; } modified=1; refresh_objects(); dirty=1; still=0; show_info();
}
static void set_language(int n);
static void command(int id){
    int editing= id==C_DUP||id==C_DEL||id==C_GROUP||id==C_UNGROUP||id==C_MBALL||id==C_MOVE||id==C_ROTATE||id==C_SCALE||
        (id>=C_NEWTOOL&&id<=C_APREVIEW)||id==C_ANCHOR||id==C_COLLIDE||id==C_ITEM||id==C_TOOL||id==C_PLAYING||id==C_LOOP||id==C_ICON||id==C_SOUND||id==C_LIGHTING||(id>=C_GROUND&&id<=C_HILLS)||(id>=C_SKYTOP&&id<=C_SKYPIC)||id==C_IMPORT||id==C_OBJ||id==C_HITBOX||id==C_HITRM||id==C_SCRIPT||id==C_SPAWN||id==C_GUIED||id==C_TERRAIN||id==C_RENDER||id==C_TEXTURE||id==C_PICKCOL||(id>=C_ADD&&id<C_ADD+NKIND);
    if(playing && editing) return;
    note[0]=0; flush_fields();
    if(id==C_SCRIPT){ if(editing_obj>=0) finish_editor(); else open_editor(); return; }
    close_editor();
    if(id==C_RESETMAP||id==C_NEWVOID||id==C_OPEN||id==C_SAVE||id==C_SAVEAS||id==C_EXPORT) set_playing(0,0);
    switch(id){
    case C_DUP:
        if(duplicate_selected()) modified=1; else if(sel>=0) warn("Out of memory: no more objects fit.");
        fill_list(); break;
    case C_DEL: if(delete_selected()) modified=1; fill_list(); break;
    case C_GROUP: if(group_selected()){ modified=1; sound_event(SND_GROUP); } fill_list(); break;
    case C_UNGROUP: if(ungroup_selected()) modified=1; fill_list(); break;
    case C_PLAY: set_playing(!playing,0); break;
    case C_CREDITS: credits_window(); break;
    case C_GUIED: gui_designer(); fill_list(); break;
    case C_TERRAIN: terrain_dialog(); break;
    case C_RENDER: render_window(); break;
    case C_TEXTURE: texture_meshes(); break;
    case C_PICKCOL: pick_object_colour(); break;
    case C_HUMAN: set_playing(!playing,1); break;
    case C_FULL:                                              /* play as the human on the whole screen */
        if(full) set_full(0);
        else { if(!playing) set_playing(1,1); if(playing) set_full(1); }
        break;
    case C_SPAWN: insert(BLOCK,2); break;
    case C_INSIDE: insert_inside=!insert_inside; CheckMenuItem(menu,C_INSIDE,insert_inside?8:0); break;
    case C_LIGHTING: lighting_open=1; select_only(-1); fill_list(); break;
    case C_ANCHOR: case C_COLLIDE: case C_ITEM: {
        int on=SendMessageA(check[id==C_ANCHOR?0:id==C_COLLIDE?1:2],0xF0,0,0)==1;                  /* BM_GETCHECK */
        for(int i=0;i<nobj;i++) if(affected(i)){ if(id==C_ANCHOR) obj[i].anchored=on; else if(id==C_COLLIDE) obj[i].collide=on; else if(is_part(i)){ obj[i].item=on; if(!on) obj[i].tool=0; } }
        modified=1; } break;
    case C_TOOL: case C_PLAYING: case C_LOOP: {
        int on=SendMessageA(check[id==C_TOOL?3:id==C_PLAYING?4:5],0xF0,0,0)==1;
        for(int i=0;i<nobj;i++) if(affected(i)){
            if(id==C_TOOL){ if(is_part(i) && obj[i].item) obj[i].tool=on; }
            else if(obj[i].type==T_SOUND){ if(id==C_PLAYING) obj[i].playing=on; else obj[i].loop=on; }
        }
        modified=1; } break;
    case C_SKYTOP: case C_SKYHOR:
        if(pick_colour(id==C_SKYTOP?&lit.top:&lit.horizon)){ lit.sky=SKY_CUSTOM; lighting_changed(); }
        break;
    case C_SKYPIC: if(load_sky_picture()) lighting_changed(); break;
    case C_IMPORT: import_object(); break;
    case C_OBJ: import_model(); break;
    case C_HITBOX: hitbox_command(0); break;
    case C_HITRM: hitbox_command(1); break;
    case C_HITSHOW: show_hit=!show_hit; CheckMenuItem(menu,C_HITSHOW,show_hit?8:0); dirty=1; break;
    case C_ICON: set_item_icon(); break;
    case C_SOUND: add_sound_file(); break;
    case C_EXPORT: export_object(); break;
    case C_SCRIPTHELP: MessageBoxA(wnd,
        "Insert > Script with an object selected, then Edit script.\nPress Play to run it. self = the object it is inside.\n\n"
        "x = 5          if x > 3 then ... elseif ... else ... end\nwhile true do ... wait(1) end      for i = 1, 10 do ... end\n\n"
        "self.x  .y  .z  .sizex  .sizey  .sizez\n.color = \"Red\"   .material = \"Neon\"   .transparency\n.anchored   .cancollide   .power (lights)   .parent\n\n"
        "find(\"Door\")   move(obj, x, y, z)   turn(obj, \"y\", degrees)   jump(obj, speed)\ntouching(a, b)   distance(a, b)   key(\"F\")\n"
        "say(...)   wait(seconds)   random(1, 6)   time()\nfloor abs sqrt sin cos min max\n\n"
        "lighting.time  .brightness  .fog        camera.x .y .z","Scripting",0x40); release_input(); break;
    case C_RESETCAM: if(player<0) reset_view(); break;
    case C_RESETMAP: new_map(0); break;
    case C_NEWVOID: new_map(1); break;
    case C_MBALL: insert(BALL,1); break;
    case C_GROUND: case C_LAKE: case C_HILLS: world^=1<<(id-C_GROUND); modified=1; break;
    case C_OPEN: open_file(); break;
    case C_SAVE: save_file(0); break;
    case C_SAVEAS: save_file(1); break;
    case C_EXIT: SendMessageA(wnd,0x10,0,0); return;
    case C_FAST: fast=!fast; CheckMenuItem(menu,C_FAST,fast?8:0); break;
    case C_GRAIN: dither=!dither; CheckMenuItem(menu,C_GRAIN,dither?8:0); break;
    case C_HELP: MessageBoxA(wnd,
        "SELECT\nClick: select (a model first; click again to go inside it)\nCtrl+click: select several\nCtrl+G: make a model    Ctrl+U: ungroup\nParent box: put an object inside another\n\n"
        "EDIT\n1 / 2 / 3: move, rotate, scale (Ctrl while scaling: both sides)\nCtrl+D: duplicate    Delete: remove    Esc: deselect\n\n"
        "PLAY (F5: free camera, F6: as the human, F11: full screen)\nEsc leaves full screen, Esc again stops.\nInsert > Spawn point: the human starts there.\nHuman: WASD walk, Space jump, Shift slow, wheel zoom.\nScripts run. Unanchored things fall, are stopped by solid\nthings and can be pushed. They do not tip or roll.\nA model or a part with things inside moves as one piece,\nand stays put if any part of it is Anchored.\n\n"
        "LIGHT AND SKY\nInsert > Light with a part selected puts a lamp inside it.\nFast graphics off: lamps cast shadows.\nClick Lighting at the top of the list for time and sky.\n\n"
        "CAMERA\nDrag: look    W A S D: fly    E / Q: up / down\nShift: slow    Wheel: forward / back    R: reset","Help",0x40); release_input(); break;
    case C_TOOLBOX: toolbox_set(!tb_open); break;
    case C_LANG0: case C_LANG0+1: case C_LANG0+2: case C_LANG0+3: set_language(id-C_LANG0); return;
    case C_NEWTOOL: insert_tool(0); break;
    case C_STARTER: insert_tool(1); break;
    case C_TOOLFLAG:
        if(sel>=0 && obj[sel].type==T_MODEL){ obj[sel].tool=!obj[sel].tool; modified=1; warn(obj[sel].tool?"This model is now a Tool: the human can pick it up (its block called \"handle\" is held).":"This model is no longer a Tool."); }
        else warn("Select a model first."); break;
    case C_MOVE: set_tool(0); break;
    case C_ROTATE: set_tool(1); break;
    case C_SCALE: set_tool(2); break;
    default:
        if(id>=C_ADD && id<C_ADD+NKIND) insert(id-C_ADD,0);
        else if(id>=C_ANEW && id<=C_ASPACE+3) animator(id);
        else if(id>=C_Q0 && id<=C_Q0+6){
            fixed_=id-C_Q0-1;
            for(int i=0;i<=6;i++) CheckMenuItem(menu,C_Q0+i,i==id-C_Q0?8:0);
        }
    }
    changed();
}
/* a drop-down list in the panel was changed */
static void choose(int r){
    if(playing) return;
    close_editor();
    int v=(int)SendMessageA(combo[r],0x147,0,0), kind=rowkind[r];                 /* CB_GETCURSEL */
    if(v<0) return;
    if(kind==R_COL && v>=NCOL){ pick_object_colour(); return; }
    switch(kind){
    case R_MAT: case R_COL: case R_TRANS:
        for(int i=0;i<nobj;i++) if(is_part(i) && affected(i)){
            if(kind==R_MAT) obj[i].mat=v; else if(kind==R_COL) obj[i].color=v; else obj[i].trans=v*10;
        }
        break;
    case R_LCOL: case R_POWER:
        for(int i=0;i<nobj;i++) if(obj[i].type==T_LIGHT && picked[i]){ if(kind==R_LCOL) obj[i].color=v; else obj[i].power=v; }
        break;
    case R_SOUND: if(sel>=0 && obj[sel].type==T_SOUND && v<n_snd){ obj[sel].icon=v+1; modified=1; } return;
    case R_PARENT: if(sel>=0 && set_parent(sel,parent_map[v])){ modified=1; fill_list(); dirty=1; still=0; } return;
    case R_TIME: lit.time=v; lighting_changed(); return;
    case R_BRIGHT: lit.bright=(v+1)*25; lighting_changed(); return;
    case R_FOG: lit.fog=v*50; lighting_changed(); return;
    case R_SKY:
        if(v==SKY_PICTURE && !has_pic){ if(load_sky_picture()) lighting_changed(); else show_panel(); return; }
        lit.sky=v; lighting_changed(); return;
    case R_CLOUDS: lit.clouds=v; lighting_changed(); return;
    case R_STARS: lit.stars=v; lighting_changed(); return;
    default: return;
    }
    refresh_objects(); modified=1;
    changed();
}

static void key_down(int k){
    if(k<256) keys[k]=1;
    if(playing && player>=0 && GetKeyState(17)>=0 && ((k>='1' && k<='9') || k=='B' || k=='F')){ hud_key(k); return; }
    if(k==116){ command(C_PLAY); return; }                      /* F5 */
    if(k==117){ command(C_HUMAN); return; }                     /* F6: play as the human */
    if(k==122){ command(C_FULL); return; }                      /* F11 */
    if(GetKeyState(17)<0){                                       /* Ctrl shortcuts */
        if(k=='S') command(C_SAVE);
        if(k=='O') command(C_OPEN);
        if(k=='N') command(C_NEWVOID);
        if(k=='G') command(C_GROUP);
        if(k=='U') command(C_UNGROUP);
        if(k=='D') command(C_DUP);
        return;
    }
    if(k=='R') command(C_RESETCAM);
    if(playing){ if(k==27){ if(full) set_full(0); else set_playing(0,0); } return; }
    if(k==46) command(C_DEL);
    if(k==27){ select_only(-1); lighting_open=0; fill_list(); dirty=1; }
    if(k=='1') set_tool(0);
    if(k=='2') set_tool(1);
    if(k=='3') set_tool(2);
}
static I64 viewproc(H w,unsigned m,U64 wp,I64 lp){
    int x=(short)(lp&0xffff), y=(short)((lp>>16)&0xffff);
    switch(m){
    case 0x0100: key_down((int)wp); return 0;
    case 0x0101: if(wp<256) keys[wp]=0; return 0;
    case 0x0008: for(int i=0;i<256;i++) keys[i]=0; drag=0; gizmo_drag_on=0; grab.axis=-1; return 0;
    case 0x000F: dirty=1; break;                                        /* repaint */
    case 0x0201: case 0x0204:
        SetFocus(w); downx=lastx=x; downy=lasty=y; moved=0;
        if(m==0x0201 && playing && hud_click(x-ox,y-oy,ow,oh)){ dirty=1; return 0; }
        SetCapture(w);
        if(m==0x0201 && !playing && gizmo_begin((x-ox)*960.f/ow,(y-oy)*540.f/oh)){ gizmo_drag_on=1; dirty=1; still=0; }
        else drag=1;
        return 0;
    case 0x0200:
        if(gizmo_drag_on){
            gizmo_drag((x-ox)*960.f/ow,(y-oy)*540.f/oh,(wp&8)!=0);   /* Ctrl held */ modified=1; stale=1; dirty=1; still=0;
        } else if(drag){
            if((x-downx)*(x-downx)+(y-downy)*(y-downy)>36) moved=1;
            if(moved){ G.yaw+=(x-lastx)*.007f; G.pitch+=(y-lasty)*.005f; clamp_view(); dirty=1; }
            lastx=x; lasty=y;
        }
        return 0;
    case 0x0202:                                                        /* left up: a click selects */
        if(gizmo_drag_on){ gizmo_drag_on=0; grab.axis=-1; dirty=1; show_panel(); }
        else if(drag && !playing && !moved && x>=ox && y>=oy && x<ox+ow && y<oy+oh){
            click_object(pick((x-ox+.5f)/ow,(y-oy+.5f)/oh),(wp&8)!=0); lighting_open=0; fill_list(); dirty=1; still=0;
        }
        drag=0; ReleaseCapture(); return 0;
    case 0x0205: drag=0; ReleaseCapture(); return 0;
    case 0x020A: wheel+=((short)(wp>>16))/120.f; return 0;
    }
    return DefWindowProcA(w,m,wp,lp);
}

#include "tbox.h"
static void layout(void){
    RECT_ r; GetClientRect(wnd,&r);
    if(full){ if(tb_wnd) ShowWindow(tb_wnd,0); MoveWindow(view,0,0,r.r,r.b,1); dirty=1; return; }
    int vw=r.r-PANEL, vh=r.b-BAR-STATUS; if(vw<64) vw=64; if(vh<64) vh=64;
    { int x=4; for(int i=0;i<NTOOL;i++){ if(i==3) x+=6; if(i==6||i==9) x+=12; int bw=i==8?104:i==9?96:82; MoveWindow(tool[i],x,4,bw,26,1); x+=bw+2; } }
    int tl= tb_open ? TBW : 0;
    if(tb_wnd){ tb_h=vh; MoveWindow(tb_wnd,0,BAR,TBW,vh,1); ShowWindow(tb_wnd,tb_open?1:0); tb_clamp(); InvalidateRect(tb_wnd,0,0); }
    MoveWindow(view,tl,BAR,vw-tl,vh,1);
    MoveWindow(editor,tl,BAR,vw-tl,vh,1);
    int px=vw+6, pw=PANEL-12;
    int lh=vh-330; if(lh<60) lh=60;
    MoveWindow(list,px,BAR,pw,lh,1);
    int y=BAR+lh+6;
    MoveWindow(info,px,y,pw,50,1); y+=54;
    panel_x=px; panel_y=y; panel_w=pw;
    place_panel();
    MoveWindow(status,0,r.b-STATUS,r.r,STATUS,1);
    InvalidateRect(wnd,0,1);
    dirty=1;
}
static void toolbox_set(int on){
    tb_open=on; CheckMenuItem(viewmenu,C_TOOLBOX,on?8:0); layout(); if(view) SetFocus(view);
}
static I64 mainproc(H w,unsigned m,U64 wp,I64 lp){
    switch(m){
    case 0x0010: flush_fields(); close_editor(); set_playing(0,0); if(may_discard()) DestroyWindow(w); return 0;      /* close button */
    case 0x0002: running=0; PostQuitMessage(0); return 0;
    case 0x0005: if(status) layout(); return 0;
    case 0x002C: if(*(const unsigned*)lp==2 || 1){ *(unsigned*)(lp+16)=21; } return 1;      /* WM_MEASUREITEM: a taller row */
    case 0x002B: draw_list_item((const char*)lp); return 1;
    case 0x0007: if(view) SetFocus(editing_obj>=0?editor:view); return 0;                     /* focus goes to the 3D view */
    case 0x0111: {
        int id=(int)(wp&0xffff), code=(int)((wp>>16)&0xffff);
        if(id>=C_FIELD0 && id<C_FIELD0+NFIELD){ if(code==0x200) apply_field(id-C_FIELD0); return 0; }      /* left the box */
        if(id==C_EDITOR){ if(code==0x300) modified=1; return 0; }
        if(id>=C_ROW0 && id<C_ROW0+NROW){ if(code==1){ choose(id-C_ROW0); SetFocus(view); } return 0; }
        if(id==C_LIST){
            if(code==1){ list_changed(); SetFocus(view); }
        } else if(id>=C_ADD){ command(id); if(running && view) SetFocus(editing_obj>=0?editor:view); }
        return 0; }
    }
    return DefWindowProcA(w,m,wp,lp);
}

static H child(const char *cls,const char *text,DW style,DW ex,int id){
    H c=CreateWindowExA(ex,cls,text,0x50000000|style,0,0,10,10,wnd,(H)(U64)id,GetModuleHandleA(0),0);
    SendMessageA(c,0x30,(U64)font,0);                              /* standard dialog font */
    return c;
}
static const char *const TOOLTXT[NTOOL]={"Move (1)","Rotate (2)","Scale (3)","Duplicate","Delete","Group","Play (F5)","Human (F6)","Full screen (F11)"};
static const char *const CHKTXT[6]={"Anchored","CanCollide","Item (picked up when touched)","Tool (held in the hand, F swings)","Playing","Loop"};
static const char *const SKYTXT[3]={"Sky top colour...","Sky horizon colour...","Load sky picture (.bmp)..."};
static const char *const FLTXT[3]={"Name","Position","Size"};
static void item(H m,int id,const char *text){ AppendMenuA(m,0,(U64)id,text); }
static void build_menu(void){
    menu=CreateMenu();
    H file=CreatePopupMenu(), edit=CreatePopupMenu(), ins=CreatePopupMenu(), help=CreatePopupMenu(), q=CreatePopupMenu();
    viewmenu=CreatePopupMenu();
    item(file,C_NEWVOID,"New void world\tCtrl+N"); item(file,C_RESETMAP,"New baseplate map");
    AppendMenuA(file,0x800,0,0);
    item(file,C_OPEN,"Open...\tCtrl+O"); item(file,C_SAVE,"Save\tCtrl+S"); item(file,C_SAVEAS,"Save as..."); AppendMenuA(file,0x800,0,0);
    item(file,C_IMPORT,"Add object from .mapobj..."); item(file,C_ICON,"Set item icon / decal picture from .png..."); item(file,C_SOUND,"Add sound from .wav or .mp3..."); item(file,C_EXPORT,"Save selection as .mapobj..."); AppendMenuA(file,0x800,0,0); item(file,C_EXIT,"Exit");
    item(edit,C_TOOLFLAG,"Make model a Tool / not a Tool"); item(edit,C_GROUP,"Group into model\tCtrl+G"); item(edit,C_UNGROUP,"Ungroup\tCtrl+U"); AppendMenuA(edit,0x800,0,0);
    item(edit,C_HITBOX,"Make hitboxes for the selected model"); item(edit,C_HITRM,"Remove its hitboxes"); item(edit,C_HITSHOW,"Show hitboxes"); AppendMenuA(edit,0x800,0,0);
    item(edit,C_PICKCOL,"Colour of the selection (RGB)..."); item(edit,C_TEXTURE,"Texture of the 3D model..."); item(edit,C_DUP,"Duplicate\tCtrl+D"); item(edit,C_DEL,"Delete\tDel"); AppendMenuA(edit,0x800,0,0);
    item(edit,C_LIGHTING,"Lighting settings"); item(edit,C_PLAY,"Play with free camera / Stop\tF5"); item(edit,C_HUMAN,"Play as the human / Stop\tF6");
    for(int i=0;i<NKIND;i++){ if(i==T_MESH) continue; if(i==NTYPES) AppendMenuA(ins,0x800,0,0); item(ins,C_ADD+i,TYPE_NAME[i]); }
    item(ins,C_OBJ,"3D model from .obj...");
    item(ins,C_GUIED,"GUI designer..."); item(ins,C_TERRAIN,"Terrain generator...");
    item(ins,C_NEWTOOL,"Tool (a model the human picks up)"); item(ins,C_STARTER,"StarterTools folder (tools inside start in the backpack)"); item(ins,C_SPAWN,"Spawn point"); item(ins,C_MBALL,"Mirror ball"); item(ins,C_IMPORT,"From .mapobj file...");
    AppendMenuA(ins,0x800,0,0);
    item(ins,C_INSIDE,"Insert into the selected object");
    AppendMenuA(ins,0x800,0,0);
    item(ins,C_LAKE,"Lake"); item(ins,C_HILLS,"Mountains");
    item(viewmenu,C_TOOLBOX,"Toolbox\tT"); item(viewmenu,C_FULL,"Full screen game\tF11"); item(viewmenu,C_RESETCAM,"Reset camera\tR"); item(viewmenu,C_GRAIN,"Film grain"); item(viewmenu,C_FAST,"Fast graphics");
    item(q,C_Q0,"Automatic"); item(q,C_Q0+1,"240 x 135"); item(q,C_Q0+2,"320 x 180");
    item(q,C_Q0+3,"480 x 270"); item(q,C_Q0+4,"640 x 360"); item(q,C_Q0+5,"800 x 450"); item(q,C_Q0+6,"960 x 540");
    AppendMenuA(viewmenu,0x10,(U64)q,"Quality");
    item(help,C_HELP,"Controls"); item(help,C_SCRIPTHELP,"Scripting");
    AppendMenuA(menu,0x10,(U64)file,"File"); AppendMenuA(menu,0x10,(U64)edit,"Edit"); AppendMenuA(menu,0x10,(U64)ins,"Insert");
    H anim=CreatePopupMenu(), spc=CreatePopupMenu();
    item(anim,C_ANEW,"New animation (in the selected model)"); AppendMenuA(anim,0x800,0,0);
    item(anim,C_AREC,"Record keyframe (the present pose)"); item(anim,C_AUPD,"Replace shown keyframe with the present pose");
    item(anim,C_APREV,"Show previous keyframe"); item(anim,C_ANEXT,"Show next keyframe"); item(anim,C_ADEL,"Remove last keyframe"); AppendMenuA(anim,0x800,0,0);
    item(anim,C_APREVIEW,"Preview (plays it, Esc stops)");
    item(spc,C_ASPACE,"0.25 s"); item(spc,C_ASPACE+1,"0.5 s"); item(spc,C_ASPACE+2,"1 s"); item(spc,C_ASPACE+3,"2 s");
    AppendMenuA(anim,0x10,(U64)spc,"Time between keyframes");
    CheckMenuItem(spc,C_ASPACE+1,8);
    AppendMenuA(menu,0x10,(U64)anim,"Animator");
    H langm=CreatePopupMenu(); for(int i=0;i<4;i++) item(langm,C_LANG0+i,LANG_NAME[i]);
    AppendMenuA(menu,0x10,(U64)viewmenu,"View"); AppendMenuA(menu,0x10,(U64)langm,"Language"); AppendMenuA(menu,0x10,(U64)help,"Help"); AppendMenuA(menu,0,C_RENDER,"Render"); AppendMenuA(menu,0,C_CREDITS,"Credits");
    CheckMenuItem(menu,C_GRAIN,dither?8:0); CheckMenuItem(menu,C_FAST,fast?8:0); CheckMenuItem(menu,C_Q0+fixed_+1,8);
    CheckMenuItem(menu,C_LANG0+lang,8); CheckMenuItem(menu,C_TOOLBOX,tb_open?8:0);
    for(int i=0;i<4;i++) CheckMenuItem(menu,C_ASPACE+i,an_space==(i==0?.25f:i==1?.5f:i==2?1.f:2.f)?8:0);
}
static void set_language(int n){
    lang=n; lang_save(); build_menu();
    SetMenu(wnd,menu); DrawMenuBar(wnd);
    for(int i=0;i<NTOOL;i++) if(i!=6 && i!=7) set_ui_text(tool[i],TOOLTXT[i]);
    set_ui_text(tool[6],playing && player<0?"Stop (F5)":"Play (F5)"); set_ui_text(tool[7],playing && player>=0?"Stop (F6)":"Human (F6)");
    for(int i=0;i<6;i++) set_ui_text(check[i],CHKTXT[i]);
    for(int i=0;i<3;i++){ set_ui_text(skybtn[i],SKYTXT[i]); set_ui_text(flabel[i],FLTXT[i]); }
    set_ui_text(scriptbtn,editing_obj>=0?"Done (back to 3D)":"Edit script...");
    fill_list(); show_panel(); show_info();
    if(tb_wnd) InvalidateRect(tb_wnd,0,0);
    dirty=1;
}

void start(void){
    SetProcessDPIAware();
    H inst=GetModuleHandleA(0);
    init_world(); lang_load(); default_map();
    WNDCLASSA_ wc={0}; wc.proc=mainproc; wc.inst=inst; wc.cls="studio"; wc.cursor=LoadCursorA(0,(const char*)32512); wc.icon=LoadIconA(inst,(const char*)1);
    wc.brush=(H)16;                                                /* standard button-face grey */
    RegisterClassA(&wc);
    WNDCLASSA_ vc={0}; vc.style=3; vc.proc=viewproc; vc.inst=inst; vc.cls="view"; vc.cursor=wc.cursor;
    RegisterClassA(&vc);
    build_menu();
    DW style=0x00CF0000|0x02000000;                                /* normal window, clip children */
    RECT_ r={0,0,960+PANEL,540+BAR+STATUS};
    AdjustWindowRect(&r,style,1);
    wnd=CreateWindowExA(0,"studio","POV - Blocks Studio",style,40,40,r.r-r.l,r.b-r.t,0,menu,inst,0);
    if(!wnd) ExitProcess(1);
    font=GetStockObject(17);
    static const int ti[NTOOL]={C_MOVE,C_ROTATE,C_SCALE,C_DUP,C_DEL,C_GROUP,C_PLAY,C_HUMAN,C_FULL};
    for(int i=0;i<NTOOL;i++) tool[i]=child("BUTTON",TOOLTXT[i],i<3?0x1009:0,0,ti[i]);   /* push-like radio */
    view=CreateWindowExA(0x200,"view",0,0x50000000,0,0,10,10,wnd,0,inst,0);
    list=child("LISTBOX",0,0x00200951,0x200,C_LIST);       /* Ctrl and Shift select several */
    info=child("STATIC","",0x80,0,0);                       /* show & as it is */
    for(int r=0;r<3;r++) flabel[r]=child("STATIC",FLTXT[r],0,0,0);
    for(int f=0;f<NFIELD;f++){ field[f]=child("EDIT","",0x80,0x200,C_FIELD0+f); SendMessageA(field[f],0xC5,f?10:NAME_LEN-1,0); }
    scriptbtn=child("BUTTON","Edit script...",0,0,C_SCRIPT);
    editor=child("EDIT","",0x00300000|0x4|0x1000|0x40|0x80,0x200,C_EDITOR);     /* many lines, Enter, scroll bars */
    SendMessageA(editor,0x30,(U64)CreateFontA(-15,0,0,0,400,0,0,0,1,0,0,0,49,"Consolas"),0);      /* fixed-width font */
    SendMessageA(editor,0xC5,SRC_MAX-1,0); ShowWindow(editor,0);
    for(int i=0;i<NROW;i++){
        label[i]=child("STATIC","",0,0,0);
        combo[i]=child("COMBOBOX",0,0x00200003,0,C_ROW0+i);
    }
    check[0]=child("BUTTON",CHKTXT[0],3,0,C_ANCHOR);
    check[1]=child("BUTTON",CHKTXT[1],3,0,C_COLLIDE);
    check[2]=child("BUTTON",CHKTXT[2],3,0,C_ITEM);
    check[3]=child("BUTTON",CHKTXT[3],3,0,C_TOOL);
    check[4]=child("BUTTON",CHKTXT[4],3,0,C_PLAYING);
    check[5]=child("BUTTON",CHKTXT[5],3,0,C_LOOP);
    skybtn[0]=child("BUTTON",SKYTXT[0],0,0,C_SKYTOP);
    skybtn[1]=child("BUTTON",SKYTXT[1],0,0,C_SKYHOR);
    skybtn[2]=child("BUTTON",SKYTXT[2],0,0,C_SKYPIC);
    for(int i=0;i<16;i++) custom_colours[i]=0xFFFFFF;
    status=child("STATIC","",0x1080,0,0);
    toolbox_create(inst);
    layout(); fill_list(); set_tool(0);
    ShowWindow(wnd,1); SetFocus(view);

    viewdc=GetDC(view);
    H mem=make_back_buffer(viewdc);
    start_threads();
    int sharp=0, frames=0;
    float fps_time=0;
    timeBeginPeriod(1);                              /* accurate short sleeps for the frame cap */
    I64 freq,last,now; QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&last);
    const char *title=0;
    while(running){
        MSG_ m;
        while(PeekMessageA(&m,0,0,0,1)){
            if(m.message==0x0012) running=0;
            if(m.message==0x0100 && m.wp==13){                       /* Enter in one of the boxes */
                int f=0; while(f<NFIELD && field[f]!=m.hwnd) f++;
                if(f<NFIELD){ apply_field(f); SetFocus(view); continue; }
            }
            TranslateMessage(&m); DispatchMessageA(&m);
        }
        if(!running) break;
        QueryPerformanceCounter(&now);
        float dt=fmin_((float)(now-last)/(float)freq,.1f); last=now;
        float f=(float)(keys['W']-keys['S']), r=(float)(keys['D']-keys['A']);
        float up=(float)((keys['E']||keys[32])-keys['Q']);
        float turn=(float)(keys[39]-keys[37]), tilt=(float)(keys[40]-keys[38]);
        if(GetKeyState(17)<0) f=r=up=0;
        play_sounds();
        if(playing){
            for(int i=0;i<256;i++) script_keys[i]=(unsigned char)keys[i];
            if(play_step(dt)){ dirty=1; stale=1; }
            if(said_changed){ said_changed=0; show_info(); }
            if(said_differs()) dirty=1;
        }
        if(player>=0){                            /* the human has the keys; the wheel zooms */
            f=r=up=0;
            if(wheel!=0){ cam_dist=fmin_(fmax_(cam_dist-wheel*1.5f,4),40); wheel=0; dirty=1; }
        }
        int moving = f!=0||r!=0||up!=0||wheel!=0;
        if(turn!=0||tilt!=0){ G.yaw+=turn*2.f*dt; G.pitch+=tilt*1.2f*dt; clamp_view(); dirty=1; }
        if(moving){
            float away=fsqrt(dot(G.pos,G.pos));
            float speed=(keys[16]?3.f:11.f)*(1+fmax_(away-60,0)/80)*dt;    /* Shift = slow; faster far out */
            fly(f,r,up,speed);
            for(;wheel>=1;wheel-=1) fly(1,0,0,1.5f);
            for(;wheel<=-1;wheel+=1) fly(-1,0,0,1.5f);
            wheel=0; dirty=1;
        }
        still = moving ? 0 : still+dt;
        { const char *t=idle_title(still); if(t!=title){ title=t; set_ui_text(wnd,t); } }
        fps_time+=dt;
        if(editing_obj>=0){ Sleep(15); fps_time=0; frames=0; continue; }
        if(!dirty){ Sleep(10); fps_time=0; frames=0; continue; }      /* nothing changed: keep the picture on screen */
        cur_w=RW[fixed_>=0?fixed_:level]; cur_h=cur_w*9/16; cur_aa=1; sharp=0; dirty=0;
        I64 t0,t1; QueryPerformanceCounter(&t0);
        GdiFlush(); render(); if(!playing) draw_gizmo(fb,MAXW,cur_w,cur_h);
        QueryPerformanceCounter(&t1);
        if(!sharp){ float ms=(float)(t1-t0)*1000/(float)freq;      /* auto resolution */
            if(ms>66 && level>1) level-=2; else if(ms>30 && level>0) level--; else if(ms<14 && level<5) level++; }
        present(viewdc,mem,view);
        if(stale){ show_info(); stale=0; }
        frames++;
        if(fps_time>=1){ shown_fps=(int)(frames/fps_time+.5f); frames=0; fps_time=0; show_info(); }
        /* at most 30 frames per second */
        I64 end; QueryPerformanceCounter(&end);
        int wait=(int)(33.4f-(float)(end-now)*1000/(float)freq);
        if(wait>0) Sleep((DW)wait);
    }
    ExitProcess(0);
}
