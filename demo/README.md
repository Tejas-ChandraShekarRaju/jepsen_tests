# Demo RocksDB App for Jepsen Testing

This is a minimal demo application consisting of a RocksDB-based server and a client that communicates via TCP, with commands submitted through file-based inotify.

## Architecture

- **Server**: Listens on TCP port 9999, handles read/write commands to RocksDB
- **Client**: Watches `/home/tejus/workspace/jepsen/tmp/demo/cmd/` directory via inotify, reads command files, sends TCP requests to server, writes responses to `/home/tejus/workspace/jepsen/tmp/demo/response/`

## Building

```bash
cd jepsen/demo
make
```

This will create:
- `demo-server` - The RocksDB server
- `demo-client` - The inotify client

## Running Manually

1. Start server:
```bash
./demo-server
```

2. Start client (in another terminal):
```bash
export DEMO_CMD_DIR=/home/tejus/workspace/jepsen/tmp/demo/cmd
export DEMO_RESP_DIR=/home/tejus/workspace/jepsen/tmp/demo/response
export DEMO_SERVER_HOST=127.0.0.1
export DEMO_SERVER_PORT=9999
./demo-client
```

3. Write a command file:
```bash
echo "write key1 value1" > /home/tejus/workspace/jepsen/tmp/demo/cmd/cmd-1.txt
```

4. Check response:
```bash
cat /home/tejus/workspace/jepsen/tmp/demo/response/cmd-1.txt
```

## Running Jepsen Test

```bash
cd jepsen/demo
lein run
```

## Commands

- `write <key> <value>` - Write a key-value pair
- `read <key>` - Read a value by key
- `ping` - Health check

## Response Format

- `OK` - Write successful
- `OK <value>` - Read successful with value
- `NOT_FOUND` - Key not found
- `ERROR <message>` - Error occurred

