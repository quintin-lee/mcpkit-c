cmake_minimum_required(VERSION 3.28)

file(READ "${CMAKE_SOURCE_DIR}/VERSION" MCPKIT_VERSION_FILE)
string(STRIP "${MCPKIT_VERSION_FILE}" MCPKIT_VERSION_FILE)
string(REGEX MATCH "^([0-9]+)\\.([0-9]+)\\.([0-9]+)" _mcpkit_version_re "${MCPKIT_VERSION_FILE}")
if(NOT _mcpkit_version_re)
  message(FATAL_ERROR "VERSION file must contain a value of the form MAJOR.MINOR.PATCH")
endif()
set(MCPKIT_VERSION "${_mcpkit_version_re}")
string(REPLACE "." ";" _mcpkit_version_parts "${MCPKIT_VERSION}")
list(GET _mcpkit_version_parts 0 MCPKIT_VERSION_MAJOR)
list(GET _mcpkit_version_parts 1 MCPKIT_VERSION_MINOR)
list(GET _mcpkit_version_parts 2 MCPKIT_VERSION_PATCH)

project(mcpkit VERSION "${MCPKIT_VERSION}" LANGUAGES C)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra)
endif()

# Always emit compile_commands.json for LSP/clangd; harmless for other generators.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

configure_file(cmake/mcpkit_version_generated.h.in
               "${CMAKE_BINARY_DIR}/include/mcpkit_version_generated.h")

include(cmake/MCPKitOptions.cmake)
if(MCPKIT_REACTOR_FORCE_POLL)
  add_compile_definitions(MCP_REACTOR_FORCE_POLL)
endif()
include(cmake/MCPKitSanitizers.cmake)
mcpkit_apply_sanitizers()

set(MCPKIT_CORE_SOURCES
  src/core/version.c
  src/core/error.c
  src/core/allocator.c
  src/core/arena.c
  src/core/context.c
  src/core/shutdown.c
  src/core/trace.c
  src/core/auth/auth_base64.c
  src/core/auth/auth_pkce.c
  src/core/auth/auth_discovery.c
  src/core/auth/auth_client.c
  src/core/auth/auth_token.c
  src/core/sha1.c
  src/logging/logger.c
  src/json/builtin.c
  src/json/api.c
  src/json/schema.c
  src/protocol/json_stream.c
  src/protocol/message.c
  src/protocol/initialize.c
  src/protocol/validate.c
  src/protocol/mrtr.c
  src/protocol/mrtr_state.c
  src/protocol/tasks.c
  src/protocol/skills.c
  src/protocol/content.c
  src/protocol/uri_template.c
  src/protocol/registry.c
  src/protocol/sampling.c
  src/protocol/policy.c
  src/server/server.c
  src/server/registry.c
  src/server/session.c
  src/server/dispatcher.c
  src/server/routes.c
  src/server/queue.c
  src/apps/csp.c
  src/apps/ui.c
  src/transport/transport.c
  src/transport/ring_buffer.c
  src/transport/stdio.c
  src/transport/sse.c
  src/transport/ws.c
  src/transport/http.c
  src/transport/http_client.c
  src/transport/async_server.c
  src/client/client.c
  src/runtime/executor.c
  src/runtime/sync.c
  src/runtime/threadpool.c
  src/runtime/timer.c
  src/runtime/loop.c
  src/runtime/reactor.c
  src/plugin/plugin.c
)

if(MCPKIT_BUILD_HTTP)
  list(APPEND MCPKIT_CORE_SOURCES
    src/transport/streamable_http.c
    src/transport/http_io_posix.c
  )
endif()
if(MCPKIT_BUILD_SOCKET)
  list(APPEND MCPKIT_CORE_SOURCES
    src/transport/socket.c
  )
endif()
if(MCPKIT_BUILD_TLS)
  # OpenSSL is linked PRIVATE so the zero-dep default build (TLS=OFF)
  # is unaffected.  The .pc / CMake config files expose no TLS symbols.
  list(APPEND MCPKIT_CORE_SOURCES
    src/transport/tls.c
  )
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(OPENSSL REQUIRED openssl)
  set(MCPKIT_TLS_LIBS ${OPENSSL_LIBRARIES})
  set(MCPKIT_TLS_INC ${OPENSSL_INCLUDE_DIRS})
  # http_client.c picks up the optional TLS connect path.
  add_compile_definitions(MCPKIT_HTTP_CLIENT_TLS=1)
endif()

add_library(mcpkit_core STATIC ${MCPKIT_CORE_SOURCES})
if(MCPKIT_BUILD_TLS)
  target_link_libraries(mcpkit_core PRIVATE ${MCPKIT_TLS_LIBS})
  target_include_directories(mcpkit_core PRIVATE ${MCPKIT_TLS_INC})
endif()
target_include_directories(mcpkit_core
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_include_directories(mcpkit_core PRIVATE "${CMAKE_BINARY_DIR}/include")

if(MCPKIT_BUILD_SHARED)
  add_library(mcpkit_shared SHARED ${MCPKIT_CORE_SOURCES})
  target_include_directories(mcpkit_shared
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:include>
  )
  target_include_directories(mcpkit_shared PRIVATE "${CMAKE_BINARY_DIR}/include")
  set_target_properties(mcpkit_shared PROPERTIES
    OUTPUT_NAME mcpkit_core
    VERSION "${MCPKIT_VERSION}"
    SOVERSION 0
  )
  target_link_libraries(mcpkit_shared PUBLIC m)
  install(TARGETS mcpkit_shared LIBRARY DESTINATION lib)
endif()

if(MCPKIT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(MCPKIT_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

if(MCPKIT_BUILD_TOOLS)
  add_subdirectory(tools)
endif()

if(MCPKIT_BUILD_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()

install(TARGETS mcpkit_core EXPORT mcpkit-targets
        ARCHIVE DESTINATION lib)
install(DIRECTORY include/mcpkit DESTINATION include)

# pkg-config
configure_file(cmake/mcpkit.pc.in "${CMAKE_CURRENT_BINARY_DIR}/mcpkit.pc" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/mcpkit.pc" DESTINATION lib/pkgconfig)

# CMake package config
install(EXPORT mcpkit-targets
        FILE mcpkit-targets.cmake
        NAMESPACE mcpkit::
        DESTINATION lib/cmake/mcpkit)
configure_file(cmake/mcpkit-config.cmake.in
               "${CMAKE_CURRENT_BINARY_DIR}/mcpkit-config.cmake" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/mcpkit-config.cmake"
        DESTINATION lib/cmake/mcpkit)

set(CPACK_PACKAGE_NAME "mcpkit")
set(CPACK_PACKAGE_VERSION "${MCPKIT_VERSION}")
set(CPACK_GENERATOR "TGZ")
include(CPack)
