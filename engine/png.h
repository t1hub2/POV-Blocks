/* A small PNG reader that turns a picture of 300 x 300 or more into a 64 x 64 icon. */
typedef struct { const unsigned char *in; int n, pos, bitbuf, bitcnt, err; unsigned char *out; unsigned long long cap, len; } Inf;
typedef struct { short count[16]; short sym[288]; } Huff;
static int inf_bit(Inf *s){
    if(!s->bitcnt){ if(s->pos>=s->n){ s->err=1; return 0; } s->bitbuf=s->in[s->pos++]; s->bitcnt=8; }
    int b=s->bitbuf&1; s->bitbuf>>=1; s->bitcnt--; return b;
}
static int inf_bits(Inf *s,int need){ int v=0; for(int i=0;i<need;i++) v|=inf_bit(s)<<i; return v; }
static void huff_make(Huff *h,const unsigned char *len,int n){
    for(int i=0;i<16;i++) h->count[i]=0;
    for(int i=0;i<n;i++) h->count[len[i]]++;
    h->count[0]=0;
    short offs[16]; offs[1]=0; for(int i=1;i<15;i++) offs[i+1]=(short)(offs[i]+h->count[i]);
    for(int i=0;i<n;i++) if(len[i]) h->sym[offs[len[i]]++]=(short)i;
}
static int huff_read(Inf *s,const Huff *h){
    int code=0, first=0, index=0;
    for(int l=1;l<16;l++){
        code|=inf_bit(s); int c=h->count[l];
        if(code-c<first) return h->sym[index+(code-first)];
        index+=c; first+=c; first<<=1; code<<=1;
        if(s->err) return -1;
    }
    return -1;
}
static const short LBASE[29]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const short LEXT[29]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const short DBASE[30]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const short DEXT[30]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
static int inf_codes(Inf *s,const Huff *lit,const Huff *dist){
    for(;;){
        int sym=huff_read(s,lit);
        if(sym<0 || s->err) return 0;
        if(sym<256){ if(s->len>=s->cap) return 0; s->out[s->len++]=(unsigned char)sym; }
        else if(sym==256) return 1;
        else {
            sym-=257; if(sym>=29) return 0;
            int len=LBASE[sym]+inf_bits(s,LEXT[sym]);
            int ds=huff_read(s,dist); if(ds<0 || ds>=30) return 0;
            unsigned long long d=(unsigned long long)(DBASE[ds]+inf_bits(s,DEXT[ds]));
            if(s->err || d>s->len || s->len+len>s->cap) return 0;
            for(int i=0;i<len;i++){ s->out[s->len]=s->out[s->len-d]; s->len++; }
        }
    }
}
/* zlib stream -> out; returns the number of bytes, or -1 */
__attribute__((noinline)) static long long inflate_zlib(const unsigned char *in,int n,unsigned char *out,unsigned long long cap){
    Inf s={in,n,2,0,0,0,out,cap,0};
    if(n<2 || (in[0]&15)!=8) return -1;
    int last;
    do {
        last=inf_bit(&s); int type=inf_bits(&s,2);
        if(s.err) return -1;
        if(type==0){
            s.bitcnt=0; if(s.pos+4>s.n) return -1;
            unsigned len=in[s.pos]|in[s.pos+1]<<8; s.pos+=4;
            if(s.pos+(int)len>s.n || s.len+len>s.cap) return -1;
            for(unsigned i=0;i<len;i++) s.out[s.len++]=in[s.pos++];
        } else if(type==1){
            static Huff lit, dist; static int made;
            if(!made){ unsigned char l[288]; int i=0; for(;i<144;i++) l[i]=8; for(;i<256;i++) l[i]=9; for(;i<280;i++) l[i]=7; for(;i<288;i++) l[i]=8;
                huff_make(&lit,l,288); unsigned char d[30]; for(i=0;i<30;i++) d[i]=5; huff_make(&dist,d,30); made=1; }
            if(!inf_codes(&s,&lit,&dist)) return -1;
        } else if(type==2){
            static const unsigned char ORDER[19]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            int nlen=inf_bits(&s,5)+257, ndist=inf_bits(&s,5)+1, ncode=inf_bits(&s,4)+4;
            if(nlen>286 || ndist>30) return -1;
            static unsigned char lengths[320]; for(int i=0;i<320;i++) lengths[i]=0;
            for(int i=0;i<ncode;i++) lengths[ORDER[i]]=(unsigned char)inf_bits(&s,3);
            static Huff lc; huff_make(&lc,lengths,19);
            static unsigned char ll[320]; for(int i=0;i<320;i++) ll[i]=0;
            int idx=0;
            while(idx<nlen+ndist){
                int sym=huff_read(&s,&lc); if(sym<0) return -1;
                if(sym<16) ll[idx++]=(unsigned char)sym;
                else {
                    int rep, val=0;
                    if(sym==16){ if(!idx) return -1; val=ll[idx-1]; rep=3+inf_bits(&s,2); }
                    else if(sym==17) rep=3+inf_bits(&s,3); else rep=11+inf_bits(&s,7);
                    if(idx+rep>nlen+ndist) return -1;
                    while(rep--) ll[idx++]=(unsigned char)val;
                }
                if(s.err) return -1;
            }
            static Huff lit2, dist2; huff_make(&lit2,ll,nlen); huff_make(&dist2,ll+nlen,ndist);
            if(!inf_codes(&s,&lit2,&dist2)) return -1;
        } else return -1;
    } while(!last);
    return (long long)s.len;
}
static unsigned be32(const unsigned char *p){ return (unsigned)p[0]<<24|p[1]<<16|p[2]<<8|p[3]; }
typedef struct { int w,h,depth,ctype; unsigned long long raw; } PngInfo;
static int png_min=300;                      /* the smallest picture accepted (a texture may be smaller) */
/* 0 ok; otherwise: 1 not a png, 2 too small, 3 too big, 4 a kind we do not read */
static int png_info(const unsigned char *d,int n,PngInfo *pi){
    static const unsigned char SIG[8]={137,80,78,71,13,10,26,10};
    if(n<33) return 1;
    for(int i=0;i<8;i++) if(d[i]!=SIG[i]) return 1;
    if(be32(d+8)!=13 || d[12]!='I'||d[13]!='H'||d[14]!='D'||d[15]!='R') return 1;
    unsigned w=be32(d+16), h=be32(d+20); int depth=d[24], ct=d[25];
    if(w<png_min || h<png_min) return 2;
    if(w>4096 || h>4096) return 3;
    if(d[28]!=0) return 4;                                   /* interlaced */
    int ch= ct==0?1: ct==2?3: ct==3?1: ct==4?2: ct==6?4: 0;
    if(!ch || (depth!=1&&depth!=2&&depth!=4&&depth!=8&&depth!=16)) return 4;
    if((ct==2||ct==4||ct==6) && depth<8) return 4;
    if(ct==3 && depth==16) return 4;
    unsigned long long rowbytes=((unsigned long long)w*ch*depth+7)/8;
    pi->w=(int)w; pi->h=(int)h; pi->depth=depth; pi->ctype=ct; pi->raw=(rowbytes+1)*h;
    if(pi->raw>(80ull<<20)) return 3;
    return 0;
}
/* work: n + pi.raw bytes. out: ICON_BYTES. Returns 0 on success. */
static int png_scaled(const unsigned char *d,int n,const PngInfo *pi,unsigned char *work,unsigned char *out,int S,int stretch){
    unsigned char *comp=work, *raw=work+n; int clen=0;
    static unsigned char pal[256][4]; int npal=0; for(int i=0;i<256;i++){ pal[i][0]=pal[i][1]=pal[i][2]=0; pal[i][3]=255; }
    int trns_gray=-1, p=8;
    while(p+12<=n){
        unsigned len=be32(d+p); const unsigned char *t=d+p+4;
        if(len>(unsigned)n || p+12+(long long)len>n) return 1;
        if(t[0]=='I'&&t[1]=='D'&&t[2]=='A'&&t[3]=='T'){ for(unsigned i=0;i<len;i++) comp[clen++]=d[p+8+i]; }
        else if(t[0]=='P'&&t[1]=='L'&&t[2]=='T'&&t[3]=='E'){ npal=(int)(len/3); if(npal>256) npal=256; for(int i=0;i<npal;i++){ pal[i][0]=d[p+8+i*3]; pal[i][1]=d[p+9+i*3]; pal[i][2]=d[p+10+i*3]; } }
        else if(t[0]=='t'&&t[1]=='R'&&t[2]=='N'&&t[3]=='S'){
            if(pi->ctype==3){ for(unsigned i=0;i<len && i<256;i++) pal[i][3]=d[p+8+i]; }
            else if(pi->ctype==0 && len>=2) trns_gray=d[p+9];
        }
        else if(t[0]=='I'&&t[1]=='E'&&t[2]=='N'&&t[3]=='D') break;
        p+=12+(int)len;
    }
    if(!clen) return 1;
    long long got=inflate_zlib(comp,clen,raw,pi->raw);
    if(got!=(long long)pi->raw) return 1;
    int w=pi->w, h=pi->h, depth=pi->depth, ct=pi->ctype;
    int ch= ct==0?1: ct==2?3: ct==3?1: ct==4?2:4;
    int bpp=(ch*depth+7)/8; int rowbytes=(w*ch*depth+7)/8;
    float scale=S/(float)(w>h?w:h);
    int dw=(int)(w*scale+.5f), dh=(int)(h*scale+.5f); if(dw<1) dw=1; if(dh<1) dh=1; if(dw>S) dw=S; if(dh>S) dh=S;
    if(stretch) dw=dh=S;
    static float acc[DECAL_PX*DECAL_PX*4]; static int cnt[DECAL_PX*DECAL_PX];
    for(int i=0;i<S*S*4;i++) acc[i]=0;
    for(int i=0;i<S*S;i++) cnt[i]=0;
    unsigned char *prev=0;
    for(int y=0;y<h;y++){
        unsigned char *row=raw+(unsigned long long)y*(rowbytes+1), f=row[0]; row++;
        for(int x=0;x<rowbytes;x++){
            int a= x>=bpp ? row[x-bpp] : 0, b= prev ? prev[x] : 0, c= (prev && x>=bpp) ? prev[x-bpp] : 0, v=row[x];
            switch(f){
                case 1: v+=a; break; case 2: v+=b; break; case 3: v+=(a+b)/2; break;
                case 4: { int pa=a+b-c, da=pa>a?pa-a:a-pa, db=pa>b?pa-b:b-pa, dc=pa>c?pa-c:c-pa; v+= (da<=db&&da<=dc)?a:(db<=dc?b:c); } break;
                case 0: break; default: return 1;
            }
            row[x]=(unsigned char)v;
        }
        prev=row;
        int dy=(y*dh)/h; int oy=(S-dh)/2;
        for(int x=0;x<w;x++){
            float r,g,bl,al=255;
            if(depth==16){ const unsigned char *q=row+x*ch*2;
                if(ct==0){ r=g=bl=q[0]; } else if(ct==4){ r=g=bl=q[0]; al=q[2]; } else { r=q[0]; g=q[2]; bl=q[4]; if(ct==6) al=q[6]; } }
            else if(ct==3){ int idx; if(depth==8) idx=row[x]; else { int per=8/depth, bi=x%per; idx=(row[x/per]>>(8-depth*(bi+1)))&((1<<depth)-1); } r=pal[idx][0]; g=pal[idx][1]; bl=pal[idx][2]; al=pal[idx][3]; }
            else if(ct==0){ int v; if(depth==8) v=row[x]; else { int per=8/depth, bi=x%per; v=(row[x/per]>>(8-depth*(bi+1)))&((1<<depth)-1); v=v*255/((1<<depth)-1); }
                r=g=bl=(float)v; if(trns_gray>=0 && depth==8 && v==trns_gray) al=0; }
            else { const unsigned char *q=row+x*ch; if(ct==4){ r=g=bl=q[0]; al=q[1]; } else { r=q[0]; g=q[1]; bl=q[2]; if(ct==6) al=q[3]; } }
            int dx=(x*dw)/w+(S-dw)/2, k=(dy+oy)*S+dx, kk=k*4;
            float wt=al/255.f;
            acc[kk]+=r*wt; acc[kk+1]+=g*wt; acc[kk+2]+=bl*wt; acc[kk+3]+=al; cnt[k]++;
        }
    }
    for(int k=0;k<S*S;k++){
        int kk=k*4;
        if(!cnt[k] || acc[kk+3]<=0){ out[kk]=out[kk+1]=out[kk+2]=out[kk+3]=0; continue; }
        float wsum=acc[kk+3]/255.f;
        out[kk]=(unsigned char)(acc[kk]/wsum+.5f); out[kk+1]=(unsigned char)(acc[kk+1]/wsum+.5f); out[kk+2]=(unsigned char)(acc[kk+2]/wsum+.5f);
        out[kk+3]=(unsigned char)(acc[kk+3]/cnt[k]+.5f);
    }
    return 0;
}
static int png_icon(const unsigned char *d,int n,const PngInfo *pi,unsigned char *work,unsigned char *out){ return png_scaled(d,n,pi,work,out,ICON_PX,0); }
static int png_decal(const unsigned char *d,int n,const PngInfo *pi,unsigned char *work,unsigned char *out){ return png_scaled(d,n,pi,work,out,DECAL_PX,1); }
