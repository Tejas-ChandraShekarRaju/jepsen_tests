/* Simple demo client for Jepsen testing
 * Client watches inotify directory for command files and sends TCP requests to server
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <limits.h>
#include <signal.h>

#define CMD_DIR_ENV "DEMO_CMD_DIR"
#define RESP_DIR_ENV "DEMO_RESP_DIR"
#define SERVER_HOST_ENV "DEMO_SERVER_HOST"
#define SERVER_PORT_ENV "DEMO_SERVER_PORT"
#define DEFAULT_CMD_DIR "/tmp/demo-cmd"
#define DEFAULT_RESP_DIR "/tmp/demo-response"
#define DEFAULT_SERVER_HOST "127.0.0.1"
#define DEFAULT_SERVER_PORT 9999
#define MAX_EVENTS 1024
#define EVENT_SIZE (sizeof(struct inotify_event))
#define BUF_LEN (MAX_EVENTS * (EVENT_SIZE + NAME_MAX + 1))
#define MAX_LINE_SIZE 1024

static volatile int running = 1;

static void
signal_handler(int sig)
{
    (void)sig;
    running = 0;
}

static int
get_server_port(void)
{
    const char *port_str = getenv(SERVER_PORT_ENV);
    if (port_str) {
        return atoi(port_str);
    }
    return DEFAULT_SERVER_PORT;
}

static const char *
get_server_host(void)
{
    const char *host = getenv(SERVER_HOST_ENV);
    if (host) {
        return host;
    }
    return DEFAULT_SERVER_HOST;
}

static const char *
get_cmd_dir(void)
{
    const char *dir = getenv(CMD_DIR_ENV);
    if (dir) {
        return dir;
    }
    return DEFAULT_CMD_DIR;
}

static const char *
get_resp_dir(void)
{
    const char *dir = getenv(RESP_DIR_ENV);
    if (dir) {
        return dir;
    }
    return DEFAULT_RESP_DIR;
}

static int
connect_to_server(void)
{
    int sock_fd;
    struct sockaddr_in server_addr;
    const char *host = get_server_host();
    int port = get_server_port();
    
    sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        return -1;
    }
    
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    
    if (inet_pton(AF_INET, host, &server_addr.sin_addr) <= 0) {
        perror("inet_pton");
        close(sock_fd);
        return -1;
    }
    
    if (connect(sock_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect");
        close(sock_fd);
        return -1;
    }
    
    return sock_fd;
}

static int
send_request(const char *cmd, char *response, size_t response_size)
{
    int sock_fd = connect_to_server();
    if (sock_fd < 0) {
        return -1;
    }
    
    /* Send command */
    if (write(sock_fd, cmd, strlen(cmd)) < 0) {
        perror("write");
        close(sock_fd);
        return -1;
    }
    
    if (write(sock_fd, "\n", 1) < 0) {
        perror("write");
        close(sock_fd);
        return -1;
    }
    
    /* Read response */
    ssize_t n = read(sock_fd, response, response_size - 1);
    if (n < 0) {
        perror("read");
        close(sock_fd);
        return -1;
    }
    
    response[n] = '\0';
    close(sock_fd);
    return 0;
}

static void
process_command_file(const char *cmd_file)
{
    FILE *fp = fopen(cmd_file, "r");
    if (!fp) {
        return;
    }
    
    char line[MAX_LINE_SIZE];
    if (fgets(line, sizeof(line), fp) == NULL) {
        fclose(fp);
        unlink(cmd_file);
        return;
    }
    fclose(fp);
    
    /* Remove newline */
    char *nl = strchr(line, '\n');
    if (nl) *nl = '\0';
    
    /* Extract filename base for response */
    const char *basename = strrchr(cmd_file, '/');
    if (!basename) basename = cmd_file;
    else basename++;
    
    const char *resp_dir = get_resp_dir();
    char resp_file[PATH_MAX];
    snprintf(resp_file, sizeof(resp_file), "%s/%s", resp_dir, basename);
    
    /* Send request to server */
    char response[MAX_LINE_SIZE];
    int rc = send_request(line, response, sizeof(response));
    
    /* Write response to file */
    FILE *resp_fp = fopen(resp_file, "w");
    if (resp_fp) {
        if (rc == 0) {
            fprintf(resp_fp, "%s", response);
        } else {
            fprintf(resp_fp, "ERROR connection failed\n");
        }
        fclose(resp_fp);
    }
    
    unlink(cmd_file);
}

static void
watch_directory(void)
{
    const char *cmd_dir = get_cmd_dir();
    const char *resp_dir = get_resp_dir();
    
    /* Create directories */
    mkdir(cmd_dir, 0755);
    mkdir(resp_dir, 0755);
    
    int inotify_fd = inotify_init();
    if (inotify_fd < 0) {
        perror("inotify_init");
        return;
    }
    
    int wd = inotify_add_watch(inotify_fd, cmd_dir, IN_CLOSE_WRITE | IN_MOVED_TO);
    if (wd < 0) {
        perror("inotify_add_watch");
        close(inotify_fd);
        return;
    }
    
    char buffer[BUF_LEN];
    
    while (running) {
        struct pollfd pfd;
        pfd.fd = inotify_fd;
        pfd.events = POLLIN;
        
        int poll_rc = poll(&pfd, 1, 1000); /* 1 second timeout */
        if (poll_rc < 0) {
            if (running) {
                perror("poll");
            }
            break;
        }
        
        if (poll_rc == 0) {
            continue; /* Timeout */
        }
        
        ssize_t length = read(inotify_fd, buffer, BUF_LEN);
        if (length < 0) {
            if (running) {
                perror("read");
            }
            break;
        }
        
        int i = 0;
        while (i < length) {
            struct inotify_event *event = (struct inotify_event *)&buffer[i];
            
            if (event->len > 0 && event->name[0] != '.') {
                char cmd_file[PATH_MAX];
                snprintf(cmd_file, sizeof(cmd_file), "%s/%s", cmd_dir, event->name);
                process_command_file(cmd_file);
            }
            
            i += EVENT_SIZE + event->len;
        }
    }
    
    inotify_rm_watch(inotify_fd, wd);
    close(inotify_fd);
}

int
main(int argc, char **argv)
{
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    const char *cmd_dir = get_cmd_dir();
    
    fprintf(stderr, "Demo client started, watching: %s\n", cmd_dir);
    fflush(stderr);
    
    watch_directory();
    
    fprintf(stderr, "Demo client shutting down\n");
    return 0;
}
