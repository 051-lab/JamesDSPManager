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

The minimal fixture owns only its bank, mutex and caller-prepared stereo buffers;
it is not a full engine or a claim of callback allocation/capacity safety.
Variable observation copies bank values without registering missing variables.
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


## Parameter and effective-rate lifecycle candidate

`LiveProgSetParameter` returns `LIVEPROG_PARAMETER_APPLIED` (1),
`LIVEPROG_PARAMETER_RELOAD_REQUIRED` (2), or `LIVEPROG_PARAMETER_REJECTED` (0).
The existing boolean `LiveProgSetVariable` wrapper returns 1 only for APPLIED.
A loaded program without executable slider code requires an explicit reload;
its running value is not mutated by either setter. Existing variables are
resolved case-insensitively through enumeration, without registration. Finite
user values only: srate, samplesblock, spl0 and spl1 are reserved in all cases.
Accepted values are owned by their compiled program. Invalid replacement keeps
the old program and overrides; valid replacement starts with its own defaults.
This changes internal layout and legacy setter semantics; rebuild consumers and
check their UI/reload handling before adoption.

`LiveProgRefreshSampleRatePaused(dsp, effectiveRate, force)` requires the caller
to hold `jdsp_lock`. The controller calls it after selecting its native DSP rate.
A changed effective rate (or forced refresh) executes init, restores accepted
host overrides, then executes slider. Init-owned history resets by this policy.
The POSIX processing mutex supports recursive ownership because controller
refresh calls effect helpers that acquire it again; this remains mutex-based
processing. The existing Windows critical-section shim is left intact.
An unchanged non-forced rate is a no-op; refreshing a disabled loaded program
preserves the disabled state. The helper rejects non-positive/non-finite rates
before mutating LiveProg; this does not certify validation of every controller
format input. Device and effective rates remain distinct when ASRC is enabled.

`parameter_lifecycle` verifies setter/rejection/reload/allocation behavior and
50 cleanup cycles using a separate test-hook production-source library.
`rate_lifecycle` verifies ordering, literal rate-derived values, history resets,
invalid rates, replacements, disabled programs, and real controller ASRC/direct
transitions, including the spectral interpolator terminal-point regression
exposed by forced compressor preparation. Test hooks are absent from `jdsp_core_baseline` and ordinary probes.
The bundled diagnostic formatter uses its aligned-access option so invalid
compilation does not introduce recoverable alignment faults.

These lifecycle tests supplement the portable baseline. They do not execute the shared
parameter/rate corpus through its operation adapter, prove four-slot behavior,
or certify lock-free processing, publication/retirement, compiler-global
serialization, production capacity, sample nonfinite accounting, Windows/MSVC,
platform devices, or listening quality. Consumers remain unadopted.


## Owned program API

`Effects/liveprogBank.h` exposes copied observations and privately owned programs.
The maintained host configures one slot and uses its existing processing mutex.
Callers must serialize all access within a bank, allow at most one processing
call per bank, stop processing before destruction,
and complete script-created workers before releasing their VM lifetime.
The runtime now serializes actual EEL compile/free entry points across banks;
hosts need no separate lock merely for those calls. This narrower policy does
not protect arbitrary VM execution or interpreter builtins. The bank processes
only the explicitly requested slot; stereo
storage and capacity are caller preconditions. This synchronous ownership step
provides no publication, retirement or independent-engine concurrency guarantee.
`owned_instance` exercises replacement, arguments and constructor unwind under
ASan; `bank_header_syntax` compiles the public interface as ISO C11.

The same bank accepts 1–4 slots, with independent programs and overrides. Rate
refresh visits every configured slot, including unloaded gaps and disabled
programs; the maintained host still configures only one. `slot_bank_lifecycle`
checks sparse slots 0/3, explicit chain ordering, independent replacement,
forced/rejected rates, partial-constructor cleanup and 25 complete lifetimes.
These direct native tests do not certify the shared slot-operation corpus.


## Compiler-global policy

One shared guard now surrounds actual EEL compile/free entry points, including
script-triggered eval compilation. It is reentrant within one thread; ordinary
arithmetic execution does not acquire it. The guard never surrounds whole bank
loads/destruction, arbitrary user execution or worker joins. Scripts using eval
can still compile, allocate and wait during processing. Same-bank caller
exclusion, worker completion and stop-before-destroy remain mandatory; broader
interpreter globals and concurrent publication are not certified.
The legacy NSEEL_getstats pointer is unsafe to observe concurrently; the new
test reads it only with all compiler workers quiescent. compiler_serialization
measures real compile/free entries, deterministic contention, nesting, eval,
plain processing and four independent banks with simple gain scripts. These
checks do not certify arbitrary background-worker teardown or native Windows.

## Detached preparation

The private prepared-program container reuses the bank's parser/compiler and
owns a complete VM before exchange. Exchange requires bank exclusion and retains
the previous program in that same container for control-side cleanup. Legacy
BankLoad still uses unrestricted EEL; the opt-in static/no-worker profile rejects
builtin eval/evalFile and ThreadInit/Create/Join/MutexLock/MutexUnlock through
compiler function validation, before any init executes. This limited profile is
not a real-time sandbox or general builtin concurrency certificate.

## Leased runtime candidate

`Effects/liveprogRuntime.h` is an opt-in opaque facade; existing bank/host APIs
remain unchanged. One host serializes control calls and candidate ownership.
A reusable control-allocated lease covers an explicit whole-bank slot chain.
TryAcquire makes one lock-free atomic attempt; unsupported atomics fail creation.
Publication/getters/control mutations return BUSY while leased. Prepare captures
format/revision, then compiles and initializes outside admission ownership.
Only static/no-worker candidates are accepted by this facade; broader script
resource, builtin-global and latency behavior remain unverified.

Publication checks owner/revision and consumes only on success, preserving enable
and resetting the replaced slot's defaults. Its preallocated container retires
the old program. Reclaim runs on control side, including while a later lease
processes the replacement. Release never compiles, destroys or joins workers.
BeginClose stops new admission; an existing lease can finish. Destroy requires
closed idle, no outstanding candidates, and externally stopped future callers.
Opaque handle ownership and callback/JNI/controller pointer lifetime remain host
responsibilities; stale pointers are not made safe by the admission state.

The lease uses captured planar-stereo capacity. Over-capacity requests silence
only min(requested frames,capacity), do not execute EEL and never grow buffers;
callers provide valid storage for that prefix. Valid disabled/unloaded slots
bypass unchanged. Failed acquisition receives no buffers; adapters must define
fallback audio before adoption. This facade boundary does not certify production
capacity/nonfinite corpus cases, whole effect callbacks or platform integrations.

Runtime live controls use the same admission boundary as publication: retry BUSY
on the serialized control owner after the whole-bank processing lease finishes.
Parameter APPLIED advances the candidate revision; rejected/legacy reload-required
outcomes do not. No-op enabled/identical nonforced format changes also retain it.
Rate changes and forced refresh use init -> restore overrides -> slider for every
loaded slot, including disabled slots. Capacity-only changes preserve history.
Every effective change rejects revision overflow before mutation. Control-side
EEL execution excludes new leases; it is not a whole-interpreter latency guarantee.

The hook-only lifecycle observer reports actual init/restore/slider completion
from the shared implementation, with UINT_MAX for detached candidates. It is
thread-local and absent from ordinary builds. Callbacks must return normally
and never reenter control/compiler APIs; the probe owns slot attribution during
its isolated load operation. These observations do not alter source scripts.

`operation_probe --request PATH` executes the bounded JDSP_OPERATION_V1 request
protocol through the opt-in shared runtime and emits observations only. Sources
are exact sibling source-N.eel files; assertions stay in the Python evaluator.
All request/source validation precedes runtime creation. Semantic script/parameter
rejections are observations; infrastructure failures return nonzero and unwind.
One preallocated lease processes ascending slots0..3 per requested block. Public
snapshots and actual hook-only lifecycle events are captured after release. This
probe links the separately identified hook variant, while four_stage_probe keeps
its ordinary-library identity. Fixture capacity never certifies production effect
buffers, processing allocation behavior or pre-sanitization nonfinite accounting.

`shared_parser` exercises the common lexical section scanner, original LF/CRLF
slices, invalid marker locations, comment/string handling, optional no-op
sections and preservation after rejected loads. Headers are lowercase, begin a
logical line after spaces/tabs, and may carry trailing whitespace or // comments.
Unknown/malformed headers now reject with -8 instead of silently losing code.
The new scanner source is listed in Manager Android.mk; Android builds and
consumer adoption remain separate gates.

`LiveProgBankLoadWithDiagnostic` and `LiveProgRuntimePrepareWithDiagnostic`
return an optional caller-owned `LiveProgDiagnostic`. Locations are one-based;
zero means unavailable. Parser failures identify the offending original marker;
compile failures identify the section, relative compiler line and mapped original
source line. Empty sample sections identify their marker with relative line zero.
Legacy APIs delegate to the same preparation and retain section-relative compiler
message prefixes. BUSY/CLOSED leave diagnostics and legacy outputs untouched.
`runtime_diagnostics` checks all four sections, CRLF/reordering, EOF, copy lifetime,
compiler offset/reset, allocation unwind, admission and tiny message buffers.

`parser_probe` links the ordinary production library and receives only source,
optional active source, capacity, frames and finite decimal stereo input. It
records actual loads, enable/configure calls, full frame output and owned
section/source diagnostics with copied runtime/slot/history snapshots. With a
baseline it processes before and after replacement; rejected loads retain their
actual failure and active-state snapshot. Serialization follows successful
candidate/retirement/lease/runtime cleanup. `parser_probe_protocol` exercises
real reordered/rejected/alternate sources, bounded CLI input and output failure.
The independent package evaluator interprets three bounded corpus profiles;
this probe supplies no expected outcome, case name or preservation label.

Final parser regressions also exercise EEL's four-byte $'c' literals before
quote escapes, and CR termination of // comments within section bodies while
headers/source lines remain LF/CRLF based. Unfinished section block comments
are rejected by shared preparation as compile failures before candidate init;
the interpreter alone otherwise accepts executable code before an unfinished
comment. Diagnostics identify the opening comment's section and original line.
