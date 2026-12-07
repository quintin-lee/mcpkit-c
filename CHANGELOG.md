# Changelog

Format follows Keep a Changelog. Versions follow SemVer.

## [Unreleased]

### Added

- Built-in Streamable HTTP client transport (`mcp_http_client_create`):
  plugs straight into `mcp_client_create()`, no host-written HTTP stack.
  `send` posts the JSON-RPC body and consumes the HTTP response
  synchronously (application/json or SSE `data:` events), capturing
  `Mcp-Session-Id`; HTTP 4xx/5xx become synthesized JSON-RPC error
  responses. Plain TCP by default; `opts->tls` requires
  `MCPKIT_BUILD_TLS=ON`. Backend teardown via `mcp_http_client_destroy()`
  (stop + free).

- POSIX file-descriptor backend for the Streamable HTTP serve loop
  (`mcp_http_io_posix_init` / `mcp_http_io_posix_set_timeout` /
  `mcp_http_serve_fd`): bridge any connected socket or pipe to
  `mcp_http_serve()` with per-call read/write timeouts and clean-EOF
  termination; built with `MCPKIT_BUILD_HTTP=ON`.

- Official MCP conformance integration: `examples/conformance-server` fixture,
  `tests/conformance/run.sh`, pinned baseline, CI workflow and documentation.
- Client lifecycle modes (`mcp_client_lifecycle_t`, `mcp_client_connect_ex`):
  `INITIALIZE`, `DISCOVER` (2026-07-28 stateless `server/discover` plus
  per-request `_meta`) and `AUTO` (discover with initialize fallback).
- `mcp_message_set_meta()` for attaching per-request protocol metadata to
  JSON-RPC messages.
- Transparent SEP-2549 client response cache (`ttlMs` / `cacheScope`), with
  `*_list_changed` / `resources/updated` invalidation and explicit control
  APIs; automatic `tools/list` pagination is capped at 64 pages.
- Declarative draft 2020-12 schema builders (`mcp_schema_field_t`,
  `MCP_SCHEMA_FIELD`, `MCP_SCHEMA_FIELD_ENUM`, `MCP_SCHEMA_FIELD_ARRAY`,
  `mcp_schema_from_fields`, `mcp_schema_from_types`).

### Fixed

- Gate `resultType` decoration on negotiated `2026-07-28` so older revisions
  keep strict result schemas (conformance wire-schema checks).
- Treat an omitted `tools/call` `arguments` member as `{}` rather than JSON
  `null`, allowing no-argument tools with object input schemas.
- Stop down-negotiating a client-proposed `2026-07-28` to `2025-11-25`;
  adopt the version offered in per-request `_meta` on unnegotiated sessions.
- Correct `MCP_PROTOCOL_VERSION_LATEST` in the module reference (`2025-11-25`).
- Schema validation now accepts JSON Schema union types (`type: [...]`) and
  the `null` primitive, as required by SEP-2106 arbitrary outputSchema.

## [0.3.0] - 2026-11-27

### Added

- **Request-Scoped Monotonic Arena Allocator (`mcp_arena_t`)**:
  - Implemented chunked bump allocator in `src/core/arena.c` and `include/mcpkit/core/arena.h` for zero-malloc request processing.
  - Supports arbitrary power-of-two alignments (`mcp_arena_alloc_aligned`), string duplication (`mcp_arena_strdup`), and realloc-in-place optimization for top bumps.
  - Implemented O(1) bulk reset (`mcp_arena_reset`) recycling chunk blocks without OS malloc/free round-trips, and direct adapter bridge to `mcp_allocator_t` (`mcp_arena_as_allocator`).
  - Integrated request-scoped arena lifecycle into async worker threads (`mcp_async_server`), achieving zero heap allocation overhead during request processing.
  - Microbenchmark throughput: **29.4M allocations/sec** at 0.02 µs latency.

- **Direct Streaming JSON-RPC Serializer (`mcp_json_stream_t`)**:
  - Implemented zero-intermediate-DOM streaming serializer in `src/protocol/json_stream.c` and `include/mcpkit/protocol/json_stream.h`.
  - Formats JSON-RPC responses, error envelopes, and notifications directly into pre-allocated memory buffers, bypassing DOM allocation overhead.
  - Microbenchmark throughput: **15.2M QPS** at 0.05 µs latency.

- **Streamable HTTP Event Ring Buffer & Stream Resumption**:
  - Implemented circular event ring buffer `mcp_event_ring_buffer_t` in `src/transport/ring_buffer.c` and `include/mcpkit/transport/ring_buffer.h`.
  - Assigns monotonic 64-bit event IDs and replays missed events upon client reconnection with `Last-Event-ID`.
  - Implemented buffer rollover with oldest entry eviction and HTTP 410 Gone expiration detection.

- **Fine-Grained Subscription Engine & Notification Routing**:
  - Implemented session-level sink observers (`mcp_session_sink_fn`) and targeted notification dispatching in `src/server/session.c` and `src/server/routes.c`.
  - Supports granular URI-based subscription registration and filtering via standard `resources/subscribe` and `resources/unsubscribe` endpoints.

- **HTTP Conditional Caching & ETag Validation**:
  - Added 64-bit FNV-1a ETag computation across tool, resource, and prompt registry states in `src/transport/streamable_http.c`.
  - Emits `ETag` headers on list responses and returns `HTTP 304 Not Modified` on `If-None-Match` cache hits.
  - Built-in pagination bypass ensures requests carrying cursor parameters receive fresh slices regardless of ETag match.

- **Streamable HTTP Tool Server Reference Architecture & Acceptance Test Suite**:
  - Added reference implementation `examples/http-tool-server/main.c` demonstrating Streamable HTTP endpoints, tool execution, dynamic templates, and conditional caching.
  - Added automated 12-stage sequential acceptance script `examples/http-tool-server/test.sh`.

- **Official Model Context Protocol Full Conformance (Phase 1 & Phase 2)**:
  - **Dynamic Capabilities Advertisement & Negotiation**: Server dynamically computes and advertises `tools.listChanged`, `resources.listChanged`, `resources.subscribe`, and `prompts.listChanged` during `initialize` handshake based on registered capabilities, while accepting custom overrides (`mcp_server_set_capabilities`).
  - **Server Instructions Advertisement**: Added `mcp_server_set_instructions()` and `mcp_server_get_instructions()` to advertise markdown guidelines in initialize results.
  - **Resource Templates & Dynamic Resolution**: Implemented `mcp_resource_template_t` with RFC 6570 Level 4 URI matching, variable extraction, and handler dispatching (`mcp_server_add_resource_template`).
  - **Resource & Template Metadata & Annotations**: Added `mcp_resource_set_description`, `mcp_resource_set_size`, `mcp_resource_set_annotations`, and `mcp_resource_template_set_annotations` supporting audience, priority, and metadata tagging.
  - **Multimedia AudioContent Support**: Implemented `AudioContent` creation and inspection (`mcp_content_audio_new`, `mcp_content_audio_new_annotated`, `mcp_tool_result_audio_new`).
  - **Official Completion Reference Alignment**: Aligned `completion/complete` parameter schemas to official `ref/prompt` and `ref/resource` structures.
  - **In-flight Request Cancellation**: Added `mcp_cancellation_token_t`, `mcp_tool_is_cancelled()`, `mcp_tool_cancel_reason()`, and handler dispatching for `notifications/cancelled`.
  - **Tool Execution Progress Reporting**: Added `mcp_tool_report_progress()` dispatching standard `notifications/progress` based on `_meta.progressToken`.
  - **Server Logging Notifications**: Added `mcp_server_send_log()` and `mcp_server_send_log_text()` emitting `notifications/message` filtered by session log levels.
  - **Bidirectional Symmetric Ping**: Supported bidirectional pinging where servers can ping connected clients via `mcp_server_ping_client()`.
  - **Server Roots Changed Notification**: Added `mcp_server_set_roots_changed_handler()` to process client-emitted `notifications/roots/list_changed`.
  - **Sampling & Prompt Message Builders**: Added ergonomic helper constructors for sampling requests (`mcp_sampling_params_add_message`, `mcp_sampling_params_add_text_message`, `mcp_sampling_params_set_system_prompt`) and prompt get responses (`mcp_prompt_message_new`, `mcp_prompt_message_new_text`).
  - **Default InputSchema Fallback**: Ensured tools without schemas default to standard `{ "type": "object" }`.
  - **Prompt Argument Descriptors**: Added `mcp_prompt_add_argument()` supporting official MCP PromptArgument definitions.
  - **Standard Client Convenience Methods**: Added `mcp_client_ping()`, `mcp_client_list_prompts()`, `mcp_client_get_prompt()`, `mcp_client_list_resource_templates()`, `mcp_client_read_resource()`, `mcp_client_subscribe_resource()`, `mcp_client_unsubscribe_resource()`, and notification dispatching.

- **Umbrella Header Completeness**:
  - Exported all public layers and modules in `include/mcpkit/mcpkit.h` including arena allocator, json stream, sampling, auth, ring buffer, sse, ws, and async server.

## [0.2.0] - 2026-11-19

### Added

- Ergonomic Tool Result Constructors (SEP-1249 / Round 3 Health Check A3-005):
  - Added `mcp_tool_result_text_new()` and `mcp_tool_result_error_new()` in `include/mcpkit/protocol/content.h` to simplify tool handler authoring from 40+ lines of nested JSON DOM allocations down to a single call.
  - Simplified `examples/minimal-server/main.c` echo handler using `mcp_tool_result_text_new()`.
  - Added `mcpkit/protocol/content.h` to umbrella header `mcpkit.h`.

- Root Core Allocator Extension (Round 3 Health Check A3-002):
  - Added `void mcp_free(mcp_context_t *ctx, void *ptr)` in `include/mcpkit/core/context.h` providing a canonical, context-aware memory release primitive across all library layers.

- Cross-Platform POSIX `poll()` Fallback for Event Reactor:
  - Implemented full POSIX `poll()` fallback in `src/runtime/reactor.c` for non-Linux platforms (macOS / BSD) or when `<sys/epoll.h>` is unavailable, fulfilling the zero-dependency cross-platform reactor contract.
  - Added `MCPKIT_REACTOR_FORCE_POLL` build option in `cmake/MCPKitOptions.cmake` and `CMakeLists.txt` for dual-engine verification on Linux.
  - Added self-pipe non-blocking wakeup mechanism (`pipe()` + `fcntl(FD_CLOEXEC, O_NONBLOCK)`) for portable cross-thread notification.
  - Implemented dynamic event snapshot collection in `mcp_reactor_step` to prevent iterator invalidation and starvation across descriptor removals or reentrant additions.
  - Added unit test fixtures (`test_reentrant_remove_sibling`, `test_reentrant_add_within_cb`) in `tests/unit/test_reactor.c` verifying reentrancy and dispatch order symmetry.

- Async Server Stability, Diagnostics & Lifecycle Hardening:
  - Added `mcp_async_server_active_connections()` API in `include/mcpkit/transport/async_server.h` to inspect live active connections tracked by `mcp_async_server_t`.
  - Added design specification and implementation plan for async server zero-leak connection management, two-phase streaming HTTP parsing, and session reaper (`docs/superpowers/specs/2026-10-30-async-server-stability-and-leak-free-design.md`, `docs/superpowers/plans/2026-10-30-async-server-stability-and-leak-free.md`).

### Changed

- Architectural Layering & Decoupling (Round 3 Health Check A3-001):
  - Decoupled `include/mcpkit/protocol/policy.h` and `src/protocol/policy.c` from `mcpkit/server/session.h`, resolving lower-layer protocol inversion. Policy predicates now take `mcp_proto_version_t` directly.

- Modularization of Core Auth (Round 3 Health Check A3-003):
  - Decomposed 1539-line monolithic `src/core/auth.c` into specialized sub-modules in `src/core/auth/` (`auth_base64.c`, `auth_pkce.c`, `auth_discovery.c`, `auth_client.c`, `auth_token.c`, `internal.h`).

- Base64 Allocator Contract & Error Handling (Round 3 Health Check A3-002):
  - Refactored `mcp_base64_decode()` to allocate via `alloc_of(ctx)` and return `mcp_status_t` instead of bare `int`.
  - Caller memory release standardized on `mcp_free(ctx, ptr)`.

- Documentation Synchronization (Round 3 Health Check A3-006 & A3-007):
  - Synchronized `MCPKIT_BUILD_TLS` and `MCPKIT_REACTOR_FORCE_POLL` options in `README.md`.
  - Added umbrella header (`mcpkit.h`) architecture guide and quickstart in `docs/module-reference.md`.

- Build System & Hygiene:
  - Enforced `-Wall -Wextra` compiler flags in root `CMakeLists.txt` for GNU and Clang compilers.
  - Pruned unused no-op build options (`MCPKIT_BUILD_APPS`, `MCPKIT_BUILD_CLIENT`, `MCPKIT_BUILD_SERVER`) from `cmake/MCPKitOptions.cmake` and updated `README.md`.

### Fixed

- Compiler Warnings & Bounded Formatting (Round 3 Health Check A3-004):
  - Eliminated GCC `-O3` `-Wformat-truncation` warnings in `src/transport/streamable_http.c` via bounded string copy helper `set_err_param()`.
  - Eliminated all compiler warnings under `-Wall -Wextra` across the codebase, including unused `ctx` in `mcp_server_outbox_pop()`, unused `dlogf()` in `src/server/dispatcher.c`, and unused test helper `compl_fail()` in `tests/unit/test_dispatcher.c`.

- High-Concurrency Asynchronous I/O Reactor & Streamable HTTP / WebSocket Transports:
  - Non-blocking Reactor runtime (`include/mcpkit/runtime/reactor.h`, `src/runtime/reactor.c`) with Linux `epoll` engine, POSIX `poll` fallback, event masks (`MCP_EVENT_READ`, `MCP_EVENT_WRITE`, `MCP_EVENT_ERROR`, `MCP_EVENT_HUP`), thread-safe inter-thread notification (`mcp_reactor_wakeup`), and zero external dependencies in core.
  - Standalone SHA-1 implementation (`src/core/sha1.h`, `src/core/sha1.c`) for RFC 6455 Sec-WebSocket-Accept handshake validation and key computation.
  - RFC 6455 WebSocket frame codec (`include/mcpkit/transport/ws.h`, `src/transport/ws.c`) supporting text/binary payloads, unfragmented/fragmented frames, control frames (Ping/Pong/Close), and client XOR 4-byte masking.
  - WebSocket bidirectional client transport (`mcp_ws_transport_create`, `mcp_ws_client_connect`) compatible with standard `mcp_transport_t` and `mcp_client_t`.
  - Unified high-concurrency async server (`include/mcpkit/transport/async_server.h`, `src/transport/async_server.c`) multiplexing MCP Streamable HTTP POST (with `Mcp-Session-Id` session negotiation), Server-Sent Events (SSE) streaming (`GET /mcp`), and WebSocket connections on a single TCP port.
  - New examples `examples/async-server` (multi-protocol server demo) and `examples/ws-client` (RFC 6455 WebSocket client demo).
  - High-concurrency stress test (`tests/acceptance/test_async_concurrency.c`, `tests/acceptance/async_accept.sh`) driving 1,000+ concurrent requests across mixed HTTP, SSE, and WebSocket connections with 0 packet drops and clean shutdown.

- MCP 2026-07-28 Specification Alignment & Extensions:
  - Client ID Metadata Documents (SEP-991 / draft-ietf-oauth-client-id-metadata-document): Added `mcp_oauth_client_metadata_t` parser (`mcp_oauth_client_metadata_parse()`), validator (`mcp_oauth_client_metadata_validate()`), serializer (`mcp_oauth_client_metadata_serialize()`), and memory cleanup in `mcpkit/core/auth.h` and `src/core/auth.c`.
  - RFC 9207 Authorization Response Issuer Validation (SEP-2468): Added `mcp_oauth_validate_issuer()` in `mcpkit/core/auth.h` and parsed `client_id_metadata_document_supported` in RFC 8414 metadata discovery.
  - RFC 8693 OAuth 2.0 Token Exchange for Enterprise Managed Authorization (SEP-990): Added standard token exchange grant and token type URN macros (`MCP_OAUTH_GRANT_TYPE_TOKEN_EXCHANGE`, `MCP_OAUTH_TOKEN_TYPE_*`), request builder (`mcp_oauth_build_token_exchange_request()`), and response parser/cleanup (`mcp_oauth_token_exchange_response_parse()`, `mcp_oauth_token_exchange_response_cleanup()`) in `mcpkit/core/auth.h` and `src/core/auth.c`.
  - Tool Output Schema (SEP-2106) & Structured Content (SEP-1613): Added `outputSchema` support for tools (`mcp_tool_set_output_schema()`, `mcp_tool_output_schema()`), exposure in `tools/list`, and automated output validation of `structuredContent` in `tools/call` (`mcp_tool_result_set_structured_content()`, `mcp_tool_result_get_structured_content()`).
  - URL Mode Elicitation Helpers (SEP-1036): Added `mcp_mrtr_elicit_request_url_mode_new()` and `mcp_mrtr_elicit_request_get_url()` in `mcpkit/protocol/mrtr.h`, removing deprecated `elicitationId` and correlating via parent `requestState`.
  - RFC 6570 Level 3 & Level 4 URI Template Support: Added matching and expansion for Level 3 operators (path segments `{/var}`, fragments `{#var}`, labels `{.var}`, query parameters `{?var}` with prefix suppression), and Level 4 modifiers (prefix length truncation `{var:len}` and explode composite array expansion/reverse matching `{list*}`, `{/list*}`, `{?list*}`) in `mcpkit/protocol/uri_template.h` and `src/protocol/uri_template.c`.
- Sampling with Tools (SEP-1577):
  - Added protocol data structures, parameter builders, and inspection helpers (`mcp_sampling_params_new()`, `mcp_sampling_params_add_tool()`, `mcp_sampling_params_set_tool_choice()`, `mcp_sampling_params_get_tool_count()`, `mcp_sampling_params_get_tool_at()`, `mcp_sampling_params_get_tool_choice()`) in `mcpkit/protocol/sampling.h` and `src/protocol/sampling.c`.
  - Added constructors for `tool_use` (`mcp_sampling_content_tool_use_new()`) and `tool_result` (`mcp_sampling_content_tool_result_new()`) content blocks.
  - Added unit and client dispatch test coverage in `tests/unit/test_sampling_tools.c`.
- MCP Registry Manifest & CLI Tooling (Official MCP Registry schema):
  - Added MCP Registry server manifest parser, validator, and serializer (`mcp_registry_manifest_parse()`, `mcp_registry_manifest_validate()`, `mcp_registry_manifest_serialize()`) in `mcpkit/protocol/registry.h` and `src/protocol/registry.c`.
  - Added CLI subcommands `manifest init [name]`, `manifest validate <file>`, `registry search <query>`, and `registry info <server-id>` in `tools/mcpkit-cli/main.c`.
  - Added unit test coverage in `tests/unit/test_registry_manifest.c` and acceptance tests in `tests/acceptance/cli_accept.sh`.
- OAuth 2.1 Client Authorization Flow (SEP-2207, SEP-1046, RFC 7636):
  - Added OAuth 2.1 token response parsing (`mcp_oauth_token_response_parse()`, `mcp_oauth_token_response_cleanup()`) and URL-encoded request body builders (`mcp_oauth_build_token_request_pkce()`, `mcp_oauth_build_refresh_request()`, `mcp_oauth_build_client_credentials_request()`) in `mcpkit/core/auth.h` and `src/core/auth.c`.
  - Added Bearer token management in `mcpkit/client/client.h` and `src/client/client.c` (`mcp_client_set_bearer_token()`, `mcp_client_get_bearer_token()`).
  - Added unit test coverage in `tests/unit/test_auth_client.c`.
- Developer CLI Utilities (`auth` & `schema`):
  - Added `mcpkit-cli auth pkce` to generate cryptographically secure PKCE S256 code verifier (64 chars) and code challenge (43 chars).
  - Added `mcpkit-cli auth token-exchange <subject-token> [subject-token-type] [actor-token] [actor-token-type]` to build RFC 8693 Token Exchange form-encoded POST requests with sensible defaults.
  - Added `mcpkit-cli schema validate <schema> <instance>` supporting file paths or inline JSON with detailed path-level validation error diagnostics via `mcp_schema_validate_verbose()`.
  - Added end-to-end acceptance tests in `tests/acceptance/cli_accept.sh`.
- Developer CLI Inspector Subcommands (`discover` & `listen`) and C SDK Discovery API:
  - Added `mcpkit-cli discover <server-bin>` to statelessly probe server capabilities (`server/discover`) without requiring an `initialize` handshake.
  - Added `mcpkit-cli listen <server-bin> [filter] [timeout_sec]` to stream real-time events via `subscriptions/listen` with flexible filtering (`tools`, `prompts`, `resources`, `all`, resource URIs, or raw JSON), periodic timeout detection, signal handling (`SIGINT`/`SIGTERM`), and graceful cancellation (`notifications/cancelled`).
  - Added `mcp_client_discover()` in `mcpkit/client/client.h` and `src/client/client.c` as a client API for capability discovery.
  - Added CLI acceptance tests in `tests/acceptance/cli_accept.sh` verifying `discover` and `listen` against `stdio-server`.
- Content Annotations and Audience Tagging (SEP-1249):
  - Added `mcpkit/protocol/content.h` and `src/protocol/content.c` defining `mcp_content_annotations_t`, `mcp_content_audience_t` bitmasks (`MCP_AUDIENCE_USER`, `MCP_AUDIENCE_ASSISTANT`), and serialization to/from JSON.
  - Added constructors `mcp_content_text_new_annotated()`, `mcp_content_image_new_annotated()`, `mcp_content_resource_new_annotated()`, and extraction function `mcp_content_extract_annotations()`.
- Client Active Roots Notification:
  - Added `mcp_client_notify_roots_list_changed()` in `mcpkit/client/client.h` enabling clients to emit `notifications/roots/list_changed` when filesystem roots are modified.
- RFC 6570 URI Templates Matching & Expansion (Level 1 & Level 2):
  - Added `mcpkit/protocol/uri_template.h` and `src/protocol/uri_template.c` supporting simple expansion `{var}` and reserved expansion `{+var}`.
  - Implemented `mcp_uri_template_match()` extracting variables from concrete URIs into JSON objects with automatic URL-decoding, and `mcp_uri_template_expand()` producing expanded URI strings.
- Streamable HTTP SSE Streaming Frame Parser (W3C SSE):
  - Added `mcpkit/transport/sse.h` and `src/transport/sse.c` implementing `mcp_sse_parser_t` with arbitrary chunk boundary resilience, CRLF/CR/LF line ending handling, multiline data accumulation, comment filtering, and `Last-Event-ID` tracking for connection resumption.
- RFC 7636 PKCE & OAuth 2.1 Metadata Utilities:
  - Added `mcpkit/core/auth.h` and `src/core/auth.c` implementing SHA-256 + unpadded Base64URL `code_challenge` computation (`mcp_pkce_compute_challenge()`, validated against RFC 7636 Appendix B test vector), cryptographically secure `code_verifier` generator (`mcp_pkce_generate()`), and RFC 8414 OAuth 2.0 / 2.1 metadata parser (`mcp_oauth_metadata_parse()`).
- Tasks Extension (`io.modelcontextprotocol/tasks`, SEP-2663):
  - Protocol data structures in `mcpkit/protocol/tasks.h`: `mcp_task_status_t` (`working`, `input_required`, `completed`, `failed`, `cancelled`), `mcp_task_desc_t`, and task manager `mcp_task_mgr_t`.
  - Server integration: `mcp_server_enable_tasks()`, `mcp_server_get_task_mgr()`, dispatcher routes `tasks/get`, `tasks/update`, `tasks/cancel`, and dynamic capability advertising under `capabilities.extensions["io.modelcontextprotocol/tasks"]` in `server/discover`.
  - Client helper APIs: `mcp_client_tasks_get()`, `mcp_client_tasks_update()`, and `mcp_client_tasks_cancel()`.
  - L3 validation requiring string `taskId` parameter.
- Skills Extension (`io.modelcontextprotocol/skills`, SEP-2640):
  - Protocol data structures in `mcpkit/protocol/skills.h`: `mcp_skill_resource_t`, `mcp_skill_t`, and `mcp_skill_registry_t` for managing agent tool and workflow skill manifests.
  - Server integration: `mcp_server_enable_skills()`, `mcp_server_get_skill_registry()`, dispatcher routes `skills/list` (paginated with `CacheableResult` metadata) and `skills/get` (lookup by name or URI), and dynamic capability advertising under `capabilities.extensions["io.modelcontextprotocol/skills"]` in `server/discover`.
  - Client helper APIs: `mcp_client_skills_list()` and `mcp_client_skills_get()`.
  - L3 validation requiring string `name` or `uri`.
- W3C Trace Context Propagation (SEP-414):
  - `mcp_trace_extract_from_meta()` and `mcp_trace_inject_into_meta()` in `mcpkit/core/trace.h` for extracting and injecting W3C `traceparent`, `tracestate`, and `baggage` fields in `_meta` JSON objects.
- CI: `ci-fuzz` workflow builds with `-DMCPKIT_BUILD_FUZZ=ON` and drives
  the four stdin fuzz harnesses against valid/invalid/empty inputs via
  `tests/fuzz/fuzz_run.sh`; a crash (rc >= 128) fails the job.
- CI: `ci-package` workflow runs the CPack `package` target, extracts the
  TGZ, and smoke-checks the packaged layout (lib, headers, mcpkit.pc,
  mcpkit-config.cmake) plus `pkg-config --exists mcpkit`.
- `tests/fuzz/fuzz_run.sh`: reusable local/CI driver for the stdin
  fuzz harnesses; exit 0 means all harnesses ran without crashing.
- `mcp_tls_transport_create`: OpenSSL-backed TLS transport adapter
  (behind `MCPKIT_BUILD_TLS`, default OFF).  The default zero-dep build
  is unchanged; when enabled, links OpenSSL PRIVATE to `mcpkit_core`.
  Both client and server handshakes are deferred to
  `mcp_transport_start()`; peer certificate verification is disabled
  by default (development / loopback use only).
- `mcp_http_serve_with_auth()`: optional Bearer-token authentication for
  Streamable HTTP POST traffic, via a host-supplied validation callback;
  401 + `WWW-Authenticate: Bearer` on missing/invalid token.  `auth_fn==NULL`
  preserves the existing `mcp_http_serve` behavior exactly.
- Multi Round-Trip Requests (MRTR, MCP 2026-07-28 spec):
  - Protocol helpers in `mcpkit/protocol/mrtr.h`: `mcp_mrtr_elicit_request_new`,
    `mcp_mrtr_result_input_required_new`, `mcp_mrtr_is_input_required`,
    `mcp_mrtr_get_request_state`, `mcp_mrtr_get_input_requests`,
    `mcp_mrtr_input_response_new`, and `mcp_elicit_action_t`.
  - Server-side V2 tools: `mcp_tool_call_ctx_t`, `mcp_tool_handler_v2_fn`,
    `mcp_tool_new_v2()`. Dispatcher `route_tools_call` extracts `inputResponses`
    and `requestState` to support multi-turn resumption; `InputRequiredResult`
    is returned to the client without `complete` decoration.
  - Client-side auto-retry engine: `mcp_client_call_tool_mrtr()` drives up to
    5 round-trips automatically via host-injected `mcp_client_mrtr_elicit_fn`
    callback registered with `mcp_client_set_mrtr_elicit_handler()`.
  - Server-side secure `requestState` engine (Phase 2): `mcp_mrtr_state_pack()`,
    `mcp_mrtr_state_unpack()`, `mcp_mrtr_state_pack_raw()`, `mcp_mrtr_state_unpack_raw()`,
    and `mcp_mrtr_state_free()`. Provides zero-dependency C99 HMAC-SHA256 tamper-proofing,
    URL-safe Base64 token packing, and TTL expiration enforcement for distributed or
    stateless server resumption.
  - Example server `examples/mrtr-server` demonstrating interactive 2FA
    transaction authorization with secure HMAC-SHA256 signed `requestState` tokens.
  - Fix in `src/transport/socket.c`: added carry buffer to `sock_recv` so that
    trailing pipelined bytes across newline boundaries are never dropped.
- Protocol statelessness (MCP 2026-07-28 spec):
  - `mcp_message_meta` accessor, `mcp_result_inject_result_type` and
    `mcp_result_inject_meta` decorators, `mcp_server_set_list_cache` /
    `mcp_server_set_response_meta` host config setters, `mcp_session_client_meta`
    accessor, and `server/discover` RPC route.
  - All successful responses now carry `resultType: "complete"`; list responses
    additionally carry `ttlMs` / `cacheScope` when configured.
  - Dispatcher allows `server/discover` pre-flight probes and requests carrying
    `_meta` to bypass the session uninitialized gate without requiring prior
    handshake (SEP-2575).
  - Streamable HTTP transport (`src/transport/streamable_http.c`) supports
    stateless POST requests (with `_meta` or `server/discover`) without
    requiring or returning `Mcp-Session-Id` header (SEP-2567).
  - Streamable HTTP Header Mirror Validation (SEP-2243): incoming HTTP POST
    requests are validated against `MCP-Protocol-Version`, `Mcp-Method`, and
    `Mcp-Name`. Missing required headers or mismatches return standard
    JSON-RPC error responses with HTTP 400 (`MCP_RPC_HEADER_MISMATCH` -32020 or
    `MCP_RPC_UNSUPPORTED_PROTOCOL_VERSION` -32022).
  - Subscriptions Stream (`subscriptions/listen`) Protocol (SEP-2575):
    added `subscriptions/listen` method and `notifications/subscriptions/acknowledged`
    notification to method tables and dispatcher. Registers event filters
    (`toolsListChanged`, `promptsListChanged`, `resourcesListChanged`,
    `resourceSubscriptions`) and returns subscription acknowledgment carrying
    the subscription ID under `_meta["io.modelcontextprotocol/subscriptionId"]`.
    Tracks subscription cancellations via `notifications/cancelled`.
  - Subscription Notification Delivery & Filter Enforcement (SEP-2575):
    added `mcp_session_has_active_subscription()`, `mcp_session_is_subscribed_to_notification()`,
    `mcp_session_build_notification()`, and `mcp_server_session_notify()` to filter
    and automatically attach `_meta["io.modelcontextprotocol/subscriptionId"]` on
    streams with active subscriptions. `mcp_server_notify_client()` transparently
    routes through active session filters.
  - Graceful Closure for Subscriptions (SEP-2575):
    added `mcp_session_build_subscription_closure()` and `mcp_server_session_close_subscription()`
    to emit the final JSON-RPC response completing the original `subscriptions/listen` request
    (`resultType: complete` and `io.modelcontextprotocol/subscriptionId`).
    Added `mcp_response_ok_string_id_new()` and `mcp_response_ok_number_id_new()` builders
    in `mcpkit/protocol/message.h`.
  - Client-Side Subscriptions & Message Stream APIs:
    added `mcp_client_subscriptions_listen()`, `mcp_client_cancel_subscription()`, and
    `mcp_client_recv_message()` in `mcpkit/client/client.h`.
  - Client-Side Streamable HTTP Header Mirroring (SEP-2243):
    added `mcp_http_request_new()`, `mcp_http_request_set_header()`,
    `mcp_http_request_set_body()`, `mcp_http_request_serialize()`, and
    `mcp_http_request_set_mcp_metadata()` in `mcpkit/transport/http.h`.
    Added `MCP_PROTOCOL_VERSION_2026_07_28` and `MCP_PROTOCOL_VERSION_2025_11_25` constants
    in `mcpkit/protocol/initialize.h`.
  - CacheableResult for Resources & Request-level Log Level (SEP-2549, SEP-2575, SEP-2577):
    `resources/read` and `resources/templates/list` results are decorated with
    `ttlMs` and `cacheScope` when list cache is configured. Requests carrying
    `_meta["io.modelcontextprotocol/logLevel"]` dynamically adjust the server
    log floor for that request.
  - Standard error codes: `MCP_RPC_HEADER_MISMATCH` (-32020),
    `MCP_RPC_MISSING_REQUIRED_CLIENT_CAPABILITY` (-32021),
    `MCP_RPC_UNSUPPORTED_PROTOCOL_VERSION` (-32022).

- `mcp_socket_serve`: multi-connection TCP accept-loop; each accepted
  connection is served on a threadpool worker.  Blocks until
  `mcp_shutdown_requested()`; drains in-flight connections before
  returning.  `pool=NULL` runs connections inline (sequential).
- Concurrency hardening: `log_floor` is now an `atomic_int` and
  `subscribed_uris` is guarded by `pthread_mutex_t subscribed_lock` so
  that concurrent `mcp_server_dispatch` calls from multiple threadpool
  workers cannot race on the advanced-method server state.

- Transport I/O timeouts: `mcp_transport_set_timeout` / `get_timeout`
  (per-call read/write deadlines in ms, 0 = block forever); socket and
  stdio backends return `MCP_ERR_TIMEOUT` on expiry.
- Bounded dispatch queue: `MCP_QUEUE_MAX_LEN` (1024); push beyond the
  cap fails with `MCP_ERR_NOMEM`.
- Cursor pagination on `tools/list`, `resources/list`, `prompts/list`
  (100 entries per page via `nextCursor` / `params.cursor`);
  `mcp_client_list_tools` follows pages and merges them transparently.
- Graceful shutdown: `mcp_request_shutdown()` /
  `mcp_shutdown_requested()` / `mcp_shutdown_clear()`; `mcp_loop_run`
  and `mcp_stdio_serve` drain in-flight requests and return
  `MCP_ERR_CANCELLED`.
- Observability: `mcp_logger_logf` formatter, dispatch-path log sites,
  atomic `mcp_server_counters()` snapshot, `mcp_server_set_tracer()`
  BEGIN/END request hook.
- Protocol honesty: one shared method table (`method_table.h`)
  between L2 validation and the dispatcher route; the 15 spec-known
  but unimplemented methods (roots, sampling, elicitation, resource
  subscriptions, ...) are no longer silent — a request for one is
  answered `-32601` Method Not Found, while the NOTIFICATION kind of
  `notifications/initialized` is still consumed by the dispatcher.
- Server→client push: `mcp_server_notify_client()` enqueues a
  notification in a per-server outbox; `mcp_server_outbox_pop()`
  drains it. `mcp_stdio_serve` and `mcp_loop_run` flush the outbox
  before each read, so tool handlers can push updates mid-request.
- Example hardening: `socket-server` handlers migrated from the
  error-prone chained-`object_set` pattern to
  `mcp_json_object_set_take`.
- Advanced protocol methods: `logging/setLevel` (drives the per-server log
  floor of the dispatcher's log sites; `warn` accepted as an alias for
  `warning`), `resources/subscribe` / `resources/unsubscribe`
  (per-server deduplicated subscription set, idempotent),
  `resources/templates/list` (honest empty `{templates: []}`); advanced
  notifications (`notifications/cancelled`, `notifications/progress`, the
  four `*_list_changed`, `notifications/resources/updated`,
  `logging/message`) are consumed by `mcp_server_notify` rather than
  answered as requests.
- `mcp_server_request_client`: push a server->client numbered request
  (`roots/list`, `sampling/createMessage`, `elicitation/create`, ...) into
  the per-server outbox; serve loops drain it before each transport read.
- Client provider injection: `mcp_client_set_roots_provider` /
  `mcp_client_set_sample_provider` /
  `mcp_client_set_elicitation_provider` register host callbacks that answer
  the corresponding server->client requests; `mcp_client_handle_server_request`
  routes an incoming `roots/list`, `sampling/createMessage`, or
  `elicitation/create` to the registered provider and builds the response
  (`-32601` when no provider is set or it returns NULL).
  `notifications/roots/list_changed` is now consumed by `mcp_server_notify`
  (moved from the spec-known-unrouted L2 set to the notification table).
- `mcp_stdio_serve_with_client` / `mcp_loop_run_with_client`: serve-loop
  variants that route `roots/list`, `sampling/createMessage`, and
  `elicitation/create` REQUEST messages to a host-supplied client; the
  client's registered providers answer them and the response is sent
  over the transport.  All other methods go through normal server
  dispatch.  Client = NULL gives identical behaviour to the base
   functions.

- File-server example: root-jailed `read_file` tool with offset/limit
  pagination over stdio (`examples/file-server/main.c`).
- Tool-level `_meta`: `mcp_tool_set_meta()` / `mcp_tool_meta()` advertised
  in `tools/list`.
- Apps-server example: stdio demo with tool-level `_meta.ui`, result
  `_meta.ui` helpers (`mcp_apps_tool_set_ui()`,
  `mcp_apps_result_ui_uri()`), and `apps_acceptance` test.
- Transport acceptance: `transport_socket_acceptance` (default) and
  `transport_http_acceptance` (`MCPKIT_BUILD_HTTP=ON`) driving
  `socket-server` / `http-server` over the wire
  (`tests/acceptance/transport_accept.sh` + `probe_sock`).
- Host-caps example: server-initiated `sampling/createMessage` +
  `roots/list` demo over stdio (`examples/host-caps/main.c`,
  `mcp_server_request_client()` outbox push) with `hostcaps_acceptance`
  wire test (`tests/acceptance/hostcaps_accept.sh` + `probe_hostcaps`).

### Fixed

- `queue_grow` NOMEM dangling pointer: if the sessions realloc failed
  after the msgs realloc had succeeded, `q->msgs` was left pointing to the
  old (possibly invalidated) allocation and `nm` leaked. Now `q->msgs` is
  committed to the new buffer before the sessions realloc is attempted, so a
  sessions failure leaves the queue in a safe state (no dangling pointer,
  no leak).
- `mcp_client_list_tools` double-free: `mcp_json_object_set_take` destroys
  `acc` on failure; the error path called `mcp_json_destroy(ctx, acc)` a
  second time. Removed the redundant destroy.
- `mcp_server_request_client` ID namespace collision: `next_server_id`
  previously started at `1.0`, identical to the client's `next_id`, making
  it ambiguous which in-flight request a response with `id=1.0` belonged
  to in a dual-role process. Server-originated IDs now start at `1000.0`.

## [0.1.0] - 2026-09-20

### Added

- Socket TCP transport (line-framed, server/client modes) with
  socket-server example (`MCPKIT_BUILD_SOCKET`, default ON).
- `completion/list` + `completion/complete` (provider registry,
  prefix match, client API) with prompt-server example.
- GitHub Actions CI (gcc / clang / ASan+UBSan triple gate),
  HTTP + schema + message fuzz targets with deterministic corpora,
  shared-library option with pkg-config and CMake package files.
- `mcp_json_object_set_take`: failure-consumes-value attach variant
  unifying all multi-step object-build paths.
- Version single-sourced from `VERSION` via generated header macro;
  `mcpkit-cli` reports the library version.
- Formal Doxygen contracts on all public headers + `Doxyfile`
  (generated `docs/api`, 205 pages, zero warnings); module-level
  `@file` blocks sit at the top of every header.
- NDEBUG-independent `CHECK` macro rolled out to all test files.
- Phase 0 bootstrap: CMake build, C23 baseline, core
  (`types` / `error` / `result` / `version`) with unit tests.
- Phase 1: pluggable allocator, logger, context, zero-dependency JSON.
- Phase 2: JSON-RPC message envelope, initialize handshake, schema
  builder/validator, three-level validation pipeline with error mapping.
- Phase 3: server registry (tool/resource/prompt), multi-session lifecycle,
  dispatch pipeline with queue and session gating, minimal-server and
  multi-session examples.
- Phase 4: four-method transport interface, stdio line-delimited framing
  with 4MB cap, stdio serve loop over server dispatch, stdio-server example.
- Phase 5: sync client (initialize, tools/resources/prompts) over any transport.
- Phase 6: runtime layer — sync executor, C11 threadpool executor, timer,
  and transport-agnostic event loop; threadpool-server example.
- Phase 7: MCP Apps extension — tool visibility, session permission masks,
  CSP builder, UI resource with lifecycle, apps-host example.
- Phase 8: static plugin registry, buffer-level HTTP/1.1, Streamable HTTP
  serve loop with session map + SSE compat, adapters landing zone,
  http-server example (MCPKIT_BUILD_HTTP=ON).
- Phase 9: mcpkit-cli (inspect/call/validate/test), deterministic JSON
  fuzz corpus, CMake sanitizer presets, CPack TGZ packaging, CLI
  acceptance test against P3/P7 example services.

### Fixed

- Schema `integer` check accepted out-of-int64-range finite doubles
  (now symmetric ±2^53-1 bounds with regression tests).
- Plugin registry merged to single-pass first-fit; HTTP header-end
  off-by-one at exact buffer end.
- Double-free class in chained `object_set` paths (client complete,
  `result_with_ui`, `tool_error_result`, `ui_read`): per-step checks,
  then unified via `object_set_take`.
- Completion provider received a borrowed `argument` pointer — now
  cloned before the callback.
- Protocol builders destroyed caller-owned values on failure,
  contradicting the caller-retains contract.
- Global plugin registry is now mutex-guarded (thread-safe).
- I/O hardening: EINTR retry on `accept()`/stdio reads,
  `MSG_NOSIGNAL` on socket sends, `SIGPIPE` ignored in all example
  and CLI binaries (closed peer → EPIPE/`MCP_ERR_IO`, no kill).
- `test_executor` counters are now atomic (killed the 32-task
  threadpool count flake).
