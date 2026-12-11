# HyperAppsRuntime Architecture

HyperAppsRuntime is the shared native service for HyperApps applications. It replaces app-owned native-operation implementations with one runtime process and a small QuickJS/Falcon bridge.

## Deployment

Runtime files live under `/userdisk/HyperApps_Root/bin/runtime`:

```text
bin/runtime/
  hyperapps-runtime       # standalone ARM runtime daemon
  extensions/             # runtime extension modules
  config/                 # runtime configuration and extension policy
  logs/                   # bounded runtime logs
```

Mutable queues, task state, and persistent application data remain under `/userdisk/HyperApps_Root/storage`. Runtime sockets and pid/lock files belong in a runtime-owned volatile directory, not in the extension directory.

## Process model

- One runtime daemon per device; the first bridge client starts it if it is not already running.
- Applications and JSAPI bridge modules are clients. They never load extension shared objects themselves.
- The daemon owns a bounded worker pool and a request queue. Slow filesystem, network, process, archive, and package operations run on workers, never on the QuickJS thread.
- Clients submit requests and receive request IDs immediately. They poll/await completion through the bridge; worker threads never touch a QuickJS context.
- Every request has an ID, operation name, versioned payload, deadline, and optional cancellation token. Responses carry the same ID and a structured result/error.
- Use a framed local IPC protocol over a Unix-domain socket. Validate peer credentials where supported, cap frame size, reject malformed messages, and serialize writes per connection.

## Initial IPC protocol

Version 1 uses a fixed-size header followed by UTF-8 JSON payload:

- magic: `HART`
- protocol version
- message kind: request / response / event
- request ID
- payload byte length

The receiver validates magic, version, message kind, request ID, and maximum payload size before parsing JSON. Protocol structs use fixed-width integer fields and explicitly defined byte order; never transmit native pointers, `size_t`, or compiler-dependent structs.

## Runtime API domains

1. `fs.*`: stat, list, mkdir, read, write, rename, remove, copy, streaming read/write.
2. `task.*`: submit, status, cancel, logs, wait.
3. `process.*`: allow-listed process launch and status; no arbitrary shell string as the normal API.
4. `network.*`: HTTP transfer tasks, CA bundle management, progress and cancellation.
5. `package.*`: AMR inspection, install, update, uninstall and app discovery.
6. `event.*`: publish/subscribe notifications for task progress, filesystem changes, runtime state and extension events.
7. `runtime.*`: version, health, capabilities, diagnostics and graceful shutdown.

All operations return structured errors with stable error codes, human-readable messages, and optional platform errno.

## Extension framework

- Extensions are shared objects loaded by the runtime only.
- Each extension exports a versioned descriptor and lifecycle entry points: query ABI, initialize, register operations, handle request, and shutdown.
- Each extension declares an ID, version, ABI range, supported architecture, and requested capabilities in a manifest.
- The runtime validates the manifest and ABI before loading; unknown capabilities are denied.
- Extensions register namespaced operations (for example `media.probe` or `archive.extract`) and cannot replace core namespaces.
- Extension work is scheduled through the runtime worker pool. Extensions must not retain client-owned payload pointers after a request returns.
- Start with an in-process extension ABI. Out-of-process isolation can be added later for untrusted extensions; do not claim that an in-process extension is a security sandbox.

## QuickJS/Falcon bridge

The bridge is intentionally thin. It starts/connects to the daemon, submits a framed request, exposes request IDs and non-blocking result polling, and translates structured responses into JS values. It must not perform filesystem or process operations itself except the minimum needed to bootstrap the runtime.

The JS facade exposes Promise-style calls by submitting once and polling without blocking the JS thread. Runtime worker threads must never call QuickJS APIs. Event delivery is polled/drained on the JS thread until a documented Falcon/QuickJS cross-thread wake-up mechanism is confirmed.

## Migration rules

- Keep existing app-facing method names temporarily through compatibility adapters (for example `hyperfile_local_ops` becomes a facade over the runtime).
- Migrate filesystem access first, then task/process and package operations, then network and media.
- Remove `execShell` filesystem fallback from the normal app path once runtime filesystem APIs are available. Do not silently fall back to shell when runtime is unavailable; return a clear runtime-unavailable error.
- Preserve current app IDs and data paths. Runtime installation must be idempotent and must not reset `HyperFile_Data` or `HyperApps_Root/storage`.
- Bremm is out of scope for this project and must not be introduced as a dependency.

## Initial implementation milestones

1. Runtime daemon skeleton: startup, singleton lock, Unix socket, protocol framing, health/version request, bounded worker queue, clean shutdown.
2. QuickJS bridge: ensure/start/connect, submit, poll, cancel, health; no direct filesystem implementation in the bridge.
3. Core filesystem extension and JS facade; migrate `FileSystem.js`.
4. Task/process and package APIs; adapt existing `hyperfile_local_ops` callers without breaking app-facing APIs.
5. Network transfer and event/progress APIs; migrate curl-based download tasks.
6. Extension packaging, manifest validation, ABI compatibility checks, diagnostics and tests for ARMv7/glibc 2.23 plus ARM64 target.

## Non-goals for the first milestone

- Rewriting all application code at once.
- Introducing Bremm or a second package manager.
- Loading arbitrary third-party native code without ABI/capability validation.
- Blocking the JS thread while waiting for a worker or holding QuickJS values across threads.
