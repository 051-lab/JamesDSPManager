#include "probe_support.h"
#include <string.h>
int32_t i32_from_p24_big_endian(const uint8_t *packed24);
int32_t i32_from_p24_little_endian(const uint8_t *packed24);

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--intentional-failure") == 0)
        PROBE_REQUIRE(0);
    const uint8_t bigNegative[3]={0xc0,0,0}, littleNegative[3]={0,0,0xc0};
    PROBE_REQUIRE(i32_from_p24_big_endian(bigNegative)==-1073741824);
    PROBE_REQUIRE(i32_from_p24_little_endian(littleNegative)==-1073741824);
    JamesDSPGlobalMemoryAllocation();
    JamesDSPLib *d = calloc(1, sizeof(*d));
    PROBE_REQUIRE(d);
    JamesDSPInit(d, 64, 48000);
    PROBE_REQUIRE(d->isMutexSuccess && d->tmpBuffer[0]);
    JLimiterSetEnabled(d, 0);
    /* Exact binary fractions: +1/4, -1/2, zero, +1/2, -1/4, +1/8. */
    uint8_t left[] = {0,0,0x20, 0,0,0xc0, 0,0,0};
    uint8_t right[] = {0,0,0x40, 0,0,0xe0, 0,0,0x10};
    uint8_t outLeft[11], outRight[11], interleaved[18], out[20];
    memset(outLeft, 0xa5, sizeof(outLeft));
    memset(outRight, 0xa5, sizeof(outRight));
    d->processInt24PackedDeinterleaved(d,left,right,outLeft+1,outRight+1,3);
    PROBE_REQUIRE(outLeft[0]==0xa5 && outLeft[10]==0xa5);
    PROBE_REQUIRE(outRight[0]==0xa5 && outRight[10]==0xa5);
    PROBE_REQUIRE(memcmp(outLeft+1,left,9)==0 && memcmp(outRight+1,right,9)==0);
    for (size_t i=0;i<3;i++) {
        memcpy(interleaved+i*6,left+i*3,3);
        memcpy(interleaved+i*6+3,right+i*3,3);
    }
    memset(out,0xa5,sizeof(out));
    d->processInt24PackedMultiplexd(d,interleaved,out+1,3);
    PROBE_REQUIRE(out[0]==0xa5 && out[19]==0xa5);
    PROBE_REQUIRE(memcmp(out+1,interleaved,18)==0);
    /* In-place conversion must preserve both channel order and sample sign. */
    d->processInt24PackedMultiplexd(d,interleaved,interleaved,3);
    PROBE_REQUIRE(memcmp(out+1,interleaved,18)==0);
    JamesDSPFree(d);
    free(d);
    JamesDSPGlobalMemoryDeallocation();
    return 0;
}
