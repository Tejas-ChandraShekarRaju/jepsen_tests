# Jepsen Linearizability Test for Demo RocksDB

A complete implementation of a Jepsen linearizability test for a RocksDB-based system with concurrent read/write operations running locally.

## Project Overview

This project demonstrates how to:
1. **Build a simple concurrent system** - demo-server (RocksDB on TCP) + demo-client (file-based IPC)
2. **Generate concurrent operations** - 5 processes, 3 shared keys, 60 total operations
3. **Record operation history** - With nanosecond-precision timestamps
4. **Verify linearizability** - Using Knossos to check consistency guarantees

**Note**: This is a LOCAL test running all components on a single machine with accurate timing. For actual distributed testing, you'd need NTP clock synchronization, multiple nodes, and network-aware timing.

## Project Structure

```
jepsen/
├── README.md                          # This file
├── .gitignore                         # Git ignore rules
├── demo/                              # Main demo application
│   ├── src/                           # Source code
│   │   ├── demo-server.c              # RocksDB server (TCP on port 9999)
│   │   └── demo-client.c              # File-based client (inotify watcher)
│   ├── src/jepsen/                    # Clojure test code
│   │   └── demo_test.clj              # Linearizability test implementation
│   ├── project.clj                    # Leiningen project config
│   ├── Makefile                       # Build C binaries
│   ├── run-test.sh                    # Convenient test runner script
│   ├── LINEARIZABILITY_TEST_EXPLAINED.md  # How the test works
│   ├── results/                       # Test report output (timestamped)
│   └── README.md                      # Demo-specific documentation
└── tmp/                               # Runtime temporary files
    └── demo/                          # Command/response directories (created at runtime)
```

## Quick Start

### Prerequisites

```bash
sudo apt-get install -y librocksdb-dev build-essential openjdk-11-jdk leiningen
```

### Build and Run

```bash
cd demo
./run-test.sh
```

Or manually:

```bash
cd demo
make clean && make        # Build C binaries
lein deps                 # Install dependencies
lein run                  # Run the test
```

## Test Output

The test generates a detailed report saved to:
```
demo/results/detailed_report_YYYYMMDD_HHMMSS.txt
```

Report includes:
- **Overall Status**: Linearizability result (PASS/FAIL)
- **Operation Statistics**: Write/read counts, success rate
- **Key Statistics**: Operations per key
- **Sample Operations**: First 15 events with timestamps
- **Timing Analysis**: Test duration and timing info
- **Linearizability Check**: Whether operations are linearizable

Example output:
```
✅ Overall Status:
   Linearizability: ✓ PASS
   Total Events: 120
   Total Operations: 60

📈 Operation Statistics:
   Write Operations: 30
   Read Operations: 30
   Successful: 60 (100.0%)
   Failed: 0

⏱️ Timing Analysis:
   Test duration: 403.42 ms

🔍 Linearizability Checker:
   ✅ All operations can be reordered into a valid sequential execution
```

## Architecture

### demo-server (C)
- Listens on TCP port 9999
- Stores data in RocksDB
- Handles read/write commands from clients
- Supports: `write <key> <value>`, `read <key>`, `ping`

### demo-client (C)
- Watches command directory via inotify
- Sends TCP requests to server
- Writes responses to response directory
- Environment variables: `DEMO_CMD_DIR`, `DEMO_RESP_DIR`, `DEMO_SERVER_HOST`, `DEMO_SERVER_PORT`

### Jepsen Test (Clojure)
- Generates 120 concurrent events (60 operations × 2 events each)
- 5 concurrent processes
- 3 shared keys - all processes operate on all keys
- Mix of write and read operations
- Records timestamps with nanosecond precision
- Uses Knossos to verify linearizability

## What Linearizability Means

**Linearizability** guarantees that:
1. **Atomicity**: Each operation appears to execute instantly
2. **Real-time ordering**: If operation A completes before B starts, A appears before B
3. **Consistency**: All operations can be reordered into a valid sequential execution

See `demo/LINEARIZABILITY_TEST_EXPLAINED.md` for detailed explanation.

## How to Extend

### Modify Test Parameters
Edit `demo/src/jepsen/demo_test.clj`:
```clojure
; Change number of processes
(range 5)   ; Change 5 to different concurrency level

; Change number of keys
(range 3)   ; Change 3 for more/fewer keys

; Change operations per key
(range 4)   ; Change 4 for more/fewer operations
```

### Add Fault Injection
Modify `