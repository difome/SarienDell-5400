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
    if(temp>=75 || (reasons&0xfc3))a->warm=8;
    if(a->warm && temp<=69)a->warm--;
    if(ceiling<22 || a->warm || !active || active>2 || threads>2 ||
       total>255 || peak<60 || temp>=74){
        a->limit=ceiling;
        a->previous=a->votes=0;
        return ceiling;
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
static int adaptive_request(U64 caps,U64 old,unsigned level,U64 *out){
    if(level<=22)return hwp_request(caps,old,level,out);
    if(level>39 || level>(caps&255) || !hwp_request(caps,old,22,out))return 0;
    *out=(*out&0xff)|((U64)level<<8)|(48ULL<<24);
    return 1;
}
