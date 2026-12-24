#pragma once
#include "hwp.h"
typedef struct {
    unsigned int warm, votes, previous, limit, mild, clear;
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
    /* Keep the long hardware cooldown separate. For software-only
       events count cooler samples without discarding progress on noise. */
    if(temp>=80 || (reasons&0xfc3)){
        if(a->warm<8)a->warm=8;
        a->mild=0;
    }else if(temp>=(multi?78u:75u)){
        if(!a->warm)a->mild=1;
        if(a->warm<8)a->warm=8;
    }else if(a->warm){
        if(temp<=69 || (a->mild && temp<=(multi?76u:74u)))a->warm--;
    }
    /* A hard event still blocks full boost until the normal cooldown.
       Permit only level 24 after 64 consecutive cool, flag-free samples. */
    if(a->warm && !a->mild && temp<=76 && !reasons){
        if(a->clear<64)a->clear++;
    }else a->clear=0;
    /* A short UI burst can migrate between siblings before the next tick.
       Only lower the entry threshold for cool, light AC workloads. */
    unsigned burst=ceiling==22 && active && active<=2 && threads<=2 &&
                   total<=220 && peak>=40 && temp<68;
    if(ceiling<22 || a->warm || !active || active>2 || threads>2 ||
       total>255 || (peak<60 && !burst) || temp>=74){
        /* The caller supplies level 22 only on unrestricted AC. Keep
           the existing fallback on warm silicon and any power limit. */
        unsigned sustained=ceiling;
        if(multi && !a->warm && temp<78){
            /* Keep the existing multi-core maximum and ease off before
               the 78 C cooldown. Avoid a jump from 25 to 30 at 71 C. */
            if(temp<=70)sustained=30;
            else if(temp<=72)sustained=28;
            else if(temp<=74)sustained=26;
            else if(temp<=76)sustained=25;
            else sustained=23;
        }
        /* Recover one step at a time when cooling under sustained load.
           Keep an active core responsive even if threads migrate. */
        if(ceiling==22 && a->mild && a->warm && a->warm<=4 &&
           active && peak>=60 && temp<=74)sustained=24;
        if(ceiling==22 && a->clear==64 && active && peak>=60 && temp<=74)sustained=24;
        if(ceiling==22 && !a->warm && !multi && active && peak>=60 &&
           temp<75)sustained=temp<=72 ? 26 : 24;
        a->limit=sustained;
        a->previous=a->votes=0;
        return sustained;
    }
    if(a->previous!=active){if(active==2)a->limit=22;a->previous=active; a->votes=0;}
    if(a->votes<2)a->votes++;
    unsigned top=active==1?39:38;
    if(a->votes<2 && burst){
        a->limit=30;
        return 30;
    }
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
    if(peak>=20 || sum>=70)return 25;
    if(peak>=10 || sum>=40)return 50;
    return 100;
}

static int adaptive_request(U64 caps,U64 old,unsigned level,U64 *out){
    if(level<=22)return hwp_request(caps,old,level,out);
    if(level>39 || level>(caps&255) || !hwp_request(caps,old,22,out))return 0;
    *out=(*out&0xff)|((U64)level<<8)|(48ULL<<24);
    return 1;
}
