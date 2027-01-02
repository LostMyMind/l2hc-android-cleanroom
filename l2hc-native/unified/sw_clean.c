/* Clean rate-switch driver: one instance A->B->A, plus independent baselines.
 * Usage: sw_clean <pcm> <outdir> <nframes> <rateA> <rateB>
 * Include the SAME rate144 source that build.sh compiles. */
#include "src/l2hc_native.c"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t all[1920*2*3*64];
static int per;
static void* new_enc(int br){
    uint32_t sz=0; AudioL2hcEncGetSize(&sz);
    void* buf=calloc(1,sz+64); void* enc=NULL; AudioL2hcEncInit(&enc,buf,sz);
    L2hcEncParam p __attribute__((aligned(8))); memset(&p,0,sizeof(p));
    p.sample_rate=96000; p.bps=24; p.channels=2; p.frame_samples=(int16_t)960; p.bitrate_kbps=br;
    int rc=AudioL2hcEncSetParam(enc,&p); if(rc!=0){fprintf(stderr,"SetParam rc=%d\n",rc);exit(5);}
    return enc;
}
static void set_rate(void* enc,int br){
    L2hcEncParam p __attribute__((aligned(8))); memset(&p,0,sizeof(p));
    p.sample_rate=96000; p.bps=24; p.channels=2; p.frame_samples=(int16_t)960; p.bitrate_kbps=br;
    int rc=AudioL2hcEncSetParam(enc,&p); if(rc!=0){fprintf(stderr,"SetParam rc=%d\n",rc);exit(5);}
}
static void dump(const char* path,void* enc,int f0,int nf){
    static uint8_t out[16384]; L2hcEncIo io={0}; io.out_buffer=out;
    FILE* fo=fopen(path,"wb");
    for(int f=f0;f<f0+nf;f++){
        memset(out,0,sizeof(out)); io.in_buffer=all+(size_t)f*per; io.in_bytes=per;
        AudioL2hcEncApply(enc,&io); fwrite(out,1,io.out_bytes,fo);
    }
    fclose(fo);
}
int main(int argc,char**argv){
    const char* pcm=argv[1]; const char* dir=argv[2]; int n=atoi(argv[3]);
    int ra=atoi(argv[4]), rb=atoi(argv[5]);
    FILE* fp=fopen(pcm,"rb"); int total=fread(all,1,sizeof(all),fp); fclose(fp);
    per=960*6;
    if(total<(3*n)*per){ printf("pcm too short %d\n",total); return 1; }
    char path[512];
    /* one instance: A -> B -> A. Phase must start clean at frame 0. */
    void* sw=new_enc(ra);
    snprintf(path,sizeof(path),"%s/sw_p1.bin",dir); dump(path,sw,0,n);
    set_rate(sw,rb); snprintf(path,sizeof(path),"%s/sw_p2.bin",dir); dump(path,sw,n,n);
    set_rate(sw,ra); snprintf(path,sizeof(path),"%s/sw_p3.bin",dir); dump(path,sw,2*n,n);
    printf("DONE n=%d A=%d B=%d\n",n,ra,rb);
    return 0;
}
