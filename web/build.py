import base64,subprocess,shutil,glob
for f in glob.glob('../engine/*.h'): shutil.copy(f,'.')
s=open('store.h').read()
s=s.replace("#ifdef _WIN32\n","""#ifdef __wasm__
static char pool_[96u<<20] __attribute__((aligned(16)));
static unsigned long long pool_used;
static void *set_aside(unsigned long long n){ n=(n+4095)&~4095ull; if(pool_used+n>sizeof pool_) return 0; void *p=pool_+pool_used; pool_used+=n; return p; }
static int take(void *p,unsigned long long n){ (void)p;(void)n; return 1; }
#elif defined(_WIN32)
""",1); open('store.h','w').write(s)
c=open('core.h').read()
c=c.replace("static int MAXOBJ=1<<20;","#ifdef __wasm__\nstatic int MAXOBJ=1<<16;\n#else\nstatic int MAXOBJ=1<<20;\n#endif",1)
c=c.replace("#define MAXSCRIPT (1<<14)","#ifdef __wasm__\n#define MAXSCRIPT 512\n#else\n#define MAXSCRIPT (1<<14)\n#endif",1)
open('core.h','w').write(c)
subprocess.check_call("clang --target=wasm32 -O3 -ffast-math -msimd128 -ffreestanding -fno-stack-protector -nostdlib -Wall -Wno-unused-function -c web.c -o web.o && wasm-ld --no-entry --export-dynamic --initial-memory=%d --max-memory=%d -z stack-size=262144 -o web.wasm web.o"%(128<<20,256<<20),shell=True)
s=open('page.html').read()
s=s.replace('@@WASM@@',base64.b64encode(open('web.wasm','rb').read()).decode()).replace('@@DEMO@@',base64.b64encode(open('demo.voidmap','rb').read()).decode())
import json
snd={n:base64.b64encode(open('sounds/%s.wav'%n,'rb').read()).decode() for n in ['jump','death','fling','group']}
import sys; sys.path.insert(0,'../i18n'); from tr_web import WEB
from tr_new import NEW
WEB=list(WEB)+[r for r in NEW if r[0] not in {x[0] for x in WEB}]
s=s.replace('@@SND@@',json.dumps(snd)).replace('@@TRW@@',json.dumps({r[0]:list(r[1:]) for r in WEB},ensure_ascii=False))
s=s.replace('@@LOGO@@',open('logo_b64.txt').read())
open('POV-Blocks-Android.html','w').write(s); print(len(s))
