/* Memory for the objects. Each list gets a large range of addresses once, and pages
   are only taken from the system as the world grows, so nothing ever moves. */
#ifdef _WIN32
__declspec(dllimport) void *VirtualAlloc(void*,unsigned long long,unsigned long,unsigned long);
static void *set_aside(unsigned long long n){ return VirtualAlloc(0,n,0x2000,4); }        /* MEM_RESERVE */
static int take(void *p,unsigned long long n){ return VirtualAlloc(p,n,0x1000,4)!=0; }    /* MEM_COMMIT */
#else
#include <sys/mman.h>
static void *set_aside(unsigned long long n){ void *p=mmap(0,n,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0); return p==MAP_FAILED?0:p; }
static int take(void *p,unsigned long long n){
    unsigned long long a=(unsigned long long)p&~4095ull;
    return !mprotect((void*)a,(unsigned long long)p+n-a,PROT_READ|PROT_WRITE);
}
#endif
/* name, entries per object */
#define PER_OBJECT(X) X(obj,1) X(picked,1) X(glow_,1) X(geo,1) X(lamp_of,1) X(body_first,1) X(body_next,1) \
    X(model_lo,1) X(model_hi,1) X(bvh,2) X(bvh_item,1) X(order,1) X(depth_of,1) X(kid_first,1) X(kid_next,1) \
    X(target,1) X(grabbed,1) X(saved,1) X(vel,1) X(roll_x,1) X(roll_z,1) X(unturned,1) X(near_ids,1) \
    X(loaded,1) X(loaded_src,1) X(loaded_len,1) X(script_names,1) \
    X(tmp_a,1) X(tmp_b,1) X(tmp_c,1) X(mark_a,1) X(mark_b,1) X(mark_c,1) X(mark_d,1) X(slot_used,1) X(low_y,1) X(parent_map,1) \
    X(gait_on,1) X(gait_called,1) X(gait_phase,1) X(gait_amp,1) X(gait_feet,1) X(gait_home,1)
#define SPARE 16                                        /* a few entries past the last object */
static int reserve(int n){
    if(n<=obj_cap) return 1;
    if(n>MAXOBJ) return 0;
    int to=(n+511)&~511;
#define GROW(a,per) if(!take(a,(unsigned long long)(to+SPARE)*(per)*sizeof *(a))) return 0;
    PER_OBJECT(GROW)
#undef GROW
    obj_cap=to;
    return 1;
}
static int script_cap;
static int reserve_scripts(int n){
    if(n<=script_cap) return 1;
    if(n>MAXSCRIPT) return 0;
    int to=(n+15)&~15;
    if(!take(script_src,(unsigned long long)to*sizeof *script_src) || !take(prog,(unsigned long long)to*sizeof *prog)) return 0;
    script_cap=to;
    return 1;
}
static void init_store(void){
    if(obj) return;
    script_src=set_aside((unsigned long long)MAXSCRIPT*sizeof *script_src);
    prog=set_aside((unsigned long long)MAXSCRIPT*sizeof *prog);
    for(;;){
        int ok=1;
#define ASIDE(a,per) if(ok && !(a=set_aside((unsigned long long)(MAXOBJ+SPARE)*(per)*sizeof *(a)))) ok=0;
        PER_OBJECT(ASIDE)
#undef ASIDE
        if(ok || MAXOBJ<=4096) break;
        MAXOBJ/=2;
    }
    reserve(1); reserve_scripts(1);
}
