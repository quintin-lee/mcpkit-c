/**
 * @defgroup mcpkit-client MCP client
 *
 * High-level request/response client. Results are deep-cloned to the
 * caller; mcp_client_list_tools auto-paginates tools/list responses.
 *
 * @{
 */
/**
 * @file client.h
 * @brief High-level JSON-RPC client over a transport.
 * @ingroup mcpkit-client
 *
 * Ownership:
 * - mcp_client_create(): caller owns the client; destroy with
 *   mcp_client_destroy(ctx, client).
 * - mcp_client_request / mcp_client_call_tool / mcp_client_get_prompt /
 *   mcp_client_complete: on MCP_OK the params JSON value is TAKEN into
 *   the request and destroyed after the round-trip; *result_out (if
 *   non-NULL) receives a CLONED result owned by the caller. On error the
 *   params value is still consumed (destroyed) and *result_out is set to
 *   NULL.
 * - mcp_client_initialize: *server_info_out (if non-NULL) receives a
 *   cloned serverInfo value owned by the caller; NULL if absent.
 * - mcp_client_protocol_version(): returns a BORROWED string; valid only
 *   while the client is alive.
 */

#ifndef MCPKIT_CLIENT_CLIENT_H
#define MCPKIT_CLIENT_CLIENT_H

#include <stdbool.h>
#include <stddef.h>

#include "mcpkit/core/error.h"
#include "mcpkit/json/value.h"
#include "mcpkit/protocol/mrtr.h"


typedef struct mcp_context mcp_context_t;
typedef struct mcp_transport mcp_transport_t;
typedef struct mcp_message mcp_message_t;

typedef struct mcp_client mcp_client_t;

/**
 * @brief Client lifecycle strategy used by mcp_client_connect_ex().
 *
 * MCP 2026-07-28 removes the protocol-level initialize handshake: a client
 * calls `server/discover` once and carries its protocol version, identity
 * and capabilities in a top-level `_meta` object on every subsequent
 * request. Older revisions keep the stateful initialize/initialized flow.
 */
typedef enum mcp_client_lifecycle {
    MCP_CLIENT_LIFECYCLE_INITIALIZE = 0, /**< legacy initialize handshake */
    MCP_CLIENT_LIFECYCLE_DISCOVER,       /**< 2026 stateless discover lifecycle */
    MCP_CLIENT_LIFECYCLE_AUTO,           /**< try discover, fall back to initialize */
} mcp_client_lifecycle_t;

/**
 * @brief Creates a client bound to the given transport.
 * @param ctx Context; may be NULL (default allocator).
 * @param transport Transport to use; must outlive the client.
 * @return Owned mcp_client_t, or NULL on OOM.
 */
mcp_client_t *mcp_client_create(mcp_context_t *ctx, mcp_transport_t *transport);

/**
 * @brief Destroys a client.
 * @param ctx Context; may be NULL.
 * @param client Client to destroy; NULL is a no-op.
 */
void mcp_client_destroy(mcp_context_t *ctx, mcp_client_t *client);

/**
 * @brief Starts the underlying transport.
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @return The transport's status code.
 */
mcp_status_t mcp_client_connect(mcp_context_t *ctx, mcp_client_t *client);

/**
 * @brief Starts the transport and establishes the chosen MCP lifecycle.
 *
 * In DISCOVER mode the client sends `server/discover` (no initialize or
 * `notifications/initialized`) and thereafter attaches per-request `_meta`
 * with `io.modelcontextprotocol/protocolVersion`, `clientInfo` and
 * `capabilities`. AUTO first tries discover and falls back to the legacy
 * initialize handshake when the server does not support `server/discover`.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param lifecycle Lifecycle strategy (see mcp_client_lifecycle_t).
 * @param client_name Client identity; copied internally.
 * @param client_version Client version; copied internally.
 * @param preferred_version Protocol version to offer; NULL means
 *                          `MCP_PROTOCOL_VERSION_2026_07_28` for DISCOVER
 *                          and `MCP_PROTOCOL_VERSION_LATEST` otherwise.
 * @return MCP_OK on success, or the first failing status.
 */
mcp_status_t mcp_client_connect_ex(mcp_context_t *ctx, mcp_client_t *client,
                                   mcp_client_lifecycle_t lifecycle,
                                   const char *client_name,
                                   const char *client_version,
                                   const char *preferred_version);

/**
 * @brief Stops the underlying transport.
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @return The transport's status code.
 */
mcp_status_t mcp_client_disconnect(mcp_context_t *ctx, mcp_client_t *client);

/**
 * @brief Controls transparent SEP-2549 response caching.
 *
 * When enabled (the default), cacheable reads (`server/discover`,
 * `tools/list`, `prompts/list`, `resources/list`,
 * `resources/templates/list`, `resources/read`) are stored only when the
 * server sends a positive `ttlMs` hint. Matching `*_list_changed` and
 * `notifications/resources/updated` notifications invalidate the cache.
 */
void mcp_client_set_response_cache_enabled(mcp_context_t *ctx, mcp_client_t *client,
                                           bool enabled);
bool mcp_client_response_cache_enabled(const mcp_client_t *client);
size_t mcp_client_response_cache_size(const mcp_client_t *client);
size_t mcp_client_response_cache_hits(const mcp_client_t *client);
void mcp_client_clear_response_cache(mcp_context_t *ctx, mcp_client_t *client);

/** Upper bound for automatic nextCursor pagination (tools/list). */
#define MCP_CLIENT_LIST_MAX_PAGES 64

/**
 * @brief Performs the full MCP initialize handshake.
 *
 * Sends the initialize request, validates the response id, stores the
 * negotiated protocol version, and fires notifications/initialized
 * (fire-and-forget; send status is returned but the notification has
 * no response).
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param client_name Copied internally; caller may free.
 * @param client_version Copied internally; caller may free.
 * @param server_info_out Optional; receives a caller-owned cloned
 *                         serverInfo JSON value, or NULL if absent.
 * @return MCP_OK on success; MCP_ERR_PROTOCOL on id mismatch.
 */
mcp_status_t mcp_client_initialize(mcp_context_t *ctx, mcp_client_t *client,
                                   const char *client_name, const char *client_version,
                                   mcp_json_value_t **server_info_out);

/**
 * @brief Sets custom capabilities to be merged into the client's initialize request.
 *
 * "roots" and "sampling" capabilities are automatically advertised if
 * providers are registered via mcp_client_set_roots_provider / mcp_client_set_sampling_provider,
 * but may also be explicitly customized or extended here.
 *
 * @param ctx          Context; may be NULL.
 * @param client       Target client; must not be NULL.
 * @param capabilities Capabilities JSON object (cloned); pass NULL to clear.
 * @return MCP_OK on success; error code on failure.
 */
mcp_status_t mcp_client_set_capabilities(mcp_context_t *ctx, mcp_client_t *client,
                                         const mcp_json_value_t *capabilities);

/**
 * @brief Returns instructions provided by the server during initialize, if any.
 *
 * @param client Target client; must not be NULL.
 * @return Borrowed instructions string or NULL if none was sent by server.
 */
const char *mcp_client_get_server_instructions(const mcp_client_t *client);

/**
 * @brief Returns the negotiated protocol version string.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @return BORROWED string valid only while the client is alive, or NULL
 *         if mcp_client_initialize has not yet succeeded.
 */
const char *mcp_client_protocol_version(mcp_context_t *ctx, const mcp_client_t *client);

/**
 * @brief Generic JSON-RPC request/response round-trip.
 *
 * params is consumed on both success and failure (destroyed after
 * building the request). result_out may be NULL to discard the result.
 * For error responses the status is mapped from the RPC error code via
 * mcp_rpc_code_to_status.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param method JSON-RPC method name (e.g. "tools/list"); not owned.
 * @param params Optional params object; consumed (destroyed) on all paths.
 * @param result_out On MCP_OK receives a caller-owned cloned result;
 *                   may be NULL to discard.
 * @return MCP_OK on success; mapped MCP_ERR_* on protocol error.
 */
mcp_status_t mcp_client_request(mcp_context_t *ctx, mcp_client_t *client,
                                const char *method, mcp_json_value_t *params,
                                mcp_json_value_t **result_out);

/**
 * @brief Sends ping (no params, no result).
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_ping(mcp_context_t *ctx, mcp_client_t *client);

/**
 * @brief Sends server/discover request to inspect server capabilities statelessly.
 *
 * Can be sent before or after initialize. Result contains serverName,
 * serverVersion, protocolVersion, capabilities, etc.
 *
 * @param ctx        Context; may be NULL.
 * @param client     Target client.
 * @param result_out Receives the caller-owned cloned result JSON object on MCP_OK.
 * @return MCP_OK on success; MCP_ERR_* on transport or protocol error.
 */
mcp_status_t mcp_client_discover(mcp_context_t *ctx, mcp_client_t *client,
                                 mcp_json_value_t **result_out);

/**
 * @brief Sends tools/list.
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param tools_out Receives a caller-owned cloned tools array.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_list_tools(mcp_context_t *ctx, mcp_client_t *client,
                                   mcp_json_value_t **tools_out);

/**
 * @brief Sends tools/call with the named tool and args.
 *
 * args is consumed on all paths.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param name Tool name; not owned.
 * @param args Optional params object; consumed on all paths.
 * @param result_out Receives a caller-owned cloned result on MCP_OK.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_call_tool(mcp_context_t *ctx, mcp_client_t *client,
                                  const char *name, mcp_json_value_t *args,
                                  mcp_json_value_t **result_out);

/**
 * @brief High-level helper: invokes a tool and extracts the first text content block.
 *
 * Internally builds the tools/call request, transmits it over the bound transport,
 * parses the response, and extracts content[0].text into a newly allocated heap string.
 *
 * Contract & Ownership Rules:
 * - On successful JSON-RPC round-trip (regardless of tool success or tool domain error),
 *   the function returns MCP_OK, populates *out_text with the result/error message,
 *   and sets *out_is_error (if non-NULL) to indicate whether the tool reported an error.
 *   The caller MUST free *out_text via mcp_free(ctx, *out_text) on MCP_OK.
 * - On transport error, timeout, protocol parse failure, or OOM, the function returns
 *   a non-zero mcp_status_t error code, and *out_text is guaranteed to remain NULL.
 *
 * @param ctx             Context; may be NULL (default allocator).
 * @param client          Initialized client handle; must not be NULL.
 * @param tool_name       Name of the tool to execute; must not be NULL.
 * @param json_args_str   Arguments JSON string (e.g. "{\"text\":\"hello\"}"), or NULL for no args.
 * @param out_text        Receives newly allocated text string on MCP_OK.
 *                        Caller frees with mcp_free(ctx, *out_text).
 * @param out_is_error    Optional output flag: set to true if server returned isError:true.
 * @return MCP_OK on successful RPC round-trip;
 *         MCP_ERR_PROTOCOL on malformed JSON or response mismatch;
 *         MCP_ERR_NOMEM on allocation failure;
 *         MCP_ERR_INVALID_ARGUMENT on invalid client/tool_name.
 */
mcp_status_t mcp_client_call_tool_text(mcp_context_t *ctx,
                                       mcp_client_t *client,
                                       const char *tool_name,
                                       const char *json_args_str,
                                       char **out_text,
                                       bool *out_is_error);

/**
 * @brief High-level helper: invokes a tool with a parsed or constructed JSON argument object.
 *
 * Internally clones the borrowed `args_obj` before passing to tools/call, ensuring the
 * caller retains full ownership of `args_obj`. On success, sets `*out_result` to the
 * owned result object, which the caller frees with `mcp_json_destroy(ctx, *out_result)`.
 *
 * @param ctx             Context; may be NULL.
 * @param client          Initialized client handle; must not be NULL.
 * @param tool_name       Name of the tool to execute; must not be NULL.
 * @param args_obj        Borrowed JSON object containing tool arguments; may be NULL.
 * @param out_result      Receives owned JSON object corresponding to response "result".
 *                        Caller destroys with mcp_json_destroy(ctx, *out_result).
 * @return MCP_OK on success;
 *         MCP_ERR_INVALID_ARGUMENT on NULL client/tool_name/out_result or non-object args_obj;
 *         MCP_ERR_NOMEM on allocation failure;
 *         MCP_ERR_* on transport or protocol error.
 */
mcp_status_t mcp_client_call_tool_json(mcp_context_t *ctx,
                                       mcp_client_t *client,
                                       const char *tool_name,
                                       const mcp_json_value_t *args_obj,
                                       mcp_json_value_t **out_result);

/**
 * @brief Host-injected callback invoked by `mcp_client_call_tool_mrtr` when
 *        the server returns an `InputRequiredResult`.
 *
 * The callback must collect user input for every entry in `input_requests`
 * and return an owned JSON array of `inputResponses` entries. Build each
 * entry with `mcp_mrtr_input_response_new()`.
 *
 * @param ctx            Context; may be NULL.
 * @param input_requests Borrowed JSON array from the server's
 *                       `InputRequiredResult.inputRequests` field.
 * @param request_state  Borrowed opaque string from the server's
 *                       `InputRequiredResult.requestState` field; NULL if
 *                       the server did not include one.
 * @param user_data      Opaque pointer registered with
 *                       `mcp_client_set_mrtr_elicit_handler`.
 * @return Owned JSON array of `inputResponse` objects to send back, or
 *         NULL to cancel the tool call (the retry loop returns
 *         MCP_ERR_CANCELLED).
 */
typedef mcp_json_value_t *(*mcp_client_mrtr_elicit_fn)(
    mcp_context_t *ctx,
    const mcp_json_value_t *input_requests,
    const char *request_state,
    void *user_data);

/**
 * @brief Registers the MRTR elicitation callback on the client.
 *
 * When `mcp_client_call_tool_mrtr` encounters an `InputRequiredResult` it
 * invokes this callback to collect user input before re-issuing the call.
 * A NULL callback disables MRTR retry: the raw `InputRequiredResult` is
 * returned as-is to the caller.
 *
 * @param ctx       Context; may be NULL.
 * @param client    Target client; must not be NULL.
 * @param fn        Elicitation callback, or NULL to clear.
 * @param user_data Opaque pointer forwarded to fn on each call.
 */
void mcp_client_set_mrtr_elicit_handler(mcp_context_t *ctx, mcp_client_t *client,
                                        mcp_client_mrtr_elicit_fn fn, void *user_data);

/**
 * @brief Sends `tools/call` and drives the MRTR retry loop automatically.
 *
 * If the server returns `resultType == "input_required"` and an MRTR
 * elicitation handler is registered (via `mcp_client_set_mrtr_elicit_handler`),
 * this function:
 *   1. Invokes the elicitation callback with `inputRequests` + `requestState`.
 *   2. Re-issues `tools/call` with `inputResponses` + `requestState`.
 *   3. Repeats until a complete result or at most `MCP_MRTR_MAX_HOPS` retries.
 *
 * If no elicitation handler is registered the `InputRequiredResult` is
 * returned to the caller unchanged (same behaviour as `mcp_client_call_tool`).
 *
 * @param ctx        Context; may be NULL.
 * @param client     Target client; must not be NULL.
 * @param name       Tool name; not owned.
 * @param args       Optional arguments object; consumed on all paths.
 * @param result_out Receives a caller-owned cloned result on MCP_OK.
 * @return MCP_OK on success; MCP_ERR_CANCELLED if the elicitation callback
 *         returned NULL (user cancelled); MCP_ERR_PROTOCOL if max hops
 *         exceeded; other MCP_ERR_* codes on transport or protocol errors.
 */
mcp_status_t mcp_client_call_tool_mrtr(mcp_context_t *ctx, mcp_client_t *client,
                                        const char *name, mcp_json_value_t *args,
                                        mcp_json_value_t **result_out);

/** @brief Maximum number of MRTR round-trips before giving up. */
#define MCP_MRTR_MAX_HOPS 5

/**
 * @brief Sends resources/read for the given URI.
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param uri Resource URI; not owned.
 * @param result_out Receives a caller-owned cloned result on MCP_OK.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_read_resource(mcp_context_t *ctx, mcp_client_t *client,
                                      const char *uri, mcp_json_value_t **result_out);

/**
 * @brief Sends resources/list.
 *
 * @param ctx        Context; may be NULL.
 * @param client     Target client.
 * @param cursor     Optional pagination cursor; may be NULL.
 * @param result_out Receives the caller-owned cloned result JSON object on MCP_OK.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_list_resources(mcp_context_t *ctx, mcp_client_t *client,
                                       const char *cursor, mcp_json_value_t **result_out);

/**
 * @brief Sends resources/templates/list.
 *
 * @param ctx        Context; may be NULL.
 * @param client     Target client.
 * @param cursor     Optional pagination cursor; may be NULL.
 * @param result_out Receives the caller-owned cloned result JSON object on MCP_OK.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_list_resource_templates(mcp_context_t *ctx, mcp_client_t *client,
                                                const char *cursor, mcp_json_value_t **result_out);

/**
 * @brief Sends resources/subscribe to subscribe to resource updates.
 *
 * @param ctx        Context; may be NULL.
 * @param client     Target client.
 * @param uri        Target resource URI.
 * @param result_out Receives caller-owned cloned result on MCP_OK; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_subscribe_resource(mcp_context_t *ctx, mcp_client_t *client,
                                           const char *uri, mcp_json_value_t **result_out);

/**
 * @brief Sends resources/unsubscribe to unsubscribe from resource updates.
 *
 * @param ctx        Context; may be NULL.
 * @param client     Target client.
 * @param uri        Target resource URI.
 * @param result_out Receives caller-owned cloned result on MCP_OK; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_unsubscribe_resource(mcp_context_t *ctx, mcp_client_t *client,
                                             const char *uri, mcp_json_value_t **result_out);

/**
 * @brief Sends prompts/list.
 *
 * @param ctx        Context; may be NULL.
 * @param client     Target client.
 * @param cursor     Optional pagination cursor; may be NULL.
 * @param result_out Receives the caller-owned cloned result JSON object on MCP_OK.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_list_prompts(mcp_context_t *ctx, mcp_client_t *client,
                                     const char *cursor, mcp_json_value_t **result_out);

/**
 * @brief Sends logging/setLevel to adjust the server logging threshold.
 *
 * @param ctx        Context; may be NULL.
 * @param client     Target client.
 * @param level_str  Logging level string ("debug", "info", "warning", "error", etc.).
 * @param result_out Receives caller-owned cloned result on MCP_OK; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_set_logging_level(mcp_context_t *ctx, mcp_client_t *client,
                                          const char *level_str, mcp_json_value_t **result_out);




/**
 * @brief Sends prompts/get with the named prompt and args.
 *
 * args is consumed on all paths.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param name Prompt name; not owned.
 * @param args Optional params object; consumed on all paths.
 * @param result_out Receives a caller-owned cloned result on MCP_OK.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_get_prompt(mcp_context_t *ctx, mcp_client_t *client,
                                   const char *name, mcp_json_value_t *args,
                                   mcp_json_value_t **result_out);

/**
 * @brief Sends completion/complete.
 *
 * ref is a string such as "prompt/argName"; args is the "argument"
 * object, consumed on all paths. *result_out receives a cloned
 * completions array on MCP_OK.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param ref Completion reference string; not owned.
 * @param args Optional argument object; consumed on all paths.
 * @param result_out Receives a caller-owned cloned completions array.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_complete(mcp_context_t *ctx, mcp_client_t *client,
                                 const char *ref, mcp_json_value_t *args,
                                 mcp_json_value_t **result_out);

/**
 * @brief Sends completion/complete for a prompt reference (official schema ref/prompt).
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param prompt_name Prompt name; not owned.
 * @param arg_name Argument name to complete; not owned.
 * @param arg_value Current argument value prefix; not owned.
 * @param result_out Receives a caller-owned cloned result on MCP_OK; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_complete_prompt(mcp_context_t *ctx, mcp_client_t *client,
                                        const char *prompt_name, const char *arg_name,
                                        const char *arg_value, mcp_json_value_t **result_out);

/**
 * @brief Sends completion/complete for a resource reference (official schema ref/resource).
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param resource_uri Resource URI; not owned.
 * @param arg_name Argument name to complete; not owned.
 * @param arg_value Current argument value prefix; not owned.
 * @param result_out Receives a caller-owned cloned result on MCP_OK; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_complete_resource(mcp_context_t *ctx, mcp_client_t *client,
                                          const char *resource_uri, const char *arg_name,
                                          const char *arg_value, mcp_json_value_t **result_out);


/**
 * @brief Sends tasks/get to query task status.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param task_id Task ID string; not owned.
 * @param result_out Receives a caller-owned cloned result on MCP_OK; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_tasks_get(mcp_context_t *ctx, mcp_client_t *client,
                                  const char *task_id, mcp_json_value_t **result_out);

/**
 * @brief Sends tasks/update to submit input responses to an interactive task.
 *
 * input_responses is consumed on all paths.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param task_id Task ID string; not owned.
 * @param input_responses Optional input responses array or object; consumed on all paths.
 * @param result_out Receives a caller-owned cloned result on MCP_OK; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_tasks_update(mcp_context_t *ctx, mcp_client_t *client,
                                     const char *task_id, mcp_json_value_t *input_responses,
                                     mcp_json_value_t **result_out);

/**
 * @brief Sends tasks/cancel to request task cancellation.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param task_id Task ID string; not owned.
 * @param result_out Receives a caller-owned cloned result on MCP_OK; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_tasks_cancel(mcp_context_t *ctx, mcp_client_t *client,
                                     const char *task_id, mcp_json_value_t **result_out);

/**
 * @brief Sends skills/list to discover skills available on the server.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param cursor Optional pagination cursor; not owned, may be NULL.
 * @param result_out Receives a caller-owned cloned result on MCP_OK; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_skills_list(mcp_context_t *ctx, mcp_client_t *client,
                                    const char *cursor, mcp_json_value_t **result_out);

/**
 * @brief Sends skills/get to retrieve a skill and its manifest.
 *
 * If name_or_uri contains "://", it is sent as the "uri" parameter;
 * otherwise it is sent as the "name" parameter.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client.
 * @param name_or_uri Skill name or URI; not owned.
 * @param result_out Receives a caller-owned cloned result on MCP_OK; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_skills_get(mcp_context_t *ctx, mcp_client_t *client,
                                   const char *name_or_uri, mcp_json_value_t **result_out);


/**
 * @brief Sends subscriptions/listen to open a subscription stream with the server.
 *
 * Emits the JSON-RPC request `subscriptions/listen` and expects the server's initial
 * acknowledgment notification (`notifications/subscriptions/acknowledged`).
 *
 * @param ctx                   Context; may be NULL.
 * @param client                Target client.
 * @param notifications_filter  Filter object (e.g. {"toolsListChanged": true}); consumed on all paths. May be NULL.
 * @param ack_out               Optional; on MCP_OK receives the caller-owned acknowledgment message.
 * @return MCP_OK on success; MCP_ERR_* on protocol or transport error.
 */
mcp_status_t mcp_client_subscriptions_listen(mcp_context_t *ctx, mcp_client_t *client,
                                             mcp_json_value_t *notifications_filter,
                                             mcp_message_t **ack_out);

/**
 * @brief Cancels an active subscription stream by sending notifications/cancelled.
 *
 * @param ctx              Context; may be NULL.
 * @param client           Target client.
 * @param subscription_id  Optional subscription ID string; if non-NULL, attached in _meta.
 * @return MCP_OK on success; MCP_ERR_* on transport error.
 */
mcp_status_t mcp_client_cancel_subscription(mcp_context_t *ctx, mcp_client_t *client,
                                            const char *subscription_id);

/**
 * @brief Cancels an in-flight request by sending notifications/cancelled.
 *
 * Implements official MCP cancellation specification with params.requestId and optional reason.
 *
 * @param ctx         Context; may be NULL.
 * @param client      Target client.
 * @param req_id_str  Request ID string, or NULL if number ID is provided.
 * @param req_id_num  Request ID number (used if req_id_str is NULL).
 * @param reason      Optional human-readable reason; may be NULL.
 * @return MCP_OK on success.
 */
mcp_status_t mcp_client_cancel_request(mcp_context_t *ctx, mcp_client_t *client,
                                       const char *req_id_str, double req_id_num,
                                       const char *reason);


/**
 * @brief Receives the next message from the transport (notification or response).
 *
 * @param ctx       Context; may be NULL.
 * @param client    Target client.
 * @param msg_out   Receives the caller-owned parsed message on MCP_OK.
 * @return MCP_OK on success; MCP_ERR_* on transport or parse error.
 */
mcp_status_t mcp_client_recv_message(mcp_context_t *ctx, mcp_client_t *client,
                                     mcp_message_t **msg_out);

/**
 * @brief Callback invoked whenever a notification matching the active subscription arrives.
 *
 * @param client    Client handle.
 * @param method    Notification method name (e.g. "notifications/tools/list_changed").
 * @param params    Borrowed JSON parameters object (may be NULL).
 * @param user_data User context pointer.
 * @return true to continue listening; false to stop the listening loop gracefully.
 */
typedef bool (*mcp_client_notification_fn)(mcp_client_t *client,
                                           const char *method,
                                           const mcp_json_value_t *params,
                                           void *user_data);

/**
 * @brief Registers a callback to receive server-initiated notifications.
 *
 * @param ctx      Context; may be NULL.
 * @param client   Target client.
 * @param handler  Notification handler callback; pass NULL to clear.
 * @param user_data Opaque pointer forwarded to handler.
 */
void mcp_client_set_notification_handler(mcp_context_t *ctx,
                                         mcp_client_t *client,
                                         mcp_client_notification_fn handler,
                                         void *user_data);


/**
 * @brief High-level helper: subscribes to server notifications and pumps incoming events.
 *
 * Lifecycle & Timeout Rules:
 * - Executes subscriptions/listen, extracts subscriptionId, and enters the event pump.
 * - When max_events is reached, callback returns false, or inactivity_timeout_ms expires,
 *   the function automatically transmits `notifications/cancelled` for the subscriptionId,
 *   and returns cleanly to preserve connection frame alignment.
 * - inactivity_timeout_ms specifies the maximum wait time for the next event; if no event
 *   arrives within this interval, the loop exits with MCP_ERR_TIMEOUT.
 *
 * @param ctx                   Context; may be NULL.
 * @param client                Initialized client handle; must not be NULL.
 * @param filter_mask           Filter string (e.g. "tools", "resources", "all") or JSON filter object.
 * @param inactivity_timeout_ms Inactivity timeout per read in milliseconds (0 = block forever).
 * @param max_events            Maximum number of events to process before returning (0 = unlimited).
 * @param callback              Notification handler callback; must not be NULL.
 * @param user_data             Opaque pointer passed to callback.
 * @return MCP_OK on clean completion; MCP_ERR_TIMEOUT if inactivity timeout expires; MCP_ERR_* on failure.
 */
mcp_status_t mcp_client_listen_stream(mcp_context_t *ctx,
                                      mcp_client_t *client,
                                      const char *filter_mask,
                                      int inactivity_timeout_ms,
                                      size_t max_events,
                                      mcp_client_notification_fn callback,
                                      void *user_data);

/**
 * @brief Host-injected callback that responds to a roots/list request
 *        sent by the server to the client.
 *
 * The callback receives ctx and user_data.  It returns an owned JSON
 * array of Root objects ([{uri, name?}, …]) that the client will send
 * as the result of the roots/list request.  Return NULL if the host
 * does not support roots; the client will reply with a -32601 error.
 */
typedef mcp_json_value_t *(*mcp_client_roots_fn)(mcp_context_t *ctx, void *user_data);

/**
 * @brief Registers the host's roots provider on the client.
 *
 * fn is stored on the client; user_data is passed back to fn on each
 * invocation.  A NULL fn clears the provider (client replies -32601 to
 * any roots/list request).
 *
 * @param ctx Context; may be NULL (default allocator).
 * @param c Target client; must not be NULL.
 * @param fn Provider callback, or NULL to clear.
 * @param user_data Opaque pointer passed to fn on each call.
 */
void mcp_client_set_roots_provider(mcp_context_t *ctx, mcp_client_t *c,
                                   mcp_client_roots_fn fn, void *user_data);

/**
 * @brief Emits a notifications/roots/list_changed notification to the server.
 *
 * Informs the server that the client's list of roots has changed, prompting
 * the server to re-query via roots/list.
 *
 * @param ctx    Context; may be NULL.
 * @param client Initialized and connected client instance; must not be NULL.
 * @return MCP_OK on success, or transport write error.
 */
mcp_status_t mcp_client_notify_roots_list_changed(mcp_context_t *ctx, mcp_client_t *client);

/**
 * @brief Host-injected callback that responds to a sampling/createMessage
 *        request sent by the server to the client.
 *
 * The callback receives the request parameters (messages, modelPreferences,
 * systemPrompt, maxTokens) as a single JSON object and returns an owned
 * result JSON object conforming to the spec's sampling response shape
 * ({role, content, model, stopReason}).  Return NULL if sampling is not
 * supported; the client will reply with a -32601 error.
 */
typedef mcp_json_value_t *(*mcp_client_sample_fn)(mcp_context_t *ctx,
                                                   const mcp_json_value_t *params,
                                                   void *user_data);

/**
 * @brief Registers the host's sampling provider on the client.
 *
 * fn is stored on the client; user_data is passed back to fn on each
 * invocation.  A NULL fn clears the provider (client replies -32601 to
 * any sampling/createMessage request).
 *
 * @param ctx Context; may be NULL (default allocator).
 * @param c Target client; must not be NULL.
 * @param fn Provider callback, or NULL to clear.
 * @param user_data Opaque pointer passed to fn on each call.
 */
void mcp_client_set_sample_provider(mcp_context_t *ctx, mcp_client_t *c,
                                    mcp_client_sample_fn fn, void *user_data);

/**
 * @brief Host-injected callback that responds to an elicitation/create
 *        request sent by the server to the client.
 *
 * The callback receives the request parameters (message, requestedSchema)
 * as a single JSON object and returns an owned result JSON object
 * containing the user-supplied data.  Return NULL if elicitation is not
 * supported; the client will reply with a -32601 error.
 */
typedef mcp_json_value_t *(*mcp_client_elicitation_fn)(mcp_context_t *ctx,
                                                       const mcp_json_value_t *params,
                                                       void *user_data);

/**
 * @brief Registers the host's elicitation provider on the client.
 *
 * fn is stored on the client; user_data is passed back to fn on each
 * invocation.  A NULL fn clears the provider (client replies -32601 to
 * any elicitation/create request).
 *
 * @param ctx Context; may be NULL (default allocator).
 * @param c Target client; must not be NULL.
 * @param fn Provider callback, or NULL to clear.
 * @param user_data Opaque pointer passed to fn on each call.
 */
void mcp_client_set_elicitation_provider(mcp_context_t *ctx, mcp_client_t *c,
                                         mcp_client_elicitation_fn fn, void *user_data);

/**
 * @brief Routes an incoming server-originated JSON-RPC request to the
 *        registered provider and builds the response to send back.
 *
 * Recognized methods: roots/list, sampling/createMessage, elicitation/create.
 *
 * If no provider is registered (or the provider returns NULL), the
 * response is an mcp_response_err_new with MCP_RPC_METHOD_NOT_FOUND
 * (-32601).  For roots/list a NULL provider means "roots not supported";
 * the error message is chosen accordingly.
 *
 * The caller does NOT own `req`; it is only read.  On MCP_OK the caller
 * owns *resp_out (an mcp_message_t) and must serialize + send it, then
 * destroy it with mcp_message_destroy.
 *
 * @param ctx        Context; may be NULL.
 * @param c          Target client; NULL returns INVALID_ARGUMENT.
 * @param req        Parsed server-originated request (MCP_MSG_REQUEST kind).
 * @param resp_out   Receives the caller-owned response message.
 * @return MCP_OK on success (even when the response is a -32601 error
 *         — the host should still send it); INVALID_ARGUMENT if c or
 *         req is NULL; NOMEM on allocation failure.
 */
mcp_status_t mcp_client_handle_server_request(mcp_context_t *ctx, mcp_client_t *c,
                                              const mcp_message_t *req,
                                              mcp_message_t **resp_out);

/**
 * @brief Sets the OAuth Bearer token to be used for requests by this client.
 *
 * Copies the token string. If bearer_token is NULL, clears any stored token.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client; must not be NULL.
 * @param bearer_token Bearer token string to copy, or NULL to clear.
 * @return MCP_OK on success; INVALID_ARGUMENT if client is NULL; NOMEM on allocation failure.
 */
mcp_status_t mcp_client_set_bearer_token(mcp_context_t *ctx, mcp_client_t *client,
                                         const char *bearer_token);

/**
 * @brief Retrieves the currently stored OAuth Bearer token, if any.
 *
 * @param ctx Context; may be NULL.
 * @param client Target client; may be NULL.
 * @return Borrowed token pointer owned by client, or NULL if unset/client is NULL.
 */
const char *mcp_client_get_bearer_token(mcp_context_t *ctx, const mcp_client_t *client);

/**
 * @brief Registers a tool's input schema for SEP-2243 Mcp-Param-* mirroring.
 *
 * The schema is deep-cloned and stored in the client's internal schema
 * cache. When mcp_client_call_tool or mcp_client_call_tool_mrtr is
 * called for the named tool, the client walks the cached schema for
 * x-mcp-header annotations and sets the corresponding Mcp-Param-*
 * headers on the outgoing HTTP request (5-step encoding:
 * type conversion, leading/trailing whitespace check, ASCII check,
 * control-char check, base64 sentinel when needed).
 *
 * Clients that never call this function will not send any Mcp-Param-*
 * headers (spec: no-schema clients SHOULD not send them).
 *
 * The mirroring is gated: only when client->version >= 2026-07-28.
 * 2025-11-25 clients skip mirroring entirely even if a schema is set.
 *
 * @param ctx        Context; may be NULL (default allocator).
 * @param client     Target client; must not be NULL.
 * @param tool_name  Tool name; copied internally.
 * @param input_schema Input schema JSON object (borrowed); must not be NULL.
 * @return MCP_OK on success; MCP_ERR_NOMEM on allocation failure;
 *         MCP_ERR_INVALID_ARGUMENT on NULL client or schema.
 */
mcp_status_t mcp_client_set_tool_schema(mcp_context_t *ctx, mcp_client_t *client,
                                       const char *tool_name,
                                       const mcp_json_value_t *input_schema);

/**
 * @brief Borrowed view of one Mcp-Param-* header computed for a tools/call.
 *
 * Returned by mcp_client_get_xmcp_params; both fields are BORROWED
 * pointers valid only while the client is alive (or until the next
 * mcp_client_call_tool / mcp_client_call_tool_mrtr rebuilds the list).
 */
typedef struct mcp_client_xmcp_param_view {
    const char *name;   /* header suffix, e.g. "Region" */
    const char *value;  /* encoded value (plain or base64 sentinel) */
} mcp_client_xmcp_param_view_t;

/**
 * @brief Returns the Mcp-Param-* headers computed for the most recent
 *        tools/call mirroring pass.
 *
 * The list is rebuilt on every mcp_client_call_tool /
 * mcp_client_call_tool_mrtr. For a non-2026 client, a client with no
 * cached schema, or a tool with no x-mcp-header annotations the list is
 * empty. The host's HTTP transport reads this list and, for each entry,
 * calls mcp_http_request_set_xmcp_param(ctx, req, entry->name,
 * entry->value) before serializing and sending the request.
 *
 * @param client  Target client; may be NULL (yields an empty view).
 * @param n_out   Receives the entry count (0 if none).
 * @return Borrowed array of n_out entries (may be NULL when n_out is 0).
 */
const mcp_client_xmcp_param_view_t *mcp_client_get_xmcp_params(const mcp_client_t *client,
                                                               size_t *n_out);

/** @} */

#endif

