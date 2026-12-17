#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include "shrincs_bip.h"

enum { NONE, STOCK, PR59, RAM16, STORED16, CUT16, HALF, NEAR };
enum { SPACE=4352, SIG=SHR_SIG_SF_SIZE_MAX };
_Static_assert(SHR_N==16 && SHR_FXMSS_HEIGHT==255 && SIG==4619,"parameters");
typedef struct {
    uint8_t bytes[SPACE]; /* root tag, right leaves, bottom left, optional spine nodes */
    uint32_t d, cover, mode;
} Public;
typedef struct { uint64_t cpu,wall,sha,parents,leaves; } Measure;
static uint64_t leaf_calls,parent_calls;
#ifdef METER
extern uint64_t sha2_256_compress_count;
#define BLOCKS sha2_256_compress_count
#else
#define BLOCKS UINT64_C(0)
#endif
static uint64_t ns(clockid_t clock){
    struct timespec t;
    if (clock_gettime(clock,&t)) abort();
    return (uint64_t)t.tv_sec*1000000000u + t.tv_nsec;
}
static void start(Measure *m){
    m->leaves=leaf_calls; m->parents=parent_calls; m->sha=BLOCKS;
    m->wall=ns(CLOCK_MONOTONIC); m->cpu=ns(CLOCK_PROCESS_CPUTIME_ID);
}
static void stop(Measure *m){
    m->cpu=ns(CLOCK_PROCESS_CPUTIME_ID)-m->cpu; m->wall=ns(CLOCK_MONOTONIC)-m->wall;
    m->leaves=leaf_calls-m->leaves; m->parents=parent_calls-m->parents; m->sha=BLOCKS-m->sha;
}
static unsigned limit(unsigned d,unsigned mode){
    switch(mode){
        case CUT16: return d<16?d:16;
        case HALF: return (d+1)/2;
        case NEAR: return d>16?d-15:d;
        default: return d;
    }
}
static unsigned size_for(unsigned d,unsigned mode){
    return mode==NONE?0:16*(limit(d,mode)+2+(mode==STORED16?(d-1)/16:0));
}
static const Public *active;
/* C rendering of #59's uxmss_auth_path using the identical Jade compressor.
   The experimental extension changes only the starting depth of the sibling. */
static bool test_path(const shr_sha_ctx* base,unsigned d,unsigned k,uint64_t i,
                       const uint8_t *leaves,uint8_t *out){
    if (!active || d!=active->d || k<1 || k>active->cover || leaves!=active->bytes+16) return false;
    unsigned L=d;
    if(active->mode!=PR59){
        L=((k+15)/16)*16;
        if(L>active->cover) L=active->cover;
    }
    const uint8_t *left=(L==active->cover)?leaves+16*L:leaves+16*(active->cover+L/16);
    if(k==d) memcpy(out,leaves+16*(i?d:d-1),16);
    else {
        uint8_t pair[32];
        memcpy(out,left,16);
        for(unsigned j=L;j>k;j--){
            memcpy(pair,out,16);
            memcpy(pair+16,leaves+16*(j-1),16);
            shr_fxmss_parent(base,j-1,0,pair,out);
        }
    }
    for(unsigned j=1;j<k;j++) memcpy(out+16*j,leaves+16*(k-j-1),16);
    return true;
}
#include "fx.inc"

/* Link-time seam for the sole call from unchanged shr_sign. */
bool __wrap_shr_fxmss_sign(const uint8_t* digest,const uint8_t* sk,const shr_sha_ctx* base,uint64_t i,
        uint32_t h,const uint8_t* st,uint8_t* cache,uint8_t* out,shrincs_progress_cb cb,
        void *ud,uint16_t from,uint16_t to){
    if(!active || active->mode==NONE || active->mode==STOCK)
        return shr_fxmss_sign(digest,sk,base,i,h,st,cache,out,cb,ud,from,to);
    return alt_sign(digest,sk,base,i,h,st,cache,out,cb,ud,from,to);
}
/* Use the actual Jade root tag. Additionally validate all represented public
   nodes up to that root at load, on both arms, before using a cache. */
static bool walk(Public *p,const uint8_t *pk,unsigned cut,bool compare){
    uint8_t pair[32],node[16];
    uint8_t *a=p->bytes+16;
    unsigned L=p->cover;
    shr_sha_ctx base;
    shr_hash_seed(&base,pk);
    memcpy(node,a+16*L,16);
    for(unsigned j=L;j>0;j--){
        if(j<L && j%16==0 && p->mode>=RAM16){
            uint8_t *extra=a+16*(L+j/16);
            if(compare && memcmp(extra,node,16))return false;
            memcpy(extra,node,16);
        }
        if(j==cut)memcpy(a+16*cut,node,16);
        memcpy(pair,node,16);
        memcpy(pair+16,a+16*(j-1),16);
        shr_fxmss_parent(&base,j-1,0,pair,node);
    }
    shr_hash_free(&base);
    return !memcmp(node,pk+32,16);
}
int keygen(const uint8_t *seed,unsigned d,uint8_t *sk,uint8_t *pk,uint8_t *raw,uint8_t *sl,Measure *m){
    if(!d || d>255 || shr_multicore_available())return 0;
    shr_set_multicore(false);
    uint8_t st[2]={0,d};
    start(m);
    bool ok=shr_keygen(seed,st,sk,pk,raw+16,sl+16,NULL,NULL);
    stop(m);
    if(!ok)return 0;
    memcpy(raw,pk+32,16);
    memcpy(sl,pk+16,16);
    return 1;
}
int pack(unsigned d,unsigned mode,const uint8_t *raw,const uint8_t *pk,Public *p,Measure *m){
    if(!d || d>255 || mode>NEAR || memcmp(raw,pk+32,16))return -1;
    *p=(Public){.d=d,.mode=mode,.cover=d};
    start(m);
    if(mode!=NONE)memcpy(p->bytes,raw,16*(d+2));
    unsigned cut=limit(d,mode);
    bool ok=(mode<STORED16 || walk(p,pk,cut,false));
    stop(m);
    if(!ok)return -1;
    return (int)size_for(d,mode);
}
static bool match(const uint8_t *sk,const uint8_t *pk,unsigned d){
    return d && d<=255 && sk[64]==0 && sk[65]==d && !memcmp(sk+32,pk,32)&& !memcmp(sk+66,pk+32,16);
}
int load_record(const char *path,unsigned d,unsigned mode,const uint8_t *pk,Public *p,Measure *m){
    if(!d || d>255 || mode>NEAR)return 0;
    start(m);
    *p=(Public){.d=d,.mode=mode,.cover=limit(d,mode)};
    if(mode!=NONE){
        size_t size=size_for(d,mode);
        int fd=open(path,O_RDONLY|O_CLOEXEC);
        if(fd<0)return 0;
        struct stat st;
        bool ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_size==(off_t)size &&
            read(fd,p->bytes,size)==(ssize_t)size;
        if(close(fd) || !ok || memcmp(p->bytes,pk+32,16))return 0;
        if(!walk(p,pk,0,mode==STORED16))return 0;
    }
    stop(m);
    return 1;
}
/* On a miss, rebuild the omitted suffix once, retaining it only in RAM. */
static bool refill(Public *p,const uint8_t *sk,const uint8_t *pk){
    const unsigned first=p->cover,d=p->d;
    uint8_t *a=p->bytes+16;
    uint8_t node[16],pair[32],expected[16];
    memcpy(expected,a+16*first,16);
    shr_sha_ctx base;
    shr_hash_seed(&base,pk);
    shr_fxmss_leaf(sk,&base,sk+64,d,0,a+16*d);
    memcpy(node,a+16*d,16);
    for(unsigned j=d;j>first;j--){
        shr_fxmss_leaf(sk,&base,sk+64,j,1,a+16*(j-1));
        memcpy(pair,node,16);
        memcpy(pair+16,a+16*(j-1),16);
        shr_fxmss_parent(&base,j-1,0,pair,node);
    }
    shr_hash_free(&base);
    if(memcmp(expected,node,16))return false;
    p->cover=d;
    return walk(p,pk,0,false);
}
int verify_msg(const uint8_t* msg,size_t ml,const uint8_t* ctx,size_t cl,
           const uint8_t *pk,const uint8_t *sig,size_t len,Measure *m){
    start(m);
    bool ok=shr_verify(msg,ml,sig,len,ctx,cl,pk);
    stop(m);
    return ok;
}
/* State is external. Only a synthetic, independently assigned counter is
   accepted. Advance before a cryptographic attempt. Never infer it from cache. */
int checked(Public *p,const uint8_t *sk,const uint8_t *pk,const uint8_t *msg,size_t ml,
            const uint8_t *ctx,size_t cl,uint64_t *next,uint64_t i,uint8_t *out,Measure *m){
    uint64_t idx; uint8_t height;
    if(!next || i!=*next || i>p->d || !match(sk,pk,p->d) || cl>255 ||
       !shr_sf_leaf_select(sk+64,&i,&idx,&height) || idx!=(i<p->d) ||
       height!=255-(i==p->d?i:i+1))return 0;
    (*next)++;
    memset(m,0,3*sizeof(*m));
    if(i>=p->cover && p->cover<p->d){
        start(m);
        if(!refill(p,sk,pk)){p->d=0;return 0;}
        stop(m);
    }
    size_t expected=shr_sig_size(sk,&i);
    if(expected>SIG)return 0;
    active=p;
    start(m+1);
    size_t len=shr_sign(msg,ml,ctx,cl,sk,&i,NULL,out,p->mode?p->bytes+16:NULL,NULL,NULL,NULL);
    stop(m+1);
    active=NULL;
    if(len!=expected || !verify_msg(msg,ml,ctx,cl,pk,out,len,m+2)){
        memset(out,0,expected);p->d=0;return 0;
    }
    return (int)len;
}
unsigned public_bytes(void){return sizeof(Public);}
unsigned pad_size(void){return SHR_WOTS_C_GRIND_PAD;}
#ifdef COLD
/* One fresh process per trial. The synthetic key and reserved index are
   pre-supplied through a pipe. No wallet, persistent counter or real key I/O. */
int main(int argc,char **argv){
    if(argc!=4)return 2;
    unsigned d=atoi(argv[1]),mode=atoi(argv[2]);
    uint8_t sk[82],pk[48],msg[32],sig[SIG];
    uint64_t i;
    if(fread(sk,1,82,stdin)!=82 || fread(pk,1,48,stdin)!=48 || fread(msg,1,32,stdin)!=32 ||
       fread(&i,8,1,stdin)!=1 || !match(sk,pk,d) || i>d)return 3;
    uint64_t next=i;
    Public p;
    Measure m[5]={0};
    start(m+4);
    if(!load_record(argv[3],d,mode,pk,&p,m))return 4;
    int len=checked(&p,sk,pk,msg,32,NULL,0,&next,i,sig,m+1);
    stop(m+4);
    if(!len || next!=i+1)return 5;
    struct rusage u;
    if(getrusage(RUSAGE_SELF,&u))return 6;
    uint64_t rss=(uint64_t)u.ru_maxrss;
    fwrite(m,sizeof(m),1,stdout);
    fwrite(&rss,8,1,stdout);
    fwrite(sig,1,len,stdout);
    return 0;
}
#endif
