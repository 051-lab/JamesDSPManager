#include "probe_support.h"
#include <string.h>
static int32_t count_var(const char *name, float *value, void *opaque) {
    (void)name; (void)value; ++*(int *)opaque; return 1;
}
int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--intentional-failure")) PROBE_REQUIRE(0);
    for (int i=0; i<2; ++i) {
        JamesDSPLib dsp;
        PROBE_REQUIRE(probe_fixture_init(&dsp, 48000));
        int before=0, after=0; float value;
        NSEEL_VM_enumallvars(dsp.eel.vm, count_var, &before);
        PROBE_REQUIRE(!probe_observe_variable(&dsp, "absent_observation", &value));
        NSEEL_VM_enumallvars(dsp.eel.vm, count_var, &after);
        PROBE_REQUIRE(before == after);
        PROBE_REQUIRE(probe_observe_variable(&dsp, "srate", &value) && value == 48000);
        PROBE_REQUIRE(probe_fixture_prepare(&dsp, 77));
        probe_fixture_destroy(&dsp);
    }
    return 0;
}
