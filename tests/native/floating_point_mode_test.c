#include "probe_support.h"
#include <math.h>
/* Volatile forces runtime reads; fast-math must not turn these into true. */
int main(void) {
    volatile float invalid[]={NAN,INFINITY,-INFINITY};
    volatile float valid[]={0.0f,0.5f,-0.5f};
    for (int i=0;i<3;i++) {
        PROBE_REQUIRE(!isfinite(invalid[i]));
        PROBE_REQUIRE(isfinite(valid[i]));
    }
    return 0;
}
