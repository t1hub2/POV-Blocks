/* MPEG audio Layer III (mp3) decoder, written for this game: MPEG-1 and MPEG-2 (22.05, 24, 16 kHz),
   mono and stereo, normal and joint (mid/side) stereo. It decodes one frame at a time so a song never has to be
   unpacked into memory. Not supported: intensity stereo and mixed blocks (both are very rare). */
#include "mp3tab.h"

typedef struct { const unsigned char *p; int pos, end; } Mp3Br;                    /* bit reader; bits, not bytes */
static unsigned mp3_bits(Mp3Br *b,int n){
    unsigned v=0;
    while(n>0){
        if(b->pos>=b->end){ v<<=n; b->pos+=n; return v; }
        int byte=b->p[b->pos>>3], avail=8-(b->pos&7), take=n<avail?n:avail;
        v=(v<<take)|(unsigned)((byte>>(avail-take))&((1<<take)-1));
        b->pos+=take; n-=take;
    }
    return v;
}

#define MP3_RES 512
typedef struct {
    const unsigned char *data; int size, pos;
    int sr, ch, ver, started;
    unsigned char res[MP3_RES+2048]; int res_n;                                     /* the bit reservoir */
    float over[2][576];                                                             /* IMDCT overlap */
    float vbuf[2][1024]; int voff[2];                                               /* synthesis filter memory */
    float pcm[2][1152]; int npcm;                                                   /* the last frame, in -1..1 */
} Mp3;

/* ---- tables made on first use ---- */
static short mp3_tree[1500][2]; static int mp3_ntree, mp3_root[1400+32], mp3_tinit;
static float mp3_pow43[8207+16], mp3_cos36[36][18], mp3_cos12[12][6], mp3_synth[64][32], mp3_D[512];
static float mp3_w36[4][36], mp3_w12[12], mp3_cs[8], mp3_ca[8];
static double mp3_cos_d(double x){
    const double PI=3.14159265358979323846;
    x-=2*PI*(double)(long long)(x/(2*PI)); if(x>PI) x-=2*PI; if(x<-PI) x+=2*PI;
    double t=1, s=1, x2=x*x;
    for(int i=1;i<20;i++){ t*=-x2/((2*i-1)*(2*i)); s+=t; }
    return s;
}
static double mp3_sin_d(double x){ return mp3_cos_d(x-1.57079632679489661923); }
static double mp3_cbrt_d(double v){ if(v<=0) return 0; double y=v>1?v/3:1; for(int i=0;i<60;i++) y=y-(y*y*y-v)/(3*y*y); return y; }
static double mp3_sqrt_d(double v){ if(v<=0) return 0; double y=v>1?v:1; for(int i=0;i<60;i++) y=.5*(y+v/y); return y; }
static void mp3_addcode(int root,int code,int len,int sym){
    int node=root;
    for(int i=len-1;i>=0;i--){
        int bit=(code>>i)&1;
        if(i==0){ mp3_tree[node][bit]=(short)(-1-sym); return; }
        if(mp3_tree[node][bit]<=0){ if(mp3_ntree>=1499) return; mp3_tree[node][bit]=(short)mp3_ntree; mp3_tree[mp3_ntree][0]=mp3_tree[mp3_ntree][1]=0; mp3_ntree++; }
        node=mp3_tree[node][bit];
    }
}
static void mp3_init(void){
    if(mp3_tinit) return; mp3_tinit=1;
    const double PI=3.14159265358979323846;
    mp3_ntree=0;
    int seen[32], ns=0;                                                               /* trees for each distinct table */
    for(int t=1;t<32;t++){
        int xl=MP3_HMETA[t][1]; if(!xl) { mp3_root[t]=-1; continue; }
        int off=MP3_HMETA[t][0], found=-1;
        for(int k=0;k<ns;k++) if(MP3_HMETA[seen[k]][0]==off) found=seen[k];
        if(found>=0){ mp3_root[t]=mp3_root[found]; continue; }
        seen[ns++]=t; mp3_root[t]=mp3_ntree; mp3_tree[mp3_ntree][0]=mp3_tree[mp3_ntree][1]=0; mp3_ntree++;
        int n=xl*xl;
        for(int i=0;i<n;i++) mp3_addcode(mp3_root[t],MP3_HCODE[off+i],MP3_HLEN[off+i],i);
    }
    mp3_root[32]=mp3_ntree; mp3_tree[mp3_ntree][0]=mp3_tree[mp3_ntree][1]=0; mp3_ntree++;      /* quad table A */
    for(int i=0;i<16;i++) mp3_addcode(mp3_root[32],MP3_QCODE[i],MP3_QLEN[i],i);
    for(int i=0;i<8207+16;i++) mp3_pow43[i]=(float)(((double)i)*mp3_cbrt_d((double)i));
    for(int i=0;i<36;i++) for(int k=0;k<18;k++) mp3_cos36[i][k]=(float)mp3_cos_d(PI/72*(2*i+1+18)*(2*k+1));
    for(int i=0;i<12;i++) for(int k=0;k<6;k++) mp3_cos12[i][k]=(float)mp3_cos_d(PI/24*(2*i+1+6)*(2*k+1));
    for(int i=0;i<64;i++) for(int k=0;k<32;k++) mp3_synth[i][k]=(float)mp3_cos_d((16+i)*(2*k+1)*PI/64);
    for(int i=0;i<=256;i++){
        double v=MP3_WIN[i]/65536.0; mp3_D[i]=(float)v;
        if(i!=0) mp3_D[512-i]=(float)((i&63)!=0 ? -v : v);
    }
    for(int i=0;i<36;i++){
        mp3_w36[0][i]=(float)mp3_sin_d(PI/36*(i+.5));
        mp3_w36[1][i]= i<18 ? mp3_w36[0][i] : i<24 ? 1.f : i<30 ? (float)mp3_sin_d(PI/12*(i-18+.5)) : 0.f;
        mp3_w36[3][i]= i<6 ? 0.f : i<12 ? (float)mp3_sin_d(PI/12*(i-6+.5)) : i<18 ? 1.f : mp3_w36[0][i];
        mp3_w36[2][i]=0;
    }
    for(int i=0;i<12;i++) mp3_w12[i]=(float)mp3_sin_d(PI/12*(i+.5));
    static const double C[8]={-.6,-.535,-.33,-.185,-.095,-.041,-.0142,-.0037};
    for(int i=0;i<8;i++){ double sq=mp3_sqrt_d(1+C[i]*C[i]); mp3_cs[i]=(float)(1/sq); mp3_ca[i]=(float)(C[i]/sq); }
}
static float mp3_p2q(int q){                                                        /* 2 ^ (q / 4) */
    static const double B[4]={1,1.18920711500272106672,1.41421356237309504880,1.68179283050742908606};
    double v=B[q&3]; int e=q>>2;
    while(e>0){ v*=2; e--; } while(e<0){ v*=.5; e++; }
    return (float)v;
}

/* scale factor bands: long (22 + end) and short (13 + end), by sampling rate */
static const short MP3_SFL[6][23]={
    {0,4,8,12,16,20,24,30,36,44,52,62,74,90,110,134,162,196,238,288,342,418,576},      /* 44100 */
    {0,4,8,12,16,20,24,30,36,42,50,60,72,88,106,128,156,190,230,276,330,384,576},      /* 48000 */
    {0,4,8,12,16,20,24,30,36,44,54,66,82,102,126,156,194,240,296,364,448,550,576},     /* 32000 */
    {0,6,12,18,24,30,36,44,54,66,80,96,116,140,168,200,238,284,336,396,464,522,576},   /* 22050 and 16000 */
    {0,6,12,18,24,30,36,44,54,66,80,96,114,136,162,194,232,278,332,394,464,540,576},   /* 24000 */
    {0,6,12,18,24,30,36,44,54,66,80,96,116,140,168,200,238,284,336,396,464,522,576}};
static const short MP3_SFS[6][14]={
    {0,4,8,12,16,22,30,40,52,66,84,106,136,192},
    {0,4,8,12,16,22,28,38,50,64,80,100,126,192},
    {0,4,8,12,16,22,30,42,58,78,104,138,180,192},
    {0,4,8,12,18,24,32,42,56,74,100,132,174,192},
    {0,4,8,12,18,26,36,48,62,80,104,136,180,192},
    {0,4,8,12,18,26,36,48,62,80,104,134,174,192}};
static int mp3_band_set(const Mp3 *m){
    if(m->ver==1) return m->sr==44100?0 : m->sr==48000?1 : 2;
    return m->sr==22050?3 : m->sr==24000?4 : 5;
}

/* ---- a stream ---- */
static int mp3_open(Mp3 *m,const unsigned char *d,int n){
    mp3_init();
    m->data=d; m->size=n; m->res_n=0; m->npcm=0; m->started=0;
    for(int c=0;c<2;c++){ m->voff[c]=0; for(int i=0;i<1024;i++) m->vbuf[c][i]=0; for(int i=0;i<576;i++) m->over[c][i]=0; }
    int p=mp3_start(d,n); Mp3Hdr h;
    while(p>=0 && p+4<=n){
        if(mp3_hdr(d+p,&h) && p+h.bytes<=n){
            Mp3Hdr g; if(p+h.bytes+4>n || (mp3_hdr(d+p+h.bytes,&g) && g.sr==h.sr)){ m->pos=p; m->sr=h.sr; m->ch=h.ch; m->ver=h.ver; return 1; }
        }
        p++;
    }
    return 0;
}
static void mp3_rewind(Mp3 *m){ mp3_open(m,m->data,m->size); }

typedef struct {
    int part23, big, gain, sfc, ws, bt, mixed, ts[3], sbg[3], r0, r1, preflag, sscale, c1tab;
    int sf[39];                                                                      /* long: 0..21, short: sfb * 3 + window */
} Mp3Gr;

static int mp3_huff_sym(Mp3Br *b,int root){
    int node=root;
    for(int i=0;i<24;i++){
        int nx=mp3_tree[node][mp3_bits(b,1)];
        if(nx<0) return -1-nx;
        if(nx==0 || b->pos>b->end+32) return -1;
        node=nx;
    }
    return -1;
}

/* the synthesis polyphase filter: 32 subband samples in, 32 pcm samples out */
static void mp3_synth_run(Mp3 *m,int c,const float *S,float *out){
    float *V=m->vbuf[c];
    m->voff[c]=(m->voff[c]-64)&1023; int o=m->voff[c];
    for(int i=0;i<64;i++){ float s=0; for(int k=0;k<32;k++) s+=mp3_synth[i][k]*S[k]; V[(o+i)&1023]=s; }
    for(int j=0;j<32;j++){
        float s=0;
        for(int i=0;i<8;i++) s+=mp3_D[64*i+j]*V[(o+128*i+j)&1023]+mp3_D[64*i+32+j]*V[(o+128*i+96+j)&1023];
        out[j]=s;
    }
}

/* decode the next frame into m->pcm. Returns samples per channel, 0 at the end of the file. */
static int mp3_frame(Mp3 *m){
    Mp3Hdr h;
    for(;;){
        if(m->pos+4>m->size) return 0;
        if(mp3_hdr(m->data+m->pos,&h) && h.sr==m->sr && h.ch==m->ch && h.ver==m->ver){
            if(m->pos+h.bytes>m->size) return 0;
            break;
        }
        m->pos++;
    }
    const unsigned char *fp=m->data+m->pos; m->pos+=h.bytes;
    int ngr= h.ver==1 ? 2 : 1, nch=h.ch;
    int si_len= h.ver==1 ? (nch==1?17:32) : (nch==1?9:17);
    int body=h.hdr_len+si_len;
    if(h.bytes<body){ m->npcm=0; return 0; }
    Mp3Br si={fp+h.hdr_len,0,si_len*8};
    int mdb=(int)mp3_bits(&si,h.ver==1?9:8);
    mp3_bits(&si,h.ver==1? (nch==1?5:3) : (nch==1?1:2));
    int scfsi[2][4]={{0}};
    if(h.ver==1) for(int c=0;c<nch;c++) for(int i=0;i<4;i++) scfsi[c][i]=(int)mp3_bits(&si,1);
    static Mp3Gr gr[2][2];
    for(int g=0;g<ngr;g++) for(int c=0;c<nch;c++){
        Mp3Gr *q=&gr[g][c];
        q->part23=(int)mp3_bits(&si,12); q->big=(int)mp3_bits(&si,9); q->gain=(int)mp3_bits(&si,8);
        q->sfc=(int)mp3_bits(&si,h.ver==1?4:9); q->ws=(int)mp3_bits(&si,1);
        q->bt=0; q->mixed=0; q->sbg[0]=q->sbg[1]=q->sbg[2]=0; q->ts[0]=q->ts[1]=q->ts[2]=0;
        if(q->ws){
            q->bt=(int)mp3_bits(&si,2); q->mixed=(int)mp3_bits(&si,1);
            q->ts[0]=(int)mp3_bits(&si,5); q->ts[1]=(int)mp3_bits(&si,5);
            for(int i=0;i<3;i++) q->sbg[i]=(int)mp3_bits(&si,3);
            q->r0= q->bt==2 ? 8 : 7; q->r1=36;
        } else {
            for(int i=0;i<3;i++) q->ts[i]=(int)mp3_bits(&si,5);
            q->r0=(int)mp3_bits(&si,4); q->r1=(int)mp3_bits(&si,3);
        }
        q->preflag= h.ver==1 ? (int)mp3_bits(&si,1) : 0;
        q->sscale=(int)mp3_bits(&si,1); q->c1tab=(int)mp3_bits(&si,1);
    }
    /* the main data: the end of the reservoir, then this frame's own bytes */
    int own=h.bytes-body; if(own>2048) own=2048;
    int keep= mdb<m->res_n ? mdb : m->res_n;
    static unsigned char buf[MP3_RES+2048];
    for(int i=0;i<keep;i++) buf[i]=m->res[m->res_n-keep+i];
    for(int i=0;i<own;i++) buf[keep+i]=fp[body+i];
    int total=keep+own, usable= mdb<=m->res_n;
    /* remember the last 511 bytes for the next frame */
    {   int all=m->res_n+own; if(all>MP3_RES) all=MP3_RES;
        static unsigned char nr[MP3_RES+2048]; int n0=0;
        for(int i=0;i<m->res_n;i++) nr[n0++]=m->res[i];
        for(int i=0;i<own;i++) nr[n0++]=fp[body+i];
        int from=n0-all; for(int i=0;i<all;i++) m->res[i]=nr[from+i]; m->res_n=all; }
    int nsamp= ngr*576;
    for(int c=0;c<2;c++) for(int i=0;i<1152;i++) m->pcm[c][i]=0;
    m->npcm=nsamp;
    if(!usable){ return nsamp; }

    int set=mp3_band_set(m);
    const short *sfl=MP3_SFL[set], *sfs=MP3_SFS[set];
    static const int SLEN1[16]={0,0,0,0,3,1,1,1,2,2,2,3,3,3,4,4}, SLEN2[16]={0,1,2,3,0,1,2,3,1,2,3,1,2,3,2,3};
    static const int PRETAB[22]={0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,3,2,0};
    static const int NRSFB[3][3][4]={{{6,5,5,5},{9,9,9,9},{6,9,9,9}},{{6,5,7,3},{9,9,12,6},{6,9,12,6}},{{11,10,0,0},{18,18,0,0},{15,18,0,0}}};
    int bitpos=0;                                                                  /* where this granule/channel's data starts */
    static float xr[2][576];
    static float sbs[2][32][18];
    for(int g=0;g<ngr;g++){
        for(int c=0;c<nch;c++){
            Mp3Gr *q=&gr[g][c];
            Mp3Br b={buf,bitpos,total*8}; int end=bitpos+q->part23;
            bitpos=end;
            for(int i=0;i<39;i++) q->sf[i]=0;
            static int is[576+4]; for(int i=0;i<580;i++) is[i]=0;
            if(end>total*8 || q->big>288){ for(int i=0;i<576;i++) xr[c][i]=0; continue; }
            if(q->bt==2 && q->mixed){ for(int i=0;i<576;i++) xr[c][i]=0; continue; }          /* mixed blocks are not supported */
            /* scale factors */
            if(h.ver==1){
                int s1=SLEN1[q->sfc], s2=SLEN2[q->sfc];
                if(q->bt==2){
                    for(int i=0;i<36;i++) q->sf[i]=(int)mp3_bits(&b,i<18?s1:s2);
                } else {
                    static const int GB[5]={0,6,11,16,21};
                    for(int grp=0;grp<4;grp++){
                        if(g==1 && scfsi[c][grp]){ for(int i=GB[grp];i<GB[grp+1];i++) q->sf[i]=gr[0][c].sf[i]; }
                        else for(int i=GB[grp];i<GB[grp+1];i++) q->sf[i]=(int)mp3_bits(&b,grp<2?s1:s2);
                    }
                }
            } else {
                int sc=q->sfc, sl[4], idx;
                if(sc<400){ sl[0]=(sc>>4)/5; sl[1]=(sc>>4)%5; sl[2]=(sc&15)>>2; sl[3]=sc&3; idx=0; }
                else if(sc<500){ sc-=400; sl[0]=(sc>>2)/5; sl[1]=(sc>>2)%5; sl[2]=sc&3; sl[3]=0; idx=1; }
                else { sc-=500; sl[0]=sc/3; sl[1]=sc%3; sl[2]=0; sl[3]=0; idx=2; q->preflag=1; }
                int kind= q->bt==2 ? 1 : 0, k=0;
                for(int part=0;part<4;part++) for(int i=0;i<NRSFB[idx][kind][part] && k<39;i++) q->sf[k++]=(int)mp3_bits(&b,sl[part]);
            }
            /* spectrum values */
            int pairs=q->big*2; if(pairs>576) pairs=576;
            int r1s, r2s;
            if(q->bt==2){ r1s=36; r2s=576; }
            else { int a=q->r0+1; if(a>22) a=22; int bb=q->r0+q->r1+2; if(bb>22) bb=22; r1s=sfl[a]; r2s=sfl[bb]; }
            int i=0;
            while(i<pairs){
                int region= i<r1s ? 0 : i<r2s ? 1 : 2;
                int tab=q->ts[region];
                int lim= region==0 ? r1s : region==1 ? r2s : 576; if(lim>pairs) lim=pairs;
                if(tab==0 || !MP3_HMETA[tab][1]){ i=lim; continue; }
                int xl=MP3_HMETA[tab][1], lin=MP3_HMETA[tab][2], root=mp3_root[tab];
                for(;i<lim && i+1<580;i+=2){
                    int s=mp3_huff_sym(&b,root); if(s<0){ i=pairs; break; }
                    int x=s/xl, y=s%xl;
                    if(lin && x==15) x+=(int)mp3_bits(&b,lin);
                    if(x && mp3_bits(&b,1)) x=-x;
                    if(lin && (y==15 || y==-15)) {}
                    if(lin && y==15) y+=(int)mp3_bits(&b,lin);
                    if(y && mp3_bits(&b,1)) y=-y;
                    is[i]=x; is[i+1]=y;
                }
            }
            int cnt=pairs;
            {   int root=q->c1tab ? -1 : mp3_root[32];
                while(cnt<=572 && b.pos<end){
                    int s;
                    if(root<0){ s=15-(int)mp3_bits(&b,4); } else { s=mp3_huff_sym(&b,root); if(s<0) break; }
                    int v=(s>>3)&1, w=(s>>2)&1, x=(s>>1)&1, y=s&1;
                    if(v && mp3_bits(&b,1)) v=-v; if(w && mp3_bits(&b,1)) w=-w;
                    if(x && mp3_bits(&b,1)) x=-x; if(y && mp3_bits(&b,1)) y=-y;
                    is[cnt]=v; is[cnt+1]=w; is[cnt+2]=x; is[cnt+3]=y; cnt+=4;
                }
            }
            /* requantize */
            float *out=xr[c]; int sh=q->sscale?1:0;                                  /* scale factor step: 1/2 or 1 */
            if(q->bt!=2){
                int line=0;
                for(int sb=0;sb<22;sb++){
                    int e=-(sh?1:0); (void)e;
                    int sfv=q->sf[sb]+(q->preflag?PRETAB[sb]:0);
                    float f=mp3_p2q(q->gain-210-(sh?4:2)*sfv);
                    for(;line<sfl[sb+1];line++){
                        int v=is[line], a= v<0?-v:v; float m2= a<8207 ? mp3_pow43[a] : 0.f;
                        out[line]= v<0 ? -m2*f : m2*f;
                    }
                }
                for(;line<576;line++) out[line]=0;
            } else {
                int pos=0;
                for(int sb=0;sb<13;sb++){
                    int wdt=sfs[sb+1]-sfs[sb];
                    for(int w=0;w<3;w++){
                        float f=mp3_p2q(q->gain-210-8*q->sbg[w]-(sh?4:2)*q->sf[sb*3+w]);
                        for(int k=0;k<wdt;k++){
                            int v=pos<576? is[pos]:0; pos++;
                            int a= v<0?-v:v; float m2= a<8207 ? mp3_pow43[a] : 0.f;
                            out[(sfs[sb]+k)*3+w]= v<0 ? -m2*f : m2*f;
                        }
                    }
                }
            }
        }
        /* stereo: mid/side */
        if(nch==2 && h.mode==1 && (h.modeext&2)){
            for(int i=0;i<576;i++){ float a=xr[0][i], b2=xr[1][i]; xr[0][i]=(a+b2)*.70710678f; xr[1][i]=(a-b2)*.70710678f; }
        }
        /* alias reduction, IMDCT, overlap, frequency inversion, synthesis */
        for(int c=0;c<nch;c++){
            Mp3Gr *q=&gr[g][c]; float *x=xr[c]; int bt=q->bt;
            if(bt!=2) for(int sb=1;sb<32;sb++) for(int i=0;i<8;i++){
                float a=x[18*sb-1-i], b2=x[18*sb+i];
                x[18*sb-1-i]=a*mp3_cs[i]-b2*mp3_ca[i]; x[18*sb+i]=b2*mp3_cs[i]+a*mp3_ca[i];
            }
            for(int sb=0;sb<32;sb++){
                float t36[36]; float *in=x+18*sb; float *ov=m->over[c]+18*sb;
                if(bt!=2){
                    const float *w=mp3_w36[bt];
                    for(int i=0;i<36;i++){ float s=0; for(int k=0;k<18;k++) s+=in[k]*mp3_cos36[i][k]; t36[i]=s*w[i]; }
                } else {
                    for(int i=0;i<36;i++) t36[i]=0;
                    for(int w=0;w<3;w++) for(int i=0;i<12;i++){
                        float s=0; for(int k=0;k<6;k++) s+=in[3*k+w]*mp3_cos12[i][k];
                        t36[6+6*w+i]+=s*mp3_w12[i];
                    }
                }
                for(int j=0;j<18;j++){
                    float v=t36[j]+ov[j]; ov[j]=t36[18+j];
                    if((sb&1) && (j&1)) v=-v;
                    sbs[c][sb][j]=v;
                }
            }
            for(int t=0;t<18;t++){
                float S[32]; for(int sb=0;sb<32;sb++) S[sb]=sbs[c][sb][t];
                mp3_synth_run(m,c,S,m->pcm[c]+g*576+t*32);
            }
        }
    }
    if(nch==1) for(int i=0;i<nsamp;i++) m->pcm[1][i]=m->pcm[0][i];
    return nsamp;
}
