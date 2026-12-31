// Differential test on a Mac with Rosetta. Exercise this demo's exact bitstream.
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "artwork.h"
int __attribute__((ms_abi)) decodeArt(ArtModel *,const unsigned char *,const unsigned char *,unsigned char *);
static struct { ArtModel m; unsigned char guard[128]; } c,as;
int main(void) {
    double t=clock();
    if(!artStream(&c.m)) return 2;
    double u=clock();
    int ok=decodeArt(&as.m,packedArt,packedArt+sizeof packedArt,as.m.bytes+16+ART_SIZE);
    double v=clock();
    printf("valid %d, C %.3f s, asm %.3f s, %d bytes\n",ok,(u-t)/CLOCKS_PER_SEC,(v-u)/CLOCKS_PER_SEC,ART_SIZE);
    for (int i=0;i<ART_SIZE;i++) {
        if(c.m.bytes[16+i]!=as.m.bytes[16+i]){
            printf("DIFF byte %d, got %02x expected %02x\n",i,as.m.bytes[16+i],c.m.bytes[16+i]);
            return 1;
        }
    }
    if(memcmp(&c,&as,sizeof c)){
        puts("Decoded bytes match but internal state or guard differs");
        return 3;
    }
    if(!ok)return 4;
    puts("PASS  full output, predictor state, counters and guard are identical");
    memset(&as,0,sizeof as);
    if(decodeArt(&as.m,packedArt,packedArt+sizeof packedArt-1,as.m.bytes+16+ART_SIZE))return 5;
    puts("PASS  truncated input rejected");
    return 0;
}
