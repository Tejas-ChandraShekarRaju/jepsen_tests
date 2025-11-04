# Jepsen Linearizability Test for Demo RocksDB

A linearizability test for a RocksDB-based system with concurrent read/write operations.

## Quick Start

```bash
cd demo
./run-test.sh
```

## Prerequisites

```bash
sudo apt-get install -y librocksdb-dev build-essential openjdk-11-jdk leiningen
```

## What It Does

- **demo-server**: 1 RocksDB server on TCP port 9999
- **demo-client**: 1 file-based client using inotify
- **Test**: 5 Jepsen threads run concurrently and issue read/write commands to the client
  - Generates 120 concurrent events (60 operations × 2 events each)
  - Mix of write and read operations
  - Records timestamps with nanosecond precision
  - Verifies linearizability using Knossos

## Test Output

Detailed report saved to `demo/results/detailed_report_YYYYMMDD_HHMMSS.txt`

Includes:
- Linearizability result (PASS/FAIL)
- Operation statistics
- Sample operations
- Timing analysis

## Files

- `demo/src/demo-server.c` - RocksDB server
- `demo/src/demo-client.c` - File-based client
- `demo/src/jepsen/demo_test.clj` - Test implementation
- `demo/LINEARIZABILITY_TEST_EXPLAINED.md` - Detailed explanation of how the test works

## References

- Jepsen: https://github.com/jepsen-io/jepsen
- Knossos: https://github.com/jepsen-io/knossos
- RocksDB: https://rocksdb.org/