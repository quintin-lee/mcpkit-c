/**
 * @file http_client.h
 * @brief Built-in Streamable HTTP client transport.
 * @ingroup mcpkit-transport
 *
 * Closes the client half of the Streamable HTTP story: a plain-POSIX
 * (optionally TLS) socket transport that a host plugs straight into
 * `mcp_client_create()`.  No host-written HTTP stack, no fetch callback.
 *
 * Request/response behaviour:
 * - `send` posts the JSON-RPC body to `POST <path>` (default `/mcp`),
 *   then **synchronously reads the HTTP response** and stashes the
 *   deliverable JSON-RPC messages (application/json body, or the
 *   `data:` payloads of a `text/event-stream` response).  The session
 *   issued by the server (`Mcp-Session-Id` response header) is captured
 *   and replayed on every subsequent request.
 * - `recv` pops the next stashed JSON-RPC message.  When the stash is
 *   empty (connection idle) it returns `MCP_ERR_IO`.
 * - HTTP 4xx/5xx responses are converted into a synthesized JSON-RPC
 *   error response (`code -32000`, message carries the HTTP status and a
 *   truncated body excerpt) so `mcp_client_*` callers observe a normal
 *   error object instead of a transport failure.
 *
 * Timeouts: per-call deadlines are honoured via `mcp_transport_set_timeout`
 * (0 = block forever).
 *
 * Built into the core library by default (plain TCP, zero extra
 * dependencies).  `opts->tls` additionally requires `MCPKIT_BUILD_TLS=ON`
 * (OpenSSL); in a TLS-less build `start` returns `MCP_ERR_UNSUPPORTED`
 * when the flag is set.
 */
#ifndef MCPKIT_TRANSPORT_HTTP_CLIENT_H
#define MCPKIT_TRANSPORT_HTTP_CLIENT_H

#include <stdbool.h>
#include <stdint.h>

#include "mcpkit/core/error.h"
#include "mcpkit/transport/transport.h"

typedef struct mcp_context mcp_context_t;

/**
 * @brief Options for mcp_http_client_create.
 */
typedef struct mcp_http_client_opts {
    const char *host;          /**< Required: hostname or IP literal. */
    uint16_t    port;         /**< Required: server TCP port. */
    const char *path;         /**< Optional: request path; NULL = "/mcp". */
    const char *extra_headers;/**< Optional: raw header lines appended to the
                                  request, each `\r\n`-terminated; NULL = none. */
    bool        tls;          /**< Optional: TLS (requires MCPKIT_BUILD_TLS). */
} mcp_http_client_opts_t;

/**
 * @brief Creates a Streamable HTTP client transport.
 *
 * @param ctx  Context; may be NULL (default allocator).
 * @param opts Options; host and port are required.  NULL opts or a NULL
 *             host returns NULL.
 * @return Owned mcp_transport_t, or NULL on OOM or invalid arguments.
 *         Call `mcp_client_connect()` / `mcp_transport_start()` before use.
 */
mcp_transport_t *mcp_http_client_create(mcp_context_t *ctx,
                                        const mcp_http_client_opts_t *opts);

/**
 * @brief Stops the transport and frees the backend created by
 *        mcp_http_client_create().
 *
 * mcp_transport_destroy() only frees the wrapper (the backend is
 * host-owned), so this is the matching teardown for transports built by
 * mcp_http_client_create().  Call it after mcp_client_destroy() on any
 * client bound to the transport.
 */
void mcp_http_client_destroy(mcp_context_t *ctx, mcp_transport_t *transport);

#endif /* MCPKIT_TRANSPORT_HTTP_CLIENT_H */
