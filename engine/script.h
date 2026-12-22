/* A small Lua-style scripting language. Scripts are compiled when Play is pressed and
   run a little every frame, so a script can never freeze the program. They can only
   touch the objects in the world: no files, no memory, nothing outside Studio. */
#define SC_CODE 1400
#define SC_CONST 200
#define SC_POOL 1200
#define SC_VARS 64
#define SC_STACK 32
#define SC_NAME 20
#define SC_BUDGET 4000          /* instructions per script per frame */

enum { V_NIL, V_NUM, V_BOOL, V_STR, V_OBJ, V_LIGHTING, V_CAMERA, V_GUI };
typedef struct { int t; float n; const char *s; int i; } Val;

enum { OP_END, OP_CONST, OP_LOAD, OP_STORE, OP_GET, OP_SET, OP_DUP, OP_POP,
       OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD, OP_NEG, OP_NOT, OP_EQ, OP_NE, OP_LT, OP_LE, OP_GT, OP_GE,
       OP_JMP, OP_JFALSE, OP_AND, OP_OR, OP_CALL, OP_FORTEST };

enum { PR_X, PR_Y, PR_Z, PR_SX, PR_SY, PR_SZ, PR_COLOR, PR_MATERIAL, PR_TRANS, PR_ANCHORED, PR_COLLIDE,
       PR_POWER, PR_NAME, PR_PARENT, PR_TIME, PR_BRIGHT, PR_FOG, PR_PLAYING, PR_LOOP, PR_EQUIPPED, PR_ACTIVATED,
       PR_TEXT, PR_VISIBLE, PR_WIDTH, PR_HEIGHT, PR_TEXTCOLOR, PR_VALUE, PR_CLICKED, PR_TEXTSIZE, PR_ICON, PR_ALIGN, NPROP };
static const char *const PROP[NPROP]={"x","y","z","sizex","sizey","sizez","color","material","transparency",
    "anchored","cancollide","power","name","parent","time","brightness","fog","playing","loop","equipped","activated",
    "text","visible","width","height","textcolor","value","clicked","textsize","icon","align"};

enum { FN_WAIT, FN_SAY, FN_PRINT, FN_RANDOM, FN_FLOOR, FN_ABS, FN_SQRT, FN_SIN, FN_COS, FN_MIN, FN_MAX, FN_TIME,
       FN_FIND, FN_MOVE, FN_TURN, FN_TOUCHING, FN_DISTANCE, FN_KEY, FN_JUMP, FN_WALK, FN_DAMAGE, FN_HEAL, FN_HEALTH, FN_HAS, FN_TAKE, FN_USED, FN_PLAY, FN_TARGET, FN_HP, FN_DIALOG,
       FN_GUI, FN_NEWGUI, FN_REMOVEGUI, FN_DESTROY, FN_TELEPORT, FN_PLAYERX, FN_PLAYERY, FN_PLAYERZ, NFN };
static const struct { const char *name; int lo,hi; } FN[NFN]={
    {"wait",0,1},{"say",0,16},{"print",0,16},{"random",0,2},{"floor",1,1},{"abs",1,1},{"sqrt",1,1},{"sin",1,1},{"cos",1,1},
    {"min",2,2},{"max",2,2},{"time",0,0},{"find",1,1},{"move",4,4},{"turn",3,3},{"touching",2,2},{"distance",2,2},{"key",1,1},{"jump",2,2},{"walk",3,4},
    {"damage",1,1},{"heal",1,1},{"health",0,0},{"has",1,1},{"take",1,1},{"used",1,1},{"play",1,1},{"target",2,2},{"hp",1,1},{"dialog",1,5},
    {"gui",1,1},{"newgui",1,2},{"removegui",1,1},{"destroy",1,1},{"teleport",3,3},{"playerx",0,0},{"playery",0,0},{"playerz",0,0}};

typedef struct { unsigned char op,arg; short a; } Ins;
typedef struct {
    Ins code[SC_CODE]; short line[SC_CODE]; int ncode;
    Val k[SC_CONST]; int nk;
    char pool[SC_POOL]; int npool;
    int nvar, self_var, lighting_var, camera_var;
    /* running state */
    Val var[SC_VARS], stack[SC_STACK]; int sp, pc, running, owner;
    float wake;
} Prog;
static Prog *prog;
static char (*script_names)[32];                /* names handed out to scripts */
static unsigned char script_keys[256];          /* keys held, filled in by the window */
static char said[200], script_error[200];
static int said_changed, lights_dirty;
static float play_time;
static unsigned rng=12345;
static char rt_str[32][64]; static int rt_n;      /* texts made while running ("a" + 1) */

/* ---- small text helpers (no C library) ---- */
static char *tput(char *p,char *end,const char *s){ while(*s && p<end) *p++=*s++; *p=0; return p; }
static char *tnum(char *p,char *end,float v){          /* up to two decimals */
    if(v<0){ if(v<-.005f) p=tput(p,end,"-"); v=-v; }
    if(v>1e9f) return tput(p,end,"huge");
    int whole=(int)v, frac=(int)((v-(float)whole)*100+.5f);
    if(frac>=100){ whole++; frac-=100; }
    char t[16]; int n=0; do{ t[n++]=(char)('0'+whole%10); whole/=10; }while(whole);
    while(n && p<end) *p++=t[--n];
    if(frac && p+3<=end){ *p++='.'; *p++=(char)('0'+frac/10); if(frac%10) *p++=(char)('0'+frac%10); }
    *p=0; return p;
}
static int same(const char *a,const char *b){ while(*a && *a==*b){ a++; b++; } return *a==*b; }
static int low_(int c){ return c>='A'&&c<='Z' ? c+32 : c; }
static int same_nocase(const char *a,const char *b){ while(*a && low_((unsigned char)*a)==low_((unsigned char)*b)){ a++; b++; } return low_((unsigned char)*a)==low_((unsigned char)*b); }
static int is_digit(int c){ return c>='0'&&c<='9'; }
static int is_alpha(int c){ return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_'; }
/* reads "-12.5"; returns characters used, 0 if there is no number */
static int parse_number(const char *s,float *out){
    int i=0, neg=0, digits=0; float v=0;
    while(s[i]==' ') i++;
    if(s[i]=='-'){ neg=1; i++; }
    while(is_digit(s[i])){ if(v<1e12f) v=v*10+(float)(s[i]-'0'); i++; digits++; }
    if((s[i]=='.' || s[i]==',') && is_digit(s[i+1])){ float f=.1f; i++; while(is_digit(s[i])){ v+=f*(float)(s[i]-'0'); f*=.1f; i++; digits++; } }
    if(!digits) return 0;
    *out=neg?-v:v; return i;
}

/* ---- compiler ---- */
enum { TK_END, TK_NUM, TK_STR, TK_NAME, TK_SYM };
static struct {
    const char *p; int line;
    int kind; float num; char text[64];
    Prog *g; char names[SC_VARS][SC_NAME];
    int depth, failed;
    int brk[32], nbrk, loops;
} C;
static void cfail(const char *msg,const char *extra){
    if(C.failed) return;
    C.failed=1;
    char *p=script_error, *e=script_error+sizeof script_error-1;
    p=tput(p,e,"line "); p=tnum(p,e,(float)C.line); p=tput(p,e,": "); p=tput(p,e,msg);
    if(extra){ p=tput(p,e," '"); p=tput(p,e,extra); p=tput(p,e,"'"); }
    C.kind=TK_END; C.text[0]=0;
}
static void next(void){
    if(C.failed){ C.kind=TK_END; C.text[0]=0; return; }
    const char *p=C.p;
    for(;;){
        if(*p=='\n'){ C.line++; p++; }
        else if(*p==' '||*p=='\t'||*p=='\r'||*p==';') p++;
        else if(p[0]=='-' && p[1]=='-'){ while(*p && *p!='\n') p++; }
        else break;
    }
    int n=0; C.text[0]=0;
    if(!*p){ C.kind=TK_END; }
    else if(is_digit(*p)){
        float v=0; while(is_digit(*p)){ if(v<1e12f) v=v*10+(float)(*p-'0'); p++; }
        if(*p=='.' && is_digit(p[1])){ float f=.1f; p++; while(is_digit(*p)){ v+=f*(float)(*p-'0'); f*=.1f; p++; } }
        C.kind=TK_NUM; C.num=v;
    } else if(is_alpha(*p)){
        while(is_alpha(*p)||is_digit(*p)){ if(n<63) C.text[n++]=*p; p++; }
        C.text[n]=0; C.kind=TK_NAME;
    } else if(*p=='"' || *p=='\''){
        char q=*p++;
        while(*p && *p!=q && *p!='\n'){ if(n<63) C.text[n++]=*p; p++; }
        C.text[n]=0; C.kind=TK_STR;
        if(*p!=q){ C.p=p; cfail("a text is missing its closing quote",0); return; }
        p++;
    } else {
        C.text[0]=*p; C.text[1]=0; C.kind=TK_SYM;
        if((p[1]=='=' && (*p=='='||*p=='~'||*p=='!'||*p=='<'||*p=='>'||*p=='+'||*p=='-'||*p=='*'||*p=='/'))){ C.text[1]='='; C.text[2]=0; p++; }
        p++;
    }
    C.p=p;
}
static int is_(const char *s){ return (C.kind==TK_NAME||C.kind==TK_SYM) && same(C.text,s); }
static int accept(const char *s){ if(!is_(s)) return 0; next(); return 1; }
static void expect(const char *s){ if(!accept(s)) cfail("expected",s); }
static int emit(int op,int arg,int a){
    Prog *g=C.g;
    if(g->ncode>=SC_CODE){ cfail("the script is too long",0); return 0; }
    g->code[g->ncode].op=(unsigned char)op; g->code[g->ncode].arg=(unsigned char)arg; g->code[g->ncode].a=(short)a;
    g->line[g->ncode]=(short)(C.line>30000?30000:C.line);
    return g->ncode++;
}
static void patch(int at){ if(!C.failed) C.g->code[at].a=(short)C.g->ncode; }
static void constant(Val v){
    Prog *g=C.g;
    if(g->nk>=SC_CONST){ cfail("too many numbers and texts",0); return; }
    g->k[g->nk]=v; emit(OP_CONST,0,g->nk++);
}
static void number_(float n){ Val v={V_NUM,0,0,0}; v.n=n; constant(v); }
static void text_(const char *s){
    Prog *g=C.g; int n=0; while(s[n]) n++;
    if(g->npool+n+1>SC_POOL){ cfail("too many texts",0); return; }
    char *d=g->pool+g->npool; for(int i=0;i<=n;i++) d[i]=s[i];
    g->npool+=n+1;
    Val v={V_STR,0,0,0}; v.s=d; constant(v);
}
static int variable(const char *name){
    Prog *g=C.g; char cut[SC_NAME]; int n=0;
    while(name[n] && n<SC_NAME-1){ cut[n]=name[n]; n++; } cut[n]=0;
    for(int i=0;i<g->nvar;i++) if(same(C.names[i],cut)) return i;
    if(g->nvar>=SC_VARS){ cfail("too many variables",0); return 0; }
    for(int i=0;i<=n;i++) C.names[g->nvar][i]=cut[i];
    return g->nvar++;
}
static int property(const char *s){
    for(int i=0;i<NPROP;i++) if(same_nocase(s,PROP[i])) return i;
    if(same_nocase(s,"colour")) return PR_COLOR;
    if(same_nocase(s,"fillcolor") || same_nocase(s,"fillcolour")) return PR_TEXTCOLOR;
    cfail("unknown property",s); return 0;
}
static int reserved(const char *s){
    static const char *const W[]={"and","or","not","if","then","elseif","else","end","while","do","for","true","false","nil","local","break"};
    for(int i=0;i<(int)(sizeof W/sizeof W[0]);i++) if(same(s,W[i])) return 1;
    return 0;
}
static void expr(void);
static int deeper(void){ if(++C.depth>40){ cfail("too deeply nested",0); return 0; } return 1; }
static void call(const char *name){
    int f=0; while(f<NFN && !same(name,FN[f].name)) f++;
    if(f==NFN){ cfail("unknown function",name); return; }
    int n=0;
    if(!is_(")")) do{ expr(); n++; }while(accept(",") && !C.failed);
    expect(")");
    if(n<FN[f].lo || n>FN[f].hi){ cfail("wrong number of values for",FN[f].name); return; }
    emit(OP_CALL,n,f);
}
static void postfix(void){
    while(accept(".")){
        if(C.kind!=TK_NAME){ cfail("expected a property name",0); return; }
        int pr=property(C.text); next(); emit(OP_GET,0,pr);
    }
}
static void primary(void){
    if(C.failed) return;
    if(C.kind==TK_NUM){ number_(C.num); next(); }
    else if(C.kind==TK_STR){ text_(C.text); next(); }
    else if(accept("(")){ expr(); expect(")"); }
    else if(accept("true")){ Val v={V_BOOL,1,0,0}; constant(v); }
    else if(accept("false")){ Val v={V_BOOL,0,0,0}; constant(v); }
    else if(accept("nil")){ Val v={V_NIL,0,0,0}; constant(v); }
    else if(C.kind==TK_NAME && !reserved(C.text)){
        char name[64]; for(int i=0;i<64;i++) name[i]=C.text[i];
        next();
        if(accept("(")) call(name); else emit(OP_LOAD,0,variable(name));
    } else cfail("did not expect",C.kind==TK_END?"the end of the script":C.text);
    postfix();
}
static void unary(void){
    if(!deeper()) return;
    if(accept("-")){ unary(); emit(OP_NEG,0,0); }
    else if(accept("not")){ unary(); emit(OP_NOT,0,0); }
    else primary();
    C.depth--;
}
static void term(void){
    unary();
    for(;;){
        int op= is_("*")?OP_MUL : is_("/")?OP_DIV : is_("%")?OP_MOD : 0;
        if(!op) return;
        next(); unary(); emit(op,0,0);
    }
}
static void sum_(void){
    term();
    for(;;){
        int op= is_("+")?OP_ADD : is_("-")?OP_SUB : 0;
        if(!op) return;
        next(); term(); emit(op,0,0);
    }
}
static void comparison(void){
    sum_();
    for(;;){
        int op= is_("==")?OP_EQ : (is_("~=")||is_("!="))?OP_NE : is_("<")?OP_LT : is_("<=")?OP_LE : is_(">")?OP_GT : is_(">=")?OP_GE : 0;
        if(!op) return;
        next(); sum_(); emit(op,0,0);
    }
}
static void and_(void){
    comparison();
    while(accept("and")){ int j=emit(OP_AND,0,0); comparison(); patch(j); }
}
static void expr(void){
    if(!deeper()) return;
    and_();
    while(accept("or")){ int j=emit(OP_OR,0,0); and_(); patch(j); }
    C.depth--;
}
static void block(void);
static int block_ends(void){ return C.kind==TK_END || is_("end") || is_("else") || is_("elseif"); }
static void loop_body(int *first_break){
    *first_break=C.nbrk; C.loops++;
    block();
    C.loops--;
}
static void patch_breaks(int first){ while(C.nbrk>first) patch(C.brk[--C.nbrk]); }
static void if_(void){
    expr(); expect("then");
    int skip=emit(OP_JFALSE,0,0);
    block();
    if(is_("elseif") || is_("else")){
        int out=emit(OP_JMP,0,0); patch(skip);
        if(accept("elseif")){ if(deeper()){ if_(); C.depth--; } }
        else { next(); block(); expect("end"); }
        patch(out);
    } else { expect("end"); patch(skip); }
}
/* after a call used as a statement: f(..).a.b = value, or just ignore what it returns */
static void call_tail(void){
    while(accept(".")){
        if(C.kind!=TK_NAME){ cfail("expected a property name",0); return; }
        int pr=property(C.text); next();
        int op= is_("+=")?OP_ADD : is_("-=")?OP_SUB : is_("*=")?OP_MUL : is_("/=")?OP_DIV : 0;
        if(op || is_("=")){
            next();
            if(op){ emit(OP_DUP,0,0); emit(OP_GET,0,pr); }
            expr();
            if(op) emit(op,0,0);
            emit(OP_SET,0,pr); return;
        }
        emit(OP_GET,0,pr);
    }
    emit(OP_POP,0,0);
}
static void statement(void){
    if(accept("if")){ if_(); return; }
    if(accept("while")){
        int top=C.g->ncode, first;
        expr(); expect("do");
        int out=emit(OP_JFALSE,0,0);
        loop_body(&first);
        expect("end");
        emit(OP_JMP,0,top); patch(out); patch_breaks(first);
        return;
    }
    if(accept("for")){
        if(C.kind!=TK_NAME || reserved(C.text)){ cfail("expected a variable name after",  "for"); return; }
        int v=variable(C.text); next();
        expect("="); expr(); emit(OP_STORE,0,v);
        expect(",");
        /* the limit and the step are kept in two hidden variables, side by side */
        if(C.g->nvar+2>SC_VARS){ cfail("too many variables",0); return; }
        int lim=C.g->nvar; C.names[lim][0]=0; C.names[lim+1][0]=0; C.g->nvar+=2;
        expr(); emit(OP_STORE,0,lim);
        if(accept(",")) expr(); else number_(1);
        emit(OP_STORE,0,lim+1);
        expect("do");
        int top=emit(OP_LOAD,0,v); emit(OP_LOAD,0,lim); emit(OP_LOAD,0,lim+1);
        int out=emit(OP_FORTEST,0,0), first;
        loop_body(&first);
        expect("end");
        emit(OP_LOAD,0,v); emit(OP_LOAD,0,lim+1); emit(OP_ADD,0,0); emit(OP_STORE,0,v);
        emit(OP_JMP,0,top); patch(out); patch_breaks(first);
        return;
    }
    if(accept("break")){
        if(!C.loops){ cfail("'break' is only allowed inside a loop",0); return; }
        if(C.nbrk>=32){ cfail("too many 'break's",0); return; }
        C.brk[C.nbrk++]=emit(OP_JMP,0,0);
        return;
    }
    accept("local");
    if(C.kind!=TK_NAME || reserved(C.text)){ cfail("did not expect",C.kind==TK_END?"the end of the script":C.text); return; }
    char name[64]; for(int i=0;i<64;i++) name[i]=C.text[i];
    next();
    if(accept("(")){ call(name); call_tail(); return; }
    int var=variable(name), pr=-1;
    while(accept(".")){
        if(C.kind!=TK_NAME){ cfail("expected a property name",0); return; }
        if(pr<0) emit(OP_LOAD,0,var); else emit(OP_GET,0,pr);
        pr=property(C.text); next();
    }
    int op= is_("+=")?OP_ADD : is_("-=")?OP_SUB : is_("*=")?OP_MUL : is_("/=")?OP_DIV : 0;
    if(op) next(); else expect("=");
    if(pr<0){
        if(op) emit(OP_LOAD,0,var);
        expr();
        if(op) emit(op,0,0);
        emit(OP_STORE,0,var);
    } else {
        if(op){ emit(OP_DUP,0,0); emit(OP_GET,0,pr); }
        expr();
        if(op) emit(op,0,0);
        emit(OP_SET,0,pr);
    }
}
static void block(void){
    if(!deeper()) return;
    while(!block_ends() && !C.failed) statement();
    C.depth--;
}
/* returns 0 and fills script_error when the script has a mistake */
static int compile(Prog *g,const char *source){
    g->ncode=g->nk=g->npool=g->nvar=0; g->running=0;
    C.p=source; C.line=1; C.g=g; C.depth=0; C.failed=0; C.nbrk=0; C.loops=0;
    g->self_var=variable("self"); g->lighting_var=variable("lighting"); g->camera_var=variable("camera");
    next();
    block();
    if(C.kind!=TK_END) cfail("did not expect",C.text);
    emit(OP_END,0,0);
    return !C.failed;
}

/* ---- running ---- */
static void rfail(Prog *g,const char *msg){
    g->running=0;
    int at=g->pc-1; if(at<0 || at>=g->ncode) at=0;
    char *p=said, *e=said+sizeof said-1;
    p=tput(p,e,"Script error, line "); p=tnum(p,e,(float)g->line[at]); p=tput(p,e,": "); p=tput(p,e,msg);
    said_changed=1;
}
static int truthy(Val v){ return !(v.t==V_NIL || (v.t==V_BOOL && !v.n)); }
static int finite_(float f){ union { float f; unsigned u; } w; w.f=f; return (w.u&0x7f800000u)!=0x7f800000u; }
static Val num_val(float n){ Val v={V_NUM,0,0,0}; v.n=n; return v; }
static Val bool_val(int b){ Val v={V_BOOL,0,0,0}; v.n=(float)(b!=0); return v; }
static Val str_val(const char *s){ Val v={V_STR,0,0,0}; v.s=s; return v; }
static Val gui_val(int i){ Val v={V_GUI,0,0,0}; v.i=i; if(i<0) v.t=V_NIL; return v; }
static Val obj_val(int i){ Val v={V_OBJ,0,0,0}; v.i=i; if(i<0) v.t=V_NIL; return v; }
static int equal_(Val a,Val b){
    if(a.t!=b.t) return 0;
    if(a.t==V_STR) return same_nocase(a.s,b.s);
    if(a.t==V_OBJ || a.t==V_GUI) return a.i==b.i;
    if(a.t==V_NUM || a.t==V_BOOL) return a.n==b.n;
    return 1;
}
static char *show_value(char *p,char *e,Val v){
    switch(v.t){
    case V_NUM: return tnum(p,e,v.n);
    case V_STR: return tput(p,e,v.s);
    case V_BOOL: return tput(p,e,v.n?"true":"false");
    case V_OBJ: { char s[32]; object_name(s,v.i); return tput(p,e,s); }
    case V_GUI: return tput(p,e,v.i>=0 && v.i<ngui ? gui[v.i].name : "gui");
    case V_LIGHTING: return tput(p,e,"lighting");
    case V_CAMERA: return tput(p,e,"camera");
    default: return tput(p,e,"nil");
    }
}
/* an object by its name; those in the same model as the script are preferred */
static int find_object(const char *name,int from){
    int home=-1;
    for(int k=from,n=0;k>=0 && n<nobj;k=obj[k].parent,n++) if(obj[k].type==T_MODEL) home=k;
    for(int pass=0;pass<2;pass++) for(int i=0;i<nobj;i++){
        if(pass==0 && (home<0 || !under(i,home))) continue;
        char s[32]; object_name(s,i);
        if(same_nocase(s,name)) return i;
    }
    return -1;
}
/* move an object, together with everything inside it */
static void move_tree(int i,v3 by){
    for(int k=0;k<nobj;k++) if(under(k,i)){
        v3 p=add(obj[k].pos,by);
        obj[k].pos=V(fmin_(fmax_(p.x,-8000),8000),fmin_(fmax_(p.y,-8000),8000),fmin_(fmax_(p.z,-8000),8000));
    }
    refresh_objects();
}
static int word_index(Val v,const char *const *names,int n){
    if(v.t==V_NUM){ int i=(int)(v.n+.5f); return i>=0 && i<n ? i : -1; }
    if(v.t==V_STR) for(int i=0;i<n;i++) if(same_nocase(v.s,names[i])) return i;
    return -1;
}
static float gui_pct(int v){ return v*.1f; }
static Val gui_colour_val(unsigned c){
    char *d=rt_str[rt_n++&31]; const char *hx="0123456789ABCDEF";
    d[0]='#'; for(int i=0;i<6;i++) d[1+i]=hx[(c>>(20-4*i))&15]; d[7]=0; return str_val(d);
}
static int gui_get(Prog *g,Val o,int pr,Val *out){
    if(o.i<0 || o.i>=ngui || !gui[o.i].name[0]){ rfail(g,"that GUI element was removed"); return 0; }
    Gui *q=&gui[o.i];
    switch(pr){
    case PR_X: *out=num_val(gui_pct(q->x)); break;
    case PR_Y: *out=num_val(gui_pct(q->y)); break;
    case PR_WIDTH: *out=num_val(gui_pct(q->w)); break;
    case PR_HEIGHT: *out=num_val(gui_pct(q->h)); break;
    case PR_TEXT: *out=str_val(q->text); break;
    case PR_NAME: *out=str_val(q->name); break;
    case PR_VISIBLE: *out=bool_val(q->vis); break;
    case PR_COLOR: *out=gui_colour_val(q->bg); break;
    case PR_TEXTCOLOR: *out=gui_colour_val(q->fg); break;
    case PR_VALUE: *out=num_val((float)q->value); break;
    case PR_TEXTSIZE: *out=num_val(gui_pct(q->size)); break;
    case PR_ICON: *out=num_val((float)q->icon); break;
    case PR_ALIGN: *out=str_val(q->align==0?"left":q->align==1?"right":"center"); break;
    case PR_CLICKED: *out=bool_val(q->clk); q->clk=0; break;       /* true once per click */
    default: rfail(g,"GUI elements do not have that property"); return 0;
    }
    return 1;
}
static int gui_set(Prog *g,Val o,int pr,Val v){
    if(o.i<0 || o.i>=ngui || !gui[o.i].name[0]){ rfail(g,"that GUI element was removed"); return 0; }
    Gui *q=&gui[o.i];
    int number= v.t==V_NUM && finite_(v.n);
    if((pr==PR_X || pr==PR_Y || pr==PR_WIDTH || pr==PR_HEIGHT || pr==PR_VALUE || pr==PR_TEXTSIZE || pr==PR_ICON) && !number){ rfail(g,"that property needs a number"); return 0; }
    switch(pr){
    case PR_X: q->x=(int)(fmin_(fmax_(v.n,-50),100)*10); break;
    case PR_Y: q->y=(int)(fmin_(fmax_(v.n,-50),100)*10); break;
    case PR_WIDTH: q->w=(int)(fmin_(fmax_(v.n,1),100)*10); break;
    case PR_HEIGHT: q->h=(int)(fmin_(fmax_(v.n,1),100)*10); break;
    case PR_TEXT: { char t[64]; show_value(t,t+47,v); gui_copy_str(q->text,t,48); } break;
    case PR_VISIBLE: q->vis=truthy(v); break;
    case PR_COLOR: case PR_TEXTCOLOR: {
        unsigned c;
        if(v.t!=V_STR || !gui_parse_colour(v.s,&c)){ rfail(g,"use a colour name, or a code like \"#FF8800\""); return 0; }
        if(pr==PR_COLOR) q->bg=c; else q->fg=c;
    } break;
    case PR_VALUE: q->value=(int)(fmin_(fmax_(v.n,0),100)+.5f); break;
    case PR_TEXTSIZE: q->size=(int)(v.n*10); break;
    case PR_ICON: q->icon=(int)v.n; if(q->icon<0 || q->icon>n_icons) q->icon=0; break;
    case PR_ALIGN: q->align= v.t==V_STR ? (gui_same(v.s,"left")?0:gui_same(v.s,"right")?1:2) : v.t==V_NUM ? (int)v.n : 2; break;
    case PR_CLICKED: q->clk=truthy(v); break;
    default: rfail(g,"that GUI property can only be read"); return 0;
    }
    gui_fix(q); hud_changed=1;
    return 1;
}
static int get_prop(Prog *g,Val o,int pr,Val *out){
    if(o.t==V_GUI) return gui_get(g,o,pr,out);
    if(o.t==V_LIGHTING){
        if(pr==PR_TIME) *out=num_val((float)(lit.time-1));
        else if(pr==PR_BRIGHT) *out=num_val((float)lit.bright);
        else if(pr==PR_FOG) *out=num_val((float)lit.fog);
        else { rfail(g,"lighting has time, brightness and fog"); return 0; }
        return 1;
    }
    if(o.t==V_CAMERA){
        if(pr>PR_Z){ rfail(g,"the camera only has x, y and z"); return 0; }
        *out=num_val(pr==PR_X?G.pos.x:pr==PR_Y?G.pos.y:G.pos.z); return 1;
    }
    if(o.t!=V_OBJ){ rfail(g,o.t==V_NIL?"there is no object here (check the name, or put the script inside an object)":"only objects have properties"); return 0; }
    const Obj *b=&obj[o.i];
    switch(pr){
    case PR_X: *out=num_val(b->pos.x); break;
    case PR_Y: *out=num_val(b->pos.y); break;
    case PR_Z: *out=num_val(b->pos.z); break;
    case PR_SX: *out=num_val(b->half.x*2); break;
    case PR_SY: *out=num_val(b->half.y*2); break;
    case PR_SZ: *out=num_val(b->half.z*2); break;
    case PR_COLOR: *out= b->color>=NCOL ? gui_colour_val((unsigned)b->color&0xFFFFFF) : str_val(COL_NAME[b->color]); break;
    case PR_MATERIAL: *out=str_val(MAT_NAME[b->mat]); break;
    case PR_TRANS: *out=num_val((float)b->trans); break;
    case PR_ANCHORED: *out=bool_val(b->anchored); break;
    case PR_COLLIDE: *out=bool_val(b->collide); break;
    case PR_POWER: *out=num_val((float)(b->power+1)); break;
    case PR_NAME: {
        object_name(script_names[o.i],o.i); *out=str_val(script_names[o.i]); } break;   /* stays valid while held */
    case PR_PARENT: *out=obj_val(b->parent); break;
    case PR_PLAYING: if(b->type!=T_SOUND && !is_anim(o.i)){ rfail(g,"only a Sound part or an Animation has playing"); return 0; } *out=bool_val(b->playing); break;
    case PR_LOOP: if(b->type!=T_SOUND && !is_anim(o.i)){ rfail(g,"only a Sound part or an Animation has loop"); return 0; } *out=bool_val(b->loop); break;
    case PR_EQUIPPED: case PR_ACTIVATED:
        if(b->type!=T_MODEL || !b->tool){ rfail(g,"only a Tool has equipped and activated"); return 0; }
        *out=bool_val(tool_prop(o.i,pr==PR_ACTIVATED)); break;
    default: rfail(g,"objects do not have that property"); return 0;
    }
    return 1;
}
static int set_prop(Prog *g,Val o,int pr,Val v){
    if(o.t==V_GUI) return gui_set(g,o,pr,v);
    int number= v.t==V_NUM && finite_(v.n);
    if(o.t==V_LIGHTING){
        if(!number){ rfail(g,"lighting needs a number"); return 0; }
        int n=(int)fmin_(fmax_(v.n,-1000),1000);
        if(pr==PR_TIME){ int h= v.n<0 ? 0 : (int)fmin_(v.n,2400)%24+1; if(h!=lit.time){ lit.time=h; lights_dirty=1; } }
        else if(pr==PR_BRIGHT){ n=n<10?10:n>300?300:n; if(n!=lit.bright){ lit.bright=n; lights_dirty=1; } }
        else if(pr==PR_FOG){ n=n<0?0:n>300?300:n; if(n!=lit.fog){ lit.fog=n; lights_dirty=1; } }
        else { rfail(g,"lighting has time, brightness and fog"); return 0; }
        return 1;
    }
    if(o.t!=V_OBJ){ rfail(g,o.t==V_NIL?"there is no object here (check the name, or put the script inside an object)":"that cannot be changed"); return 0; }
    Obj *b=&obj[o.i];
    if(pr<=PR_SZ || pr==PR_TRANS || pr==PR_POWER){ if(!number){ rfail(g,"that property needs a number"); return 0; } }
    switch(pr){
    case PR_X: move_tree(o.i,V(v.n-b->pos.x,0,0)); return 1;
    case PR_Y: move_tree(o.i,V(0,v.n-b->pos.y,0)); return 1;
    case PR_Z: move_tree(o.i,V(0,0,v.n-b->pos.z)); return 1;
    case PR_SX: case PR_SY: case PR_SZ: {
        if(b->type>=NTYPES){ rfail(g,"only parts have a size"); return 0; }
        float h=fmin_(fmax_(v.n*.5f,.1f),MAXHALF);
        if(pr==PR_SX) b->half.x=h; else if(pr==PR_SY) b->half.y=h; else b->half.z=h;
    } break;
    case PR_COLOR: {
        int c=word_index(v,COL_NAME,NCOL);
        if(c<0){ unsigned rv; if(v.t==V_STR && v.s[0]=='#' && gui_parse_colour(v.s,&rv)) c=(int)(COL_CUSTOM|rv); else { rfail(g,"unknown colour (use a name, or a code like \"#FF8800\")"); return 0; } }
        b->color=c; } break;
    case PR_MATERIAL: { int m=word_index(v,MAT_NAME,NMAT); if(m<0){ rfail(g,"unknown material"); return 0; } b->mat=m; } break;
    case PR_TRANS: b->trans=((int)(fmin_(fmax_(v.n,0),100)+5)/10)*10; if(b->trans>90 && b->type>=NTYPES) b->trans=90; break;
    case PR_ANCHORED: case PR_COLLIDE:                  /* on a model: everything inside too */
        for(int i=0;i<nobj;i++) if(i==o.i || (b->type==T_MODEL && under(i,o.i))){ if(pr==PR_ANCHORED) obj[i].anchored=truthy(v); else obj[i].collide=truthy(v); }
        break;
    case PR_POWER: b->power=(int)(fmin_(fmax_(v.n,1),5)+.5f)-1; break;
    case PR_PLAYING: case PR_LOOP:
        if(b->type!=T_SOUND && !is_anim(o.i)){ rfail(g,"only a Sound part or an Animation has playing and loop"); return 0; }
        if(pr==PR_PLAYING) b->playing=truthy(v); else b->loop=truthy(v);
        return 1;                                        /* nothing to redraw yet */
    default: rfail(g,"that property can only be read"); return 0;
    }
    refresh_objects();
    return 1;
}
static float random01(void){ rng^=rng<<13; rng^=rng>>17; rng^=rng<<5; return (float)(rng&0xffffff)/16777216.f; }
/* returns 1 to go on, 0 to pause this script until a later frame (or stop it) */
static int builtin(Prog *g,int f,Val *a,int n,Val *out){
    *out=num_val(0); out->t=V_NIL;
    if((f>=FN_FLOOR && f<=FN_MAX) || (f==FN_WAIT && n) || f==FN_RANDOM)
        for(int i=0;i<n;i++) if(a[i].t!=V_NUM){ rfail(g,"that function needs numbers"); return 0; }
    switch(f){
    case FN_WAIT: g->wake=play_time+(n?fmin_(fmax_(a[0].n,0),3600):0); return 1;
    case FN_SAY: case FN_PRINT: {
        char *p=said, *e=said+sizeof said-1; *p=0;
        for(int i=0;i<n;i++) p=show_value(p,e,a[i]);
        said_changed=1; } break;
    case FN_RANDOM:
        if(n==2) *out=num_val((float)ifloor(a[0].n+random01()*fmax_(a[1].n-a[0].n+1,1)));
        else if(n==1) *out=num_val((float)ifloor(1+random01()*fmax_(a[0].n,1)));
        else *out=num_val(random01());
        break;
    case FN_FLOOR: *out=num_val(fabs_(a[0].n)<1e8f?(float)ifloor(a[0].n):a[0].n); break;
    case FN_ABS: *out=num_val(fabs_(a[0].n)); break;
    case FN_SQRT: if(a[0].n<0){ rfail(g,"sqrt of a negative number"); return 0; } *out=num_val(fsqrt(a[0].n)); break;
    case FN_SIN: case FN_COS: {
        float d=a[0].n; if(!(fabs_(d)<1e7f)) d=0;
        d-=360*(float)ifloor(d/360);
        *out=num_val(f==FN_SIN?fsin(d*.01745329f):fcos(d*.01745329f)); } break;
    case FN_MIN: *out=num_val(fmin_(a[0].n,a[1].n)); break;
    case FN_MAX: *out=num_val(fmax_(a[0].n,a[1].n)); break;
    case FN_TIME: *out=num_val(play_time); break;
    case FN_FIND: if(a[0].t!=V_STR){ rfail(g,"find needs a name in quotes"); return 0; } *out=obj_val(find_object(a[0].s,g->owner)); break;
    case FN_MOVE:
        if(a[0].t!=V_OBJ){ rfail(g,"move needs an object first"); return 0; }
        for(int i=1;i<4;i++) if(a[i].t!=V_NUM || !finite_(a[i].n)){ rfail(g,"move needs three numbers"); return 0; }
        {   int who=a[0].i; v3 by=V(a[1].n,a[2].n,a[3].n);
            /* a whole loose piece is stopped by walls; anchored things go anywhere */
            if(root_of(who)==who && !body_fixed(who)) move_solid(who,by); else move_tree(who,by);
        } break;
    case FN_TURN: {
        int axis= a[1].t!=V_STR ? -1 : same_nocase(a[1].s,"x")?0 : same_nocase(a[1].s,"y")?1 : same_nocase(a[1].s,"z")?2 : -1;
        if(a[0].t!=V_OBJ || axis<0 || a[2].t!=V_NUM || !finite_(a[2].n)){ rfail(g,"use turn(object, \"y\", degrees)"); return 0; }
        float d=a[2].n; d-=360*(float)ifloor(d/360);
        float c=fcos(d*.01745329f), s=fsin(d*.01745329f);
        int who=a[0].i; v3 mid=obj[who].pos;
        if(root_of(who)==who && !body_fixed(who)){ turn_solid(who,axis,c,s); refresh_objects(); break; }
        for(int i=0;i<nobj;i++) if(under(i,who)){
            Obj *b=&obj[i];
            b->pos=add(mid,turned(sub(b->pos,mid),axis,c,s));
            for(int k=0;k<3;k++) b->ax[k]=turned(b->ax[k],axis,c,s);
            /* keep the axes square however long it spins */
            v3 x=norm(b->ax[0]), y=norm(sub(b->ax[1],mul(x,dot(x,b->ax[1]))));
            b->ax[0]=x; b->ax[1]=y; b->ax[2]=V(x.y*y.z-x.z*y.y, x.z*y.x-x.x*y.z, x.x*y.y-x.y*y.x);
        }
        refresh_objects(); } break;
    case FN_TOUCHING: case FN_DISTANCE: {
        if((a[0].t!=V_OBJ && a[0].t!=V_CAMERA) || (a[1].t!=V_OBJ && a[1].t!=V_CAMERA)){ rfail(g,"that function needs two objects"); return 0; }
        v3 p[2], e[2];
        for(int s=0;s<2;s++){
            v3 lo=V(1e9f,1e9f,1e9f), hi=V(-1e9f,-1e9f,-1e9f); int parts=0;
            if(a[s].t==V_CAMERA){ p[s]=G.pos; e[s]=V(.4f,.4f,.4f); continue; }
            for(int i=0;i<nobj;i++) if(is_part(i) && under(i,a[s].i)){
                v3 c=obj[i].pos, h=extent(&obj[i]); parts++;
                lo=V(fmin_(lo.x,c.x-h.x),fmin_(lo.y,c.y-h.y),fmin_(lo.z,c.z-h.z)); hi=V(fmax_(hi.x,c.x+h.x),fmax_(hi.y,c.y+h.y),fmax_(hi.z,c.z+h.z));
            }
            if(parts){ p[s]=mul(add(lo,hi),.5f); e[s]=mul(sub(hi,lo),.5f); } else { p[s]=obj[a[s].i].pos; e[s]=V(0,0,0); }
        }
        v3 d=sub(p[0],p[1]);
        if(f==FN_DISTANCE) *out=num_val(fsqrt(dot(d,d)));
        else *out=bool_val(fabs_(d.x)<=e[0].x+e[1].x+.05f && fabs_(d.y)<=e[0].y+e[1].y+.05f && fabs_(d.z)<=e[0].z+e[1].z+.05f);
    } break;
    case FN_JUMP:
        if(a[0].t!=V_OBJ || a[1].t!=V_NUM || !finite_(a[1].n)){ rfail(g,"use jump(object, speed)"); return 0; }
        jump_body(root_of(a[0].i),a[1].n); break;
    case FN_DAMAGE: case FN_HEAL:
        if(a[0].t!=V_NUM || !finite_(a[0].n)){ rfail(g,"use damage(amount) or heal(amount)"); return 0; }
        if(player>=0){ if(f==FN_DAMAGE) hurt(a[0].n); else heal_(a[0].n); }
        break;
    case FN_PLAY:
        if(a[0].t!=V_STR){ rfail(g,"use play(\"Sound name\")"); return 0; }
        *out=bool_val(sound_play_named(a[0].s)); break;
    case FN_TARGET:
        if(a[0].t!=V_OBJ || a[1].t!=V_NUM || !finite_(a[1].n)){ rfail(g,"use target(object, health)"); return 0; }
        tgt_add(a[0].i,a[1].n); break;
    case FN_HP:
        if(a[0].t!=V_OBJ){ rfail(g,"use hp(object)"); return 0; }
        *out=num_val(tgt_hp_of(a[0].i)); break;
    case FN_HEALTH: *out=num_val(player>=0?health:0); break;
    case FN_HAS: case FN_TAKE: case FN_USED:
        if(a[0].t!=V_STR){ rfail(g,"use has(\"Item\"), take(\"Item\") or used(\"Item\")"); return 0; }
        *out=bool_val(f==FN_HAS ? bag_count(a[0].s)>0 : f==FN_TAKE ? bag_take(a[0].s) : (used_frames>0 && same_nocase(used_name,a[0].s)));
        break;
    case FN_WALK: {
        float speed=5;
        for(int k=1;k<n;k++) if(a[k].t!=V_NUM || !finite_(a[k].n)){ rfail(g,"use walk(character, x, z, speed)"); return 0; }
        if(n>3) speed=a[3].n;
        int r= a[0].t==V_OBJ ? gait_walk(a[0].i,a[1].n,a[2].n,speed) : -1;
        if(r<0){ rfail(g,"walk needs a loose character model"); return 0; }
        *out=bool_val(r); } break;
    case FN_DIALOG: {
        const char *rep[4]; int nr=0;
        for(int k=0;k<n;k++) if(a[k].t!=V_STR){ rfail(g,"use dialog(\"text\", \"reply\", ...) with the words in quotes"); return 0; }
        for(int k=1;k<n && nr<4;k++) rep[nr++]=a[k].s;
        if(!dialog_open(g->owner,a[0].s,rep,nr,(int)(g-prog))) break;      /* one at a time: skip if one is open */
        g->wake=1e30f; } break;
    case FN_GUI: if(a[0].t!=V_STR){ rfail(g,"gui needs a name in quotes"); return 0; } *out=gui_val(gui_find(a[0].s)); break;
    case FN_NEWGUI: {
        if(a[0].t!=V_STR || (n>1 && a[1].t!=V_STR)){ rfail(g,"use newgui(\"button\", \"Name\")"); return 0; }
        int kind=-1; for(int k=0;k<NGK;k++) if(gui_same(a[0].s,GK_NAME[k])) kind=k;
        if(kind<0){ rfail(g,"kinds are frame, label, button, bar and image"); return 0; }
        if(n>1 && gui_find(a[1].s)>=0){ *out=gui_val(gui_find(a[1].s)); break; }          /* already there: use it */
        int i=-1; for(int k=0;k<ngui;k++) if(!gui[k].name[0]){ i=k; break; }               /* a removed slot */
        if(i<0) i=gui_add(kind);
        else { gui_defaults(&gui[i],kind); gui_unique(gui[i].name,GK_NAME[kind]); }
        if(i<0){ rfail(g,"too many GUI elements"); return 0; }
        if(n>1) gui_copy_str(gui[i].name,a[1].s,20);
        hud_changed=1; *out=gui_val(i); } break;
    case FN_REMOVEGUI:
        if(a[0].t!=V_GUI || a[0].i<0 || a[0].i>=ngui){ rfail(g,"removegui needs a GUI element"); return 0; }
        gui[a[0].i].name[0]=0; gui[a[0].i].vis=0; gui[a[0].i].clk=0; hud_changed=1; break;
    case FN_DESTROY:
        if(a[0].t!=V_OBJ){ rfail(g,"destroy needs an object"); return 0; }
        for(int k=0;k<nobj;k++) if(k==a[0].i || under(k,a[0].i)){ obj[k].trans=100; obj[k].collide=0; }
        refresh_objects(); break;
    case FN_TELEPORT:
        for(int k=0;k<3;k++) if(a[k].t!=V_NUM || !finite_(a[k].n)){ rfail(g,"use teleport(x, y, z)"); return 0; }
        player_teleport(a[0].n,a[1].n,a[2].n); break;
    case FN_PLAYERX: case FN_PLAYERY: case FN_PLAYERZ: *out=num_val(player_coord(f-FN_PLAYERX)); break;
    case FN_KEY: {
        if(a[0].t!=V_STR){ rfail(g,"key needs a name in quotes"); return 0; }
        const char *s=a[0].s; int code=-1;
        if(s[0] && !s[1]){ int c=(unsigned char)s[0]; if(c>='a'&&c<='z') c-=32; code=c; }
        else if(same_nocase(s,"space")) code=32; else if(same_nocase(s,"shift")) code=16; else if(same_nocase(s,"enter")) code=13;
        else if(same_nocase(s,"left")) code=37; else if(same_nocase(s,"up")) code=38; else if(same_nocase(s,"right")) code=39; else if(same_nocase(s,"down")) code=40;
        if(code<0 || code>255){ rfail(g,"unknown key"); return 0; }
        *out=bool_val(script_keys[code]); } break;
    }
    return 1;
}
static void run(Prog *g){
    for(int steps=0;steps<SC_BUDGET && g->running;steps++){
        if(g->pc<0 || g->pc>=g->ncode){ g->running=0; return; }
        Ins in=g->code[g->pc++];
        if(g->sp>=SC_STACK-1){ rfail(g,"the calculation is too long"); return; }
        Val *s=g->stack;
        switch(in.op){
        case OP_END: g->running=0; return;
        case OP_CONST: s[g->sp++]=g->k[in.a]; break;
        case OP_LOAD: s[g->sp++]=g->var[in.a]; break;
        case OP_STORE: g->var[in.a]=s[--g->sp]; break;
        case OP_GET: { Val v; if(!get_prop(g,s[g->sp-1],in.a,&v)) return; s[g->sp-1]=v; } break;
        case OP_SET: { g->sp-=2; if(!set_prop(g,s[g->sp],in.a,s[g->sp+1])) return; } break;
        case OP_DUP: s[g->sp]=s[g->sp-1]; g->sp++; break;
        case OP_POP: g->sp--; break;
        case OP_NEG: if(s[g->sp-1].t!=V_NUM){ rfail(g,"cannot do maths with that"); return; } s[g->sp-1].n=-s[g->sp-1].n; break;
        case OP_NOT: s[g->sp-1]=bool_val(!truthy(s[g->sp-1])); break;
        case OP_EQ: case OP_NE: { g->sp--; s[g->sp-1]=bool_val(equal_(s[g->sp-1],s[g->sp])==(in.op==OP_EQ)); } break;
        case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_MOD: case OP_LT: case OP_LE: case OP_GT: case OP_GE: {
            g->sp--;
            Val a=s[g->sp-1], b=s[g->sp];
            if(in.op==OP_ADD && (a.t==V_STR || b.t==V_STR)){            /* "text" + 5 joins them */
                char *d=rt_str[rt_n++&31]; char *e=d+63; char *p=show_value(d,e,a); show_value(p,e,b);
                s[g->sp-1]=str_val(d); break;
            }
            if(a.t!=V_NUM || b.t!=V_NUM){ rfail(g,"cannot do maths with that"); return; }
            float x=a.n, y=b.n, r=0;
            if((in.op==OP_DIV || in.op==OP_MOD) && fabs_(y)<1e-20f){ rfail(g,"division by zero"); return; }
            switch(in.op){
            case OP_ADD: r=x+y; break; case OP_SUB: r=x-y; break; case OP_MUL: r=x*y; break; case OP_DIV: r=x/y; break;
            case OP_MOD: { float q=x/y; r= fabs_(q)<1e8f ? x-y*(float)ifloor(q) : 0; } break;
            }
            if(in.op>=OP_LT) s[g->sp-1]=bool_val(in.op==OP_LT?x<y:in.op==OP_LE?x<=y:in.op==OP_GT?x>y:x>=y);
            else { if(!finite_(r) || fabs_(r)>1e30f){ rfail(g,"the number got too big"); return; } s[g->sp-1]=num_val(r); }
        } break;
        case OP_JMP: g->pc=in.a; break;
        case OP_JFALSE: if(!truthy(s[--g->sp])) g->pc=in.a; break;
        case OP_AND: if(!truthy(s[g->sp-1])) g->pc=in.a; else g->sp--; break;
        case OP_OR: if(truthy(s[g->sp-1])) g->pc=in.a; else g->sp--; break;
        case OP_FORTEST: {
            g->sp-=3;
            Val v=s[g->sp], lim=s[g->sp+1], step=s[g->sp+2];
            if(v.t!=V_NUM || lim.t!=V_NUM || step.t!=V_NUM || step.n==0){ rfail(g,"'for' needs numbers, and a step that is not 0"); return; }
            if(step.n>0 ? v.n>lim.n : v.n<lim.n) g->pc=in.a;
        } break;
        case OP_CALL: {
            g->sp-=in.arg; Val out;
            if(!builtin(g,in.a,s+g->sp,in.arg,&out)) return;
            s[g->sp++]=out;
            if(in.a==FN_WAIT || in.a==FN_DIALOG) return;                  /* carry on in a later frame */
        } break;
        }
    }
}
static int nprog;
static void script_resume(int i){ if(i>=0 && i<nprog) prog[i].wake=0; }
/* compile every script object; returns -1 on success, else the object with the mistake */
static int scripts_start(void){
    nprog=0; play_time=0; said[0]=0; said_changed=1; lights_dirty=0;
    { int s=0; for(int i=0;i<nobj;i++) s+=obj[i].type==T_SCRIPT; if(!reserve_scripts(s)) return -1; }
    for(int i=0;i<nobj;i++){
        if(obj[i].type!=T_SCRIPT || obj[i].script<0) continue;
        Prog *g=&prog[nprog];
        if(!compile(g,script_src[obj[i].script])){ nprog=0; return i; }
        for(int k=0;k<SC_VARS;k++){ g->var[k]=num_val(0); g->var[k].t=V_NIL; }
        g->owner=obj[i].parent;
        g->var[g->self_var]=obj_val(g->owner);
        g->var[g->lighting_var].t=V_LIGHTING;
        g->var[g->camera_var].t=V_CAMERA;
        g->sp=0; g->pc=0; g->wake=0; g->running=1;
        nprog++;
    }
    return -1;
}
/* returns 1 if any script did something this frame */
static int scripts_step(float dt){
    int ran=0;                               /* did anything possibly change? */
    play_time+=dt;
    for(int i=0;i<nprog;i++){
        Prog *g=&prog[i];
        if(!g->running) continue;
        if(play_time>=g->wake){ run(g); ran=1; }
    }
    if(lights_dirty){ apply_lighting(); lights_dirty=0; }
    return ran;
}
