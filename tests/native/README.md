# Portable core baseline

Optional POSIX CMake build of the production C source set beneath
`Main/libjamesdsp/jni/jamesdsp/jdsp`, matching ViPER's native harness enumeration
and excluding JNI. No Android application build or source relocation is needed.

Configure with `cmake -S tests/native -B <external-output> -DCMAKE_BUILD_TYPE=Debug`,
build with `cmake --build <external-output> --parallel 4`, and run
`ctest --test-dir <external-output> --output-on-failure --no-tests=error`.
Repeat in a separate Release directory. Sanitizers default on for GCC/Clang;
address/undefined failures are fatal. The legacy GCC diagnostic allowances do
not relax sanitizers. Windows requires a separately validated platform shim.

The minimal fixture owns only its VM, mutex and caller-prepared stereo buffers;
it is not a full engine or a claim of callback allocation/capacity safety.
Variable observation enumerates the VM without registering missing variables.
The intentional failed-check test proves checks remain active under NDEBUG;
CTest expects only this deliberate nonzero exit, never sanitizer recovery.

Initial source: a577e4df2a30828da8c38bb8ada54bdbd894d09c (JamesDSPManager).
Build output records the compiler and CMake flags; package reports record source
revision and scope. No consumer adopts this candidate automatically.

Embedded stereo filterbank storage has aligned headers and channel stride. This
changes the internal JamesDSPLib layout: consumers must rebuild against matching
headers when they eventually adopt it. EEL numeric filterbank functions that cast
user RAM to WarpedPFB remain a separate gate; arbitrary RAM offsets and the
secondary-channel convention are not certified or changed here.

`four_stage_probe --source PATH --capacity 77 --rate 48000 --frames 1,2,7,32,77`
executes supplied EEL source via production load/enable/process calls. Preparation
allocates fixture buffers after enable. Its schema-1 JSON contains every stereo
output frame, per-block script counters, slider-derived rate_gain, effective rate,
load/enable outcome, operation sequence and native status. Diagnostics use stderr.
The ecosystem evaluator supplies the checked-in source and verifies all values.
Input validation bounds source bytes, frame count and total frames; a native
failure or malformed/incomplete observation cannot certify the scenario.

All native targets apply trailing `-fno-fast-math -fno-finite-math-only` on
GCC/Clang, overriding inherited `-Ofast`/fast-math assumptions. The
`floating_point_mode` runtime regression checks NaN and both infinities using
volatile reads, so NDEBUG and finite-only optimization cannot fabricate a pass.
Verify a hostile inherited configuration with a separate Release directory and
`-DCMAKE_C_FLAGS="-Ofast -ffast-math -ffinite-math-only"`; its full suite must pass.
