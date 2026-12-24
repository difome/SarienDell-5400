#pragma once
#include "hwp.h"
typedef struct {
    unsigned int warm, votes, previous, limit;
} Adaptive;

/* Only for the verified 0x03/0x0c/0x30/0xc0 sibling layout. */
static unsigned adaptive_limit(Adaptive *a, const unsigned busy[8],
                               unsigned temp, unsigned reasons, unsigned ceiling){
    unsigned active=0, threads=0, total=0, peak=0;
    for(unsigned i=0;i<8;i+=2){
        unsigned pair=busy[i]+busy[i+1];
        if(pair>=35)active++;
        if(busy[i]>=35)threads++;
        if(busy[i+1]>=35)threads++;
        if(pair>peak)peak=pair;
        total+=pair;
    }
    unsigned multi=ceiling==22 && active>=3 && peak>=60;
    if(temp>=(multi?78u:75u) || (reasons&0xfc3))a->warm=8;
    if(a->warm && temp<=69)a->warm--;
    if(ceiling<22 || a->warm || !active || active>2 || threads>2 ||
       total>255 || peak<60 || temp>=74){
        /* The caller supplies level 22 only on unrestricted AC. Keep
           the existing fallback on warm silicon and any power limit. */
        unsigned sustained=ceiling;
        if(multi && !a->warm && temp<78){
            /* Step down before the 78 C fallback. Re-enter at 70 C
               to avoid alternating between 25 and 30 near 74 C. */
            sustained=(temp<=70 || (temp<74 && a->limit==30)) ? 30 : 25;
        }
        a->limit=sustained;
        a->previous=a->votes=0;
        return sustained;
    }
    if(a->previous!=active){if(active==2)a->limit=22;a->previous=active; a->votes=0;}
    if(a->votes<2)a->votes++;
    unsigned top=active==1?39:38;
    if(a->votes<2)top=26;
    if(temp>=71 && top>27)top=27;
    else if(temp>=68 && top>30)top=30;
    else if(temp>=65 && top>34)top=34;
    if(a->limit<22)a->limit=22;
    /* Allow an initial hardware-selected burst only with cold silicon.
       Two physical cores or both SMT siblings have less thermal margin. */
    if(a->votes>=2 && threads==1 && active==1 && temp<=64 && a->limit<=26 && total<=155)
        top=39;
    else if(a->votes>=2 && active==2 && temp<=60 && a->limit<=26 && total<=220)
        top=38;
    else if(top>a->limit+3)top=a->limit+3;
    a->limit=top;
    return top;
}
/* A busy physical core needs the fast path even when total load is low.
 * Keep the original 100 ms upper bound on AC. Power callbacks wake early. */
static unsigned sample_ms(const unsigned busy[8],U64 source,U64 limit,
                          U64 temp,U64 flags,int fresh){
    if(source!=0)return 200;
    if(!fresh || limit>22 || temp>=68 || (flags&0xfc3))return 25;
    unsigned sum=0,peak=0;
    for(unsigned i=0;i<8;i+=2){
        unsigned pair=busy[i]+busy[i+1];
        if(pair>peak)peak=pair;
        sum+=pair;
    }
    if(peak>=35 || sum>=100)return 25;
    if(peak>=25 || sum>=70)return 50;
    return 100;
}

static int adaptive_request(U64 caps,U64 old,unsigned level,U64 *out){
    if(level<=22)return hwp_request(caps,old,level,out);
    if(level>39 || level>(caps&255) || !hwp_request(caps,old,22,out))return 0;
    *out=(*out&0xff)|((U64)level<<8)|(48ULL<<24);
    return 1;
}
