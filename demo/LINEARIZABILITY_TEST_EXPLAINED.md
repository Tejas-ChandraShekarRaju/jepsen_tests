# How the Jepsen Linearizability Test Works

## Overview

The test verifies that concurrent read/write operations on a key-value store (RocksDB) exhibit **linearizability** - a strong consistency guarantee meaning that all operations appear to execute atomically at some point between their invocation and completion.

## Test Components

### 1. **Operation History Generation**
- The test generates 120 concurrent events (60 operations × 2 events each):
  - 5 concurrent processes (threads)
  - 3 shared keys (0, 1, 2) - **all processes operate on all keys**
  - 4 operations per key per process = 5 × 3 × 4 = 60 total operations
  - Mix of write and read operations
  - **Key insight**: Operations from different processes INTERLEAVE on the same keys, creating true concurrency challenges

Each operation has **two events**:

```
Invoke Event:  {:type :invoke, :process 0, :f :write, :key 1, :value 5, :time 1000}
Complete Event: {:type :ok, :process 0, :f :write, :key 1, :value 5, :time 1050}
```

### 2. **Demo System**
- **demo-server**: Listens on TCP port 9999, stores data in RocksDB
- **demo-client**: Watches `/cmd` directory, sends write/read operations to server, writes responses

### 3. **Linearizability Checking** (Using Knossos)

The Jepsen framework uses the **Knossos** library to verify linearizability:

```
History (concurrent events)
        ↓
   Knossos Checker
   (with CAS Register model)
        ↓
   Can these operations be reordered
   into a sequential execution that:
   - Matches the model?
   - Respects real-time constraints?
        ↓
   Result: VALID or INVALID
```

## Why Linearizability Matters

**Without Linearizability** (Bad ❌):
```
Process 1: write(x, 1) ──────→ [returns]
Process 2:           read(x) ──→ [gets nil/0 - WRONG! Should see 1!]
```

**With Linearizability** (Good ✓):
```
Process 1: write(x, 1) ──────→ [returns at time 100]
Process 2:           read(x) ──→ [happens after 100, sees 1 - CORRECT!]
```

## How the Test Validates This

1. **Records all operations with timestamps** - Jepsen records when each operation was invoked and completed
2. **Creates an operation history** - A list of all events in order:
   ```
   1. {:type :invoke, :process 0, :f :write, :key 0, :value 1, :time 100}
   2. {:type :invoke, :process 1, :f :read,  :key 0,             :time 105}
   3. {:type :ok,     :process 0, :f :write, :key 0, :value 1, :time 110}
   4. {:type :ok,     :process 1, :f :read,  :key 0, :value 1, :time 115}
   ```
3. **Knossos verifies linearizability** - Checks if there's a valid sequential ordering:
   - Can reorder to: write(x,1) then read(x) → 1 ✓
   - Respects times: write completes before read ✓

## The CAS Register Model

The test uses `knossos.model/cas-register` which models a compare-and-set register:
- **Initial state**: nil
- **Write operation**: Sets the value
- **Read operation**: Returns current value
- **Expected behavior**: All reads see the most recent write

## Test Results Interpretation

### ✓ PASS - Linearizable
All operations can be reordered to match the model while respecting real-time constraints.
The system is correct!

### ✗ FAIL - Linearizable Violated
Operations cannot be reordered to match the model.
This indicates a consistency bug in the system.

## Example Failure Scenario

If the demo-server had a bug and delayed writes:
```
Process 0: write(x, 5) ─────────→ [delayed 500ms]
Process 1:       read(x) ────→ [happens at 100ms, sees old value]
Process 0:                            [write completes at 500ms]
```

This would be non-linearizable because read sees old value even though
write appears to have started before the read.

## Running the Test

```bash
cd /home/nash/cj/jepsen/jepsen/demo
lein run
```

The test will:
1. Start the demo-server and demo-client processes
2. Generate concurrent operations
3. Check linearizability
4. Report results
5. Clean up processes

