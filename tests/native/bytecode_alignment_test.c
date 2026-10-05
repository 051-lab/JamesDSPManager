#include "probe_support.h"
#include <math.h>
#include <string.h>
#include "Effects/eel2/eel_bytecode_access.h"

#define ROUNDTRIP(name, type, input) do { \
    type expected = (input); \
    for (size_t offset=1; offset<=4; ++offset) { \
        unsigned char bytes[64]; memset(bytes, 0xa5, sizeof(bytes)); \
        eel_bc_write_##name(bytes+offset, expected); \
        PROBE_REQUIRE(eel_bc_read_##name(bytes+offset) == expected); \
        for (size_t j=0;j<sizeof(bytes);++j) \
            if (j<offset || j>=offset+sizeof(expected)) PROBE_REQUIRE(bytes[j]==0xa5); \
    } \
} while (0)
static float identity(float x) { return x; }
static float add(float x,float y) { return x+y; }
static float *p1(void *v,float *a) { (void)v; return a; }
static float *p2(void *v,float *a,float *b) { (void)v;(void)b;return a; }
static float *p3(void *v,float *a,float *b,float *c) { (void)v;(void)b;(void)c;return a; }
static float f1(void *v,float *a) { (void)v;return *a; }
static float f2(void *v,float *a,float *b) { (void)v;return *a+*b; }
static float f3(void *v,float *a,float *b,float *c) { (void)v;return *a+*b+*c; }
static void roundtrips(void) {
    float number=0.5f; char text[]="value";
    ROUNDTRIP(opcode,EEL_BC_TYPE,13);
    ROUNDTRIP(intptr,INT_PTR,(INT_PTR)&number);
    ROUNDTRIP(i32,int32_t,-123456);
    ROUNDTRIP(float,float,-0.75f);
    ROUNDTRIP(float_ptr,float *, &number);
    ROUNDTRIP(void_ptr,void *, &number);
    ROUNDTRIP(char_ptr,char *, text);
    ROUNDTRIP(fn1,eel_bc_fn1,identity);
    ROUNDTRIP(fn2,eel_bc_fn2,add);
    ROUNDTRIP(generic_p1,eel_bc_generic_p1,p1);
    ROUNDTRIP(generic_p2,eel_bc_generic_p2,p2);
    ROUNDTRIP(generic_p3,eel_bc_generic_p3,p3);
    ROUNDTRIP(generic_f1,eel_bc_generic_f1,f1);
    ROUNDTRIP(generic_f2,eel_bc_generic_f2,f2);
    ROUNDTRIP(generic_f3,eel_bc_generic_f3,f3);
}

static void execute(char *source) {
    JamesDSPLib dsp; char error[512]; float count;
    PROBE_REQUIRE(probe_fixture_init(&dsp, 48000));
    PROBE_REQUIRE(LiveProgStringParser(&dsp, source, error, sizeof(error)) == 1);
    LiveProgEnable(&dsp);
    PROBE_REQUIRE(probe_fixture_prepare(&dsp, 7));
    for (int i=0;i<7;i++) { dsp.tmpBuffer[0][i]=0.2f; dsp.tmpBuffer[1][i]=-0.4f; }
    LiveProgProcess(&dsp, 7);
    PROBE_REQUIRE(probe_observe_variable(&dsp, "ticks", &count) && count == 7);
    for (int i=0;i<7;i++) {
        PROBE_REQUIRE(fabsf(dsp.tmpBuffer[0][i]-0.1f)<1e-5f);
        PROBE_REQUIRE(fabsf(dsp.tmpBuffer[1][i]+0.2f)<1e-5f);
    }
    probe_fixture_destroy(&dsp);
}
int main(void) {
    char legacy[]="@init\ngain=0.5;ticks=0;\n@sample\nticks+=1;spl0*=gain;spl1*=gain;";
    char enhanced[]="@init\nfunction halve(x)(x*0.5); ticks=0;\n@slider\ngain=0.5;\n@block\nloops=0;loop(3,loops+=1); k=0;while(k<2)(k+=1);\n@sample\nticks+=1; spl0=spl0>0 ? halve(spl0) : 0; spl1=-sqrt(spl1*spl1)*gain;";
    roundtrips(); execute(legacy); execute(enhanced); return 0;
}
