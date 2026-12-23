#include <assert.h>
#include <stdio.h>
#include "map.h"

int main(void)
{
    for (unsigned u=0;u<65536;u++) {
        unsigned char b[]={2,(unsigned char)u,(unsigned char)(u>>8),0x5a};
        Remap(b,3);
        unsigned expected=u==0x6f?0x70:(u==0x230?0x6f:u);
        assert(b[0]==2 && b[3]==0x5a && (b[1]+256u*b[2])==expected);
    }
    for (unsigned id=0;id<256;id++) for (unsigned n=0;n<=4;n++) {
        unsigned char b[]={(unsigned char)id,0x30,2,0};
        if (n==3 && id==2) continue;
        Remap(b,n);
        assert(b[0]==id && b[1]==0x30 && b[2]==2 && b[3]==0);
    }
    Remap(NULL,3);
    puts("PASS consumer usages, releases, unrelated IDs and lengths");
    return 0;
}
