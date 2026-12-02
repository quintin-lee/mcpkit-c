add_executable(minimal-server minimal-server/main.c)
target_link_libraries(minimal-server PRIVATE mcpkit_core)

add_executable(multi-session multi-session/main.c)
target_link_libraries(multi-session PRIVATE mcpkit_core)

add_executable(stdio-server stdio-server/main.c)
target_link_libraries(stdio-server PRIVATE mcpkit_core)

add_executable(file-server file-server/main.c)
target_link_libraries(file-server PRIVATE mcpkit_core)

add_executable(prompt-server prompt-server/main.c)
target_link_libraries(prompt-server PRIVATE mcpkit_core)

add_executable(client client/main.c)
target_link_libraries(client PRIVATE mcpkit_core)

add_executable(threadpool-server threadpool-server/main.c)
target_link_libraries(threadpool-server PRIVATE mcpkit_core)

add_executable(apps-host apps-host/main.c)
target_link_libraries(apps-host PRIVATE mcpkit_core)

add_executable(apps-server apps-server/main.c)
target_link_libraries(apps-server PRIVATE mcpkit_core)

add_executable(host-caps host-caps/main.c)
target_link_libraries(host-caps PRIVATE mcpkit_core)

add_executable(mrtr-server mrtr-server/main.c)
target_link_libraries(mrtr-server PRIVATE mcpkit_core)

add_executable(async-server async-server/main.c)
target_link_libraries(async-server PRIVATE mcpkit_core)

add_executable(http-tool-server http-tool-server/main.c)
target_link_libraries(http-tool-server PRIVATE mcpkit_core)

add_executable(conformance-server conformance-server/main.c)
target_link_libraries(conformance-server PRIVATE mcpkit_core)

add_executable(ws-client ws-client/main.c)
target_link_libraries(ws-client PRIVATE mcpkit_core)

if(MCPKIT_BUILD_HTTP)
  add_executable(http-server http-server/main.c)
  target_link_libraries(http-server PRIVATE mcpkit_core)
endif()

if(MCPKIT_BUILD_SOCKET)
  add_executable(socket-server socket-server/main.c)
  target_link_libraries(socket-server PRIVATE mcpkit_core)
endif()
