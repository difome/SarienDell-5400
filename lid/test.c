#include <windows.h>
#include <poclass.h>
#include <assert.h>
#include <stdio.h>
#include "state.h"
int main(void){
    LidState s={0};
    observe(&s,2);assert(!s.pending);
    observe(&s,1);assert(s.pending==(4|0x10000|0x40000));s.pending=0;
    observe(&s,0);assert(!s.pending);
    observe(&s,1);assert(!s.pending);
    observe(&s,0);observe(&s,0);assert(s.pending==(4|0x20000|0x80000));s.pending=0;
    for(int i=0;i<500;i++)observe(&s,0);
    assert(!s.pending);
    observe(&s,1);assert(s.pending==(4|0x10000|0x80000));s.pending=0;
    observe(&s,0);observe(&s,0);s.pending=0;
    observe(&s,2);observe(&s,2);assert(!s.opened);
    observe(&s,2);assert(s.opened && s.pending);
    puts("PASS initial, debounce, sustained close, open, sensor failure");
}
