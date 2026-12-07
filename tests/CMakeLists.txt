include_directories("${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(test_version unit/test_version.c)
target_link_libraries(test_version PRIVATE mcpkit_core)
target_include_directories(test_version PRIVATE "${CMAKE_BINARY_DIR}/include")
add_test(NAME test_version COMMAND test_version)

add_executable(test_error unit/test_error.c)
target_link_libraries(test_error PRIVATE mcpkit_core)
add_test(NAME test_error COMMAND test_error)

add_executable(test_logger unit/test_logger.c)
target_link_libraries(test_logger PRIVATE mcpkit_core)
add_test(NAME test_logger COMMAND test_logger)

add_executable(test_context unit/test_context.c)
target_link_libraries(test_context PRIVATE mcpkit_core)
add_test(NAME test_context COMMAND test_context)

add_executable(test_json_value unit/test_json_value.c)
target_link_libraries(test_json_value PRIVATE mcpkit_core)
add_test(NAME test_json_value COMMAND test_json_value)

add_executable(test_json_roundtrip unit/test_json_roundtrip.c)
target_link_libraries(test_json_roundtrip PRIVATE mcpkit_core)
add_test(NAME test_json_roundtrip COMMAND test_json_roundtrip)

add_executable(test_json_negative unit/test_json_negative.c)
target_link_libraries(test_json_negative PRIVATE mcpkit_core)
add_test(NAME test_json_negative COMMAND test_json_negative)

add_executable(test_json_backend unit/test_json_backend.c)
target_link_libraries(test_json_backend PRIVATE mcpkit_core)
add_test(NAME test_json_backend COMMAND test_json_backend)

add_executable(test_rpc_envelope unit/test_rpc_envelope.c)
target_link_libraries(test_rpc_envelope PRIVATE mcpkit_core)
add_test(NAME test_rpc_envelope COMMAND test_rpc_envelope)

add_executable(test_initialize unit/test_initialize.c)
target_link_libraries(test_initialize PRIVATE mcpkit_core)
add_test(NAME test_initialize COMMAND test_initialize)

add_executable(test_proto_negotiate unit/test_proto_negotiate.c)
target_link_libraries(test_proto_negotiate PRIVATE mcpkit_core)
add_test(NAME test_proto_negotiate COMMAND test_proto_negotiate)

add_executable(test_proto_policy_matrix unit/test_proto_policy_matrix.c)
target_link_libraries(test_proto_policy_matrix PRIVATE mcpkit_core)
add_test(NAME test_proto_policy_matrix COMMAND test_proto_policy_matrix)

add_executable(test_schema unit/test_schema.c)
target_link_libraries(test_schema PRIVATE mcpkit_core)
add_test(NAME test_schema COMMAND test_schema)

add_executable(test_schema_declarative unit/test_schema_declarative.c)
target_link_libraries(test_schema_declarative PRIVATE mcpkit_core)
add_test(NAME test_schema_declarative COMMAND test_schema_declarative)

add_executable(test_validate_negative unit/test_validate_negative.c)
target_link_libraries(test_validate_negative PRIVATE mcpkit_core)
add_test(NAME test_validate_negative COMMAND test_validate_negative)

add_executable(test_error_mapping unit/test_error_mapping.c)
target_link_libraries(test_error_mapping PRIVATE mcpkit_core)
add_test(NAME test_error_mapping COMMAND test_error_mapping)

add_executable(test_registry unit/test_registry.c)
target_link_libraries(test_registry PRIVATE mcpkit_core)
add_test(NAME test_registry COMMAND test_registry)

add_executable(test_session unit/test_session.c)
target_link_libraries(test_session PRIVATE mcpkit_core)
add_test(NAME test_session COMMAND test_session)

add_executable(test_dispatcher unit/test_dispatcher.c)
target_link_libraries(test_dispatcher PRIVATE mcpkit_core)
add_test(NAME test_dispatcher COMMAND test_dispatcher)

add_executable(test_visibility unit/test_visibility.c)
target_link_libraries(test_visibility PRIVATE mcpkit_core)
add_test(NAME test_visibility COMMAND test_visibility)

add_executable(test_queue_nomem unit/test_queue_nomem.c)
target_link_libraries(test_queue_nomem PRIVATE mcpkit_core)
add_test(NAME test_queue_nomem COMMAND test_queue_nomem)

add_executable(test_apps unit/test_apps.c)
target_link_libraries(test_apps PRIVATE mcpkit_core)
add_test(NAME test_apps COMMAND test_apps)

add_executable(test_apps_e2e unit/test_apps_e2e.c)
target_link_libraries(test_apps_e2e PRIVATE mcpkit_core)
add_test(NAME test_apps_e2e COMMAND test_apps_e2e)

add_executable(test_transport unit/test_transport.c)
target_link_libraries(test_transport PRIVATE mcpkit_core)
add_test(NAME test_transport COMMAND test_transport)

add_executable(test_stdio_limits unit/test_stdio_limits.c)
target_link_libraries(test_stdio_limits PRIVATE mcpkit_core)
add_test(NAME test_stdio_limits COMMAND test_stdio_limits)

add_executable(test_stdio_loopback unit/test_stdio_loopback.c)
target_link_libraries(test_stdio_loopback PRIVATE mcpkit_core)
add_test(NAME test_stdio_loopback COMMAND test_stdio_loopback)

add_executable(test_client unit/test_client.c)
target_link_libraries(test_client PRIVATE mcpkit_core)
add_test(NAME test_client COMMAND test_client)
add_executable(test_http_client unit/test_http_client.c)
target_link_libraries(test_http_client PRIVATE mcpkit_core)
add_test(NAME test_http_client COMMAND test_http_client)

add_executable(test_client_e2e unit/test_client_e2e.c)
target_link_libraries(test_client_e2e PRIVATE mcpkit_core)
add_test(NAME test_client_e2e COMMAND test_client_e2e)

add_executable(test_client_lifecycle unit/test_client_lifecycle.c)
target_link_libraries(test_client_lifecycle PRIVATE mcpkit_core)
add_test(NAME test_client_lifecycle COMMAND test_client_lifecycle)

add_executable(test_client_cache unit/test_client_cache.c)
target_link_libraries(test_client_cache PRIVATE mcpkit_core)
add_test(NAME test_client_cache COMMAND test_client_cache)

add_executable(test_client_providers unit/test_client_providers.c)
target_link_libraries(test_client_providers PRIVATE mcpkit_core)
add_test(NAME test_client_providers COMMAND test_client_providers)

add_executable(test_client_convenience unit/test_client_convenience.c)
target_link_libraries(test_client_convenience PRIVATE mcpkit_core)
add_test(NAME test_client_convenience COMMAND test_client_convenience)

add_executable(test_executor unit/test_executor.c)
target_link_libraries(test_executor PRIVATE mcpkit_core)
add_test(NAME test_executor COMMAND test_executor)

add_executable(test_timer unit/test_timer.c)
target_link_libraries(test_timer PRIVATE mcpkit_core)
add_test(NAME test_timer COMMAND test_timer)

add_executable(test_loop unit/test_loop.c)
target_link_libraries(test_loop PRIVATE mcpkit_core)
add_test(NAME test_loop COMMAND test_loop)

add_executable(test_reactor unit/test_reactor.c)
target_link_libraries(test_reactor PRIVATE mcpkit_core)
add_test(NAME test_reactor COMMAND test_reactor)

add_executable(test_ws_handshake unit/test_ws_handshake.c)
target_include_directories(test_ws_handshake PRIVATE "${CMAKE_SOURCE_DIR}")
target_link_libraries(test_ws_handshake PRIVATE mcpkit_core)
add_test(NAME test_ws_handshake COMMAND test_ws_handshake)

add_executable(test_transport_sendv unit/test_transport_sendv.c)
target_link_libraries(test_transport_sendv PRIVATE mcpkit_core)
add_test(NAME test_transport_sendv COMMAND test_transport_sendv)

add_executable(test_async_backpressure unit/test_async_backpressure.c)
target_link_libraries(test_async_backpressure PRIVATE mcpkit_core)
add_test(NAME test_async_backpressure COMMAND test_async_backpressure)

add_executable(test_async_drain unit/test_async_drain.c)
target_link_libraries(test_async_drain PRIVATE mcpkit_core)
add_test(NAME test_async_drain COMMAND test_async_drain)

add_executable(test_ws_frame unit/test_ws_frame.c)
target_link_libraries(test_ws_frame PRIVATE mcpkit_core)
add_test(NAME test_ws_frame COMMAND test_ws_frame)

add_executable(test_ws_transport unit/test_ws_transport.c)
target_link_libraries(test_ws_transport PRIVATE mcpkit_core)
add_test(NAME test_ws_transport COMMAND test_ws_transport)

add_executable(test_ws_randomness unit/test_ws_randomness.c)
target_link_libraries(test_ws_randomness PRIVATE mcpkit_core)
add_test(NAME test_ws_randomness COMMAND test_ws_randomness)

add_executable(test_async_server unit/test_async_server.c)
target_link_libraries(test_async_server PRIVATE mcpkit_core)
add_test(NAME test_async_server COMMAND test_async_server)

add_executable(test_async_leak unit/test_async_leak.c)
target_link_libraries(test_async_leak PRIVATE mcpkit_core)
add_test(NAME test_async_leak COMMAND test_async_leak)

add_executable(test_async_fragmentation unit/test_async_fragmentation.c)
target_link_libraries(test_async_fragmentation PRIVATE mcpkit_core)
add_test(NAME test_async_fragmentation COMMAND test_async_fragmentation)

add_executable(test_ws_continuation unit/test_ws_continuation.c)
target_link_libraries(test_ws_continuation PRIVATE mcpkit_core)
add_test(NAME test_ws_continuation COMMAND test_ws_continuation)

add_executable(test_async_session_expiry unit/test_async_session_expiry.c)
target_link_libraries(test_async_session_expiry PRIVATE mcpkit_core)
add_test(NAME test_async_session_expiry COMMAND test_async_session_expiry)
set_tests_properties(test_async_session_expiry PROPERTIES TIMEOUT 120)

add_executable(test_async_p0_concurrency unit/test_async_p0_concurrency.c)
target_link_libraries(test_async_p0_concurrency PRIVATE mcpkit_core)
add_test(NAME test_async_p0_concurrency COMMAND test_async_p0_concurrency)

add_executable(test_async_outbox_race unit/test_async_outbox_race.c)
target_link_libraries(test_async_outbox_race PRIVATE mcpkit_core)
add_test(NAME test_async_outbox_race COMMAND test_async_outbox_race)

add_executable(test_async_destroy_inflight unit/test_async_destroy_inflight.c)
target_link_libraries(test_async_destroy_inflight PRIVATE mcpkit_core)
add_test(NAME test_async_destroy_inflight COMMAND test_async_destroy_inflight)

add_executable(test_plugin unit/test_plugin.c)
target_link_libraries(test_plugin PRIVATE mcpkit_core)
add_test(NAME test_plugin COMMAND test_plugin)

add_executable(test_alloc_fail unit/test_alloc_fail.c)
target_link_libraries(test_alloc_fail PRIVATE mcpkit_core)
add_test(NAME test_alloc_fail COMMAND test_alloc_fail)

if(MCPKIT_BUILD_HTTP)
  add_executable(test_http unit/test_http.c)
  target_link_libraries(test_http PRIVATE mcpkit_core)
  add_test(NAME test_http COMMAND test_http)
  add_executable(test_http_serve unit/test_http_serve.c)
  target_link_libraries(test_http_serve PRIVATE mcpkit_core)
  add_test(NAME test_http_serve COMMAND test_http_serve)
  add_executable(test_http_2026_stateless unit/test_http_2026_stateless.c)
  target_link_libraries(test_http_2026_stateless PRIVATE mcpkit_core)
  add_test(NAME test_http_2026_stateless COMMAND test_http_2026_stateless)
  add_executable(test_http_serve_fd unit/test_http_serve_fd.c)
  target_link_libraries(test_http_serve_fd PRIVATE mcpkit_core)
  add_test(NAME test_http_serve_fd COMMAND test_http_serve_fd)
endif()

add_executable(test_json_fuzz fuzz/test_json_fuzz.c)
target_link_libraries(test_json_fuzz PRIVATE mcpkit_core)
add_test(NAME test_json_fuzz COMMAND test_json_fuzz)

add_executable(test_schema_fuzz fuzz/test_schema_fuzz.c)
target_link_libraries(test_schema_fuzz PRIVATE mcpkit_core)
add_test(NAME test_schema_fuzz COMMAND test_schema_fuzz)

add_executable(test_message_fuzz fuzz/test_message_fuzz.c)
target_link_libraries(test_message_fuzz PRIVATE mcpkit_core)
add_test(NAME test_message_fuzz COMMAND test_message_fuzz)

if(MCPKIT_BUILD_HTTP)
  add_executable(test_http_fuzz fuzz/test_http_fuzz.c)
  target_link_libraries(test_http_fuzz PRIVATE mcpkit_core)
  add_test(NAME test_http_fuzz COMMAND test_http_fuzz)
endif()

if(MCPKIT_BUILD_TOOLS AND MCPKIT_BUILD_EXAMPLES)
  add_test(NAME cli_acceptance
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/acceptance/cli_accept.sh
                   ${CMAKE_BINARY_DIR}/tools/mcpkit-cli
                   ${CMAKE_BINARY_DIR}/examples/stdio-server
                   ${CMAKE_BINARY_DIR}/examples/threadpool-server
                   ${CMAKE_BINARY_DIR}/examples/apps-host)
  add_test(NAME apps_acceptance
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/acceptance/apps_accept.sh
                   ${CMAKE_BINARY_DIR}/tools/mcpkit-cli
                   ${CMAKE_BINARY_DIR}/examples/apps-server)
  add_executable(probe_hostcaps acceptance/probe_hostcaps.c)
  target_link_libraries(probe_hostcaps PRIVATE mcpkit_core)
  add_test(NAME hostcaps_acceptance
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/acceptance/hostcaps_accept.sh
                   ${CMAKE_BINARY_DIR}/examples/host-caps
                   ${CMAKE_BINARY_DIR}/tests/probe_hostcaps)
  if(MCPKIT_BUILD_SOCKET)
    add_executable(probe_sock acceptance/probe_sock.c)
    target_link_libraries(probe_sock PRIVATE mcpkit_core)
    add_test(NAME transport_socket_acceptance
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/acceptance/transport_accept.sh
                     socket
                     ${CMAKE_BINARY_DIR}/examples/socket-server
                     ${CMAKE_BINARY_DIR}/tests/probe_sock)
  endif()
  if(MCPKIT_BUILD_HTTP)
    add_test(NAME transport_http_acceptance
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/acceptance/transport_accept.sh
                     http
                     ${CMAKE_BINARY_DIR}/examples/http-server)
  endif()
  add_executable(test_async_concurrency acceptance/test_async_concurrency.c)
  target_link_libraries(test_async_concurrency PRIVATE mcpkit_core)
  add_test(NAME async_acceptance
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/acceptance/async_accept.sh
                   ${CMAKE_BINARY_DIR}/examples/async-server
                   ${CMAKE_BINARY_DIR}/examples/ws-client
                   ${CMAKE_BINARY_DIR}/tests/test_async_concurrency)
  if(MCPKIT_ENABLE_ASAN OR MCPKIT_ENABLE_TSAN)
    # This toolchain's libasan.so does not load as the first DSO when
    # -fsanitize=address is baked into the executable; preloading it via
    # CTest's ENVIRONMENT keeps the gate functional on this platform.
    execute_process(COMMAND gcc -print-file-name=libasan.so
                    OUTPUT_VARIABLE _asan_rt OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(EXISTS "${_asan_rt}")
      set_tests_properties(async_acceptance PROPERTIES
                          ENVIRONMENT "LD_PRELOAD=${_asan_rt};ASAN_OPTIONS=detect_leaks=0")
      # detect_leaks=0: the acceptance script runs under /bin/sh (bash); leak
      # reports from bash's own command parser are false positives. Real mcpkit
      # leak coverage comes from the dedicated C unit tests.
    endif()
  endif()
endif()

if(MCPKIT_BUILD_FUZZ)
  add_executable(fuzz_json_stdin fuzz/fuzz_json_stdin.c)
  target_link_libraries(fuzz_json_stdin PRIVATE mcpkit_core)
  add_executable(fuzz_schema_stdin fuzz/fuzz_schema_stdin.c)
  target_link_libraries(fuzz_schema_stdin PRIVATE mcpkit_core)
  add_executable(fuzz_message_stdin fuzz/fuzz_message_stdin.c)
  target_link_libraries(fuzz_message_stdin PRIVATE mcpkit_core)
  if(MCPKIT_BUILD_HTTP)
    add_executable(fuzz_http_stdin fuzz/fuzz_http_stdin.c)
    target_link_libraries(fuzz_http_stdin PRIVATE mcpkit_core)
  endif()
endif()

if(MCPKIT_BUILD_SOCKET)
  add_executable(test_socket unit/test_socket.c)
  target_link_libraries(test_socket PRIVATE mcpkit_core)
  add_test(NAME test_socket COMMAND test_socket)
  add_executable(test_timeout unit/test_timeout.c)
  target_link_libraries(test_timeout PRIVATE mcpkit_core)
  add_test(NAME test_timeout COMMAND test_timeout)
  add_executable(test_socket_serve unit/test_socket_serve.c)
  target_link_libraries(test_socket_serve PRIVATE mcpkit_core)
  add_test(NAME test_socket_serve COMMAND test_socket_serve)
endif()

add_executable(test_pagination unit/test_pagination.c)
target_link_libraries(test_pagination PRIVATE mcpkit_core)
add_test(NAME test_pagination COMMAND test_pagination)

add_executable(test_shutdown unit/test_shutdown.c)
target_link_libraries(test_shutdown PRIVATE mcpkit_core)
add_test(NAME test_shutdown COMMAND test_shutdown)

add_executable(test_observability unit/test_observability.c)
target_link_libraries(test_observability PRIVATE mcpkit_core)
add_test(NAME test_observability COMMAND test_observability)
add_executable(test_notify_client unit/test_notify_client.c)
target_link_libraries(test_notify_client PRIVATE mcpkit_core)
add_test(NAME test_notify_client COMMAND test_notify_client)
add_executable(test_advanced_methods unit/test_advanced_methods.c)
target_link_libraries(test_advanced_methods PRIVATE mcpkit_core)
add_test(NAME test_advanced_methods COMMAND test_advanced_methods)

add_executable(test_stdio_serve_with_client unit/test_stdio_serve_with_client.c)
target_link_libraries(test_stdio_serve_with_client PRIVATE mcpkit_core)
add_test(NAME test_stdio_serve_with_client COMMAND test_stdio_serve_with_client)

add_executable(test_protocol_statelessness unit/test_protocol_statelessness.c)
target_link_libraries(test_protocol_statelessness PRIVATE mcpkit_core)
add_test(NAME test_protocol_statelessness COMMAND test_protocol_statelessness)

add_executable(test_mrtr unit/test_mrtr.c)
target_link_libraries(test_mrtr PRIVATE mcpkit_core)
add_test(NAME test_mrtr COMMAND test_mrtr)

add_executable(test_subscriptions_stream unit/test_subscriptions_stream.c)
target_link_libraries(test_subscriptions_stream PRIVATE mcpkit_core)
add_test(NAME test_subscriptions_stream COMMAND test_subscriptions_stream)

add_executable(test_trace_context unit/test_trace_context.c)
target_link_libraries(test_trace_context PRIVATE mcpkit_core)
add_test(NAME test_trace_context COMMAND test_trace_context)

add_executable(test_tasks_extension unit/test_tasks_extension.c)
target_link_libraries(test_tasks_extension PRIVATE mcpkit_core)
add_test(NAME test_tasks_extension COMMAND test_tasks_extension)

add_executable(test_skills_extension unit/test_skills_extension.c)
target_link_libraries(test_skills_extension PRIVATE mcpkit_core)
add_test(NAME test_skills_extension COMMAND test_skills_extension)

add_executable(test_content_annotations unit/test_content_annotations.c)
target_link_libraries(test_content_annotations PRIVATE mcpkit_core)
add_test(NAME test_content_annotations COMMAND test_content_annotations)

add_executable(test_uri_template unit/test_uri_template.c)
target_link_libraries(test_uri_template PRIVATE mcpkit_core)
add_test(NAME test_uri_template COMMAND test_uri_template)

add_executable(test_sse_parser unit/test_sse_parser.c)
target_link_libraries(test_sse_parser PRIVATE mcpkit_core)
add_test(NAME test_sse_parser COMMAND test_sse_parser)

add_executable(test_auth_pkce unit/test_auth_pkce.c)
target_link_libraries(test_auth_pkce PRIVATE mcpkit_core)
add_test(NAME test_auth_pkce COMMAND test_auth_pkce)

add_executable(test_base64_sep2243 unit/test_base64_sep2243.c)
target_link_libraries(test_base64_sep2243 PRIVATE mcpkit_core)
add_test(NAME test_base64_sep2243 COMMAND test_base64_sep2243)

add_executable(test_sep2243_xmcp_header unit/test_sep2243_xmcp_header.c)
target_link_libraries(test_sep2243_xmcp_header PRIVATE mcpkit_core)
add_test(NAME test_sep2243_xmcp_header COMMAND test_sep2243_xmcp_header)

add_executable(test_auth_client unit/test_auth_client.c)
target_link_libraries(test_auth_client PRIVATE mcpkit_core)
add_test(NAME test_auth_client COMMAND test_auth_client)

add_executable(test_auth_rfc9207_cimds unit/test_auth_rfc9207_cimds.c)
target_link_libraries(test_auth_rfc9207_cimds PRIVATE mcpkit_core)
add_test(NAME test_auth_rfc9207_cimds COMMAND test_auth_rfc9207_cimds)

add_executable(test_oauth_discovery_oidc unit/test_oauth_discovery_oidc.c)
target_link_libraries(test_oauth_discovery_oidc PRIVATE mcpkit_core)
add_test(NAME test_oauth_discovery_oidc COMMAND test_oauth_discovery_oidc)

if(MCPKIT_BUILD_HTTP)
  add_executable(test_http_mcp_param unit/test_http_mcp_param.c)
  target_link_libraries(test_http_mcp_param PRIVATE mcpkit_core)
  add_test(NAME test_http_mcp_param COMMAND test_http_mcp_param)
endif()

if(MCPKIT_BUILD_HTTP)
  add_executable(test_http_9728_scp835 unit/test_http_9728_scp835.c)
  target_link_libraries(test_http_9728_scp835 PRIVATE mcpkit_core)
  add_test(NAME test_http_9728_scp835 COMMAND test_http_9728_scp835)
endif()

add_executable(test_registry_manifest unit/test_registry_manifest.c)
target_link_libraries(test_registry_manifest PRIVATE mcpkit_core)
add_test(NAME test_registry_manifest COMMAND test_registry_manifest)

add_executable(test_sampling_tools unit/test_sampling_tools.c)
target_link_libraries(test_sampling_tools PRIVATE mcpkit_core)
add_test(NAME test_sampling_tools COMMAND test_sampling_tools)

add_executable(test_arena unit/test_arena.c)
target_link_libraries(test_arena PRIVATE mcpkit_core)
add_test(NAME test_arena COMMAND test_arena)

add_executable(test_json_stream unit/test_json_stream.c)
target_link_libraries(test_json_stream PRIVATE mcpkit_core)
add_test(NAME test_json_stream COMMAND test_json_stream)

add_executable(test_streamable_resumption unit/test_streamable_resumption.c)
target_link_libraries(test_streamable_resumption PRIVATE mcpkit_core)
add_test(NAME test_streamable_resumption COMMAND test_streamable_resumption)

add_executable(test_subscription_engine unit/test_subscription_engine.c)
target_link_libraries(test_subscription_engine PRIVATE mcpkit_core)
add_test(NAME test_subscription_engine COMMAND test_subscription_engine)

add_executable(test_http_etag unit/test_http_etag.c)
target_link_libraries(test_http_etag PRIVATE mcpkit_core)
add_test(NAME test_http_etag COMMAND test_http_etag)

add_executable(test_async_arena_lifecycle unit/test_async_arena_lifecycle.c)
target_link_libraries(test_async_arena_lifecycle PRIVATE mcpkit_core)
add_test(NAME test_async_arena_lifecycle COMMAND test_async_arena_lifecycle)

add_executable(test_phase1_spec unit/test_phase1_spec.c)
target_link_libraries(test_phase1_spec PRIVATE mcpkit_core)
add_test(NAME test_phase1_spec COMMAND test_phase1_spec)

add_executable(test_phase2_spec unit/test_phase2_spec.c)
target_link_libraries(test_phase2_spec PRIVATE mcpkit_core)
add_test(NAME test_phase2_spec COMMAND test_phase2_spec)

add_executable(test_official_spec unit/test_official_spec.c)
target_link_libraries(test_official_spec PRIVATE mcpkit_core)
add_test(NAME test_official_spec COMMAND test_official_spec)



if(MCPKIT_BUILD_TLS)
  # Generate a self-signed cert in the build directory for the TLS test.
  # The cert is written to the tests/ subdirectory of the build tree.
  add_custom_target(tls_test_cert ALL
    COMMAND ${CMAKE_COMMAND} -E env openssl req -x509 -newkey rsa:2048
            -nodes
            -keyout ${CMAKE_CURRENT_BINARY_DIR}/tls_test.key
            -out    ${CMAKE_CURRENT_BINARY_DIR}/tls_test.crt
            -days 1 -subj "/CN=localhost" 2>&1
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    COMMENT "Generating self-signed cert for TLS test"
  )
  add_executable(test_tls_transport unit/test_tls_transport.c)
  target_link_libraries(test_tls_transport PRIVATE mcpkit_core)
  add_dependencies(test_tls_transport tls_test_cert)
  add_test(NAME test_tls_transport COMMAND test_tls_transport
           ${CMAKE_CURRENT_BINARY_DIR}/tls_test.crt
           ${CMAKE_CURRENT_BINARY_DIR}/tls_test.key)
endif()
