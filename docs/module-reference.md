# Module Reference

Every public header in `include/mcpkit/`, grouped by layer. Each entry lists
the key types and functions you will use most often; read the header for the
full contract.

## Umbrella Header (`mcpkit/mcpkit.h`)

Applications can include the single umbrella header:
```c
#include "mcpkit/mcpkit.h"
```
It pulls in all public layers: `core`, `logging`, `json`, `protocol`, `server`, `client`, `transport`, `runtime`, `apps`, and `plugin`.

## Core (`mcpkit/core/`)

### `types.h`
Opaque handles: `mcp_context_t`, `mcp_json_value_t`, `mcp_json_backend_ops_t`,
`mcp_tool_t`, `mcp_resource_t`, `mcp_prompt_t`, `mcp_session_t`,
`mcp_server_t`, `mcp_transport_t`, `mcp_client_t`, `mcp_executor_t`,
`mcp_timer_t`, `mcp_loop_t`, `mcp_csp_t`, `mcp_ui_resource_t`,
`mcp_idset_t`, `mcp_schema_builder_t` (internal only).

Allocator struct (`mcp_allocator_t`):
```c
typedef struct {
    void *(*malloc_fn)(size_t, void *);
    void *(*realloc_fn)(void *, size_t, void *);
    void (*free_fn)(void *, void *);
    void *userdata;
} mcp_allocator_t;
```
`mcp_default_allocator()` returns a static struct backed by libc `malloc`.

### `error.h`
`mcp_status_t` — 11 codes:
`MCP_OK=0, MCP_ERR_INVALID_ARGUMENT, MCP_ERR_NOMEM, MCP_ERR_IO,
MCP_ERR_PROTOCOL, MCP_ERR_TIMEOUT, MCP_ERR_CANCELLED, MCP_ERR_NOT_FOUND,
MCP_ERR_ALREADY_EXISTS, MCP_ERR_UNSUPPORTED, MCP_ERR_PERMISSION`.
`mcp_status_string()` returns a human-readable name for any value, including
out-of-range (returns `"MCP_ERR_UNKNOWN"`).

### `result.h`
Convenience macros: `MCP_TRY(expr)` (returns early on non-OK),
`MCP_ASSIGN(out, expr)` (stores on OK, returns err on failure).

### `version.h`
`mcpkit_version_string()` → the build-time version macro, sourced from the
`VERSION` file at CMake configure time via a generated header.

### `capability.h`
`mcp_capability_t` — bitmask for server capabilities (tools, resources,
prompts).

### `context.h`
`mcp_context_config_t` — `{ allocator, logger, json_backend }` (any field
may be NULL; defaults are used).
```c
mcp_context_t *mcp_context_create(const mcp_context_config_t *config);
void           mcp_context_destroy(mcp_context_t *ctx);
const mcp_allocator_t *mcp_context_allocator(mcp_context_t *ctx);
mcp_logger_t    *mcp_context_logger(mcp_context_t *ctx);
```
A context is the implicit first argument to almost every API call.
Pass `NULL` to use all defaults (libc allocator, no logger, builtin JSON).

### `shutdown.h`
Process-wide graceful-shutdown flag (a `volatile sig_atomic_t`; safe to set
from a signal handler, never blocks):
```c
void mcp_request_shutdown(void);   /* e.g. from SIGTERM/SIGINT handler */
bool mcp_shutdown_requested(void);
void mcp_shutdown_clear(void);     /* host calls explicitly before a run */
```
`mcp_loop_run` and `mcp_stdio_serve` drain in-flight requests and return
`MCP_ERR_CANCELLED` once the flag is set. Pair with a finite recv timeout
so an idle loop wakes up promptly.

### `trace.h`
W3C Trace Context propagation helpers (SEP-414):
```c
typedef struct mcp_trace_context {
    char traceparent[64]; /* W3C traceparent (version-traceid-parentid-traceflags) */
    char tracestate[256]; /* W3C tracestate vendor list */
    char baggage[512];    /* W3C baggage key-value pairs */
} mcp_trace_context_t;

mcp_status_t mcp_trace_extract_from_meta(mcp_context_t *ctx,
                                         const mcp_json_value_t *meta,
                                         mcp_trace_context_t *out);

mcp_status_t mcp_trace_inject_into_meta(mcp_context_t *ctx,
                                        mcp_json_value_t *meta,
                                        const mcp_trace_context_t *trace);
```
Extracts and injects `traceparent`, `tracestate`, and `baggage` fields within `_meta` JSON objects.

### `auth.h`
RFC 7636 PKCE (Proof Key for Code Exchange) & OAuth 2.1 metadata utilities:
```c
mcp_status_t mcp_pkce_compute_challenge(const char *code_verifier,
                                        char code_challenge_out[44]);
mcp_status_t mcp_pkce_generate(mcp_context_t *ctx,
                               char code_verifier_out[129],
                               char code_challenge_out[44]);

typedef struct mcp_oauth_metadata {
    char issuer[256];
    char authorization_endpoint[256];
    char token_endpoint[256];
    char registration_endpoint[256];
    char jwks_uri[256];
    bool supports_pkce_s256;
    bool client_id_metadata_document_supported;
    /* P3: OIDC Discovery 1.0 endpoint capture (RFC 8414 §10 extension) */
    char end_session_endpoint[256];
    char revocation_endpoint[256];
    char introspection_endpoint[256];
} mcp_oauth_metadata_t;

mcp_status_t mcp_oauth_metadata_parse(mcp_context_t *ctx,
                                      const mcp_json_value_t *json_metadata,
                                      mcp_oauth_metadata_t *out_metadata);
/* P3 T1: RFC 9207 issuer gate — MUST-grade when enforce_must=true (2026),
   SHOULD-grade when false (2025-11-25). NULL resp->iss always passes. */
mcp_status_t mcp_oauth_gate_issuer(mcp_context_t *ctx,
                                   const mcp_oauth_token_response_t *resp,
                                   const char *expected_issuer,
                                   bool enforce_must);
/* P3 T3: RFC 9728 Protected Resource Metadata parse/serialize */
typedef struct mcp_protected_resource_metadata {
    char issuer[256];
    char resource[512];              /* REQUIRED */
    char authorization_server[512];  /* first element of authorization_servers */
    char scope[256];                 /* first element of scopes_supported */
    char jwks_uri[256];
} mcp_protected_resource_metadata_t;
mcp_status_t mcp_oauth_protected_resource_parse(mcp_context_t *ctx,
                                                const char *json_str,
                                                size_t len,
                                                mcp_protected_resource_metadata_t *out_meta);
char *mcp_oauth_protected_resource_serialize(mcp_context_t *ctx,
                                             const mcp_protected_resource_metadata_t *meta);
/* P3 T5: merge a base RFC 8414 document with an OIDC Discovery 1.0 extension */
mcp_status_t mcp_oauth_discovery_merge(mcp_context_t *ctx,
                                       const mcp_oauth_metadata_t *base,
                                       const mcp_oauth_metadata_t *oidc,
                                       mcp_oauth_metadata_t *merged_out);
/* P3 T2: DCR deprecation header pair (Deprecation: true + Sunset) */
mcp_status_t mcp_oauth_build_dcr_deprecation_headers(mcp_context_t *ctx,
                                                     char **deprecation_out,
                                                     char **sunset_out);
/* P4-a T2: RFC 9728 AS auto-discovery.
   Builds the RFC 8414 probe URL from the authorization_server, fetches via
   the host-supplied callback, parses the AS document, and merges with
   existing OIDC metadata.  The library does not perform network I/O itself. */
typedef int (*mcp_http_fetch_fn)(void *ud, const char *url,
                                  char **body_out, size_t *body_len_out);
mcp_status_t mcp_oauth_discover_as(mcp_context_t *ctx,
                                    const mcp_protected_resource_metadata_t *prm,
                                    mcp_http_fetch_fn fetch, void *fetch_ud,
                                    const mcp_oauth_metadata_t *existing_as,
                                    mcp_oauth_metadata_t *out_merged);
/* P4-a T0: RFC 4648 §4 std base64 + sentinel codec (used for SEP-2243
   Mcp-Param-* header encoding when a value is not plain-ASCII-safe) */
char *mcp_base64_encode(mcp_context_t *ctx, const uint8_t *in, size_t in_len);
int   mcp_base64_decode(mcp_context_t *ctx, const char *in, size_t in_len,
                       uint8_t **out, size_t *out_len);
mcp_status_t mcp_base64_sentinel_decode(mcp_context_t *ctx, const char *in, char **out);
/* RFC 9207 / SEP-2468 'iss' parameter validation (simple 2-arg form) */
bool mcp_oauth_validate_issuer(const char *expected_issuer,
                               const char *response_issuer);

typedef struct {
    char *access_token;
    char *token_type;
    uint32_t expires_in;
    char *refresh_token;
    char *scope;
    char *iss;   /* P3 T1: RFC 9207 issuer field, NULL when omitted */
} mcp_oauth_token_response_t;

mcp_status_t mcp_oauth_token_response_parse(mcp_context_t *ctx, const char *json, size_t len,
                                            mcp_oauth_token_response_t *resp_out);
void mcp_oauth_token_response_cleanup(mcp_context_t *ctx, mcp_oauth_token_response_t *resp);
void mcp_oauth_free_string(mcp_context_t *ctx, char *str);

mcp_status_t mcp_oauth_build_token_request_pkce(mcp_context_t *ctx, const char *code,
                                                const char *code_verifier, const char *redirect_uri,
                                                const char *client_id, char **body_out);

mcp_status_t mcp_oauth_build_refresh_request(mcp_context_t *ctx, const char *refresh_token,
                                             const char *client_id, const char *scope,
                                             char **body_out);

mcp_status_t mcp_oauth_build_client_credentials_request(mcp_context_t *ctx, const char *client_id,
                                                        const char *client_secret, const char *scope,
                                                        char **body_out);
```
Computes unpadded Base64URL SHA-256 S256 code challenge from a code verifier (verified against RFC 7636 test vectors), generates cryptographically secure verifiers, parses RFC 8414 OAuth 2.0 / 2.1 metadata objects, parses token responses, and builds urlencoded token exchange, refresh (SEP-2207), and client credentials (SEP-1046) request bodies.

### `arena.h`
Chunked monotonic arena allocator with realloc support (`mcp_arena_t`):
```c
mcp_arena_t *mcp_arena_create(const mcp_allocator_t *upstream, size_t default_chunk_size);
void        *mcp_arena_alloc(mcp_arena_t *arena, size_t size);
void        *mcp_arena_alloc_aligned(mcp_arena_t *arena, size_t size, size_t alignment);
void        *mcp_arena_realloc(mcp_arena_t *arena, void *ptr, size_t new_size);
char        *mcp_arena_strdup(mcp_arena_t *arena, const char *s);
void         mcp_arena_reset(mcp_arena_t *arena);
void         mcp_arena_destroy(mcp_arena_t *arena);
mcp_allocator_t mcp_arena_as_allocator(mcp_arena_t *arena);
```
Region-based bump allocator suitable for request lifecycles. Supports arbitrary power-of-two alignments, O(1) bulk reset without releasing chunk blocks back to the OS, top-bump realloc-in-place optimization, and bridging directly to `mcp_allocator_t`. Used by `mcp_async_server` worker threads for zero-malloc request parsing and dispatching (microbenchmark: 29.4M allocations/sec).


---

## Logging (`mcpkit/logging/`)

### `log.h`
`mcp_log_level_t`: `MCP_LOG_ERROR=0, MCP_LOG_WARN=1, MCP_LOG_INFO=2,
MCP_LOG_DEBUG=3`.
`mcp_log_fn` — sink callback `(level, tag, message, userdata)`.

### `logger.h`
```c
mcp_logger_t *mcp_logger_create(mcp_context_t *ctx, mcp_log_level_t max_level);
void          mcp_logger_destroy(mcp_context_t *ctx, mcp_logger_t *l);
void          mcp_log(mcp_logger_t *l, mcp_log_level_t level,
                      const char *fmt, ...);
void          mcp_logger_set_sink(mcp_logger_t *l, mcp_log_fn fn, void *ud);
/* printf-style convenience (truncated to 256 bytes incl. NUL) */
void          mcp_logger_logf(mcp_logger_t *logger, mcp_log_level_t level,
                              const char *fmt, ...);
```
Default sink writes to stderr; replace via `mcp_logger_set_sink`.
The dispatch pipeline logs rejects at WARN/ERROR and lifecycle events at
INFO; logger is never locked — the host owns thread safety.

---

## JSON (`mcpkit/json/`)

All functions take `ctx` as first argument. `ctx == NULL` → builtin JSON
backend. NULL backend pointer → builtin.

### `value.h`
Kind enum (`mcp_json_type_t`): `MCP_JSON_NULL, MCP_JSON_BOOL,
MCP_JSON_NUMBER, MCP_JSON_STRING, MCP_JSON_ARRAY, MCP_JSON_OBJECT`.

Constructors (each returns a caller-owned value or NULL on OOM):
```c
mcp_json_value_t *mcp_json_null_new(ctx);
mcp_json_value_t *mcp_json_bool_new(ctx, bool);
mcp_json_value_t *mcp_json_number_new(ctx, double);   /* NaN/Inf rejected */
mcp_json_value_t *mcp_json_string_new(ctx, const char *);
mcp_json_value_t *mcp_json_string_new_n(ctx, const char *, size_t);
mcp_json_value_t *mcp_json_array_new(ctx);
mcp_json_value_t *mcp_json_object_new(ctx);

/* Deep copy through the active backend */
mcp_json_value_t *mcp_json_clone(ctx, const mcp_json_value_t *);
void              mcp_json_destroy(ctx, mcp_json_value_t *);   /* frees tree */

/* Accessors: MCP_OK on kind match, MCP_ERR_INVALID_ARGUMENT otherwise */
mcp_json_type_t   mcp_json_type(ctx, const mcp_json_value_t *);
mcp_status_t      mcp_json_bool_value(ctx, const mcp_json_value_t *, bool *out);
mcp_status_t      mcp_json_number_value(ctx, const mcp_json_value_t *, double *out);
mcp_status_t      mcp_json_string_value(ctx, const mcp_json_value_t *, const char **out);
```

### `object.h`
```c
/* container takes ownership of val on OK; caller keeps it on ERR */
mcp_status_t          mcp_json_object_set(ctx, mcp_json_value_t *obj,
                                          const char *key, mcp_json_value_t *val);
/* take variant: val consumed on ALL paths (destroyed on ERR, obj stays alive) */
mcp_status_t          mcp_json_object_set_take(ctx, mcp_json_value_t *obj,
                                          const char *key, mcp_json_value_t *val);
const mcp_json_value_t *mcp_json_object_get(ctx, const mcp_json_value_t *obj,
                                             const char *key);   /* borrowed */
bool                  mcp_json_object_has(ctx, const mcp_json_value_t *obj,
                                           const char *key);
size_t                mcp_json_object_size(ctx, const mcp_json_value_t *obj);
const char           *mcp_json_object_key_at(ctx, const mcp_json_value_t *obj,
                                              size_t i);   /* borrowed, NULL past end */
```

### `array.h`
```c
/* container takes ownership of val on OK; caller keeps it on ERR */
mcp_status_t              mcp_json_array_append(ctx, mcp_json_value_t *arr,
                                                mcp_json_value_t *val);
const mcp_json_value_t   *mcp_json_array_get(ctx, const mcp_json_value_t *arr,
                                              size_t i);   /* borrowed */
size_t                    mcp_json_array_size(ctx, const mcp_json_value_t *arr);
```

### `json.h`
Parse / serialize / backend ops:
```c
mcp_json_value_t *mcp_json_parse(ctx, const char *text, size_t len);
char             *mcp_json_serialize(ctx, const mcp_json_value_t *);  /* owned */
void              mcp_json_free_string(ctx, char *s);                  /* same ctx */
void              mcp_json_set_backend(ctx, const mcp_json_backend_ops_t *ops);
#define MCP_JSON_MAX_DEPTH 128
```
All JSON functions route allocation through `ctx`'s allocator; NULL ctx
falls back to libc.

### `schema.h`
Builders producing standard JSON-Schema DOM:
```c
mcp_json_value_t *mcp_schema_object_new(ctx);
mcp_json_value_t *mcp_schema_string_new(ctx);
mcp_json_value_t *mcp_schema_number_new(ctx);
mcp_json_value_t *mcp_schema_integer_new(ctx);
mcp_json_value_t *mcp_schema_boolean_new(ctx);
mcp_json_value_t *mcp_schema_array_new(ctx, mcp_json_value_t *items);

mcp_status_t               mcp_schema_add_property(ctx, schema, name, subschema);
mcp_status_t               mcp_schema_add_required(ctx, schema, name);
mcp_status_t               mcp_schema_add_enum(ctx, schema, mcp_json_value_t *values);
mcp_status_t               mcp_schema_set_minimum(ctx, schema, double);
mcp_status_t               mcp_schema_set_maximum(ctx, schema, double);
mcp_status_t               mcp_schema_set_description(ctx, schema, const char *);

/* Declarative draft 2020-12 schemas from a static field table */
#define MCP_JSON_SCHEMA_DRAFT_2020_12 "https://json-schema.org/draft/2020-12/schema"
typedef struct mcp_schema_field { ... } mcp_schema_field_t;
#define MCP_SCHEMA_FIELD(name, type, required, desc) ...
#define MCP_SCHEMA_FIELD_ENUM(name, type, required, desc, ...) ...
#define MCP_SCHEMA_FIELD_ARRAY(name, items_type, required, desc) ...
mcp_json_value_t *mcp_schema_from_fields(ctx, const mcp_schema_field_t *fields, size_t n);
mcp_json_value_t *mcp_schema_from_types(ctx, const char *const *types);
 /* type union schema for SEP-2106 arbitrary outputSchema; NULL = {} */

/* MCP_OK on match, MCP_ERR_INVALID_ARGUMENT on mismatch */
mcp_status_t               mcp_schema_validate(ctx, const mcp_json_value_t *schema,
                                       const mcp_json_value_t *instance);
/* same, plus a human-readable failure path on mismatch */
mcp_status_t               mcp_schema_validate_verbose(ctx, schema, instance, char **path_out);
```

---

## Protocol (`mcpkit/protocol/`)

### `message.h`
Opaque `mcp_message_t` wrapping a JSON DOM. Kinds (`mcp_msg_kind_t`):
`MCP_MSG_INVALID / MCP_MSG_REQUEST / MCP_MSG_NOTIFICATION / MCP_MSG_RESPONSE`.

```c
/* Builders */
mcp_message_t *mcp_request_new_number_id(ctx, double id, const char *method,
                                         mcp_json_value_t *params);
mcp_message_t *mcp_request_new_string_id(ctx, const char *id, const char *method,
                                         mcp_json_value_t *params);
mcp_message_t *mcp_response_ok_new(ctx, const mcp_message_t *req,
                                   mcp_json_value_t *result);
mcp_message_t *mcp_response_ok_string_id_new(ctx, const char *id,
                                            mcp_json_value_t *result);
mcp_message_t *mcp_response_ok_number_id_new(ctx, double id,
                                            mcp_json_value_t *result);
mcp_message_t *mcp_response_err_new(ctx, const mcp_message_t *req_or_null,
                                    int code, const char *message,
                                    mcp_json_value_t *data);
mcp_message_t *mcp_notification_new(ctx, const char *method,
                                    mcp_json_value_t *params);

/* Lifecycle */
void           mcp_message_destroy(ctx, mcp_message_t *);
char          *mcp_message_serialize(ctx, const mcp_message_t *);  /* owned */
mcp_message_t *mcp_message_parse(ctx, const char *text, size_t len); /* NULL on fail */

 /* Accessors */
mcp_msg_kind_t mcp_message_kind(ctx, const mcp_message_t *);
const char    *mcp_message_jsonrpc(ctx, const mcp_message_t *);
const char    *mcp_message_method(ctx, const mcp_message_t *);
const mcp_json_value_t *mcp_message_params(ctx, const mcp_message_t *);
mcp_id_type_t  mcp_message_id_type(ctx, const mcp_message_t *);
const char    *mcp_message_id_string(ctx, const mcp_message_t *);
mcp_status_t            mcp_message_id_number(ctx, const mcp_message_t *, double *out);
const mcp_json_value_t *mcp_message_result(ctx, const mcp_message_t *);
mcp_status_t            mcp_message_error_code(ctx, const mcp_message_t *, int *out);
const char    *mcp_message_error_text(ctx, const mcp_message_t *);

/* _meta and result decorators */
const mcp_json_value_t *mcp_message_meta(ctx, const mcp_message_t *);
 /* Borrowed top-level "_meta" object on the envelope; NULL if absent or not an object. */
mcp_status_t mcp_message_set_meta(ctx, mcp_message_t *, mcp_json_value_t *meta);
 /* TAKEs meta; attaches per-request protocol metadata (stateless clients). */
mcp_status_t mcp_result_inject_result_type(ctx, mcp_json_value_t *result);
 /* Adds resultType="complete" (static string, no allocation). INVALID_ARGUMENT on NULL result. */
mcp_status_t mcp_result_inject_meta(ctx, mcp_json_value_t *result, mcp_json_value_t *meta);
 /* set_take semantics: on success OR failure the meta is consumed by the call.
  * NULL meta -> INVALID_ARGUMENT. */
```

RPC status codes used in `mcp_response_err_new` and `mcp_message_error_code`:
| Constant | Value | Meaning |
|---|---|---|
| `MCP_RPC_PARSE_ERROR` | -32700 | invalid JSON |
| `MCP_RPC_INVALID_REQUEST` | -32600 | malformed request |
| `MCP_RPC_METHOD_NOT_FOUND` | -32601 | unknown method |
| `MCP_RPC_INVALID_PARAMS` | -32602 | params failed validation |
| `MCP_RPC_INTERNAL_ERROR` | -32603 | server-internal failure |

### `initialize.h`
```c
mcp_json_value_t *mcp_initialize_params_new_v(ctx, const char *protocol_version,
                                              const char *client_name,
                                              const char *client_version);
/* returns the result JSON; caller destroys */
mcp_status_t              mcp_initialize_params_validate(ctx, const mcp_json_value_t *params);
/* negotiate returns the chosen version string (borrowed static, process lifetime; must not be freed) */
#define MCP_PROTOCOL_VERSION_2026_07_28 "2026-07-28"
#define MCP_PROTOCOL_VERSION_2025_11_25 "2025-11-25"
#define MCP_PROTOCOL_VERSION_LATEST     "2025-11-25"
#define MCP_PROTOCOL_VERSION_2024       "2024-11-05"
mcp_message_t    *mcp_initialized_notification_new(ctx);
```

### `validate.h`
Three-level pipeline. All functions return `mcp_status_t`.

```c
/* L1: JSON-RPC envelope — jsonrpc=="2.0", exactly one of result/error */
mcp_status_t mcp_validate_envelope(ctx, const mcp_message_t *msg);

 /* L2: known method name (shared 15-method server table + 3 spec-known
    non-routed names: roots/list, sampling/createMessage,
    elicitation/create; responses skip this level). A REQUEST for one of the
    non-routed names passes L2 and is answered -32601 by the dispatcher;
    NOTIFICATION kind is consumed by mcp_server_notify. */
mcp_status_t mcp_validate_method(ctx, const mcp_message_t *msg);

/* L3: per-method params rules (incl. full initialize params validation) */
mcp_status_t mcp_validate_params(ctx, const mcp_message_t *msg);

/* Convenience: run all three in order */
mcp_status_t mcp_message_validate(ctx, const mcp_message_t *msg);
```

### `mrtr.h`
Multi Round-Trip Requests protocol types and builders (MCP 2026-07-28):
```c
#define MCP_MRTR_RESULT_TYPE_COMPLETE       "complete"
#define MCP_MRTR_RESULT_TYPE_INPUT_REQUIRED "input_required"

typedef enum mcp_elicit_action {
    MCP_ELICIT_ACCEPT = 0,
    MCP_ELICIT_REJECT = 1,
    MCP_ELICIT_CANCEL = 2,
} mcp_elicit_action_t;

/* Server-side builders: build an InputRequiredResult */
mcp_json_value_t *mcp_mrtr_elicit_request_new(ctx, const char *message,
                                              const char *mode,
                                              mcp_json_value_t *schema);
mcp_json_value_t *mcp_mrtr_result_input_required_new(ctx,
                                                     mcp_json_value_t *input_requests,
                                                     const char *request_state);

/* Introspection helpers */
bool        mcp_mrtr_is_input_required(ctx, const mcp_json_value_t *result);
const char *mcp_mrtr_get_request_state(ctx, const mcp_json_value_t *result);
const mcp_json_value_t *mcp_mrtr_get_input_requests(ctx, const mcp_json_value_t *result);

/* Client-side builder */
mcp_json_value_t *mcp_mrtr_input_response_new(ctx, mcp_elicit_action_t action,
                                              mcp_json_value_t *data);

/* Server-side requestState packing & verification (Phase 2):
   Tamper-proof HMAC-SHA256 signature + TTL expiration check. */
mcp_status_t mcp_mrtr_state_pack(ctx, const mcp_json_value_t *state,
                                 const uint8_t *key, size_t key_len,
                                 uint64_t ttl_ms, char **state_out);
mcp_status_t mcp_mrtr_state_unpack(ctx, const char *state_str,
                                   const uint8_t *key, size_t key_len,
                                   mcp_json_value_t **state_out);
mcp_status_t mcp_mrtr_state_pack_raw(ctx, const void *data, size_t data_len,
                                     const uint8_t *key, size_t key_len,
                                     uint64_t ttl_ms, char **state_out);
mcp_status_t mcp_mrtr_state_unpack_raw(ctx, const char *state_str,
                                       const uint8_t *key, size_t key_len,
                                       void **data_out, size_t *data_len_out);
void         mcp_mrtr_state_free(ctx, char *state);
```

### `tasks.h`
Official MCP Tasks extension (SEP-2663, `io.modelcontextprotocol/tasks`):
```c
typedef enum mcp_task_status {
    MCP_TASK_STATUS_WORKING = 0,
    MCP_TASK_STATUS_INPUT_REQUIRED = 1,
    MCP_TASK_STATUS_COMPLETED = 2,
    MCP_TASK_STATUS_FAILED = 3,
    MCP_TASK_STATUS_CANCELLED = 4
} mcp_task_status_t;

const char   *mcp_task_status_to_string(mcp_task_status_t status);
mcp_status_t  mcp_task_status_from_string(const char *str, mcp_task_status_t *out_status);

mcp_task_desc_t *mcp_task_desc_create(mcp_context_t *ctx, const char *task_id);
void             mcp_task_desc_destroy(mcp_context_t *ctx, mcp_task_desc_t *desc);
mcp_json_value_t *mcp_task_desc_to_json(mcp_context_t *ctx, const mcp_task_desc_t *desc);

mcp_task_mgr_t  *mcp_task_mgr_create(mcp_context_t *ctx);
void             mcp_task_mgr_free(mcp_context_t *ctx, mcp_task_mgr_t *mgr);
mcp_task_desc_t *mcp_task_mgr_create_task(mcp_context_t *ctx, mcp_task_mgr_t *mgr, const char *task_id);
const mcp_task_desc_t *mcp_task_mgr_get(mcp_context_t *ctx, mcp_task_mgr_t *mgr, const char *task_id);
mcp_status_t     mcp_task_mgr_set_status(mcp_context_t *ctx, mcp_task_mgr_t *mgr, const char *task_id, mcp_task_status_t status);
mcp_status_t     mcp_task_mgr_set_result(mcp_context_t *ctx, mcp_task_mgr_t *mgr, const char *task_id, mcp_json_value_t *result);
mcp_status_t     mcp_task_mgr_set_error(mcp_context_t *ctx, mcp_task_mgr_t *mgr, const char *task_id, int code, const char *message);
mcp_status_t     mcp_task_mgr_set_input_requests(mcp_context_t *ctx, mcp_task_mgr_t *mgr, const char *task_id, mcp_json_value_t *requests);
mcp_status_t     mcp_task_mgr_cancel(mcp_context_t *ctx, mcp_task_mgr_t *mgr, const char *task_id);
```

### `skills.h`
Official MCP Skills extension (SEP-2640, `io.modelcontextprotocol/skills`):
```c
mcp_skill_resource_t *mcp_skill_resource_create(mcp_context_t *ctx, const char *path, const char *content);
void                  mcp_skill_resource_destroy(mcp_context_t *ctx, mcp_skill_resource_t *res);

mcp_skill_t *mcp_skill_create(mcp_context_t *ctx, const char *name, const char *uri, const char *description);
void         mcp_skill_destroy(mcp_context_t *ctx, mcp_skill_t *skill);
mcp_status_t mcp_skill_add_resource(mcp_context_t *ctx, mcp_skill_t *skill, mcp_skill_resource_t *res);
mcp_json_value_t *mcp_skill_to_json(mcp_context_t *ctx, const mcp_skill_t *skill);

mcp_skill_registry_t *mcp_skill_registry_create(mcp_context_t *ctx);
void                  mcp_skill_registry_free(mcp_context_t *ctx, mcp_skill_registry_t *reg);
mcp_status_t          mcp_skill_registry_add(mcp_context_t *ctx, mcp_skill_registry_t *reg, mcp_skill_t *skill);
const mcp_skill_t    *mcp_skill_registry_find(mcp_context_t *ctx, const mcp_skill_registry_t *reg, const char *name);
const mcp_skill_t    *mcp_skill_registry_find_by_uri(mcp_context_t *ctx, const mcp_skill_registry_t *reg, const char *uri);
size_t                mcp_skill_registry_count(mcp_context_t *ctx, const mcp_skill_registry_t *reg);
const mcp_skill_t    *mcp_skill_registry_get_at(mcp_context_t *ctx, const mcp_skill_registry_t *reg, size_t index);
```

### `content.h`
Content Annotations and audience tagging (SEP-1249):
```c
typedef enum mcp_content_audience {
    MCP_AUDIENCE_NONE      = 0,
    MCP_AUDIENCE_USER      = (1 << 0),
    MCP_AUDIENCE_ASSISTANT = (1 << 1),
    MCP_AUDIENCE_ALL       = (MCP_AUDIENCE_USER | MCP_AUDIENCE_ASSISTANT)
} mcp_content_audience_t;

typedef struct mcp_content_annotations {
    uint32_t audience;      /* Bitmask of mcp_content_audience_t */
    double priority;        /* 0.0 to 1.0; negative if unspecified */
    char last_modified[64]; /* ISO-8601 timestamp string */
} mcp_content_annotations_t;

mcp_json_value_t *mcp_content_text_new_annotated(ctx, const char *text, const mcp_content_annotations_t *annotations);
mcp_json_value_t *mcp_content_image_new_annotated(ctx, const char *data_b64, const char *mime_type, const mcp_content_annotations_t *annotations);
mcp_json_value_t *mcp_content_resource_new_annotated(ctx, const char *uri, const char *mime_type, const char *text_or_blob, bool is_bin, const mcp_content_annotations_t *annotations);
mcp_status_t      mcp_content_extract_annotations(ctx, const mcp_json_value_t *content_obj, mcp_content_annotations_t *out_annotations);
```

### `uri_template.h`
RFC 6570 URI Template matching and expansion (Level 1 & 2):
```c
mcp_status_t mcp_uri_template_match(mcp_context_t *ctx, const char *pattern, const char *uri, mcp_json_value_t **out_variables);
mcp_status_t mcp_uri_template_expand(mcp_context_t *ctx, const char *pattern, const mcp_json_value_t *variables, char **out_uri);
void         mcp_uri_template_free_string(mcp_context_t *ctx, char *uri);
```
Matches concrete URIs against patterns like `"file:///{+path}"` or `"items/{id}"`, extracts variable values into a JSON object, and expands templates with provided variables.

### `registry.h`
Official MCP Registry server manifest (`mcp.json`) parser, validator, and serializer:
```c
typedef enum {
    MCP_TRANSPORT_KIND_UNKNOWN = 0,
    MCP_TRANSPORT_KIND_STDIO,
    MCP_TRANSPORT_KIND_STREAMABLE_HTTP,
    MCP_TRANSPORT_KIND_SOCKET
} mcp_registry_transport_kind_t;

typedef struct {
    char *name;
    char *version;
    char *description;
    char *author;
    char *license;
    char *repository;
    mcp_registry_transport_kind_t transport;
    bool has_tools;
    bool has_resources;
    bool has_prompts;
} mcp_registry_manifest_t;

mcp_status_t mcp_registry_manifest_parse(mcp_context_t *ctx, const char *json_str, size_t len, mcp_registry_manifest_t *m_out);
mcp_status_t mcp_registry_manifest_validate(mcp_context_t *ctx, const mcp_registry_manifest_t *m, char *err_msg_out);
char        *mcp_registry_manifest_serialize(mcp_context_t *ctx, const mcp_registry_manifest_t *m);
void         mcp_registry_free_string(mcp_context_t *ctx, char *str);
void         mcp_registry_manifest_cleanup(mcp_context_t *ctx, mcp_registry_manifest_t *m);
```
Parses, validates, and generates official MCP Registry server manifest documents (`mcp.json`) for discovering, installing, and publishing servers.

### `sampling.h`
Sampling with Tools extension protocol builders and parsers (SEP-1577):
```c
typedef enum {
    MCP_TOOL_CHOICE_AUTO = 0,
    MCP_TOOL_CHOICE_NONE,
    MCP_TOOL_CHOICE_REQUIRED,
    MCP_TOOL_CHOICE_SPECIFIC
} mcp_sampling_tool_choice_t;

typedef struct {
    const char *name;
    const char *description;
    const mcp_json_value_t *input_schema;
} mcp_sampling_tool_def_t;

mcp_json_value_t *mcp_sampling_params_new(mcp_context_t *ctx, uint32_t max_tokens);
mcp_status_t      mcp_sampling_params_add_tool(mcp_context_t *ctx, mcp_json_value_t *params, const mcp_sampling_tool_def_t *tool);
mcp_status_t      mcp_sampling_params_set_tool_choice(mcp_context_t *ctx, mcp_json_value_t *params, mcp_sampling_tool_choice_t mode, const char *specific_tool_name);
size_t            mcp_sampling_params_get_tool_count(mcp_context_t *ctx, const mcp_json_value_t *params);
const mcp_json_value_t *mcp_sampling_params_get_tool_at(mcp_context_t *ctx, const mcp_json_value_t *params, size_t index);
mcp_status_t      mcp_sampling_params_get_tool_choice(mcp_context_t *ctx, const mcp_json_value_t *params, mcp_sampling_tool_choice_t *out_mode, const char **out_specific_tool_name);
mcp_json_value_t *mcp_sampling_content_tool_use_new(mcp_context_t *ctx, const char *id, const char *name, mcp_json_value_t *input);
mcp_json_value_t *mcp_sampling_content_tool_result_new(mcp_context_t *ctx, const char *tool_use_id, const char *content, bool is_error);
```
Constructs and inspects `sampling/createMessage` requests carrying tool definitions and tool choice modes, and builds `tool_use` / `tool_result` content blocks for LLM message exchanges.

### `json_stream.h`
High-speed streaming JSON-RPC 2.0 serializer (`mcp_json_stream_t`):
```c
typedef struct mcp_json_stream mcp_json_stream_t;

void mcp_json_stream_init(mcp_json_stream_t *s, char *buf, size_t cap);
mcp_status_t mcp_json_stream_write_response_envelope(mcp_json_stream_t *s,
                                                     mcp_json_rpc_id_t id,
                                                     const char *raw_result_json);
mcp_status_t mcp_json_stream_write_error_envelope(mcp_json_stream_t *s,
                                                  mcp_json_rpc_id_t id,
                                                  int error_code,
                                                  const char *message,
                                                  const char *raw_data_json);
mcp_status_t mcp_json_stream_write_notification(mcp_json_stream_t *s,
                                                const char *method,
                                                const char *raw_params_json);
```
Directly formats JSON-RPC envelopes into pre-allocated memory buffers, completely bypassing DOM tree creation and destruction overhead (microbenchmark: 15.2M QPS).

### `policy.h`
Version-dependent protocol policy queries for server routes.
Centralizes 2026-07-28 behavior gates that would otherwise scatter through
route handlers and transport code (deprecated method detection, deterministic
list sorting, default cache hint injection, and P3 authorization hardening gates):
```c
/* 2026: deprecated methods (ping, logging/setLevel, resources/subscribe,
   resources/unsubscribe are removed) */
bool mcp_proto_policy_method_deprecated(mcp_context_t *ctx,
                                        const mcp_session_t *session,
                                        const char *method);
/* 2026: default cache hints (ttlMs:0 + cacheScope:"private") when unset */
bool mcp_proto_policy_cache_defaults_applied(mcp_context_t *ctx,
                                             const mcp_session_t *session);
/* 2026: sort tools/resources/prompts lists by name */
bool mcp_proto_policy_sort_lists_by_name(mcp_context_t *ctx,
                                         const mcp_session_t *session);
/* P3: true when negotiated version >= 2025-11-25 (drives RFC 9207 MUST,
   RFC 9728 resource_metadata, CIMD deprecation headers, SEP-835 scope) */
bool mcp_proto_policy_auth_hardening_active(mcp_context_t *ctx,
                                            const mcp_session_t *session);
/* P3: true when negotiated version >= 2025-11-25 and DCR is in its
   deprecation window (drives DCR deprecation headers / CIMD preferred) */
bool mcp_proto_policy_cimd_preferred(mcp_context_t *ctx,
                                     const mcp_session_t *session);
/* P4-a T0: true when negotiated version >= 2026-07-28
   (drives SEP-2243 Mcp-Param-* consistency check and client mirroring) */
bool mcp_proto_policy_sep2243_active(mcp_context_t *ctx,
                                     const mcp_session_t *session);
```

---

## Server (`mcpkit/server/`)

### `server.h`
```c
mcp_server_t *mcp_server_create(mcp_context_t *ctx, const char *name,
                                const char *version);
void          mcp_server_destroy(mcp_context_t *ctx, mcp_server_t *s);

/* Ownership: after add_*, the server owns the object; destroy frees it. */
mcp_status_t           mcp_server_add_tool(ctx, s, mcp_tool_t *);
mcp_status_t           mcp_server_add_resource(ctx, s, mcp_resource_t *);
mcp_status_t           mcp_server_add_resource_template(ctx, s, mcp_resource_template_t *);
mcp_status_t           mcp_server_add_prompt(ctx, s, mcp_prompt_t *);

mcp_session_t *mcp_server_create_session(ctx, s);
void           mcp_server_destroy_session(ctx, s, mcp_session_t *);

/* Core dispatch: validates, routes, fills resp (caller destroys on OK). */
mcp_status_t           mcp_server_dispatch(ctx, s, session, mcp_message_t *req,
                                  mcp_message_t **resp_out);
mcp_status_t           mcp_server_notify(ctx, s, session, mcp_message_t *notif);

/* Capabilities & Instructions advertisement */
mcp_status_t           mcp_server_set_capabilities(ctx, s, const mcp_json_value_t *caps_json);
mcp_status_t           mcp_server_set_instructions(mcp_server_t *srv, const char *instructions);
const char            *mcp_server_get_instructions(const mcp_server_t *srv);

/* Bidirectional Server->Client RPC & Ping */
mcp_status_t           mcp_server_ping_client(ctx, s, session, mcp_client_response_fn cb, void *user_data, uint64_t *assigned_id_out);
mcp_status_t           mcp_server_set_roots_changed_handler(ctx, s, mcp_server_roots_changed_fn handler, void *user_data);

/* Server notifications: resources list changed & logging */
mcp_status_t           mcp_server_notify_resources_changed(ctx, s);
mcp_status_t           mcp_server_send_log(ctx, s, session, mcp_log_level_t level, const char *logger_name, const mcp_json_value_t *data);
mcp_status_t           mcp_server_send_log_text(ctx, s, session, mcp_log_level_t level, const char *logger_name, const char *text);

/* Server->client push: enqueue a notification; drained by serve loops
   (mcp_stdio_serve / mcp_loop_run) or a host-owned transport. TAKES
   params on OK, caller retains on error. */
mcp_status_t           mcp_server_notify_client(ctx, s, const char *method,
                                       mcp_json_value_t *params);
mcp_status_t           mcp_server_session_notify(ctx, s, session, const char *method,
                                        mcp_json_value_t *params);
mcp_status_t           mcp_server_session_close_subscription(ctx, s, session,
                                                    mcp_message_t **resp_out);
/* Pop one pending push (LIFO); caller owns and destroys the message.
   MCP_ERR_NOT_FOUND with *out = NULL when empty. */
mcp_status_t           mcp_server_outbox_pop(ctx, s, mcp_message_t **out);

/* Server->client numbered request (e.g. roots/list, sampling/createMessage):
    built with the server's next_server_id counter (starts at 1000.0 to
    avoid collision with client-side request IDs which start at 1.0),
    enqueued in the outbox; serve loops drain it before each transport
    read. TAKES params on OK, caller retains on error. */
mcp_status_t           mcp_server_request_client(ctx, s, const char *method,
                                        mcp_json_value_t *params);

/* Observability: lock-free atomic counters (monotonic, never reset) */
typedef struct mcp_server_counters {
    uint64_t requests_total;        /* dispatch entries */
    uint64_t requests_error;        /* requests ending in an RPC error */
    uint64_t notifications_total;   /* successful notifications */
    uint64_t tools_called;          /* tool handler invocations */
} mcp_server_counters_t;
mcp_status_t           mcp_server_counters(ctx, s, mcp_server_counters_t *out);

/* Request tracer hook: BEGIN/END per dispatch with method, status
   (0 on success, RPC code on error) and duration_ns. May fire on worker
   threads — the callback must be thread-safe and must not call back
   into the server. */
typedef enum { MCP_TRACE_BEGIN, MCP_TRACE_END } mcp_trace_event_t;
typedef void (*mcp_trace_fn)(mcp_context_t *ctx, mcp_trace_event_t ev,
                             const char *method, int status,
                             uint64_t duration_ns, void *userdata);
/* Statelessness: host configures list-cache TTL/scope and response _meta
   (cloned internally; caller may free the original after calling).
   ttl_ms=0 / scope=NULL omits the corresponding fields from list results. */
mcp_status_t  mcp_server_set_list_cache(ctx, s, uint64_t ttl_ms, const char *scope_or_null);
mcp_status_t  mcp_server_set_response_meta(ctx, s, mcp_json_value_t *meta_or_null);

/* P3 T3: RFC 9728 Protected Resource Metadata configuration.
   Value-copy semantics; has_pr_meta=false (default) -> GET
   /.well-known/oauth-protected-resource returns 404, 401 challenge
   omits resource_metadata. Once set, 401 under 2025-11-25+ sessions
   includes resource_metadata=\"<resource>\" in WWW-Authenticate. */
mcp_status_t mcp_server_set_protected_resource_metadata(ctx, s,
    const mcp_protected_resource_metadata_t *pr_meta);
const mcp_protected_resource_metadata_t *mcp_server_get_protected_resource_metadata(
    ctx, s);   /* borrowed; NULL when has_pr_meta==false */
```

### `tool.h`
```c
mcp_tool_t *mcp_tool_new(ctx, const char *name, const char *desc,
                         mcp_json_value_t *input_schema,
                         mcp_tool_handler_fn handler, void *user_data);
/* V1 handler signature */
typedef mcp_status_t (*mcp_tool_handler_fn)(
    mcp_context_t *ctx, mcp_session_t *session,
    const mcp_json_value_t *args, void *user_data,
    mcp_json_value_t **result_out);

/* V2 MRTR-capable tool */
typedef struct mcp_tool_call_ctx {
    const mcp_json_value_t *args;            /* request arguments */
    const mcp_json_value_t *input_responses; /* client responses on retry */
    const char             *request_state;   /* server-embedded state token */
    const mcp_json_value_t *progress_token;  /* progress token from _meta */
    mcp_session_t          *session;         /* current session */
    void                   *cancellation_token; /* request cancellation token */
} mcp_tool_call_ctx_t;

bool         mcp_tool_is_cancelled(const mcp_tool_call_ctx_t *call_ctx);
const char  *mcp_tool_cancel_reason(const mcp_tool_call_ctx_t *call_ctx);
mcp_status_t mcp_tool_report_progress(mcp_context_t *ctx,
                                      const mcp_tool_call_ctx_t *call_ctx,
                                      double progress, double total,
                                      const char *message_or_null);

typedef mcp_status_t (*mcp_tool_handler_v2_fn)(
    mcp_context_t *ctx, mcp_session_t *session,
    const mcp_tool_call_ctx_t *call_ctx, void *user_data,
    mcp_json_value_t **result_out);

mcp_tool_t *mcp_tool_new_v2(ctx, const char *name, const char *desc,
                            mcp_json_value_t *input_schema,
                            mcp_tool_handler_v2_fn handler, void *user_data);

void          mcp_tool_destroy(ctx, mcp_tool_t *);

/* Visibility (MCP Apps layer; default = BOTH) */
typedef enum mcp_tool_visibility {
    MCP_TOOL_VIS_MODEL = 0,
    MCP_TOOL_VIS_APP   = 1,
    MCP_TOOL_VIS_BOTH  = 2,
} mcp_tool_visibility_t;
mcp_status_t           mcp_tool_set_visibility(ctx, mcp_tool_t *, mcp_tool_visibility_t);
mcp_status_t           mcp_tool_require_perms(ctx, mcp_tool_t *, uint32_t perm_mask);

/* Tool-level _meta advertised in tools/list (TAKEs ownership; NULL clears) */
mcp_status_t           mcp_tool_set_meta(ctx, mcp_tool_t *, mcp_json_value_t *meta);
const mcp_json_value_t *mcp_tool_meta(const mcp_tool_t *);  /* borrowed */
```

### `resource.h` / `prompt.h`
```c
/* handler: (ctx, session, uri, user_data, contents_out) */
mcp_resource_t *mcp_resource_new(ctx, const char *uri, const char *name,
                                 const char *mime_type_or_null,
                                 mcp_resource_read_fn on_read, void *ud);
void            mcp_resource_destroy(ctx, mcp_resource_t *);
mcp_status_t    mcp_resource_set_description(ctx, mcp_resource_t *, const char *desc);
mcp_status_t    mcp_resource_set_size(mcp_resource_t *, int64_t size);
mcp_status_t    mcp_resource_set_annotations(ctx, mcp_resource_t *, const mcp_json_value_t *annotations);

/* Resource templates (RFC 6570 Level 4 pattern matching) */
mcp_resource_template_t *mcp_resource_template_new(ctx, const char *uri_template,
                                                   const char *name, const char *desc,
                                                   const char *mime_type,
                                                   mcp_resource_template_read_fn on_read,
                                                   void *ud);
void            mcp_resource_template_destroy(ctx, mcp_resource_template_t *);
mcp_status_t    mcp_resource_template_set_annotations(ctx, mcp_resource_template_t *, const mcp_json_value_t *annotations);

/* handler: (ctx, session, args_or_null, user_data, messages_out) */
mcp_prompt_t   *mcp_prompt_new(ctx, const char *name, const char *desc,
                               mcp_prompt_get_fn on_get, void *ud);
void           mcp_prompt_destroy(ctx, mcp_prompt_t *);
mcp_status_t    mcp_prompt_add_argument(ctx, mcp_prompt_t *, const char *name, const char *desc, bool required);

/* Prompt message builders */
mcp_json_value_t *mcp_prompt_message_new(ctx, const char *role, mcp_json_value_t *content);
mcp_json_value_t *mcp_prompt_message_new_text(ctx, const char *role, const char *text);
```

### `session.h`
```c
 bool mcp_session_is_initialized(ctx, const mcp_session_t *);
 /* Borrowed top-level _meta captured from the initialize request; NULL if absent. */
const mcp_json_value_t *mcp_session_client_meta(ctx, const mcp_session_t *);
 /* Apps-host flag: affects tool visibility filter in tools/list */
mcp_status_t  mcp_session_set_apps_host(ctx, mcp_session_t *, int flag);
bool mcp_session_is_apps_host(ctx, const mcp_session_t *);
/* Permission grants (mask semantics: 0 = none; all-bits = all granted) */
mcp_status_t  mcp_session_grant(ctx, mcp_session_t *, uint32_t perm_mask);
mcp_status_t  mcp_session_revoke(ctx, mcp_session_t *, uint32_t perm_mask);
bool mcp_session_grants(ctx, const mcp_session_t *, uint32_t perm_mask);
/* nonzero if any bit in mask is granted */

/* Subscriptions (SEP-2575) */
bool mcp_session_has_active_subscription(ctx, const mcp_session_t *);
bool mcp_session_is_subscribed_to_notification(ctx, const mcp_session_t *, const char *method, const mcp_json_value_t *params);
mcp_status_t  mcp_session_build_notification(ctx, const mcp_session_t *, const char *method, mcp_json_value_t *params, mcp_message_t **out);
mcp_status_t  mcp_session_build_subscription_closure(ctx, mcp_session_t *, mcp_message_t **resp_out);
```

### `dispatcher.h`
Per-session message queue plus single-step processing.
```c
mcp_queue_t  *mcp_queue_create(ctx);
void          mcp_queue_destroy(ctx, mcp_queue_t *q);
mcp_status_t  mcp_queue_push(ctx, q, session, msg);
mcp_status_t  mcp_queue_pop(ctx, q, session_out, msg_out);
size_t        mcp_queue_size(ctx, const mcp_queue_t *q);
mcp_status_t  mcp_server_process_one(ctx, server, q, resp_out);
```
Ownership: the queue TAKES the message on `mcp_queue_push` success (`MCP_OK`);
on error the message is NOT consumed and the caller retains it. `mcp_queue_pop`
hands ownership to the caller on `MCP_OK`. `mcp_server_process_one` destroys
the message internally after dispatch; on `MCP_OK` `*resp_out` is a
caller-owned response (NULL when the message was a notification).
Push fails with `MCP_ERR_NOMEM` once the queue holds `MCP_QUEUE_MAX_LEN`
(1024) messages — the host must drain before pushing more. The queue borrows
the session pointer; it does not own sessions.

List pagination: `tools/list`, `resources/list`, `prompts/list` return at
most 100 entries per call. Pass the returned `nextCursor` string back as
`params.cursor` for the next page; the last page omits `nextCursor`.
A malformed `cursor` fails with `MCP_ERR_INVALID_PARAMS`.

### Advanced protocol methods

 `logging/setLevel` (`debug`/`info`/`notice`/`warning`/`error`, `warn`
 accepted as an alias) sets the per-server log floor that gates the
 dispatcher's `dlogf_srv` sites; requests carrying `_meta["io.modelcontextprotocol/logLevel"]`
 also dynamically update the log floor. `resources/subscribe` /
 `resources/unsubscribe` maintain a per-server deduplicated subscription set
 (idempotent); `resources/templates/list` and `resources/read` are decorated
 with `ttlMs` and `cacheScope` as CacheableResults (SEP-2549 / SEP-2575).
 `subscriptions/listen` opens a notification stream with registered filters
 (`toolsListChanged`, `promptsListChanged`, `resourcesListChanged`,
 `resourceSubscriptions`) and returns `notifications/subscriptions/acknowledged`
 carrying `_meta["io.modelcontextprotocol/subscriptionId"]` (SEP-2575).
 Advanced notifications (`notifications/cancelled`, `notifications/progress`,
 the four `*_list_changed`, `notifications/resources/updated`, `logging/message`,
 `notifications/subscriptions/acknowledged`) are consumed by `mcp_server_notify`
 (counter bump + DEBUG log, no response).

 `server/discover` returns a full capability object: `serverName`,
 `serverVersion`, `protocolVersion`, `toolsCount`, `resourcesCount`,
 `promptsCount`, `listTtlMs`/`listCacheScope` (only when configured),
 `supportsStateless`/`supportsMeta` (both `true`), and `resultType: "complete"`.

---

## Transport (`mcpkit/transport/`)

### `transport.h`
Four-method interface. All backends implement these:
```c
typedef struct {
    int (*start)(mcp_context_t *, mcp_transport_t *);
    int (*send) (mcp_context_t *, mcp_transport_t *, const char *, size_t);
    int (*recv) (mcp_context_t *, mcp_transport_t *, char **line_out);
    int (*stop) (mcp_context_t *, mcp_transport_t *);
} mcp_transport_ops_t;

mcp_transport_t *mcp_transport_create(ctx, const mcp_transport_ops_t *ops,
                                      void *backend);
void             mcp_transport_destroy(ctx, mcp_transport_t *t);
mcp_status_t              mcp_transport_start(ctx, mcp_transport_t *t);
mcp_status_t              mcp_transport_stop(ctx, mcp_transport_t *t);
mcp_status_t              mcp_transport_send(ctx, mcp_transport_t *t,
                                    const char *data, size_t len);
mcp_status_t              mcp_transport_recv(ctx, mcp_transport_t *t, char **line_out);
void            *mcp_transport_backend(ctx, mcp_transport_t *t);

/* Per-call I/O timeouts in ms (0 = block forever, the default).
   Stored on the wrapper; socket and stdio backends honor them and
   return MCP_ERR_TIMEOUT on expiry. */
mcp_status_t              mcp_transport_set_timeout(ctx, mcp_transport_t *t,
                                          uint64_t read_ms, uint64_t write_ms);
mcp_status_t              mcp_transport_get_timeout(ctx, const mcp_transport_t *t,
                                          uint64_t *read_ms_out,
                                          uint64_t *write_ms_out);
```
`recv` returns `MCP_ERR_IO` when the input stream is at EOF and there is no
incomplete line. `send` is fire-and-forget on stdio (line-buffered); on
HTTP it appends to the request buffer.

### `stdio.h`
```c
mcp_transport_t *mcp_stdio_transport_create(ctx, FILE *in, FILE *out);
/* NULL in/out → uses stdin/stdout */
mcp_status_t              mcp_stdio_serve(ctx, mcp_server_t *, mcp_transport_t *t);
mcp_status_t              mcp_stdio_serve_with_client(ctx, mcp_server_t *, mcp_client_t *client_or_null, mcp_transport_t *t);
```
Framing: one JSON-RPC message per line (`\n`-terminated, `\r` stripped).
Oversized lines (> `MCP_PROTOCOL_MAX_MESSAGE_BYTES` = 4 MB) are discarded
and `recv` returns `MCP_ERR_PROTOCOL`. Honors the wrapper recv timeout
(`MCP_ERR_TIMEOUT` on expiry); returns `MCP_ERR_CANCELLED` once
`mcp_shutdown_requested()` is set.

### `socket.h`
```c
mcp_transport_t *mcp_socket_transport_create(ctx, const char *host_or_null,
                                             uint16_t port, bool server_mode);
mcp_status_t mcp_socket_serve(ctx, mcp_server_t *srv, uint16_t port,
                     mcp_executor_t *pool_or_null);
```
`mcp_socket_transport_create`: in server mode binds+listens on 0.0.0.0:port
(port 0 = ephemeral); in client mode connects immediately. `start()` in
server mode accepts a single connection; in client mode it is a no-op.

`mcp_socket_serve`: accept-loop on the calling thread; each accepted
connection is submitted to `pool` (threadpool) and served by a worker.
Blocks until `mcp_shutdown_requested()`; drains `pool` before returning.
`pool_or_null` = NULL runs each connection inline (sequential, no
concurrency). Newline-framed, same 4 MB cap as stdio.

### `tls.h`
*(OpenSSL; built only when `MCPKIT_BUILD_TLS=ON`)*
```c
mcp_transport_t *mcp_tls_transport_create(ctx, const char *host_or_null,
                                          uint16_t port, bool server_mode,
                                          const char *cert_or_null,
                                          const char *key_or_null);
```
Server: `port` = listen port, `cert`/`key` = PEM file paths.
Client: `host_or_null` = "127.0.0.1" or IP, `port` = server port,
`cert`/`key` = NULL (no peer cert verification by default).
The TLS handshake is deferred to `mcp_transport_start()` for both
modes (server runs `SSL_accept` on the accepted conn; client runs
`SSL_connect`).  Call `start()` on both sides before using
`send`/`recv`; a second `start()` is a no-op.
Line framing, 4 MB cap, deadline semantics match `socket.h`.
Link OpenSSL PRIVATE to `mcpkit_core` only when `MCPKIT_BUILD_TLS=ON`.

### `http.h`
Buffer-level HTTP/1.1 parser/builder (no sockets).
```c
mcp_http_request_t *mcp_http_parse_request(ctx, const char *data, size_t len);
void                mcp_http_request_destroy(ctx, mcp_http_request_t *req);
mcp_http_method_t   mcp_http_request_method(ctx, const mcp_http_request_t *);
const char         *mcp_http_request_target(ctx, const mcp_http_request_t *);
const char         *mcp_http_header(ctx, const mcp_http_request_t *, const char *name);
const char         *mcp_http_request_body(ctx, const mcp_http_request_t *, size_t *len_out);
mcp_http_request_t *mcp_http_request_new(ctx, mcp_http_method_t method, const char *target);
mcp_status_t                 mcp_http_request_set_header(ctx, mcp_http_request_t *req, const char *name, const char *value);
mcp_status_t                 mcp_http_request_set_body(ctx, mcp_http_request_t *req, const char *body, size_t len);
const char         *mcp_http_request_serialize(ctx, mcp_http_request_t *req);
mcp_status_t                 mcp_http_request_set_mcp_metadata(ctx, mcp_http_request_t *req, const char *proto_ver, const char *method, const char *name);
/* P4-a T4: set a Mcp-Param-{Name} header (SEP-2243 client-side mirroring).
   `name` is the suffix (e.g. "Region"); the library prefixes "Mcp-Param-".
   The value is the encoded result (plain string, or =?base64?…?= sentinel
   when the original value was not plain-ASCII-safe). */
mcp_status_t                 mcp_http_request_set_xmcp_param(ctx, mcp_http_request_t *req, const char *name, const char *value);

mcp_http_response_t *mcp_http_response_new(ctx, int status, const char *reason);
mcp_status_t                  mcp_http_response_set_header(ctx, resp, const char *name, const char *value);
mcp_status_t                  mcp_http_response_set_body(ctx, resp, const char *body, size_t len);
const char          *mcp_http_response_serialize(ctx, mcp_http_response_t *resp);
void                 mcp_http_response_destroy(ctx, mcp_http_response_t *resp);
```

### `streamable_http.h`
Session-management serve loop over `mcp_http_io_t` (opaque read/write callbacks):
```c
mcp_status_t mcp_http_serve(ctx, mcp_server_t *, mcp_http_io_t *io);
/* Wraps a JSON-RPC body as an SSE-compatible event stream (owned string) */
char       *mcp_sse_wrap(ctx, const char *json_text);
/* Bearer-token auth gate: every POST must carry "Authorization: Bearer <tok>";
   callback returns false or header missing/non-Bearer -> 401 + WWW-Authenticate.
   auth_fn==NULL is identical to mcp_http_serve. GET/DELETE unaffected. */
typedef bool (*mcp_http_auth_fn)(mcp_context_t *ctx,
                                  const char *bearer_token, void *user_data);
mcp_status_t mcp_http_serve_with_auth(ctx, mcp_server_t *, mcp_http_io_t *,
                                       mcp_http_auth_fn auth_fn, void *auth_ud);

/* P3 T4: SEP-835 incremental scope consent.
   The v2 callback returns a structured result so a host can distinguish
   a plain DENY from a SCOPE_INSUFFICIENT rejection; the 401 challenge
   composes RFC 6750 / RFC 9728 / SEP-835 fragments (scope,
   resource_metadata, error_description), each NULL fragment omitted. */
typedef enum mcp_http_auth_result_code {
    MCP_HTTP_AUTH_OK = 0,
    MCP_HTTP_AUTH_DENY,
    MCP_HTTP_AUTH_SCOPE_INSUFFICIENT
} mcp_http_auth_result_code_t;
typedef struct mcp_http_auth_result {
    mcp_http_auth_result_code_t code;
    const char *scope;             /* space-separated, SCOPE_INSUFFICIENT only */
    const char *resource_metadata; /* RFC 9728 URL, optional */
    const char *error_description; /* free-form reason, optional */
} mcp_http_auth_result_t;
typedef void (*mcp_http_auth_result_v2_fn)(mcp_context_t *ctx,
                                           const char *bearer_token,
                                           void *user_data,
                                           mcp_http_auth_result_t *out);
mcp_status_t mcp_http_serve_with_auth_v2(ctx, mcp_server_t *, mcp_http_io_t *,
                                          mcp_http_auth_result_v2_fn auth_fn_v2,
                                          void *auth_user_data);
```
Accepts `POST` (JSON-RPC body), `GET` (SSE stream or 405), `DELETE`
(session teardown). Sessions are loop-local (up to 16, `sess-N` ids);
destroyed when the loop exits. Validates `MCP-Protocol-Version`,
`Mcp-Method`, and `Mcp-Name` header mirroring on POST requests per
SEP-2243, rejecting mismatches with HTTP 400 and standard JSON-RPC errors
(`MCP_RPC_HEADER_MISMATCH` -32020 / `MCP_RPC_UNSUPPORTED_PROTOCOL_VERSION` -32022).

**P3 T3 routing:** `GET /.well-known/oauth-protected-resource` is a public
endpoint (no auth) that returns 200 + the configured PRM JSON when
`mcp_server_set_protected_resource_metadata` has been called, or 404
otherwise. When the PRM is configured and the request's
`MCP-Protocol-Version` header is at or above 2025-11-25, `send_unauthorized`
in `handle_post` appends `resource_metadata="<resource>"` to the
`WWW-Authenticate` Bearer challenge (MUST-grade under 2026; the gate is
the same boolean, MUST/SHOULD distinction is documented in the P3 spec).

### `http_io_posix.h`
Reusable POSIX file-descriptor backend for `mcp_http_io_t` (built with
`MCPKIT_BUILD_HTTP=ON`). Bridges any connected socket (or pipe) to the
synchronous Streamable HTTP serve loop; the host keeps ownership of the
descriptor and the adapter never closes it.
```c
typedef struct mcp_http_io_posix {
    int fd;                    /* borrowed descriptor; never closed here */
    uint64_t read_timeout_ms;  /* 0 = wait indefinitely (the default) */
    uint64_t write_timeout_ms; /* 0 = wait indefinitely */
} mcp_http_io_posix_t;
void       mcp_http_io_posix_init(mcp_http_io_t *io, mcp_http_io_posix_t *state, int fd);
void       mcp_http_io_posix_set_timeout(mcp_http_io_posix_t *state,
                                         uint64_t read_ms, uint64_t write_ms);
/* Convenience: serve one Streamable HTTP connection on fd (stack-local
   adapter + mcp_http_serve). Returns MCP_OK on clean EOF, MCP_ERR_TIMEOUT
   on timeout, MCP_ERR_IO on errors. */
mcp_status_t mcp_http_serve_fd(mcp_context_t *ctx, mcp_server_t *server, int fd);
```

### `http_client.h`
Built-in Streamable HTTP **client** transport: bridge a live server to
`mcp_client_create()` with plain POSIX sockets (zero extra deps) and
optional OpenSSL TLS.  `send` posts the JSON-RPC body and reads the
response synchronously (JSON or SSE `data:` events), capturing the
server-issued `Mcp-Session-Id`; `recv` pops the stashed JSON-RPC
messages.  HTTP 4xx/5xx are converted into a synthesized JSON-RPC error
response (`code -32000`).
```c
typedef struct mcp_http_client_opts {
    const char *host;          /* required */
    uint16_t    port;         /* required */
    const char *path;         /* optional; NULL = "/mcp" */
    const char *extra_headers;/* optional raw header lines, each CRLF-terminated */
    bool        tls;          /* requires MCPKIT_BUILD_TLS=ON */
} mcp_http_client_opts_t;
mcp_transport_t *mcp_http_client_create(mcp_context_t *ctx,
                                        const mcp_http_client_opts_t *opts);
/* Stop + free the backend and the wrapper (call after mcp_client_destroy). */
void mcp_http_client_destroy(mcp_context_t *ctx, mcp_transport_t *transport);
```

### `sse.h`
W3C Server-Sent Events (SSE) streaming frame parser:
```c
typedef struct mcp_sse_event {
    const char *event;      /* Event type, defaults to "message" */
    const char *data;       /* Event data, multiline concatenated with '\n' */
    const char *id;         /* Event ID string, or NULL */
    int64_t retry_ms;       /* Reconnection retry time in ms, or -1 */
} mcp_sse_event_t;

typedef void (*mcp_sse_event_cb)(const mcp_sse_event_t *ev, void *userdata);

mcp_sse_parser_t *mcp_sse_parser_create(mcp_context_t *ctx, mcp_sse_event_cb on_event, void *userdata);
mcp_status_t      mcp_sse_parser_feed(mcp_context_t *ctx, mcp_sse_parser_t *parser, const char *chunk, size_t len);
const char       *mcp_sse_parser_last_event_id(mcp_context_t *ctx, const mcp_sse_parser_t *parser);
void              mcp_sse_parser_destroy(mcp_context_t *ctx, mcp_sse_parser_t *parser);
```
Streaming parser handling arbitrary chunk boundaries, CRLF/CR/LF line endings, multiline data accumulation, comments, and `Last-Event-ID` tracking for connection resumption.

### `ws.h`
RFC 6455 WebSocket transport and frame codec (zero-dependency C23):
```c
typedef enum {
    MCP_WS_OP_CONT   = 0x0,
    MCP_WS_OP_TEXT   = 0x1,
    MCP_WS_OP_BINARY = 0x2,
    MCP_WS_OP_CLOSE  = 0x8,
    MCP_WS_OP_PING   = 0x9,
    MCP_WS_OP_PONG   = 0xA,
} mcp_ws_opcode_t;

typedef struct {
    bool fin;
    mcp_ws_opcode_t opcode;
    bool masked;
    uint8_t mask_key[4];
    size_t payload_len;
    char *payload;
} mcp_ws_frame_t;

mcp_status_t mcp_ws_parse_frame(mcp_context_t *ctx, const uint8_t *buf, size_t len,
                                mcp_ws_frame_t *frame_out, size_t *consumed_out);
mcp_status_t mcp_ws_encode_frame(mcp_context_t *ctx, const mcp_ws_frame_t *frame,
                                 uint8_t **out, size_t *out_len);
void mcp_ws_frame_destroy(mcp_context_t *ctx, mcp_ws_frame_t *frame);

mcp_transport_t *mcp_ws_transport_create(mcp_context_t *ctx, int fd, bool is_client);
mcp_transport_t *mcp_ws_client_connect(mcp_context_t *ctx, const char *url);
```

### `async_server.h`
High-concurrency unified async server for Streamable HTTP/SSE and WebSocket:
```c
typedef struct {
    uint16_t port;                /**< Port to listen on (0 = ephemeral). */
    const char *bind_addr;        /**< Interface to bind (default "0.0.0.0" if NULL). */
    size_t max_connections;       /**< Max concurrent connections (default 10000 if 0). */
    uint32_t keepalive_timeout_s; /**< Idle session timeout in seconds (default 60 if 0). */
    bool enable_websocket;        /**< Accept WebSocket upgrade requests (default true). */
    bool enable_sse;              /**< Accept SSE streaming requests (default true). */
} mcp_async_server_config_t;

mcp_async_server_t *mcp_async_server_create(mcp_context_t *ctx, mcp_server_t *server,
                                            mcp_executor_t *pool,
                                            const mcp_async_server_config_t *cfg);
uint16_t mcp_async_server_get_port(const mcp_async_server_t *s);
void mcp_async_server_destroy(mcp_context_t *ctx, mcp_async_server_t *s);
mcp_status_t mcp_async_server_run(mcp_context_t *ctx, mcp_async_server_t *s);
mcp_status_t mcp_async_server_step(mcp_context_t *ctx, mcp_async_server_t *s, int timeout_ms);
void mcp_async_server_stop(mcp_context_t *ctx, mcp_async_server_t *s);
size_t mcp_async_server_active_connections(const mcp_async_server_t *s);
```

### `ring_buffer.h`
Thread-safe event ring buffer for SSE / Streamable HTTP resumption (`mcp_event_ring_buffer_t`):
```c
typedef struct mcp_event_ring_buffer mcp_event_ring_buffer_t;
typedef void (*mcp_event_replay_fn)(uint64_t id, const char *data, size_t len, void *userdata);

mcp_event_ring_buffer_t *mcp_event_ring_buffer_create(const mcp_allocator_t *alloc,
                                                      size_t capacity);
void         mcp_event_ring_buffer_destroy(mcp_event_ring_buffer_t *rb);
mcp_status_t mcp_event_ring_buffer_push(mcp_event_ring_buffer_t *rb,
                                        const char *data, size_t len,
                                        uint64_t *assigned_id);
mcp_status_t mcp_event_ring_buffer_replay(mcp_event_ring_buffer_t *rb,
                                          uint64_t last_event_id,
                                          mcp_event_replay_fn replay_fn,
                                          void *userdata);
```
Maintains a bounded history of SSE event payloads with monotonic 64-bit sequence IDs. Enables transparent event replay upon reconnection with `Last-Event-ID` and returns `MCP_ERR_NOT_FOUND` (HTTP 410 Gone) when requested events have rolled off the buffer.

---

## Client (`mcpkit/client/`)

### `client.h`
Synchronous client over any `mcp_transport_t`. Caller owns all returned
JSON values; client takes `params` on every failure path (no leaks).

```c
mcp_client_t *mcp_client_create(ctx, mcp_transport_t *t);
void         mcp_client_destroy(ctx, mcp_client_t *c);
mcp_status_t          mcp_client_connect(ctx, mcp_client_t *c);

/* Lifecycle selection (2026-07-28 stateless vs legacy handshake) */
typedef enum mcp_client_lifecycle {
    MCP_CLIENT_LIFECYCLE_INITIALIZE = 0,  /* legacy initialize + initialized */
    MCP_CLIENT_LIFECYCLE_DISCOVER,        /* server/discover + per-request _meta */
    MCP_CLIENT_LIFECYCLE_AUTO,            /* discover, fall back to initialize */
} mcp_client_lifecycle_t;
mcp_status_t mcp_client_connect_ex(ctx, mcp_client_t *c,
                                   mcp_client_lifecycle_t lifecycle,
                                   const char *client_name,
                                   const char *client_version,
                                   const char *preferred_version_or_null);
 /* DISCOVER sends server/discover without a handshake and injects
  * io.modelcontextprotocol/{protocolVersion,clientInfo,capabilities} into
  * the _meta of every subsequent request. AUTO falls back to initialize. */

mcp_status_t          mcp_client_disconnect(ctx, mcp_client_t *c);

/* SEP-2549 transparent response cache (enabled by default) */
void         mcp_client_set_response_cache_enabled(ctx, mcp_client_t *, bool enabled);
bool         mcp_client_response_cache_enabled(const mcp_client_t *);
size_t       mcp_client_response_cache_size(const mcp_client_t *);
size_t       mcp_client_response_cache_hits(const mcp_client_t *);
void         mcp_client_clear_response_cache(ctx, mcp_client_t *);
#define      MCP_CLIENT_LIST_MAX_PAGES 64
 /* Cacheable reads are stored only when the server sends ttlMs > 0;
  * *_list_changed / resources/updated notifications invalidate entries.
  * mcp_client_list_tools follows at most 64 nextCursor pages. */

/* initialize: fire-and-forget initialized notification; returns send status */
mcp_status_t          mcp_client_initialize(ctx, c, const char *client_name,
                                   const char *client_version,
                                   mcp_json_value_t **server_info_out);

/* Convenience methods — each takes params (client takes ownership on failure),
   returns result (caller destroys). */
mcp_status_t          mcp_client_ping(ctx, c);
mcp_status_t          mcp_client_discover(ctx, c, mcp_json_value_t **result_out);
mcp_status_t          mcp_client_list_tools(ctx, c, mcp_json_value_t **result_out);
/* list_tools auto-paginates: follows nextCursor and returns the merged
   {"tools": [...]} object, so callers never see pages. */
mcp_status_t          mcp_client_call_tool(ctx, c, const char *name,
                                  mcp_json_value_t *args,
                                  mcp_json_value_t **result_out);
/* MRTR auto-retry loop: automatically handles input_required responses up to
   MCP_MRTR_MAX_HOPS (5). Invokes the registered elicitation handler to collect
   user input and re-issues tools/call with inputResponses + requestState. */
typedef mcp_json_value_t *(*mcp_client_mrtr_elicit_fn)(
    mcp_context_t *ctx, const mcp_json_value_t *input_requests,
    const char *request_state, void *user_data);
void         mcp_client_set_mrtr_elicit_handler(ctx, c, mcp_client_mrtr_elicit_fn fn, void *ud);
mcp_status_t          mcp_client_call_tool_mrtr(ctx, c, const char *name,
                                       mcp_json_value_t *args,
                                       mcp_json_value_t **result_out);
mcp_status_t          mcp_client_read_resource(ctx, c, const char *uri,
                                      mcp_json_value_t **result_out);
mcp_status_t          mcp_client_list_resources(ctx, c, const char *cursor,
                                        mcp_json_value_t **result_out);
mcp_status_t          mcp_client_list_resource_templates(ctx, c, const char *cursor,
                                                 mcp_json_value_t **result_out);
mcp_status_t          mcp_client_subscribe_resource(ctx, c, const char *uri,
                                            mcp_json_value_t **result_out);
mcp_status_t          mcp_client_unsubscribe_resource(ctx, c, const char *uri,
                                              mcp_json_value_t **result_out);
mcp_status_t          mcp_client_list_prompts(ctx, c, const char *cursor,
                                      mcp_json_value_t **result_out);
mcp_status_t          mcp_client_get_prompt(ctx, c, const char *name,
                                   mcp_json_value_t *args,
                                   mcp_json_value_t **result_out);
mcp_status_t          mcp_client_notify_roots_list_changed(ctx, c);

/* Subscriptions (SEP-2575) */
mcp_status_t          mcp_client_subscriptions_listen(ctx, c, mcp_json_value_t *filter, mcp_message_t **ack_out);
mcp_status_t          mcp_client_cancel_subscription(ctx, c, const char *subscription_id);
mcp_status_t          mcp_client_recv_message(ctx, c, mcp_message_t **msg_out);

/* Tasks & Skills extensions (SEP-2663, SEP-2640) */
mcp_status_t          mcp_client_tasks_get(ctx, c, const char *task_id, mcp_json_value_t **result_out);
mcp_status_t          mcp_client_tasks_update(ctx, c, const char *task_id, mcp_json_value_t *input_responses, mcp_json_value_t **result_out);
mcp_status_t          mcp_client_tasks_cancel(ctx, c, const char *task_id, mcp_json_value_t **result_out);
mcp_status_t          mcp_client_skills_list(ctx, c, const char *cursor, mcp_json_value_t **result_out);
mcp_status_t          mcp_client_skills_get(ctx, c, const char *name_or_uri, mcp_json_value_t **result_out);

/* Low-level request: any method; result_out may be NULL.
   mcp_status_t: OK on success (result_out set), MCP_ERR_PROTOCOL on
   a real JSON-RPC error response (error_code maps via mcp_rpc_code_to_status),
   transport/alloc status otherwise. */
mcp_status_t          mcp_client_request(ctx, c, const char *method,
                                mcp_json_value_t *params,
                                mcp_json_value_t **result_out);

const char  *mcp_client_protocol_version(ctx, const mcp_client_t *c);

/* Server->client provider injection (roots/sampling/elicitation).
   Each set_*_provider stores a host callback; NULL fn clears it.
   mcp_client_handle_server_request routes an incoming request to the
   matching provider and builds the response (caller owns *resp_out,
   serialize + send + mcp_message_destroy). No provider, or provider
   returns NULL -> -32601 response. */
void         mcp_client_set_roots_provider(ctx, c, mcp_client_roots_fn fn, void *ud);
mcp_status_t mcp_client_notify_roots_list_changed(ctx, c);
void         mcp_client_set_sample_provider(ctx, c, mcp_client_sample_fn fn, void *ud);
void         mcp_client_set_elicitation_provider(ctx, c, mcp_client_elicitation_fn fn, void *ud);
mcp_status_t          mcp_client_handle_server_request(ctx, c, const mcp_message_t *req,
                                              mcp_message_t **resp_out);

/* OAuth 2.1 Bearer token management */
mcp_status_t mcp_client_set_bearer_token(mcp_context_t *ctx, mcp_client_t *client,
                                         const char *bearer_token);
const char  *mcp_client_get_bearer_token(mcp_context_t *ctx, const mcp_client_t *client);

/* P4-a T4: SEP-2243 Mcp-Param-* client-side mirroring.
   Register a tool's input schema (deep-cloned) so that
   mcp_client_call_tool can walk x-mcp-header annotations before sending
   and compute the Mcp-Param-* header values via 5-step encoding.
   Gate: only active when the negotiated version is 2026-07-28. */
mcp_status_t mcp_client_set_tool_schema(mcp_context_t *ctx, mcp_client_t *client,
                                       const char *tool_name,
                                       const mcp_json_value_t *input_schema);
/* View of the Mcp-Param-* headers computed for the most recent tools/call.
   Rebuilt on every mcp_client_call_tool.  For a non-2026 client, a client
   with no cached schema, or a tool with no x-mcp-header annotations the
   list is empty.  The host's HTTP transport reads this list and calls
   mcp_http_request_set_xmcp_param per entry before serializing the request. */
typedef struct mcp_client_xmcp_param_view {
    const char *name;   /* header suffix, e.g. "Region" */
    const char *value;  /* encoded value (plain or =?base64?…?= sentinel) */
} mcp_client_xmcp_param_view_t;
const mcp_client_xmcp_param_view_t *mcp_client_get_xmcp_params(
    const mcp_client_t *client, size_t *n_out);
```

---

## Runtime (`mcpkit/runtime/`)

### `task.h`
```c
typedef void (*mcp_task_fn)(mcp_context_t *ctx, void *arg);
```

### `executor.h`
Three-slot backend ops: `{ submit, wait, destroy_backend }`.
```c
mcp_executor_t *mcp_executor_create(ctx, const mcp_executor_ops_t *ops,
                                    void *backend);
void            mcp_executor_destroy(ctx, mcp_executor_t *ex);
mcp_status_t             mcp_executor_submit(ctx, ex, mcp_task_fn fn, void *arg);
mcp_status_t             mcp_executor_wait(ctx, ex);   /* blocks until drained */
```

### `sync.h`
Single-thread executor. `submit` runs the task inline; `wait` is a no-op.
```c
mcp_executor_t *mcp_sync_executor_create(ctx);
```

### `threadpool.h`
C11 `<threads.h>` backed. `0` threads → returns NULL.
Destroy without wait discards pending tasks.
```c
mcp_executor_t *mcp_threadpool_create(ctx, size_t thread_count);
/* task runs with the ctx captured at submit time (per-node) */
```

### `timer.h`
Monotonic (`CLOCK_MONOTONIC`) timer wheel.
```c
mcp_timer_t  *mcp_timer_create(ctx);
void          mcp_timer_destroy(ctx, mcp_timer_t *t);
mcp_status_t           mcp_timer_schedule(ctx, t, uint64_t delay_ms, mcp_task_fn fn, void *arg);
mcp_status_t    mcp_timer_poll(ctx, t, size_t *fired_out);   /* runs all due tasks in FIFO order */
size_t          mcp_timer_cancel(ctx, t, mcp_task_fn fn, void *arg);   /* returns count removed */
```

### `loop.h`
Transport-agnostic event loop combining recv, timer, and executor:
```c
mcp_status_t mcp_loop_run(ctx, mcp_server_t *srv, mcp_transport_t *t,
                 mcp_executor_t *ex_or_null, mcp_timer_t *timer_or_null);
mcp_status_t mcp_loop_run_with_client(ctx, mcp_server_t *srv, mcp_client_t *client_or_null,
                             mcp_transport_t *t,
                             mcp_executor_t *ex_or_null, mcp_timer_t *timer_or_null);
/* Returns MCP_ERR_NOT_FOUND on EOF; aborts on send/alloc failure */
```
When `ex_or_null` is non-NULL, each dispatch job is submitted to the
executor and the loop waits before the next iteration (sequential,
session-safe). When `timer_or_null` is non-NULL, `poll` is called before
every recv. The loop drains in-flight requests and returns
`MCP_ERR_CANCELLED` once `mcp_shutdown_requested()` is set; a finite
recv timeout keeps an idle loop responsive to shutdown.
`mcp_loop_run_with_client` additionally routes `roots/list`,
`sampling/createMessage`, and `elicitation/create` to the host-supplied
client's providers; all other methods go through normal server dispatch.

### `reactor.h`
Non-blocking Reactor I/O multiplexer (`epoll` on Linux, POSIX `poll` fallback):
```c
typedef enum {
    MCP_EVENT_READ  = 1 << 0,
    MCP_EVENT_WRITE = 1 << 1,
    MCP_EVENT_ERROR = 1 << 2,
    MCP_EVENT_HUP   = 1 << 3,
} mcp_event_mask_t;

typedef void (*mcp_reactor_callback_fn)(mcp_context_t *ctx, int fd,
                                        mcp_event_mask_t events, void *user_data);

mcp_reactor_t *mcp_reactor_create(mcp_context_t *ctx);
void           mcp_reactor_destroy(mcp_context_t *ctx, mcp_reactor_t *r);
mcp_status_t   mcp_reactor_add(mcp_context_t *ctx, mcp_reactor_t *r, int fd,
                               mcp_event_mask_t events, mcp_reactor_callback_fn cb, void *user_data);
mcp_status_t   mcp_reactor_modify(mcp_context_t *ctx, mcp_reactor_t *r, int fd, mcp_event_mask_t events);
mcp_status_t   mcp_reactor_remove(mcp_context_t *ctx, mcp_reactor_t *r, int fd);
mcp_status_t   mcp_reactor_step(mcp_context_t *ctx, mcp_reactor_t *r, int timeout_ms);
mcp_status_t   mcp_reactor_wakeup(mcp_context_t *ctx, mcp_reactor_t *r);
```

---

## Apps (`mcpkit/apps/`)

### `csp.h`
Content-Security-Policy builder; default-deny instance is the starting point.
```c
mcp_csp_t *mcp_csp_default_deny_new(ctx);
void       mcp_csp_destroy(ctx, mcp_csp_t *csp);
mcp_status_t        mcp_csp_set(ctx, csp, const char *directive, const char *sources_or_null);
mcp_status_t        mcp_csp_serialize(ctx, const mcp_csp_t *csp, char **out);  /* owned */
```
Directives are CSP keywords (`default-src`, `script-src`, `style-src`,
`connect-src`, …); `sources_or_null == NULL` means the directive applies
with no sources.

### `ui.h`
`ui://` UI resources, permission macros, and mount lifecycle.
```c
#define MCP_APPS_UI_MIME "text/html;profile=mcp-app"
#define MCP_APPS_UI_SCHEME "ui://"
#define MCP_APPS_PERM_CALL_TOOL (1u << 0)
#define MCP_APPS_PERM_READ_STATE (1u << 1)

/* UI resource: a regular resource tagged for Apps hosts */
mcp_resource_t *mcp_apps_ui_resource_new(ctx, const char *uri, const char *name,
                                         const char *html,
                                         const mcp_csp_t *csp_or_null);
/* Stamps _meta.ui.resourceUri into a tool-call result object */
mcp_status_t mcp_apps_result_with_ui(ctx, mcp_json_value_t *result,
                            const char *resource_uri);
/* Stamps tool-level _meta.ui.resourceUri (merges into existing _meta) */
mcp_status_t mcp_apps_tool_set_ui(ctx, mcp_tool_t *tool,
                                  const char *resource_uri);
/* Reads result._meta.ui.resourceUri back out (borrowed pointer) */
mcp_status_t mcp_apps_result_ui_uri(ctx, const mcp_json_value_t *result,
                                    const char **uri_out);

/* Mount lifecycle: host calls mount, runs on_mount, unmount runs on_unmount */
typedef void (*mcp_apps_lifecycle_fn)(ctx, mcp_session_t *session, void *user_data);
mcp_status_t mcp_apps_mount(ctx, mcp_session_t *session,
                   mcp_apps_lifecycle_fn on_mount_or_null,
                   mcp_apps_lifecycle_fn on_unmount_or_null,
                   void *user_data, mcp_apps_mount_t **handle_out);
mcp_status_t mcp_apps_unmount(ctx, mcp_apps_mount_t *handle);
```

---

## Plugin (`mcpkit/plugin/`)

Static global registry (32 entries, kind + name deduped) guarded by a
process-wide mutex.
```c
mcp_status_t mcp_plugin_register(mcp_plugin_kind_t kind,
                                 const char *name, const void *ptr);
mcp_status_t mcp_plugin_unregister(mcp_plugin_kind_t kind, const char *name);
const void  *mcp_plugin_find(mcp_plugin_kind_t kind, const char *name);  /* borrowed, do not free */
size_t       mcp_plugin_count(mcp_plugin_kind_t kind);
```
`kind` is the `mcp_plugin_kind_t` enum (see `mcpkit/plugin/plugin.h` for members).
No ctx — global (matches the `mcp_default_allocator` precedent).

---

## CLI Tool (`mcpkit-cli`)

Standalone developer diagnostic and inspection CLI aligning with the official MCP Inspector.

```bash
usage: mcpkit-cli discover <server-bin>
       mcpkit-cli inspect <server-bin>
       mcpkit-cli call <server-bin> <tool> [args-json]
       mcpkit-cli listen <server-bin> [filter] [timeout_sec]
       mcpkit-cli manifest init [name]
       mcpkit-cli manifest validate <file>
       mcpkit-cli registry search <query>
       mcpkit-cli registry info <server-id>
       mcpkit-cli validate <file>
       mcpkit-cli test <server-bin>
```

### Commands

- **`discover <server-bin>`**: Probes server capabilities statelessly via `server/discover` without requiring an `initialize` handshake. Prints server name, supported protocol versions, tool/resource/prompt counts, and active extension capabilities (`tasks`, `skills`, stateless metadata).
- **`inspect <server-bin>`**: Performs full client initialization and queries `tools/list` and `resources/list`, dumping all definitions.
- **`call <server-bin> <tool> [args-json]`**: Invokes a specific tool with JSON arguments and prints the result.
- **`listen <server-bin> [filter] [timeout_sec]`**: Establishes a real-time notification stream (`subscriptions/listen`). Supports filtering by notification kind (`tools`, `prompts`, `resources`, `all`, or resource URI) or custom JSON filter. Streams incoming events with periodic timeout detection, handles `SIGINT`/`SIGTERM`, and gracefully cancels active subscriptions (`notifications/cancelled`).
- **`manifest init [name]`**: Scaffolds a template `mcp.json` server manifest configured with standard transports and tool flags.
- **`manifest validate <file>`**: Validates an `mcp.json` server manifest against official MCP Registry schema rules.
- **`registry search <query>`**: Searches official MCP registry packages by name, ID, or description.
- **`registry info <server-id>`**: Inspects detailed package metadata, installation command, and capability flags for a specific server package.
- **`validate <file>`**: Validates a file of newline-delimited JSON-RPC messages against MCP protocol schemas.
- **`test <server-bin>`**: Runs basic health checks (ping, non-empty tools list) against a server binary.

