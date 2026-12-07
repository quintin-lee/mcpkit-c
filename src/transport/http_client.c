/**
 * @file http_client.c
 * @brief Built-in Streamable HTTP client transport (POSIX socket, optional TLS).
 *
 * Request/response contract (see mcp_http_client.h): `send` posts the
 * JSON-RPC body and synchronously consumes the HTTP response, stashing the
 * deliverable JSON-RPC messages; `recv` pops stashed messages.
 */
#define _POSIX_C_SOURCE 200809L
#include "mcpkit/transport/http_client.h"

#include <errno.h>
#include <limits.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "internals.h"
#include "mcpkit/core/context.h"
#include "mcpkit/core/types.h"

#ifdef MCPKIT_HTTP_CLIENT_TLS
#include <openssl/ssl.h>
#endif

#define MAX_REASON 128
#define ERROR_EXCERPT_MAX 200

typedef struct mcp_http_client_backend {
    int          fd;
    const char *host;
    uint16_t    port;
    char       *path;
    char       *extra_headers;
    bool        tls;
    char       *session_id;  /* owned; captured from Mcp-Session-Id */

    /* Stashed, fully consumed HTTP responses as JSON-RPC messages */
    char  **stash;
    size_t stash_len;
    size_t stash_cap;

#ifdef MCPKIT_HTTP_CLIENT_TLS
    SSL *ssl;
#endif
} mcp_http_client_backend_t;

static const mcp_allocator_t *alloc_of(mcp_context_t *ctx) {
    return ctx != NULL ? mcp_context_allocator(ctx) : mcp_default_allocator();
}

/* Case-insensitive "name: value" header lookup. Returns the value start
   (skipping leading spaces) or NULL. */
static const char *hdr_value(const char *line, const char *name) {
    size_t n = strlen(name);
    if (strlen(line) < n) return NULL;
    for (size_t i = 0; i < n; i++) {
        char c = line[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        char m = name[i];
        if (m >= 'a' && m <= 'z') m = (char)(m - 32);
        if (c != m) return NULL;
    }
    const char *v = line + n;
    while (*v == ' ') v++;
    return *v != '\0' ? v : NULL;
}

static mcp_status_t wait_readable(int fd, uint64_t timeout_ms) {
    struct pollfd pfd;
    memset(&pfd, 0, sizeof(pfd));
    pfd.fd = fd;
    pfd.events = POLLIN;
    int to = timeout_ms != 0 ? (timeout_ms > (uint64_t)INT_MAX ? INT_MAX : (int)timeout_ms)
                             : -1;
    for (;;) {
        int r = poll(&pfd, 1, to);
        if (r > 0) return MCP_OK;
        if (r == 0) return timeout_ms != 0 ? MCP_ERR_TIMEOUT : MCP_ERR_IO;
        if (errno == EINTR) continue;
        return MCP_ERR_IO;
    }
}

static mcp_status_t read_some(mcp_context_t *ctx, mcp_http_client_backend_t *b,
                              char *buf, size_t cap, size_t *n_out, uint64_t read_ms) {
#ifdef MCPKIT_HTTP_CLIENT_TLS
    if (b->tls) {
        int n = SSL_read(b->ssl, buf, (int)cap);
        if (n > 0) {
            *n_out = (size_t)n;
            return MCP_OK;
        }
        if (n == 0) return MCP_OK;  /* clean EOF: *n_out stays 0 */
        int e = SSL_get_error(b->ssl, n);
        if (e == SSL_ERROR_WANT_READ || e == SSL_ERROR_WANT_WRITE) {
            mcp_status_t st = wait_readable(b->fd, read_ms);
            if (st != MCP_OK) return st;
            return read_some(ctx, b, buf, cap, n_out, read_ms);
        }
        return MCP_ERR_IO;
    }
#endif
    *n_out = 0;
    mcp_status_t st = wait_readable(b->fd, read_ms);
    if (st != MCP_OK) return st;
    ssize_t n = recv(b->fd, buf, cap, 0);
    if (n > 0) {
        *n_out = (size_t)n;
        return MCP_OK;
    }
    if (n == 0) return MCP_OK;  /* clean EOF */
    if (errno == EINTR) return read_some(ctx, b, buf, cap, n_out, read_ms);
    return MCP_ERR_IO;
}

/* Growable byte buffer (ctx allocator). */
typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} buf_t;

static mcp_status_t buf_append(mcp_context_t *ctx, buf_t *b, const char *s, size_t n) {
    if (n == 0) return MCP_OK;
    const mcp_allocator_t *a = alloc_of(ctx);
    if (b->len + n + 1 > b->cap) {
        size_t ncap = b->cap ? b->cap : 512;
        while (b->len + n + 1 > ncap) ncap *= 2;
        char *nd = a->realloc_fn(b->data, ncap, a->userdata);
        if (nd == NULL) return MCP_ERR_NOMEM;
        b->data = nd;
        b->cap = ncap;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return MCP_OK;
}

static void buf_free(mcp_context_t *ctx, buf_t *b) {
    if (b->data != NULL) alloc_of(ctx)->free_fn(b->data, alloc_of(ctx)->userdata);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

/* Copies `s` into a new owned string via the ctx allocator. */
static char *copy_str(mcp_context_t *ctx, const char *s, size_t n) {
    const mcp_allocator_t *a = alloc_of(ctx);
    char *out = a->malloc_fn(n + 1, a->userdata);
    if (out == NULL) return NULL;
    memcpy(out, s, n);
    out[n] = '\0';
    return out;
}

/* Stash one JSON-RPC message. */
static mcp_status_t stash_push(mcp_context_t *ctx, mcp_http_client_backend_t *b,
                              const char *msg, size_t n) {
    if (b->stash_len + 1 > b->stash_cap) {
        size_t ncap = b->stash_cap ? b->stash_cap * 2 : 4;
        char **ns = alloc_of(ctx)->realloc_fn(b->stash, ncap * sizeof(char *),
                                               alloc_of(ctx)->userdata);
        if (ns == NULL) return MCP_ERR_NOMEM;
        b->stash = ns;
        b->stash_cap = ncap;
    }
    char *s = copy_str(ctx, msg, n);
    if (s == NULL) return MCP_ERR_NOMEM;
    b->stash[b->stash_len++] = s;
    return MCP_OK;
}

/* Replace the session id (owned). */
static mcp_status_t set_session(mcp_context_t *ctx, mcp_http_client_backend_t *b,
                               const char *sid, size_t n) {
    if (b->session_id != NULL) {
        alloc_of(ctx)->free_fn(b->session_id, alloc_of(ctx)->userdata);
        b->session_id = NULL;
    }
    if (n == 0) return MCP_OK;
    b->session_id = copy_str(ctx, sid, n);
    return b->session_id != NULL ? MCP_OK : MCP_ERR_NOMEM;
}

/*
 * Parse the raw JSON body for a top-level "id" literal (the value text,
 * e.g. `42` or `"abc"`).  Returns an owned copy, or NULL for requests
 * without an id (notifications).  Only the first occurrence is scanned,
 * which matches mcpkit's own serializer layout.
 */
static char *extract_id(mcp_context_t *ctx, const char *body, size_t n) {
    /* Find "id": — scan for the quoted key followed by a colon.
       Matches mcpkit's own serializer layout (first occurrence). */
    size_t i = 0;
    while (i + 4 <= n) {
        if (memcmp(body + i, "\"id\":", 5) != 0) {
            i++;
            continue;
        }
        size_t start = i + 5;
        while (start < n && body[start] == ' ') start++;
        size_t end = start;
        if (body[end] == '"') {
            /* string id: copy the whole quoted literal */
            end = start + 1;
            while (end < n && (body[end] != '"' || body[end - 1] == '\\')) end++;
            if (end >= n) return NULL;
            end++;
        } else {
            while (end < n && body[end] != ',' && body[end] != '}' && body[end] != ' ') end++;
        }
        if (end == start) return NULL;
        return copy_str(ctx, body + start, end - start);
    }
    return NULL;
}

static mcp_status_t http_send(mcp_context_t *ctx, mcp_transport_t *t,
                              const char *body, size_t body_len) {
    if (t == NULL || (body == NULL && body_len > 0)) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_http_client_backend_t *b = mcp_transport_backend(ctx, t);
    if (b == NULL || b->fd < 0) {
        return MCP_ERR_IO;
    }
    uint64_t read_ms = 0, write_ms = 0;
    mcp_transport_get_timeout(ctx, t, &read_ms, &write_ms);
    const mcp_allocator_t *a = alloc_of(ctx);

    /* ---- build the request ---- */
    buf_t req = {0};
    char tmp[64];
    size_t off_req;
    int n = snprintf(tmp, sizeof(tmp), "POST %s HTTP/1.1\r\n", b->path);
    if (n <= 0) return MCP_ERR_IO;
    mcp_status_t rst = MCP_OK;
    rst = buf_append(ctx, &req, tmp, (size_t)n);
    n = snprintf(tmp, sizeof(tmp), "Host: %s:%u\r\n", b->host, b->port);
    rst = rst == MCP_OK ? buf_append(ctx, &req, tmp, (size_t)n) : rst;
    rst = rst == MCP_OK
              ? buf_append(ctx, &req, "Content-Type: application/json\r\n",
                           strlen("Content-Type: application/json\r\n"))
              : rst;
    rst = rst == MCP_OK
              ? buf_append(ctx, &req, "Accept: application/json, text/event-stream\r\n",
                           strlen("Accept: application/json, text/event-stream\r\n"))
              : rst;
    if (b->session_id != NULL) {
        n = snprintf(tmp, sizeof(tmp), "Mcp-Session-Id: %s\r\n", b->session_id);
        rst = rst == MCP_OK ? buf_append(ctx, &req, tmp, (size_t)n) : rst;
    }
    if (b->extra_headers != NULL) {
        rst = rst == MCP_OK
                  ? buf_append(ctx, &req, b->extra_headers,
                               strlen(b->extra_headers))
                  : rst;
    }
    n = snprintf(tmp, sizeof(tmp), "Content-Length: %zu\r\n\r\n", body_len);
    rst = rst == MCP_OK ? buf_append(ctx, &req, tmp, (size_t)n) : rst;
    rst = rst == MCP_OK ? buf_append(ctx, &req, body, body_len) : rst;
    if (rst != MCP_OK) {
        buf_free(ctx, &req);
        return rst;
    }

    /* ---- write the request ---- */
    off_req = 0;
    while (off_req < req.len) {
        ssize_t w = send(b->fd, req.data + off_req, req.len - off_req, MSG_NOSIGNAL);
        if (w > 0) {
            off_req += (size_t)w;
            continue;
        }
        if (w < 0 && errno == EINTR) continue;
        buf_free(ctx, &req);
        return MCP_ERR_IO;
    }
    buf_free(ctx, &req);
    (void)write_ms;

    /* ---- read + consume the response ---- */
    char *req_id = extract_id(ctx, body, body_len);
    buf_t resp = {0};
    int  http_code = 0;
    char reason[MAX_REASON];
    memset(reason, 0, sizeof(reason));
    bool is_sse = false;
    size_t content_length = 0;
    bool  have_cl = false;

    /* status line */
    for (;;) {
        buf_t lbuf = {0};
        for (;;) {
            char c;
            size_t c_n = 0;
            mcp_status_t st = read_some(ctx, b, &c, 1, &c_n, read_ms);
            if (st != MCP_OK) {
                buf_free(ctx, &lbuf);
                return st == MCP_ERR_TIMEOUT ? st : MCP_ERR_IO;
            }
            if (c_n == 0) {
                /* EOF before a full status line */
                if (lbuf.len == 0) return MCP_ERR_IO;
                break;
            }
            buf_append(ctx, &lbuf, &c, 1);
            if (c == '\n') break;
            if (lbuf.len >= 512) { buf_free(ctx, &lbuf); return MCP_ERR_PROTOCOL; }
        }
        if (lbuf.len == 0) return MCP_ERR_IO;
        /* strip trailing \r\n */
        size_t ll = lbuf.len;
        while (ll > 0 && (lbuf.data[ll - 1] == '\n' || lbuf.data[ll - 1] == '\r')) ll--;
        lbuf.data[ll] = '\0';
        if (sscanf(lbuf.data, "%*[^ ] %11d %127[^\r\n]", &http_code, reason) != 2) {
            buf_free(ctx, &lbuf);
            return MCP_ERR_PROTOCOL;
        }
        buf_free(ctx, &lbuf);
        if (http_code >= 100 && http_code < 200) continue;  /* interim */
        break;
    }

    /* headers */
    for (;;) {
        buf_t lbuf = {0};
        bool eof = false;
        for (;;) {
            char c;
            size_t c_n = 0;
            mcp_status_t st = read_some(ctx, b, &c, 1, &c_n, read_ms);
            if (st != MCP_OK) { buf_free(ctx, &lbuf); return st; }
            if (c_n == 0) { eof = true; break; }
            buf_append(ctx, &lbuf, &c, 1);
            if (c == '\n') break;
        }
        if (eof && lbuf.len == 0) break;
        size_t ll = lbuf.len;
        while (ll > 0 && (lbuf.data[ll - 1] == '\n' || lbuf.data[ll - 1] == '\r')) ll--;
        lbuf.data[ll] = '\0';
        if (ll == 0) {
            buf_free(ctx, &lbuf);
            break;  /* blank line: headers done */
        }
        const char *cl = hdr_value(lbuf.data, "Content-Length:");
        if (cl != NULL) {
            content_length = strtoull(cl, NULL, 10);
            have_cl = true;
        }
        const char *ct = hdr_value(lbuf.data, "Content-Type:");
        if (ct != NULL && strstr(ct, "text/event-stream") != NULL) is_sse = true;
        const char *sid = hdr_value(lbuf.data, "Mcp-Session-Id:");
        if (sid != NULL) {
            size_t sn = strlen(sid);
            if (set_session(ctx, b, sid, sn) != MCP_OK) {
                buf_free(ctx, &lbuf);
                return MCP_ERR_NOMEM;
            }
        }
        buf_free(ctx, &lbuf);
    }

    /* body */
    if (http_code >= 400) {
        /* Drain up to content-length bytes (or EOF) for the excerpt. */
        if (have_cl) {
            size_t n = content_length;
            if (n > 2048) n = 2048;
            size_t got = 0;
            while (got < n) {
                char tmpbuf[256];
                size_t c_n = 0;
                mcp_status_t st = read_some(ctx, b, tmpbuf, sizeof(tmpbuf), &c_n,
                                             read_ms);
                if (st != MCP_OK) break;
                if (c_n == 0) break;
                buf_append(ctx, &resp, tmpbuf, c_n);
                got += c_n;
            }
        }
        /* Synthesize a JSON-RPC error response. */
        buf_t err = {0};
        mcp_status_t est = MCP_OK;
        const char *id = req_id != NULL ? req_id : "null";
        size_t ex = resp.len > ERROR_EXCERPT_MAX ? ERROR_EXCERPT_MAX : resp.len;
        est = buf_append(ctx, &err, "{\"jsonrpc\":\"2.0\",\"id\":",
                         strlen("{\"jsonrpc\":\"2.0\",\"id\":"));
        est = est == MCP_OK ? buf_append(ctx, &err, id, strlen(id)) : est;
        est = est == MCP_OK
                  ? buf_append(ctx, &err,
                               ",\"error\":{\"code\":-32000,\"message\":\"HTTP ",
                               strlen(",\"error\":{\"code\":-32000,\"message\":\"HTTP "))
                  : est;
        char hdr[96];
        int hn = snprintf(hdr, sizeof(hdr), "%d %s", http_code, reason);
        if (hn > 0) est = est == MCP_OK ? buf_append(ctx, &err, hdr, (size_t)hn) : est;
        est = est == MCP_OK ? buf_append(ctx, &err, ": ", 2) : est;
        for (size_t i = 0; i < ex && est == MCP_OK; i++) {
            char c = resp.data[i];
            if (c == '"' || c == '\\') {
                est = buf_append(ctx, &err, "\\", 1);
                est = est == MCP_OK ? buf_append(ctx, &err, &c, 1) : est;
            } else if ((unsigned char)c >= 0x20) {
                est = buf_append(ctx, &err, &c, 1);
            }
        }
        est = est == MCP_OK ? buf_append(ctx, &err, "\"}}", 3) : est;
        mcp_status_t st = est == MCP_OK ? stash_push(ctx, b, err.data, err.len)
                                        : est;
        buf_free(ctx, &err);
        buf_free(ctx, &resp);
        if (req_id != NULL) a->free_fn(req_id, a->userdata);
        return st;
    }

    if (is_sse) {
        /* Read the whole stream until EOF, then split into data events. */
        buf_t stream = {0};
        for (;;) {
            char tmp[4096];
            size_t c_n = 0;
            mcp_status_t st = read_some(ctx, b, tmp, sizeof(tmp), &c_n, read_ms);
            if (st != MCP_OK) {
                buf_free(ctx, &stream);
                buf_free(ctx, &resp);
                return st == MCP_ERR_TIMEOUT ? st : MCP_ERR_IO;
            }
            if (c_n == 0) break;  /* EOF */
            buf_append(ctx, &stream, tmp, c_n);
        }
        /* Parse SSE: data: lines, blank-line terminated, multiline data
           joined with '\n' per the SSE spec.  CRLF is normalized first. */
        {
            size_t j = 0;
            for (size_t k = 0; k < stream.len; k++) {
                if (stream.data[k] == '\r') continue;  /* drop CRLF/CR */
                stream.data[j++] = stream.data[k];
            }
            stream.len = j;
            stream.data[j] = '\0';
        }
        const char *p = stream.data;
        const char *pend = p + stream.len;
        while (p < pend) {
            const char *blank = strstr(p, "\n\n");
            size_t block_len = blank != NULL ? (size_t)(blank - p)
                                             : (size_t)(pend - p);
            buf_t ev = {0};
            const char *lp = p;
            const char *lend = p + block_len;
            while (lp < lend) {
                const char *nl = memchr(lp, '\n', (size_t)(lend - lp));
                if (nl == NULL) nl = lend;
                size_t ll = (size_t)(nl - lp);
                if (ll >= 5 && memcmp(lp, "data:", 5) == 0) {
                    size_t off = 5;
                    while (off < ll && lp[off] == ' ') off++;
                    if (ev.len > 0) buf_append(ctx, &ev, "\n", 1);
                    buf_append(ctx, &ev, lp + off, ll - off);
                }
                lp = nl + 1;
            }
            if (ev.len > 0) {
                mcp_status_t st = stash_push(ctx, b, ev.data, ev.len);
                buf_free(ctx, &ev);
                if (st != MCP_OK) {
                    buf_free(ctx, &stream);
                    buf_free(ctx, &resp);
                    if (req_id != NULL) a->free_fn(req_id, a->userdata);
                    return st;
                }
            } else {
                buf_free(ctx, &ev);
            }
            if (blank == NULL) break;
            p = blank + 2;
        }
        buf_free(ctx, &stream);
        buf_free(ctx, &resp);
        if (req_id != NULL) a->free_fn(req_id, a->userdata);
        return MCP_OK;
    }

    /* application/json body: exactly content-length bytes */
    if (have_cl && content_length > 0) {
        size_t got = 0;
        while (got < content_length) {
            char tmp[4096];
            size_t c_n = 0;
            mcp_status_t st = read_some(ctx, b, tmp, sizeof(tmp), &c_n, read_ms);
            if (st != MCP_OK) {
                buf_free(ctx, &resp);
                if (req_id != NULL) a->free_fn(req_id, a->userdata);
                return st == MCP_ERR_TIMEOUT ? st : MCP_ERR_IO;
            }
            if (c_n == 0) break;  /* early EOF */
            buf_append(ctx, &resp, tmp, c_n);
            got += c_n;
        }
        if (resp.len > 0) {
            mcp_status_t st = stash_push(ctx, b, resp.data, resp.len);
            buf_free(ctx, &resp);
            if (req_id != NULL) a->free_fn(req_id, a->userdata);
            return st;
        }
        /* 202 / empty: nothing to deliver */
        buf_free(ctx, &resp);
        if (req_id != NULL) a->free_fn(req_id, a->userdata);
        return MCP_OK;
    }

    buf_free(ctx, &resp);
    if (req_id != NULL) a->free_fn(req_id, a->userdata);
    return MCP_OK;
}

static mcp_status_t http_recv(mcp_context_t *ctx, mcp_transport_t *t, char **line_out) {
    if (t == NULL || line_out == NULL) return MCP_ERR_INVALID_ARGUMENT;
    mcp_http_client_backend_t *b = mcp_transport_backend(ctx, t);
    if (b == NULL || b->fd < 0) return MCP_ERR_IO;
    if (b->stash_len == 0) return MCP_ERR_IO;  /* no pending response */
    *line_out = b->stash[0];
    b->stash[0] = NULL;
    b->stash_len--;
    memmove(b->stash, b->stash + 1, b->stash_len * sizeof(char *));
    return MCP_OK;
}

static mcp_status_t http_start(mcp_context_t *ctx, mcp_transport_t *t) {
    if (t == NULL) return MCP_ERR_INVALID_ARGUMENT;
    mcp_http_client_backend_t *b = mcp_transport_backend(ctx, t);
    if (b == NULL) return MCP_ERR_INVALID_ARGUMENT;
    if (b->fd >= 0) return MCP_OK;  /* already connected */

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *res = NULL;
    char portstr[16];
    snprintf(portstr, sizeof(portstr), "%u", b->port);
    if (getaddrinfo(b->host, portstr, &hints, &res) != 0 || res == NULL) {
        return MCP_ERR_IO;
    }
    int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (fd < 0) {
        freeaddrinfo(res);
        return MCP_ERR_IO;
    }
    if (connect(fd, res->ai_addr, res->ai_addrlen) != 0) {
        freeaddrinfo(res);
        close(fd);
        return MCP_ERR_IO;
    }
    freeaddrinfo(res);
    b->fd = fd;

#ifdef MCPKIT_HTTP_CLIENT_TLS
    if (b->tls) {
        SSL_CTX *sctx = SSL_CTX_new(TLS_method());
        if (sctx == NULL) {
            close(fd);
            b->fd = -1;
            return MCP_ERR_IO;
        }
        SSL *ssl = SSL_new(sctx);
        if (ssl == NULL) {
            SSL_CTX_free(sctx);
            close(fd);
            b->fd = -1;
            return MCP_ERR_IO;
        }
        SSL_set_fd(ssl, fd);
        if (SSL_connect(ssl) != 1) {
            SSL_free(ssl);
            SSL_CTX_free(sctx);
            close(fd);
            b->fd = -1;
            return MCP_ERR_IO;
        }
        b->ssl = ssl;
    }
#else
    if (b->tls) {
        close(fd);
        b->fd = -1;
        return MCP_ERR_UNSUPPORTED;  /* TLS not built in */
    }
#endif
    return MCP_OK;
}

static mcp_status_t http_stop(mcp_context_t *ctx, mcp_transport_t *t) {
    if (t == NULL) return MCP_ERR_INVALID_ARGUMENT;
    mcp_http_client_backend_t *b = mcp_transport_backend(ctx, t);
    if (b == NULL || b->fd < 0) return MCP_OK;
#ifdef MCPKIT_HTTP_CLIENT_TLS
    if (b->tls && b->ssl != NULL) {
        SSL_shutdown(b->ssl);
        SSL_free(b->ssl);
        b->ssl = NULL;
    }
#endif
    close(b->fd);
    b->fd = -1;
    return MCP_OK;
}

const mcp_transport_ops_t kMcpHttpClientOps = {
    .start = http_start,
    .send  = http_send,
    .recv  = http_recv,
    .stop  = http_stop,
    .sendv = NULL,
};

mcp_transport_t *mcp_http_client_create(mcp_context_t *ctx,
                                        const mcp_http_client_opts_t *opts) {
    if (opts == NULL || opts->host == NULL || opts->port == 0) {
        return NULL;
    }
    const mcp_allocator_t *a = alloc_of(ctx);
    mcp_http_client_backend_t *b = a->malloc_fn(sizeof(*b), a->userdata);
    if (b == NULL) return NULL;
    memset(b, 0, sizeof(*b));
    b->fd = -1;
    b->host = opts->host;
    b->port = opts->port;
    b->tls = opts->tls;

    const char *path = opts->path != NULL ? opts->path : "/mcp";
    b->path = copy_str(ctx, path, strlen(path));
    if (b->path == NULL) {
        a->free_fn(b, a->userdata);
        return NULL;
    }
    if (opts->extra_headers != NULL) {
        b->extra_headers = copy_str(ctx, opts->extra_headers,
                                    strlen(opts->extra_headers));
        if (b->extra_headers == NULL) {
            a->free_fn(b->path, a->userdata);
            a->free_fn(b, a->userdata);
            return NULL;
        }
    }
#ifdef MCPKIT_HTTP_CLIENT_TLS
    b->ssl = NULL;
#endif
    mcp_transport_t *t = mcp_transport_create(ctx, &kMcpHttpClientOps, b);
    if (t == NULL) {
        if (b->path != NULL) a->free_fn(b->path, a->userdata);
        if (b->extra_headers != NULL) a->free_fn(b->extra_headers, a->userdata);
        a->free_fn(b, a->userdata);
        return NULL;
    }
    return t;
}

void mcp_http_client_destroy(mcp_context_t *ctx, mcp_transport_t *transport) {
    if (transport == NULL) return;
    /* Stop (closes the socket / TLS session) before freeing the backend. */
    mcp_transport_stop(ctx, transport);
    mcp_http_client_backend_t *b = mcp_transport_backend(ctx, transport);
    if (b != NULL) {
        const mcp_allocator_t *a = alloc_of(ctx);
        if (b->path != NULL) a->free_fn(b->path, a->userdata);
        if (b->extra_headers != NULL) a->free_fn(b->extra_headers, a->userdata);
        if (b->session_id != NULL) a->free_fn(b->session_id, a->userdata);
        for (size_t i = 0; i < b->stash_len; i++) {
            if (b->stash[i] != NULL) a->free_fn(b->stash[i], a->userdata);
        }
        if (b->stash != NULL) a->free_fn(b->stash, a->userdata);
        a->free_fn(b, a->userdata);
    }
    mcp_transport_destroy(ctx, transport);
}
