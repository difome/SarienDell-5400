#include <assert.h>
#include <stdio.h>
#include "adaptive.h"
static void adaptive_tests(void){
    Adaptive ui={0};
    unsigned click[8]={40};
    assert(adaptive_limit(&ui,click,62,0,22)==30);
    assert(adaptive_limit(&ui,click,68,0,22)==22);
    assert(adaptive_limit(&ui,click,60,0,16)==16);
    assert(adaptive_limit(&ui,click,60,1024,22)==22);
    assert(adaptive_limit(&ui,click,60,0,22)==22);
    Adaptive a={0};
    unsigned busy[8]={99};
    for(int j=0;j<10;j++)adaptive_limit(&a,busy,57,0,22);
    assert(a.limit==39);
    busy[1]=98;
    assert(adaptive_limit(&a,busy,58,0,22)==39);
    busy[1]=0;busy[2]=99;
    for(int j=0;j<10;j++)adaptive_limit(&a,busy,58,0,22);
    assert(a.limit==38);
    busy[4]=99;
    assert(adaptive_limit(&a,busy,60,0,22)==30);
    Adaptive full={0};
    unsigned all[8]={99,99,99,99,99,99,99,99};
    assert(adaptive_limit(&full,all,73,0,22)==26);
    assert(adaptive_limit(&full,all,74,0,22)==26);
    assert(adaptive_limit(&full,all,60,0,16)==16);
    assert(adaptive_limit(&full,all,60,1024,22)==22);
    assert(adaptive_limit(&full,all,70,0,22)==22);
    for(int i=0;i<8;i++)adaptive_limit(&full,all,60,0,22);
    assert(full.limit==30);
    assert(adaptive_limit(&full,all,73,0,22)==26);
    assert(adaptive_limit(&full,all,74,0,22)==26);
    assert(adaptive_limit(&full,all,72,0,22)==28);
    assert(adaptive_limit(&full,all,70,0,22)==30);
    assert(adaptive_limit(&full,all,75,0,22)==25);
    assert(adaptive_limit(&full,all,77,0,22)==23);
    assert(adaptive_limit(&full,all,78,0,22)==22);
    assert(adaptive_limit(&full,all,76,0,22)==22);
    for(int j=0;j<2;j++)assert(adaptive_limit(&full,all,72,0,22)==22);
    assert(adaptive_limit(&full,all,73,0,22)==24);
    for(int j=0;j<3;j++)assert(adaptive_limit(&full,all,74,0,22)==24);
    assert(adaptive_limit(&full,all,73,0,22)==26);
    assert(adaptive_limit(&full,all,78,0,22)==22);
    for(int j=0;j<8;j++)adaptive_limit(&full,all,76,0,22);
    assert(full.limit==25);
    assert(adaptive_limit(&full,all,78,0,22)==22);
    assert(adaptive_limit(&full,all,73,1024,22)==22);
    for(int j=0;j<20;j++)assert(adaptive_limit(&full,all,73,0,22)==22);
    assert(adaptive_limit(&full,all,73,0,16)==16);
    Adaptive single={0};
    unsigned one[8]={95};
    assert(adaptive_limit(&single,one,75,0,22)==22);
    for(int j=0;j<8;j++)adaptive_limit(&single,one,74,0,22);
    assert(single.limit==24);
    assert(adaptive_limit(&single,one,74,0,16)==16);
    assert(adaptive_limit(&full,all,80,3,22)==22);
    full.warm=16;
    for(int j=0;j<20;j++)assert(adaptive_limit(&full,all,72,0,22)==22);
    assert(full.warm==16);
    for(int j=0;j<43;j++)assert(adaptive_limit(&full,all,74,0,22)==22);
    assert(adaptive_limit(&full,all,74,0,22)==24);
    assert(adaptive_limit(&full,all,74,0,16)==16);
    assert(adaptive_limit(&full,all,75,0,22)==22);
    assert(adaptive_limit(&full,all,77,0,22)==22);
    for(int j=0;j<63;j++)assert(adaptive_limit(&full,all,73,0,22)==22);
    assert(adaptive_limit(&full,all,73,1024,22)==22);
    assert(adaptive_limit(&full,all,73,0,22)==22);
    busy[4]=0;
    assert(adaptive_limit(&a,busy,62,0,16)==16);
    assert(adaptive_limit(&a,busy,77,0,22)==22);
    assert(adaptive_limit(&a,busy,62,1024,22)==22);
    U64 request;
    assert(adaptive_request(0x01091027,0x60001601,30,&request) && request==0x30001e01);
    assert(adaptive_request(0x01091027,0x60001601,39,&request) && request==0x30002701);
    assert(!adaptive_request(0x01091027,0x60001601,40,&request));
    puts("PASS HWP 1/2/3 cores, SMT, DC, temperature, PL1, request bounds");
}
static void hardware_tests(void){
    U64 out=0, s[]={0,100,2,0,0};
    assert(policy_ac(s) && policy_limit(s)==22);
    s[3]=1200;assert(policy_limit(s)==12);
    s[3]=0;s[1]=50;assert(policy_limit(s)==8);
    s[1]=100;s[2]=0;assert(policy_limit(s)==16);
    s[2]=2;s[4]=1;assert(policy_limit(s)==16);
    s[4]=0;
    s[0]=1;
    assert(!policy_ac(s) && policy_limit(s)==16);
    assert(hwp_request(0x04081027,0x80002704,22,&out) && out==0x60001604);
    assert(hwp_request(0x04081027,0x80002704,16,&out) && out==0x80001004);
    assert(hwp_request(0x04081012,0,22,&out) && out==0x60001204);
    assert(!hwp_request(0,0,22,&out));
    assert(!hwp_request(0x04081027,1ULL<<42,22,&out));
    assert(!hwp_request(0x04081027,0,27,&out));
    assert(!hwp_request(0x04081027,0,1,&out));
    puts("PASS HWP range, autonomous request, EPP and AC checks");
}
static void cadence_tests(void){
    unsigned b[8]={0};
    assert(sample_ms(b,0,22,50,0,1)==100);
    for(int j=0;j<8;j++)b[j]=7;
    assert(sample_ms(b,0,22,55,0,1)==50);
    b[0]=19;
    assert(sample_ms(b,0,22,55,0,1)==25);
    b[0]=28;
    assert(sample_ms(b,0,22,55,0,1)==25);
    for(int i=0;i<8;i++)b[i]=0;
    for(int i=0;i<8;i++){
        b[i]=35;
        assert(sample_ms(b,0,22,55,0,1)==25);
        b[i]=0;
    }
    assert(sample_ms(b,0,39,50,0,1)==25);
    assert(sample_ms(b,0,22,68,0,1)==25);
    assert(sample_ms(b,0,22,50,1024,1)==25);
    assert(sample_ms(b,0,22,50,0,0)==25);
    assert(sample_ms(b,1,16,55,0,1)==200);
    puts("PASS AC idle, split load, single busy core, thermal, stale and battery intervals");
}
int main(void){
    cadence_tests();
    adaptive_tests();
    hardware_tests();
    assert(valid_temp(0x88260008));
    assert(!valid_temp(0x88140008));
    assert(!valid_temp(0x08260008));
    assert(!valid_temp(0x88260009));
    return 0;
}
