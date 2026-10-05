#include "probe_support.h"
#include <string.h>
int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--intentional-failure")) PROBE_REQUIRE(0);
    for (int i=0; i<2; ++i) {
        JamesDSPLib dsp;
        PROBE_REQUIRE(probe_fixture_init(&dsp, 48000));
        size_t before=0, after=0; float value;
        before=probe_slot_info(&dsp).variableCount;
        PROBE_REQUIRE(LiveProgBankSlotCount(dsp.liveprogBank)==1);
        PROBE_REQUIRE(!probe_observe_variable(&dsp, "absent_observation", &value));
        after=probe_slot_info(&dsp).variableCount;
        PROBE_REQUIRE(before == after);
        PROBE_REQUIRE(probe_observe_variable(&dsp, "srate", &value) && value == 48000);
        PROBE_REQUIRE(probe_fixture_prepare(&dsp, 77));
        probe_fixture_destroy(&dsp);
    }
    return 0;
}
