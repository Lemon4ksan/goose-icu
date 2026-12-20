# goose-icu Architecture

`goose-icu` provides two layers inside the same package (`icu.build`):

1. **`namespace icu`** ([`icu.goose`](../icu.goose), `icu/*.goose`):
   backend-agnostic opaque-handle wrappers over the C11 System ICU dynamic
   loader (`shim/icu_bridge.c`, `shim/icu_format.c`). Existing public APIs in
   `namespace icu` are not renamed or changed.
2. **`namespace icu_kernel`** (`kernel/*.goose`): a pure-Goose validation,
   dispatch, and simulation slice with zero mutable globals and zero heap
   allocations. It sits alongside `namespace icu` and can test UTF-8/WTF-8
   stepping, BCP-47 pre-validation, `FormatPart` contiguity, generational handle
   lifetime, and number skeleton construction without loading System ICU.

See [`docs/internals.md`](internals.md) for the generated index of module
diagrams, defenses, invariants, and peer/OS quirks extracted from source by
`python tools/logbook.py`.

## Glossary (internal `icu_kernel` mechanisms)

Standard specifications keep their established names: `Unicode`, `CLDR`,
`LDML`, `ECMA-402`, `ICU`, `BCP-47`, `UAX #29`, `NFC`, `NFD`, `NFKC`, `NFKD`,
`UTF-8`, `UTF-16`, `WTF-8`, `BiDi`, and `IANA`.

- **Kernel State** (`IcuKernelState` in `kernel/ir.goose`): caller-owned
  256-slot generational handle ledger and pending request tracker.
- **Packed Spec** (`NumberSpecPacked` in `kernel/ir.goose`): compact POD struct
  packing 10 option fields into a `u32` bitfield plus fixed byte arrays and
  caller-buffer offsets, replacing the 21-parameter FFI call in new code.
- **Part Verifier** (`verify_format_parts` in `kernel/utf8.goose`): enforces
  contiguous, monotonic, bounded `FormatPart` spans landing on UTF-8 codepoint
  boundaries.
- **Boundary Cursor** (`decode_utf8_fwd` / `decode_utf8_bwd` in
  `kernel/utf8.goose`): forward/backward UTF-8 and optional WTF-8 decoder that
  explicitly flags overlong sequences, truncated tails, and lone surrogates.
- **Skeleton Forge** (`kernel/skeleton.goose`): pure-Goose ICU number skeleton
  builder mirroring `build_number_skeleton_v3` for offline unit tests.
- **Text Fuzzer** (`kernel/sim.goose`): deterministic SplitMix64 simulator
  exercising boundary lengths, locales, surrogates, BiDi inputs, handle replay,
  `FormatPart` checks, and skeleton validation.

## Known gaps and version notes

- **BiDi**: `ubidi_*` is not exposed by `shim/icu_bridge.c` (only
  `Bidi_Control` and `Bidi_Mirrored` binary properties exist at
  `shim/icu_bridge.c:2059-2062`). `OpKind.BidiResolve` returns
  `KernelStatus.Unsupported`.
- **C shim threading**: `g_handles[2048]` (`shim/icu_bridge.c:376`) and
  `g_script_valid_cache[512]` (`shim/icu_bridge.c:2175`) have no mutex or atomic
  guards. Callers sharing the C bridge across threads must serialize access.
- **C shim heap allocations**: `shim/icu_bridge.c` and `shim/icu_format.c`
  allocate temporary UTF-16 and `FormatPart` buffers on the C heap.
- **Public API rename status**: replacing the 21-parameter
  `native_number_format_open_v3` signature is out of scope without explicit
  user approval; existing `namespace icu` signatures remain intact.
- **Version metadata**: `version.txt`, `.release-please-manifest.json`, and
  `CHANGELOG.md` are at `0.2.0`. Local `git tag -l` shows only `v0.1.0`, and
  `README.md` lines 52 and 60 still reference `@v0.1.0`. No tags were created
  here.
