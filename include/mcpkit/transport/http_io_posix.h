/**
 * @file http_io_posix.h
 * @brief Reusable POSIX file-descriptor backend for mcp_http_io_t.
 * @ingroup mcpkit-transport
 *
 * Bridges any connected socket (or pipe) to the synchronous Streamable
 * HTTP serve loop.  The host keeps ownership of the descriptor; the
 * adapter never closes it.  Optional per-call read/write timeouts make
 * an otherwise blocking descriptor responsive to shutdown conditions.
 *
 * Typical use:
 * @code
 *   mcp_http_io_t io;
 *   mcp_http_io_posix_t state;
 *   mcp_http_io_posix_init(&io, &state, client_fd);
 *   mcp_http_io_posix_set_timeout(&state, 5000, 5000);
 *   mcp_http_serve(ctx, server, &io);
 * @endcode
 */
#ifndef MCPKIT_TRANSPORT_HTTP_IO_POSIX_H
#define MCPKIT_TRANSPORT_HTTP_IO_POSIX_H

#include <stdint.h>

#include "mcpkit/core/error.h"
#include "mcpkit/transport/streamable_http.h"

typedef struct mcp_context mcp_context_t;
typedef struct mcp_server mcp_server_t;

typedef struct mcp_http_io_posix {
    int fd;                    /**< borrowed descriptor; never closed here */
    uint64_t read_timeout_ms;  /**< 0 = wait indefinitely (the default) */
    uint64_t write_timeout_ms; /**< 0 = wait indefinitely */
} mcp_http_io_posix_t;

/**
 * @brief Initializes an mcp_http_io_t backed by a POSIX descriptor.
 *
 * @param io       IO vtable to initialize.
 * @param state    Backend state; must outlive the serve loop.
 * @param fd       Connected socket or pipe descriptor (borrowed).
 */
void mcp_http_io_posix_init(mcp_http_io_t *io, mcp_http_io_posix_t *state, int fd);

/**
 * @brief Sets read/write timeouts in milliseconds (0 = block forever).
 */
void mcp_http_io_posix_set_timeout(mcp_http_io_posix_t *state,
                                   uint64_t read_ms, uint64_t write_ms);

/**
 * @brief Convenience: serve one Streamable HTTP connection on @p fd.
 *
 * Creates a stack-local adapter and delegates to mcp_http_serve(). Returns
 * MCP_OK on clean EOF, MCP_ERR_TIMEOUT on timeout, MCP_ERR_IO on errors.
 */
mcp_status_t mcp_http_serve_fd(mcp_context_t *ctx, mcp_server_t *server, int fd);

#endif /* MCPKIT_TRANSPORT_HTTP_IO_POSIX_H */
