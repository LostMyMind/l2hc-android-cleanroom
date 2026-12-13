// Replay Huawei's captured PackBits instruction stream through clean's bit writer,
// verify bit-exact reproduction of the Huawei frame.
#include <stdio.h>
#include <stdint.h>
#include <string.h>

// Minimal MSB-first bit writer (matches Huawei PackBits64 semantics)
typedef struct { uint64_t words[512]; int nbits; } BW;
static void bw_init(BW*b){ memset(b,0,sizeof(*b)); b->nbits=0; }
static void bw_write(BW*b, uint64_t val, int len){
    int pos=b->nbits;
    for(int i=0;i<len;i++){
        int bit=(val>>(len-1-i))&1;
        int byte=pos/8;
        if(bit) b->words[byte/8] |= (uint64_t)1<<(56-((byte%8)*8)); // placeholder
        pos++;
    }
    b->nbits=pos;
}
// simpler byte-array writer
static uint8_t out[4096]; static int nbit=0;
static void put(uint64_t val,int len){
    for(int i=0;i<len;i++){
        int bit=(val>>(len-1-i))&1;
        int p=nbit+i;
        if(bit) out[p/8]|=(0x80>>(p%8));
    }
    nbit+=len;
}
int main(int argc,char**argv){
    if(argc<3){printf("usage: replay <packbits.csv> <out.bin>\n");return 2;}
    FILE*f=fopen(argv[1],"r");
    char line[200000]; fgets(line,sizeof(line),f); fclose(f);
    memset(out,0,sizeof(out)); nbit=0;
    char*tok=strtok(line,",");
    int n=0;
    while(tok){
        long val; int len;
        if(sscanf(tok,"%lx/%d",&val,&len)==2){ put((uint64_t)val,len); n++; }
        tok=strtok(NULL,",");
    }
    int nb=(nbit+7)/8;
    FILE*o=fopen(argv[2],"wb"); fwrite(out,1,nb,o); fclose(o);
    printf("REPLAY writes=%d bits=%d bytes=%d\n",n,nbit,nb);
    return 0;
}
