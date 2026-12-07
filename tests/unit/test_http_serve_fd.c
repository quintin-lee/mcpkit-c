#include "test_check.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <poll.h>
#include <unistd.h>

#include "mcpkit/mcpkit.h"

static mcp_status_t echo_handler(mcp_context_t *ctx, mcp_session_t *session,
                                 const mcp_json_value_t *args, void *user_data,
                                 mcp_json_value_t **result_out) {
    (void)session;
    (void)user_data;
    const mcp_json_value_t *text = mcp_json_object_get(ctx, args, "text");
    const char *s = NULL;
    if (text == NULL || mcp_json_string_value(ctx, text, &s) != MCP_OK) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *result = mcp_json_object_new(ctx);
    mcp_json_value_t *stv = mcp_json_string_new(ctx, s);
    if (result == NULL || stv == NULL
        || mcp_json_object_set(ctx, result, "echo", stv) != MCP_OK) {
        mcp_json_destroy(ctx, stv);
        mcp_json_destroy(ctx, result);
        return MCP_ERR_NOMEM;
    }
    *result_out = result;
    return MCP_OK;
}

static mcp_server_t *make_server(mcp_context_t *ctx) {
    mcp_server_t *srv = mcp_server_create(ctx, "httpsrv", "0.1.0");
    CHECK(srv != NULL);
    mcp_json_value_t *schema = mcp_schema_object_new(ctx);
    CHECK(schema != NULL);
    CHECK(mcp_schema_add_property(ctx, schema, "text", mcp_schema_string_new(ctx))
          == MCP_OK);
    CHECK(mcp_schema_add_required(ctx, schema, "text") == MCP_OK);
    CHECK(mcp_server_add_tool(ctx, srv, mcp_tool_new(ctx, "echo", "Echo", schema,
                                                       echo_handler, NULL))
          == MCP_OK);
    return srv;
}

static const char *kInitBody =
    "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{"
    "\"protocolVersion\":\"2025-06-18\",\"capabilities\":{},"
    "\"clientInfo\":{\"name\":\"h\",\"version\":\"0.1.0\"}}}";
static const char *kNotifBody = "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}";
static const char *kCallBody =
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\","
    "\"params\":{\"name\":\"echo\",\"arguments\":{\"text\":\"hi fd\"}}}";

static const char *make_post(const char *body, const char *sid, char *buf, size_t cap) {
    int n;
    if (sid != NULL) {
        n = snprintf(buf, cap,
                     "POST /mcp HTTP/1.1\r\nContent-Length: %zu\r\n"
                     "Content-Type: application/json\r\nMcp-Session-Id: %s\r\n\r\n%s",
                     strlen(body), sid, body);
    } else {
        n = snprintf(buf, cap,
                     "POST /mcp HTTP/1.1\r\nContent-Length: %zu\r\n"
                     "Content-Type: application/json\r\n\r\n%s",
                     strlen(body), body);
    }
    CHECK(n > 0 && (size_t)n < cap);
    return buf;
}

static void write_all(int fd, const char *data, size_t len) {
    while (len > 0) {
        ssize_t n = write(fd, data, len);
        CHECK(n > 0);
        data += n;
        len -= (size_t)n;
    }
}

/* Accumulates data on fd until it has been silent for 150 ms. The serve
   loop writes each response in a few chunks, so 150 ms of silence means
   the response is complete. */
static size_t read_avail(int fd, char *buf, size_t cap) {
    size_t total = 0;
    struct pollfd pfd;
    for (;;) {
        memset(&pfd, 0, sizeof(pfd));
        pfd.fd = fd;
        pfd.events = POLLIN;
        int r = poll(&pfd, 1, 150);
        if (r <= 0) break;  /* idle or error: response is complete */
        ssize_t n = recv(fd, buf + total, cap - total, 0);
        if (n <= 0) break;
        total += (size_t)n;
        if (total == cap) break;
    }
    return total;
}

int main(void) {
    mcp_context_t *ctx = mcp_context_create(NULL);
    CHECK(ctx != NULL);
    mcp_server_t *srv = make_server(ctx);

    /* (a) full serve loop on a real fd: the serve loop runs in a child
       process; init + notify + call, clean EOF ends the loop with MCP_OK */
    {
        int sv[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
        pid_t pid = fork();
        CHECK(pid >= 0);
        if (pid == 0) {
            close(sv[0]);
            mcp_status_t cst = mcp_http_serve_fd(ctx, srv, sv[1]);
            close(sv[1]);
            _exit(cst == MCP_OK ? 0 : 1);
        }
        close(sv[1]);

        char b1[2048], b2[2048], b3[2048], resp[65536];
        const char *init = make_post(kInitBody, NULL, b1, sizeof(b1));
        const char *notif = make_post(kNotifBody, "sess-1", b2, sizeof(b2));
        const char *call = make_post(kCallBody, "sess-1", b3, sizeof(b3));

        write_all(sv[0], init, strlen(init));
        size_t total = read_avail(sv[0], resp, sizeof(resp));
        CHECK(total > 0 && strncmp(resp, "HTTP/1.1 200 OK", 15) == 0);
        CHECK(strstr(resp, "2025-06-18") != NULL);
        memset(resp, 0, sizeof(resp));

        write_all(sv[0], notif, strlen(notif));
        total = read_avail(sv[0], resp, sizeof(resp));
        CHECK(total > 0 && strstr(resp, "202 Accepted") != NULL);
        memset(resp, 0, sizeof(resp));

        write_all(sv[0], call, strlen(call));
        total = read_avail(sv[0], resp, sizeof(resp));
        CHECK(total > 0 && strstr(resp, "\"hi fd\"") != NULL);

        close(sv[0]);  /* EOF terminates the child's serve loop */
        int status = 0;
        CHECK(waitpid(pid, &status, 0) == pid);
        CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }

    /* (b) read timeout on an idle fd */
    {
        int sv[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
        mcp_http_io_t io;
        mcp_http_io_posix_t ps;
        memset(&io, 0, sizeof(io));
        mcp_http_io_posix_init(&io, &ps, sv[0]);
        mcp_http_io_posix_set_timeout(&ps, 50, 50);
        char rb[16];
        size_t n = (size_t)-1;
        mcp_status_t st = io.read(ctx, io.user, rb, sizeof(rb), &n);
        CHECK(st == MCP_ERR_TIMEOUT);
        close(sv[0]);
        close(sv[1]);
    }

    /* (c) invalid arguments */
    {
        mcp_http_io_t io;
        mcp_http_io_posix_t ps;
        memset(&io, 0, sizeof(io));
        mcp_http_io_posix_init(&io, &ps, -1);
        CHECK(io.read(ctx, io.user, (char *)"\0", 1, &(size_t){0}) == MCP_ERR_INVALID_ARGUMENT);
        CHECK(io.write(ctx, io.user, "x", 1) == MCP_ERR_INVALID_ARGUMENT);
        mcp_http_io_posix_init(NULL, &ps, 0);      /* NULL io: no-op */
        mcp_http_io_posix_set_timeout(NULL, 1, 1); /* NULL state: no-op */
    }

    mcp_server_destroy(ctx, srv);
    mcp_context_destroy(ctx);
    printf("test_http_serve_fd: all checks passed\n");
    return 0;
}
