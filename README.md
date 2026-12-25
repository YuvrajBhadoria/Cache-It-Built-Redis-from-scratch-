# CacheX

**A Redis-inspired, in-memory key-value server built in C++ from the ground up.**

CacheX explores the internals of high-performance caching systems: TCP networking, non-blocking I/O, custom data structures, binary protocols, expiration, and concurrency. It also serves as the caching layer for [TaskFlow](https://github.com/YuvrajBhadoria/Project-Management-System-2.0), a project management backend.

## Features

- TCP server with non-blocking sockets and a `poll()`-based event loop.
- Custom binary request/response protocol with length-prefixed messages.
- Key-value storage using a chained hash table and incremental rehashing.
- Sorted sets backed by a hash table and AVL tree for lookup and ranked queries.
- Key expiration using timers and a heap; idle connection management.
- Thread pool for background work.
- Python client and connection pooling developed for TaskFlow integration.

## Architecture

```mermaid
flowchart TD
    A[Client / TaskFlow] -->|TCP binary protocol| B[CacheX server]
    B --> C[Non-blocking event loop]
    C --> D[Protocol parser and command dispatch]
    D --> E[Hash table]
    E --> F[Key-value entries]
    E --> G[Sorted sets: hash table + AVL tree]
    C --> H[Timers and expiration heap]
    C --> I[Background thread pool]
    D -->|Encoded response| A
```

## Design decisions

| Component | Purpose |
| --- | --- |
| Non-blocking I/O | Handle multiple connections without dedicating a thread to every client |
| Incremental rehashing | Spread hash table resizing work across operations |
| AVL tree | Maintain sorted order and support rank-based traversal |
| Hash table | Efficient expected constant-time key lookup |
| Expiration heap | Find the next expiring key efficiently |
| Thread pool | Move selected background work away from the event loop |
| Binary framing | Identify complete messages over a TCP byte stream |

## Performance

Previously recorded standalone CacheX benchmark results (64-byte values):

| Workload | Clients | Pipeline depth | Throughput | Mean latency | P99 latency |
| --- | ---: | ---: | ---: | ---: | ---: |
| SET | 10 | 1 | 22,963 ops/s | 0.409 ms | — |
| GET | 10 | 1 | 27,665 ops/s | 0.347 ms | — |
| SET | 500 | 64 | 534,681 ops/s | 29.03 ms | 1,073 ms |
| GET | 500 | 64 | 1,252,620 ops/s | 13.98 ms | 435.6 ms |

The smaller runs used 100,000 requests; the larger runs used 1,000,000 requests. These are local benchmark observations, not guaranteed production throughput. Pipelining amortizes network overhead, while high concurrency increases queueing and tail latency. These figures measure cache operations, not TaskFlow HTTP requests. Hardware, benchmark methodology, and current results should be recorded when reproducing the tests.

## Getting started

Requirements: Linux or WSL, a C++17-capable compiler, and POSIX socket/thread support.

```bash
git clone https://github.com/YuvrajBhadoria/Cache-It-Built-Redis-from-scratch-.git
cd Cache-It-Built-Redis-from-scratch-
```

The server implementation lives in `src/`, and benchmark code lives in `benchmark/`. Inspect the source layout before compiling:

```bash
find src -name '*.cpp'
ls benchmark
```

Build the server using the repository's source layout and build configuration, linking the server, hash table, AVL tree, sorted set, heap and thread pool implementations with pthread support. The exact build command depends on the current directory structure.

## TaskFlow integration

CacheX is used for caching task lists and related lookups in TaskFlow. The integration uses version-based invalidation, pooled TCP connections, and graceful fallback to PostgreSQL when the cache is unavailable. PostgreSQL remains the source of truth.

```mermaid
flowchart LR
    A[FastAPI] --> B[CacheX client pool]
    B --> C[CacheX]
    A -->|Cache miss or unavailable| D[PostgreSQL]
    D -->|Populate cache| B
```

## Scope

CacheX is a systems engineering project inspired by Redis, not a drop-in Redis replacement. It uses its own wire protocol. Full Redis compatibility, replication, clustering and durable persistence are not claimed.

## Acknowledgements

The project draws on [Build Your Own Redis](https://build-your-own.org/redis/) as a learning reference for Redis-style internals.

## Author

[Yuvraj Bhadoria](https://github.com/YuvrajBhadoria)
