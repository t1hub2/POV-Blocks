#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define MAP_MAX (1<<22)
#include "core.h"
int main(int argc,char**argv){
    init_world(); classic_map(); reset_view();
    if(argc>1){ FILE*f=fopen(argv[1],"rb"); static unsigned char b[1<<22]; int n=fread(b,1,sizeof b,f); fclose(f); if(!load_map(b,n)) puts("load failed"); }
    fast=0; int w=argc>2?atoi(argv[2]):480, h=w*9/16, spp=argc>3?atoi(argv[3]):8;
    hq_begin(w,h,spp); hq_end=h; hq_next=0; hq_work();
    static unsigned char out[HQ_MAXW*HQ_MAXH]; int n=png_make((unsigned char*)malloc(png_size(w,h)+16),w,h); (void)out;
    unsigned char *pn=malloc(png_size(w,h)+16); n=png_make(pn,w,h);
    FILE*o=fopen("/tmp/hq.png","wb"); fwrite(pn,1,n,o); fclose(o); printf("ok %d bytes\n",n);
}
