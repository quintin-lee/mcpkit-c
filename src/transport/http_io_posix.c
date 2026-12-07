/**
 * @file http_io_posix.c
 * @brief POSIX file-descriptor backend for the Streamable HTTP serve loop.
 */
#define _POSIX_C_SOURCE 200809L

#include "mcpkit/transport/http_io_posix.h"

#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static mcp_status_t wait_fd(int fd, short events, uint64_t timeout_ms) {
    struct pollfd pfd;
    memset(&pfd, 0, sizeof(pfd));
    pfd.fd = fd;
    pfd.events = events;
    int to = -1;
    if (timeout_ms > 0) {
        to = timeout_ms > (uint64_t)INT_MAX ? INT_MAX : (int)timeout_ms;
    }
    for (;;) {
        int r = poll(&pfd, 1, to);
        if (r > 0) return MCP_OK;
        if (r == 0) return MCP_ERR_TIMEOUT;
        if (errno == EINTR) continue;
        return MCP_ERR_IO;
    }
}

static mcp_status_t posix_http_read(mcp_context_t *ctx, void *user, char *buf,
                                    size_t cap, size_t *n_out) {
    (void)ctx;
    if (n_out == NULL) return MCP_ERR_INVALID_ARGUMENT;
    *n_out = 0;
    mcp_http_io_posix_t *b = (mcp_http_io_posix_t *)user;
    if (b == NULL || b->fd < 0 || buf == NULL || cap == 0) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_status_t st = wait_fd(b->fd, POLLIN, b->read_timeout_ms);
    if (st != MCP_OK) return st;
    for (;;) {
        ssize_t n = recv(b->fd, buf, cap, 0);
        if (n > 0) {
            *n_out = (size_t)n;
            return MCP_OK;
        }
        if (n == 0) return MCP_OK;  /* peer closed: clean EOF */
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            st = wait_fd(b->fd, POLLIN, b->read_timeout_ms);
            if (st != MCP_OK) return st;
            continue;
        }
        return MCP_ERR_IO;
    }
}

static mcp_status_t posix_http_write(mcp_context_t *ctx, void *user,
                                     const char *data, size_t len) {
    (void)ctx;
    mcp_http_io_posix_t *b = (mcp_http_io_posix_t *)user;
    if (b == NULL || b->fd < 0 || (data == NULL && len > 0)) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    size_t off = 0;
    while (off < len) {
        mcp_status_t st = wait_fd(b->fd, POLLOUT, b->write_timeout_ms);
        if (st != MCP_OK) return st;
        ssize_t n = send(b->fd, data + off, len - off, MSG_NOSIGNAL);
        if (n > 0) {
            off += (size_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) continue;
        return MCP_ERR_IO;  /* n == 0: peer closed */
    }
    return MCP_OK;
}

void mcp_http_io_posix_init(mcp_http_io_t *io, mcp_http_io_posix_t *state, int fd) {
    if (io == NULL || state == NULL) return;
    state->fd = fd;
    state->read_timeout_ms = 0;
    state->write_timeout_ms = 0;
    io->user = state;
    io->read = posix_http_read;
    io->write = posix_http_write;
}

void mcp_http_io_posix_set_timeout(mcp_http_io_posix_t *state,
                                   uint64_t read_ms, uint64_t write_ms) {
    if (state == NULL) return;
    state->read_timeout_ms = read_ms;
    state->write_timeout_ms = write_ms;
}

mcp_status_t mcp_http_serve_fd(mcp_context_t *ctx, mcp_server_t *server, int fd) {
    mcp_http_io_t io;
    mcp_http_io_posix_t state;
    memset(&io, 0, sizeof(io));
    mcp_http_io_posix_init(&io, &state, fd);
    return mcp_http_serve(ctx, server, &io);
}
