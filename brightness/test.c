#include <assert.h>
#include <stdio.h>
#include "levels.h"

int main(void)
{
    unsigned char buffer[260],count;
    for(unsigned cap=0;cap<=256;cap++){
        for(unsigned i=0;i<sizeof(buffer);i++) buffer[i]=0xed;
        count=0;
        int ok=CopyLevels(cap,&count,buffer+1);
        assert(ok==(cap>=7));
        assert(count==(ok?7:0));
        assert(buffer[0]==0xed);
        for(unsigned i=count+1;i<sizeof(buffer);i++) assert(buffer[i]==0xed);
        if(ok){
            assert(buffer[1]==100 && buffer[2]==80);
            for(unsigned i=0;i<5;i++) assert(buffer[3+i]==20*(i+1));
        }
    }
    assert(!CopyLevels(256,NULL,buffer));
    assert(!CopyLevels(256,&count,NULL));
    for (int i=0;i<=100;i++) assert(Nearest((unsigned char)i)==(i<30?20:i<50?40:i<70?60:i<90?80:100));
    puts("PASS AC/DC defaults, levels, bounds and null arguments");
    return 0;
}
