/* SPDX-License-Identifier: Apache-2.0 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "smart_home_transport.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define SMH_GATEWAY_HEADER_SIZE 4096u

#ifndef CONFIG_SMART_HOME_TRANSPORT_GATEWAY_HOST
#define CONFIG_SMART_HOME_TRANSPORT_GATEWAY_HOST "10.0.2.2"
#endif
#ifndef CONFIG_SMART_HOME_TRANSPORT_GATEWAY_PORT
#define CONFIG_SMART_HOME_TRANSPORT_GATEWAY_PORT 18801
#endif
#ifndef CONFIG_SMART_HOME_TRANSPORT_GATEWAY_PATH
#define CONFIG_SMART_HOME_TRANSPORT_GATEWAY_PATH "/v1/chat/completions"
#endif

static uint64_t now_ms(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0u;
    }
    return (uint64_t)ts.tv_sec * 1000u +
           (uint64_t)ts.tv_nsec / 1000000u;
}

static int wait_fd(int fd, short events, uint64_t deadline)
{
    struct pollfd pfd;
    int timeout;
    int rc;

    if (fd < 0) {
        return AGENT_ERROR_NETWORK;
    }
    if (deadline && now_ms() >= deadline) {
        return AGENT_ERROR_TIMEOUT;
    }
    timeout = deadline ? (int)(deadline - now_ms()) : -1;
    pfd.fd = fd;
    pfd.events = events;
    pfd.revents = 0;
    rc = poll(&pfd, 1, timeout);
    if (rc == 0) {
        return AGENT_ERROR_TIMEOUT;
    }
    if (rc < 0) {
        return errno == EINTR ? AGENT_ERROR_TIMEOUT : AGENT_ERROR_NETWORK;
    }
    if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
        return AGENT_ERROR_NETWORK;
    }
    return AGENT_OK;
}

static int connect_gateway(const char *host, const char *port,
                           uint64_t deadline)
{
    struct addrinfo hints;
    struct addrinfo *list = NULL;
    struct addrinfo *entry;
    int fd = -1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &list) != 0 || !list) {
        return -1;
    }

    for (entry = list; entry; entry = entry->ai_next) {
        int flags;
        int error = 0;
        socklen_t error_size = sizeof(error);

        fd = socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
        if (fd < 0) {
            continue;
        }
        flags = fcntl(fd, F_GETFL, 0);
        if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
            close(fd);
            fd = -1;
            continue;
        }
        if (connect(fd, entry->ai_addr, entry->ai_addrlen) == 0) {
            break;
        }
        if (errno != EINPROGRESS || wait_fd(fd, POLLOUT, deadline) != AGENT_OK ||
            getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &error_size) < 0 ||
            error != 0) {
            close(fd);
            fd = -1;
            continue;
        }
        break;
    }
    freeaddrinfo(list);
    return fd;
}

static int send_all(int fd, const void *data, size_t length, uint64_t deadline)
{
    const char *bytes = data;
    size_t offset = 0u;

    while (offset < length) {
        ssize_t count = send(fd, bytes + offset, length - offset, MSG_NOSIGNAL);
        if (count > 0) {
            offset += (size_t)count;
            continue;
        }
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            int rc = wait_fd(fd, POLLOUT, deadline);
            if (rc != AGENT_OK) {
                return rc;
            }
            continue;
        }
        return errno == ETIMEDOUT ? AGENT_ERROR_TIMEOUT : AGENT_ERROR_NETWORK;
    }
    return AGENT_OK;
}

static int read_headers(int fd, char *headers, size_t capacity,
                        uint64_t deadline)
{
    size_t used = 0u;

    while (used + 1u < capacity) {
        ssize_t count = recv(fd, headers + used, 1u, 0);
        if (count == 1) {
            used++;
            if (used >= 4u && memcmp(headers + used - 4u, "\r\n\r\n", 4u) == 0) {
                headers[used] = '\0';
                return AGENT_OK;
            }
            continue;
        }
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            int rc = wait_fd(fd, POLLIN, deadline);
            if (rc != AGENT_OK) {
                return rc;
            }
            continue;
        }
        return errno == ETIMEDOUT ? AGENT_ERROR_TIMEOUT : AGENT_ERROR_NETWORK;
    }
    return AGENT_ERROR_LIMIT;
}

static const char *header_value(const char *headers, const char *name,
                                char *value, size_t value_size)
{
    const char *line = headers;
    size_t name_len = strlen(name);

    while (line && *line) {
        const char *end = strstr(line, "\r\n");
        const char *colon;
        size_t line_len;

        if (!end) {
            return NULL;
        }
        line_len = (size_t)(end - line);
        colon = memchr(line, ':', line_len);
        if (colon && (size_t)(colon - line) == name_len &&
            strncasecmp(line, name, name_len) == 0) {
            const char *start = colon + 1;
            const char *finish = end;
            size_t length;
            while (start < finish && (*start == ' ' || *start == '\t')) start++;
            while (finish > start && (finish[-1] == ' ' || finish[-1] == '\t')) finish--;
            length = (size_t)(finish - start);
            if (length == 0u || length >= value_size) return NULL;
            memcpy(value, start, length);
            value[length] = '\0';
            return value;
        }
        line = end + 2;
    }
    return NULL;
}

static bool contains_chunked(const char *value)
{
    size_t i;

    if (!value) {
        return false;
    }
    for (i = 0u; value[i]; i++) {
        if (tolower((unsigned char)value[i]) == 'c' &&
            strncasecmp(value + i, "chunked", 7u) == 0) {
            return true;
        }
    }
    return false;
}

static int read_body(int fd, char *body, size_t capacity, size_t *length,
                     const char *headers, uint64_t deadline)
{
    char length_text[32];
    unsigned long expected;
    char *end;
    size_t used = 0u;

    *length = 0u;
    if (header_value(headers, "Transfer-Encoding", length_text,
                     sizeof(length_text)) &&
        contains_chunked(length_text)) {
        /* The gateway is required to return Content-Length for the device
         * path. Chunked decoding remains the responsibility of the gateway. */
        return AGENT_ERROR_NETWORK;
    }
    if (!header_value(headers, "Content-Length", length_text,
                      sizeof(length_text))) {
        return AGENT_ERROR_NETWORK;
    }
    errno = 0;
    expected = strtoul(length_text, &end, 10);
    if (errno || end == length_text || *end != '\0' || expected >= capacity) {
        return AGENT_ERROR_LIMIT;
    }
    while (used < (size_t)expected) {
        ssize_t count = recv(fd, body + used, (size_t)expected - used, 0);
        if (count > 0) {
            used += (size_t)count;
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            int rc = wait_fd(fd, POLLIN, deadline);
            if (rc != AGENT_OK) return rc;
        } else {
            return errno == ETIMEDOUT ? AGENT_ERROR_TIMEOUT : AGENT_ERROR_NETWORK;
        }
    }
    body[used] = '\0';
    *length = used;
    return AGENT_OK;
}

int smart_home_gateway_http_post(const agent_http_request_t *request,
                                 agent_http_response_t *response,
                                 void *user_data)
{
    char headers[SMH_GATEWAY_HEADER_SIZE];
    char request_headers[SMH_GATEWAY_HEADER_SIZE];
    char status_text[16];
    char target_port[16];
    char gateway_port[16];
    const char *line_end;
    size_t used = 0u;
    size_t body_length = 0u;
    uint64_t deadline;
    int fd;
    int status;
    int rc;

    (void)user_data;
    if (!request || !response || !request->host || !request->path ||
        !request->port || !response->body || response->body_size < 2u) {
        return AGENT_ERROR_INVALID;
    }
    deadline = now_ms() + (request->timeout_ms ? request->timeout_ms : 30000u);
    snprintf(target_port, sizeof(target_port), "%s", request->port);
    snprintf(gateway_port, sizeof(gateway_port), "%u",
             (unsigned int)CONFIG_SMART_HOME_TRANSPORT_GATEWAY_PORT);
    fd = connect_gateway(CONFIG_SMART_HOME_TRANSPORT_GATEWAY_HOST,
                         gateway_port, deadline);
    if (fd < 0) return AGENT_ERROR_NETWORK;
    used = (size_t)snprintf(request_headers, sizeof(request_headers),
                            "%s %s HTTP/1.1\r\nHost: %s:%s\r\n"
                            "X-Target-Host: %s\r\nX-Target-Port: %s\r\n"
                            "X-Target-Path: %s\r\n"
                            "Connection: close\r\nContent-Length: %zu\r\n",
                            request->method ? request->method : "POST",
                            CONFIG_SMART_HOME_TRANSPORT_GATEWAY_PATH,
                            CONFIG_SMART_HOME_TRANSPORT_GATEWAY_HOST,
                            gateway_port, request->host, target_port,
                            request->path,
                            request->body_size);
    if (used >= sizeof(request_headers)) {
        close(fd);
        return AGENT_ERROR_LIMIT;
    }
    if (request->headers) {
        size_t extra = strlen(request->headers);
        if (used + extra + 2u >= sizeof(request_headers)) {
            close(fd);
            return AGENT_ERROR_LIMIT;
        }
        memcpy(request_headers + used, request->headers, extra);
        used += extra;
    }
    if (used + 2u >= sizeof(request_headers)) {
        close(fd);
        return AGENT_ERROR_LIMIT;
    }
    request_headers[used++] = '\r';
    request_headers[used++] = '\n';
    rc = send_all(fd, request_headers, used, deadline);
    if (rc == AGENT_OK && request->body_size) {
        rc = send_all(fd, request->body, request->body_size, deadline);
    }
    if (rc == AGENT_OK) rc = read_headers(fd, headers, sizeof(headers), deadline);
    if (rc != AGENT_OK) {
        close(fd);
        return rc;
    }
    line_end = strchr(headers, ' ');
    if (!line_end || sscanf(line_end + 1, "%15s", status_text) != 1) {
        close(fd);
        return AGENT_ERROR_NETWORK;
    }
    status = atoi(status_text);
    rc = read_body(fd, response->body, response->body_size,
                   &body_length, headers, deadline);
    close(fd);
    if (rc != AGENT_OK) return rc;
    response->status_code = status;
    response->bytes_written = body_length;
    return AGENT_OK;
}
