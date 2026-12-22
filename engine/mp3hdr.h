/* MPEG audio Layer III: reading frame headers. Used to check a file and to time it. */
typedef struct { int ver, sr, ch, mode, modeext, bytes, hdr_len, crc; } Mp3Hdr;   /* ver 1 = MPEG-1, 2 = MPEG-2 (half rate) */
/* a header at p (4 bytes available); 1 if it is a sound frame we can play */
static int mp3_hdr(const unsigned char *p,Mp3Hdr *h){
    static const int BR1[16]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
    static const int BR2[16]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0};
    static const int SR1[4]={44100,48000,32000,0}, SR2[4]={22050,24000,16000,0};
    unsigned v=(unsigned)p[0]<<24|(unsigned)p[1]<<16|(unsigned)p[2]<<8|p[3];
    if((v>>21)!=0x7FF) return 0;
    int id=(v>>19)&3, layer=(v>>17)&3, br=(v>>12)&15, sr=(v>>10)&3;
    if(layer!=1 || (id!=3 && id!=2) || !br || br==15 || sr==3) return 0;
    h->ver= id==3 ? 1 : 2;
    h->sr= h->ver==1 ? SR1[sr] : SR2[sr];
    int kbps= h->ver==1 ? BR1[br] : BR2[br], pad=(v>>9)&1;
    h->mode=(v>>6)&3; h->modeext=(v>>4)&3; h->ch= h->mode==3 ? 1 : 2;
    h->crc= !((v>>16)&1);
    h->bytes=(h->ver==1 ? 144000 : 72000)*kbps/h->sr+pad;
    h->hdr_len=4+(h->crc?2:0);
    return h->bytes>=h->hdr_len+1;
}
/* start of the sound: after an ID3v2 tag if there is one */
static int mp3_start(const unsigned char *d,int n){
    if(n>=10 && d[0]=='I' && d[1]=='D' && d[2]=='3'){
        int sz=(d[6]&127)<<21|(d[7]&127)<<14|(d[8]&127)<<7|(d[9]&127);
        return 10+sz+((d[5]&16)?10:0);
    }
    return 0;
}
/* is this an mp3 we can play? Fills in seconds, sample rate and channels. */
static int mp3_check(const unsigned char *d,int n,float *secs,int *rate,int *chans){
    int p=mp3_start(d,n); if(p<0 || p>=n) return 0;
    Mp3Hdr h; int first=-1, frames=0, bad=0; long long samples=0; int sr0=0, ch0=0;
    while(p+4<=n && bad<64){
        if(!mp3_hdr(d+p,&h)){ p++; bad++; if(first<0) continue; else { if(bad>8) break; continue; } }
        if(p+h.bytes>n){ if(first>=0) break; p++; continue; }   /* a cut-off last frame */
        if(first<0){                                       /* the first frame must be followed by another header */
            if(p+h.bytes+4<=n){ Mp3Hdr g; if(!mp3_hdr(d+p+h.bytes,&g) || g.sr!=h.sr) { p++; continue; } }
            first=p; sr0=h.sr; ch0=h.ch;
        } else if(h.sr!=sr0) { p++; continue; }
        frames++; samples+= h.ver==1 ? 1152 : 576; p+=h.bytes; bad=0;
    }
    if(first<0 || frames<1) return 0;
    *secs=(float)samples/(float)sr0; *rate=sr0; *chans=ch0;
    return 1;
}
