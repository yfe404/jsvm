# jsvm

A single static binary that evaluates one JavaScript file and exits. V8 with the
features you don't need compiled out, a build-time startup snapshot, and nothing
else. Ships on `scratch`.

Expected result: **~28-35 MB image, 3-8 ms to first eval.**

## Status

Written and reviewed, **not compiled**. V8's embedder API drifts every few
releases, and the three most likely breakages are marked `VERSION RISK` in the
source. Budget an hour for the first successful build.

## Build

```sh
docker build --target v8src -t v8src:14.0.126 .   # 25-40 min, cache this
docker build -t jsvm:latest .                     # ~2 min after the above
```

Then:

```sh
echo '1 + 1' | docker run -i --rm jsvm
echo 'jsvm.emit({ok: true})' | docker run -i --rm jsvm --quiet
```

Locally, against an existing V8 checkout:

```sh
make V8_ROOT=/path/to/v8 verify-abi
make V8_ROOT=/path/to/v8 -j$(nproc)
make V8_ROOT=/path/to/v8 check
```

## How the pieces fit

| File | Role |
|---|---|
| `args.gn` | V8 build config. Feature strip and the two ABI-affecting flags. |
| `src/bindings.{h,cc}` | Host functions, the external reference table, error reporting. Shared so the snapshot builder and runner agree on the global shape. |
| `src/mksnapshot_tool.cc` | Build-time: evaluates `preload.js`, serializes the heap. |
| `src/preload.js` | JS baked into the snapshot. |
| `src/snapshot_blob.S` | `.incbin` of the blob, because `scratch` has no filesystem to read it from. |
| `src/jsvm.cc` | The runner. Watchdog, heap cap, code cache. |

The build is two-stage by necessity: `mksnapshot_tool` cannot use a snapshot,
`jsvm` must. Same object files otherwise.

## The four things that will break

**1. `v8_enable_temporal_support = false` is mandatory.** Leave it on and the
link fails with `undefined symbol: temporal_rs_Instant_epoch_milliseconds`.
Temporal is now backed by a Rust crate (`boa-dev/temporal`) that is not in the
monolith. The workaround is building `temporal_capi` with cargo and linking
`libtemporal_capi.a` alongside; not worth it for a sandbox.

**2. ABI defines are extracted, never typed.** `v8_enable_pointer_compression`
and `v8_enable_sandbox` change struct layouts. If the embedder's defines don't
match the monolith's, you get silent heap corruption rather than a link error.
The Makefile reads them from `gn desc`. `make verify-abi` fails loudly if that
ever returns nothing, which is the actual dangerous case.

**3. `use_custom_libcxx = false` and `use_sysroot = false` are on purpose.**
`v8.h` exposes `std::unique_ptr`, `std::shared_ptr`, and `std::vector` in its
public API. Build the monolith against V8's bundled libc++ and the embedder
against the system's, and those types have different layouts on either side of
the boundary. Using system headers on both sides removes the class of problem.
Use the clang under `third_party/llvm-build`, which the Makefile does by default.

**4. `SnapshotCreator`'s constructor keeps changing.** It has had at least three
signatures across recent V8 versions. `src/mksnapshot_tool.cc` lists the
alternatives in a comment; check `include/v8-snapshot.h` in your checkout.

## Runtime notes

```
jsvm [options] [script.js]        reads stdin when no script is given

  --timeout=MS   wall-clock limit, 0 disables (default 5000)
  --heap=MB      old-space ceiling (default 128)
  --cache=PATH   read/write a persistent code cache
  --quiet        do not print the completion value
  --v8=FLAG      pass a flag through, repeatable
```

Exit codes: `0` ok, `1` uncaught exception, `2` usage, `124` timeout (matching
`timeout(1)`), `125` heap ceiling exceeded.

**`--single-threaded` is set in the source.** It drops the background compile
and concurrent-marking threads, which is a net win for scripts under ~100 ms and
a loss for anything long-running. If your workload is the latter, remove it and
switch `NewSingleThreadedDefaultPlatform` back to `NewDefaultPlatform`.

**Worth trying:** `--v8=--max-semi-space-size=32` sizes the young generation so
short scripts never scavenge at all. Zero GC for the run.

**Not worth trying:** `--jitless`. It costs 5-20x on hot code. If your runtime
blocks W^X mappings and forces it, you should not be using V8.

**V8 reserves a large virtual address range** for the sandbox. Harmless under
cgroup v2 memory limits, fatal under `RLIMIT_AS` or a restrictive seccomp
profile. Test on the real target runtime before tuning anything else.

## Scaling past one-shot

This binary is process-per-script, which costs 3-8 ms of isolate setup each
time. If that dominates your workload, the shape to move to is:

- one `Isolate` per worker thread, held for process lifetime
- one `Context::FromSnapshot` per job, disposed after

Context creation from a snapshot is tens to hundreds of microseconds against
2-5 ms for a fresh isolate, so roughly a 20x improvement on per-job overhead.

The tradeoff is a real one: **a context is not a security boundary.** Shared
heap, shared intrinsics, and any V8 bug or side channel crosses it. For mutually
hostile scripts the boundary has to be the isolate (eat the 2-5 ms) or the
process. `jsvm` as written is isolate-per-process, so it is already on the safe
side of that line.

## Adding host functions

1. Write the callback in `src/bindings.cc`.
2. Add it to `kExternalReferences`, **appending only**. Reordering the array
   makes an old snapshot call the wrong function pointer.
3. Register it in `InstallGlobals`.
4. Rebuild. The snapshot regenerates automatically; adding a reference without
   rebuilding the blob aborts on deserialization.
