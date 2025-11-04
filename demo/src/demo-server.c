/* Simple RocksDB-based demo server for Jepsen testing
 * Server listens on TCP and handles requests from clients
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>

#include <rocksdb/c.h>

#define DB_PATH "./demo_db"
#define SERVER_PORT 9999
#define MAX_KEY_SIZE 256
#define MAX_VALUE_SIZE 1024
#define MAX_LINE_SIZE 1024

static rocksdb_t *db = NULL;
static rocksdb_options_t *options = NULL;
static rocksdb_writeoptions_t *write_options = NULL;
static rocksdb_readoptions_t *read_options = NULL;
static volatile int running = 1;
static int server_fd = -1;

static void
signal_handler(int sig)
{
    (void)sig;
    running = 0;
    if (server_fd >= 0) {
        close(server_fd);
    }
}

static int
demo_db_init(void)
{
    char *err = NULL;

    options = rocksdb_options_create();
    rocksdb_options_set_create_if_missing(options, 1);
    rocksdb_options_set_error_if_exists(options, 0);

    write_options = rocksdb_writeoptions_create();
    rocksdb_writeoptions_set_sync(write_options, 1);

    read_options = rocksdb_readoptions_create();

    db = rocksdb_open(options, DB_PATH, &err);
    if (err) {
        fprintf(stderr, "Failed to open database: %s\n", err);
        return -1;
    }

    return 0;
}

static void
demo_db_cleanup(void)
{
    if (db) {
        rocksdb_close(db);
        db = NULL;
    }
    if (options) {
        rocksdb_options_destroy(options);
        options = NULL;
    }
    if (write_options) {
        rocksdb_writeoptions_destroy(write_options);
        write_options = NULL;
    }
    if (read_options) {
        rocksdb_readoptions_destroy(read_options);
        read_options = NULL;
    }
}

static int
demo_write(const char *key, const char *value)
{
    char *err = NULL;
    
    rocksdb_put(db, write_options, key, strlen(key), value, strlen(value), &err);
    
    if (err) {
        fprintf(stderr, "Write failed: %s\n", err);
        return -1;
    }
    
    return 0;
}

static int
demo_read(const char *key, char *value, size_t value_size)
{
    char *err = NULL;
    size_t value_len = 0;
    
    char *result = rocksdb_get(db, read_options, key, strlen(key), &value_len, &err);
    
    if (err) {
        fprintf(stderr, "Read failed: %s\n", err);
        return -1;
    }
    
    if (result) {
        size_t copy_len = (value_len < value_size - 1) ? value_len : value_size - 1;
        memcpy(value, result, copy_len);
        value[copy_len] = '\0';
        free(result);
        return 0;
    }
    
    return 1; /* Not found */
}

static void
handle_client(int client_fd)
{
    char line[MAX_LINE_SIZE];
    ssize_t n = read(client_fd, line, sizeof(line) - 1);
    
    if (n <= 0) {
        close(client_fd);
        return;
    }
    
    line[n] = '\0';
    
    /* Remove newline */
    char *nl = strchr(line, '\n');
    if (nl) *nl = '\0';
    
    char key[MAX_KEY_SIZE];
    char value[MAX_VALUE_SIZE];
    char response[MAX_LINE_SIZE];
    
    if (strncmp(line, "write ", 6) == 0) {
        if (sscanf(line, "write %255s %1023s", key, value) == 2) {
            if (demo_write(key, value) == 0) {
                snprintf(response, sizeof(response), "OK\n");
            } else {
                snprintf(response, sizeof(response), "ERROR\n");
            }
        } else {
            snprintf(response, sizeof(response), "ERROR invalid format\n");
        }
    } else if (strncmp(line, "read ", 5) == 0) {
        if (sscanf(line, "read %255s", key) == 1) {
            char read_value[MAX_VALUE_SIZE];
            if (demo_read(key, read_value, sizeof(read_value)) == 0) {
                snprintf(response, sizeof(response), "OK %s\n", read_value);
            } else {
                snprintf(response, sizeof(response), "NOT_FOUND\n");
            }
        } else {
            snprintf(response, sizeof(response), "ERROR invalid format\n");
        }
    } else if (strcmp(line, "ping") == 0) {
        snprintf(response, sizeof(response), "PONG\n");
    } else {
        snprintf(response, sizeof(response), "ERROR unknown command\n");
    }
    
    write(client_fd, response, strlen(response));
    close(client_fd);
}

static int
server_init(void)
{
    struct sockaddr_in addr;
    int opt = 1;
    
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        return -1;
    }
    
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(server_fd);
        return -1;
    }
    
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(SERVER_PORT);
    
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        return -1;
    }
    
    if (listen(server_fd, 10) < 0) {
        perror("listen");
        close(server_fd);
        return -1;
    }
    
    return 0;
}

int
main(int argc, char **argv)
{
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    if (demo_db_init() != 0) {
        return 1;
    }
    
    if (server_init() != 0) {
        demo_db_cleanup();
        return 1;
    }
    
    fprintf(stderr, "Demo server started on port %d, DB path: %s\n", SERVER_PORT, DB_PATH);
    fflush(stderr);
    
    while (running) {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &addr_len);
        
        if (client_fd < 0) {
            if (running) {
                perror("accept");
            }
            continue;
        }
        
        /* Handle client in same thread (simple for demo) */
        handle_client(client_fd);
    }
    
    demo_db_cleanup();
    if (server_fd >= 0) {
        close(server_fd);
    }
    fprintf(stderr, "Demo server shutting down\n");
    
    return 0;
}
