/* POSIX-only APIs (kill, socket, ...) need _DEFAULT_SOURCE under -std=c23. */
#define _DEFAULT_SOURCE
#include "test_check.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include "mcpkit/mcpkit.h"

/* ------------------------------------------------------------------ */
/* Mock Streamable HTTP server running in a forked child.            */
/* ------------------------------------------------------------------ */

static const char *hdr_find(const char *s, const char *name) {
    size_t n = strlen(name);
    const char *p = strstr(s, name);
    if (p == NULL) return NULL;
    p += n;
    while (*p == ' ') p++;
    return *p != '\0' ? p : NULL;
}

/* Copies the value of the first "id": literal in a JSON body. */
static void extract_id(const char *body, char *out, size_t cap) {
    const char *p = strstr(body, "\"id\":");
    if (p == NULL) {
        snprintf(out, cap, "null");
        return;
    }
    p += 5;
    while (*p == ' ') p++;
    size_t i = 0;
    while (p[i] != '\0' && p[i] != ',' && p[i] != '}' && i + 1 < cap) {
        out[i] = p[i];
        i++;
    }
    out[i] = '\0';
}

static bool write_all(int fd, const char *data, size_t len) {
    while (len > 0) {
        ssize_t n = write(fd, data, len);
        if (n <= 0) {
            if (errno == EINTR) continue;
            return false;
        }
        data += (size_t)n;
        len -= (size_t)n;
    }
    return true;
}

static void send_response(int conn, int code, const char *extra_hdrs, const char *json_body) {
    char resp[32768];
    int n = snprintf(resp, sizeof(resp), "HTTP/1.1 %d %s\r\n",
                     code, code == 200 ? "OK" : (code == 202 ? "Accepted" : "Not Found"));
    if (json_body != NULL) {
        int m = snprintf(resp + n, sizeof(resp) - (size_t)n,
                         "Content-Type: application/json\r\nContent-Length: %zu\r\n",
                         strlen(json_body));
        if (m > 0) n += m;
    } else {
        int m = snprintf(resp + n, sizeof(resp) - (size_t)n, "Content-Length: 0\r\n");
        if (m > 0) n += m;
    }
    if (extra_hdrs != NULL) {
        int m = snprintf(resp + n, sizeof(resp) - (size_t)n, "%s", extra_hdrs);
        if (m > 0) n += m;
    }
    n += snprintf(resp + n, sizeof(resp) - (size_t)n, "\r\n%s",
                  json_body != NULL ? json_body : "");
    write_all(conn, resp, (size_t)n);
}

static bool read_request(int conn, char *hdr, size_t hcap, char *body, size_t bcap,
                         size_t *body_len) {
    (void)bcap;
    size_t hlen = 0;
    hdr[0] = '\0';
    for (;;) {
        char c;
        ssize_t n = recv(conn, &c, 1, 0);
        if (n <= 0) return false;
        if (hlen + 2 >= hcap) return false;
        hdr[hlen++] = c;
        if (hlen >= 4 && memcmp(hdr + hlen - 4, "\r\n\r\n", 4) == 0) {
            hdr[hlen] = '\0';
            break;
        }
    }
    const char *clp = hdr_find(hdr, "Content-Length:");
    size_t cl = clp != NULL ? strtoull(clp, NULL, 10) : 0;
    *body_len = 0;
    while (*body_len < cl) {
        ssize_t n = recv(conn, body + *body_len, cl - *body_len, 0);
        if (n <= 0) return false;
        *body_len += (size_t)n;
    }
    body[*body_len] = '\0';
    return true;
}

static void handle_conn(int conn) {
    char hdr[16384];
    char body[8192];
    char jsonb[8192];
    char rid[64];
    for (;;) {
        size_t blen = 0;
        if (!read_request(conn, hdr, sizeof(hdr), body, sizeof(body), &blen)) {
            return;
        }
        (void)hdr_find(hdr, "Mcp-Session-Id:");
        extract_id(body, rid, sizeof(rid));
        int n;
        if (strstr(body, "\"initialize\"") != NULL) {
            n = snprintf(jsonb, sizeof(jsonb),
                        "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{"
                        "\"protocolVersion\":\"2025-06-18\","
                        "\"capabilities\":{\"tools\":{\"listChanged\":true}},"
                        "\"serverInfo\":{\"name\":\"mock\",\"version\":\"0.1.0\"}}}",
                        rid);
            if (n > 0) send_response(conn, 200, "Mcp-Session-Id: sess-42\r\n", jsonb);
        } else if (strstr(body, "notifications/initialized") != NULL ||
                   strstr(body, "notifications/") != NULL) {
            send_response(conn, 202, NULL, NULL);
        } else if (strstr(body, "\"ping\"") != NULL) {
            n = snprintf(jsonb, sizeof(jsonb), "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{}}",
                        rid);
            if (n > 0) send_response(conn, 200, NULL, jsonb);
        } else if (strstr(body, "tools/list") != NULL) {
            n = snprintf(jsonb, sizeof(jsonb),
                        "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{"
                        "\"tools\":[{\"name\":\"echo\",\"description\":\"Echo\","
                        "\"inputSchema\":{\"type\":\"object\"}}],\"nextCursor\":null}}",
                        rid);
            if (n > 0) send_response(conn, 200, NULL, jsonb);
        } else if (strstr(body, "tools/call") != NULL) {
            n = snprintf(jsonb, sizeof(jsonb),
                        "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{"
                        "\"content\":[{\"type\":\"text\",\"text\":\"hello http client\"}],"
                        "\"isError\":false}}",
                        rid);
            if (n > 0) send_response(conn, 200, NULL, jsonb);
        } else {
            /* Unknown method, or a request without a session: 404 + JSON body. */
            n = snprintf(jsonb, sizeof(jsonb), "{\"error\":\"no session\"}");
            if (n > 0) send_response(conn, 404, NULL, jsonb);
        }
    }
}

static void child_main(int lfd) {
    for (;;) {
        int conn = accept(lfd, NULL, NULL);
        if (conn < 0) break;
        handle_conn(conn);
        close(conn);
    }
    _exit(0);
}

int main(void) {
    /* Listening socket on an ephemeral loopback port */
    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(lfd >= 0);
    int one = 1;
    CHECK(setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)) == 0);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa.sin_port = 0;
    CHECK(bind(lfd, (struct sockaddr *)&sa, sizeof(sa)) == 0);
    CHECK(listen(lfd, 8) == 0);
    struct sockaddr_in bound;
    socklen_t sl = sizeof(bound);
    CHECK(getsockname(lfd, (struct sockaddr *)&bound, &sl) == 0);
    uint16_t port = ntohs(bound.sin_port);

    pid_t pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        child_main(lfd);
    }
    close(lfd);  /* parent side */

    mcp_context_t *ctx = mcp_context_create(NULL);
    CHECK(ctx != NULL);

    /* ---- (a) full client round-trip over the built-in HTTP transport ---- */
    mcp_http_client_opts_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.host = "127.0.0.1";
    opts.port = port;
    mcp_transport_t *tr = mcp_http_client_create(ctx, &opts);
    CHECK(tr != NULL);
    mcp_client_t *client = mcp_client_create(ctx, tr);
    CHECK(client != NULL);
    mcp_status_t st =
        mcp_client_connect_ex(ctx, client, MCP_CLIENT_LIFECYCLE_INITIALIZE, "probe", "0.1",
                              "2025-06-18");
    CHECK(st == MCP_OK);
    CHECK(mcp_client_ping(ctx, client) == MCP_OK);

    mcp_json_value_t *tools = NULL;
    CHECK(mcp_client_list_tools(ctx, client, &tools) == MCP_OK);
    const mcp_json_value_t *arr = tools != NULL ? mcp_json_object_get(ctx, tools, "tools") : NULL;
    CHECK(arr != NULL && mcp_json_array_size(ctx, arr) == 1);
    mcp_json_destroy(ctx, tools);

    char *text = NULL;
    bool is_error = true;
    CHECK(mcp_client_call_tool_text(ctx, client, "echo", "{\"text\":\"hi\"}", &text, &is_error)
          == MCP_OK);
    CHECK(text != NULL && is_error == false);
    CHECK(text != NULL && strcmp(text, "hello http client") == 0);
    if (text != NULL) mcp_free(ctx, text);
    mcp_client_destroy(ctx, client);
    /* Teardown: stop + free the backend and the wrapper. */
    mcp_http_client_destroy(ctx, tr);

    /* ---- (b) HTTP 404 -> synthesized JSON-RPC error response ---- */
    mcp_transport_t *t2 = mcp_http_client_create(ctx, &opts);
    CHECK(t2 != NULL);
    CHECK(mcp_transport_start(ctx, t2) == MCP_OK);
    /* An unknown method makes the mock return 404 + a JSON body. */
    const char *call =
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"resources/unknown\"}";
    CHECK(mcp_transport_send(ctx, t2, call, strlen(call)) == MCP_OK);
    char *line = NULL;
    CHECK(mcp_transport_recv(ctx, t2, &line) == MCP_OK);
    CHECK(line != NULL && strstr(line, "\"id\":9") != NULL);
    CHECK(line != NULL && strstr(line, "-32000") != NULL);
    CHECK(line != NULL && strstr(line, "HTTP 404") != NULL);
    mcp_json_free_string(ctx, line);
    mcp_http_client_destroy(ctx, t2);

    mcp_context_destroy(ctx);
    kill(pid, SIGKILL);
    int wstatus = 0;
    CHECK(waitpid(pid, &wstatus, 0) == pid);
    printf("test_http_client: all checks passed\n");
    return 0;
}
