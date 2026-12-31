#pragma once
#include <stdint.h>
#include <stdlib.h>

typedef struct {
    unsigned char *data;
    unsigned length, stride;
} ArtBlock;
#include "artwork.inc"
_Static_assert(sizeof(short)==2, "Invalid asset layout");

// Both decoders train the same small integer model on each bit.
// Mix exact byte histories with coarser bins and separately sampled bytes
// so changes in the low bits of a drawing coordinate do not hide patterns.
enum { ART_ORDER=7, ART_SPARSE=11, ART_BINS=15, ART_BITS=21,
       ART_MODELS=ART_ORDER+ART_SPARSE+ART_BINS*2 };
typedef struct { unsigned char n[2], tag; } ArtCount;
typedef struct {
    ArtCount counts[1<<ART_BITS];
    int16_t weights[512+ART_ORDER*8][ART_MODELS+1];
    unsigned last[65536];
    unsigned char bytes[16+ART_SIZE];
} ArtModel;

#ifndef GETWILD_X64
// Integer approximations of log2 and the inverse log-odds in Q8.
static int artLog(unsigned v) {
    int e=31-__builtin_clz(v);
    return e*256+((v<<8)>>e);
}
static unsigned artProb(int x) {
    int y=x<0?-x:x;
    if (y>3072) y=3072;
    int p=(4096*256)/(256+((256+(y&255))<<(y>>8)));
    return x>0?4096-p:p;
}

static int artStream(ArtModel *m) {
    unsigned char *raw=m->bytes+16;
    uint32_t low=0, high=UINT32_MAX;
    int best=0, run=0;
    const unsigned char *in=packedArt, *end=in+sizeof packedArt;
    uint32_t code=0;
    for (int k=0;k<4;k++) code=(code<<8) | *in++;
    for (int pos=0;pos<ART_SIZE;pos++) {
        uint32_t hashes[ART_MODELS]={0};
        const unsigned char *p=raw+pos;
        for (int k=1;k<ART_ORDER;k++)
            hashes[k]=hashes[k-1]*883+p[-k]+263;
        for (int k=0;k<ART_SPARSE;k++)
            hashes[ART_ORDER+k]=p[-k-2]+(k+100)*20573u;
        int index=ART_ORDER+ART_SPARSE;
        // The low command bytes identify path opcodes. Preserve those
        // exactly while grouping coordinates into four coarse ranges.
        uint32_t fine=2*257, coarse=8*257;
        for (int k=1;k<=ART_BINS;k++) {
            unsigned v=p[-k];
            hashes[index]=fine=fine*883+(v>>3);
            hashes[index+ART_BINS]=coarse=coarse*883+(v<8?v+128:8+(v>>6));
            index++;
        }

        // A previous occurrence of the six-byte suffix can predict an
        // entire repeated run in the score or in an animation exposure.
        unsigned key=hashes[6]*2654435769u>>16;
        if (!run) {
            best=m->last[key];
            while (run<best && run<256 && p[-1-run]==raw[best-1-run]) ++run;
        }
        m->last[key]=pos;
        unsigned node=1;
        for (int shift=7;shift>=0;--shift) {
            ArtCount *slots[ART_MODELS];
            int x[ART_MODELS+1], longest=0;
            for (int i=0;i<ART_MODELS;i++) {
                uint32_t h=(hashes[i]*883+node)*2654435769u;
                ArtCount *c=slots[i]=&m->counts[h>>(32-ART_BITS)];
                if (c->tag!=(unsigned char)h) {
                    c->n[0]=c->n[1]=0;
                    c->tag=(unsigned char)h;
                }
                int z=c->n[0], o=c->n[1];
                if (i<ART_ORDER && z+o) longest=i;
                x[i]=artLog(2*o+1)-artLog(2*z+1);
                if (o && z) x[i]=x[i]*3/4;
            }
            int expect=(raw[best]>>shift)&1;
            x[ART_MODELS]=run?(expect?1:-1)*artLog(run):0;
            unsigned rows[]={0,node,256u+p[-1],512u+longest*8+shift};
            int64_t sum=2048*x[0];
            for (int r=0;r<4;r++)
                for (int i=0;i<=ART_MODELS;i++)
                    sum+=m->weights[rows[r]][i]*x[i];
            int prob=artProb((int)(sum>>12));
            uint32_t split=low+(uint64_t)(high-low)*(4097-prob)/4098;
            int bit=code>split;
            if (bit) low=split+1; else high=split;
            while ((low^high)<(1u<<24)) {
                if (in==end) return 0;
                code=(code<<8) | *in++;
                low<<=8;
                high=(high<<8) | 255;
            }
            for (int i=0;i<=ART_MODELS;i++) {
                int delta=((bit*4096-prob)*x[i]+65536)>>17;
                for (int r=0;r<4;r++) {
                    int16_t *w=&m->weights[rows[r]][i];
                    int v=*w+delta;
                    *w=(int16_t)(v<-32768?-32768:v>32767?32767:v);
                }
            }
            for (int i=0;i<ART_MODELS;i++) {
                unsigned char *n=slots[i]->n;
                ++n[bit];
                if (n[!bit]>2) n[!bit]=2+((n[!bit]-2)>>3);
                if (n[0]+n[1]>24) {
                    n[0]=(n[0]+1)/2;
                    n[1]=(n[1]+1)/2;
                }
            }
            if (expect!=bit) run=0;
            node=node*2+bit;
        }
        raw[pos]=(unsigned char)node;
        if (run) { ++best; ++run; }
    }
    return in==end && code==low;
}

#else
#include <stddef.h>
// The x64 decoder indexes these fields directly. The reference decoder uses C.
_Static_assert(ART_MODELS==48 && ART_ORDER==7 && ART_SPARSE==11 && ART_BINS==15 &&
        ART_BITS==21 && sizeof(ArtCount)==3 &&
        offsetof(ArtModel, weights)==0x600000 && offsetof(ArtModel,last)==0x60d970 &&
        offsetof(ArtModel,bytes)+16==0x64d980, "wrong artwork model for decode.S");
int decodeArt(ArtModel *, const unsigned char *, const unsigned char *, unsigned char *);
static int artStream(ArtModel *m) {
    return decodeArt(m,packedArt,packedArt+sizeof packedArt,m->bytes+16+ART_SIZE);
}

#endif

static int unpackArtwork(void) {
#ifdef _WIN32
    ArtModel *m=VirtualAlloc(NULL,sizeof *m,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
#else
    ArtModel *m=calloc(1,sizeof *m);
#endif
    if (!m) return 0;
    int ok=artStream(m);
    const unsigned char *src=m->bytes+16;
    for (const ArtBlock *a=artBlocks;a<artBlocks+sizeof artBlocks/sizeof *a;a++) {
        for (unsigned col=0;col<a->stride;col++)
            for (unsigned pos=col;pos<a->length;pos+=a->stride)
                a->data[pos]=*src++;
        if (a->stride>1)
            for (unsigned i=a->stride;i<a->length;i++)
                a->data[i]+=a->data[i-a->stride];
    }
#ifdef _WIN32
    VirtualFree(m,0,MEM_RELEASE);
#else
    free(m);
#endif
    return ok;
}
