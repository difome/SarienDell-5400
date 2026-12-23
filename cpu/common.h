#pragma once
typedef unsigned long long U64;
#define EIST (1ULL<<16)
#define BASE_MISC 0x840089ULL
#define BASE_CTL 0x1000ULL
#define TURBO_CTL 0x2700ULL

static int valid_temp(U64 value) {
    /* Valid digital sensor, >20 degrees headroom, no active thermal event. */
    return (value & 0x80000000ULL) && ((value>>16)&127)>20 && !(value&0x15);
}
