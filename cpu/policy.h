#pragma once
#include "common.h"
enum Decision { RELEASE, BASE_ONLY, REQUEST_TURBO };
typedef struct { unsigned cool; int blocked; } Governor;
static enum Decision decide(Governor *g, int ac, int allowed, unsigned busy,
                            U64 core, U64 package, U64 limits) {
    if (ac!=1 || allowed!=1 || busy>100 || !valid_temp(core) ||
        !valid_temp(package) || (limits&3)) {
        g->blocked=1;
        g->cool=0;
        return RELEASE;
    }
    if(g->blocked){
        if(((core>>16)&127)<30 || ((package>>16)&127)<30)g->cool=0;
        else ++g->cool;
        if(g->cool<4)return BASE_ONLY;
        g->blocked=0;
        g->cool=0;
    }
    return busy>=50 ? REQUEST_TURBO : BASE_ONLY;
}
