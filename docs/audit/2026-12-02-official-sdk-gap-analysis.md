# mcpkit-c 与官方多语言 MCP SDK 差距分析 — 2026-12-02

- **基线**：`commit 7011c89` (master), `VERSION 0.3.0`
- **范围**：mcpkit-c 全量公共 API（662 个 `mcp_*` 符号、45+ 公共头文件、~32K LOC）
  对官方 SDK 生态（modelcontextprotocol 组织 10 个语言 SDK）的逐项能力比对。
- **官方生态现状（截至 2026-10/12）**：
  - Tier 1（全功能 + 一致性测试承诺）：TypeScript、Python、C#、Go、Rust、Ruby
  - Tier 2：Java；Tier 3：Swift、PHP、Kotlin
  - 2026-07-28 spec 官方要点：**stateless 核心**（去掉 `initialize`/`Mcp-Session-Id`，
    改 `server/discover` + 每请求 `_meta` + `MCP-Protocol-Version` 头）、
    **MRTR** 取代常驻双向流的 server-initiated 调用、统一 **`subscriptions/listen`** 流、
    **Tasks** 转入 `io.modelcontextprotocol/tasks` 扩展（SEP-2663：`tasks/get` 轮询 + `tasks/update`）、
    **MCP Apps** 进入正式扩展框架、**EMA**（企业托管授权）、
    **CIMD**（RFC 9207）取代 DCR（正式弃用但保留向后兼容）、
    `Roots`/`Sampling`/`Logging` 弃用（12 个月过渡期，SEP-2577）、legacy SSE 弃用。
  - 2025-11-25 spec：OIDC Discovery 1.0、icons（SEP-973）、增量 scope 同意（SEP-835）、
    RFC 9728 保护资源元数据发现（SEP-985）、JSON Schema 2020-12 字段保留（SEP-1613）、
    URL 模式 elicitation（SEP-1036）、`client_secret_basic`、`ToolChoice` 等。

---

## §1 协议能力矩阵（逐项实证）

| # | 能力 | mcpkit-c | 官方参照 | 证据 / 位置 |
|---|---|---|---|---|
| 1 | 协议版本覆盖 2024-11-05 → 2026-07-28 共 5 版 | ✅ 全部 + 版本门控 | TS v2 双时代（legacy+modern）；Go v1.7 回退到 2024-11-05 | `protocol/version.h` `mcp_proto_version_t`、`policy.h` 四个 gate |
| 2 | 2026-07-28 stateless：`server/discover` 替代 initialize | ✅ 客户端 `mcp_client_discover` + 服务端 `route_server_discover` | TS/Py/Go v2 均支持双时代 | `client.h:158`、`routes.c:209`、`test_http_2026_stateless.c` |
| 3 | 每请求 `_meta` + `MCP-Protocol-Version` 头校验 | ✅（头不匹配 `_meta` 报错） | 官方同 | `streamable_http.c:244/607` |
| 4 | MRTR 多轮往返（elicitation/sampling/roots 去常驻流） | ✅ 完整状态机 + 客户端 handler | Go v1.7 同；TS 双时代 | `protocol/mrtr.c`、`mrtr_state.c`、`examples/mrtr-server` |
| 5 | URL 模式 elicitation（SEP-1036） | ✅ | Go/Py 2025-11-25+ | `mrtr.h:94-124` |
| 6 | 统一 `subscriptions/listen` 流（SEP-2575，按通知类型订阅 + ack + `_meta.subscriptionId`） | ✅ | Go v1.7 同 | `test_subscription_engine.c`、`module-reference` 高级方法节 |
| 7 | 确定性 list 排序 + 默认缓存提示（2026-07-28 要求） | ✅ policy gate | 官方同 | `policy.h` `mcp_proto_policy_sort_lists_by_name` / `cache_defaults_applied` |
| 8 | ETag 304 + `ttlMs`/`cacheScope`（SEP-2549/2575） | ✅ | 官方 Tier1 要求 | `test_http_etag.c`、`server.h:667` |
| 9 | SSE 断点回放（Last-Event-ID 单调事件环 + 410 Gone 过期） | ✅ 超出官方要求 | 官方无强制 | `ring_buffer.c`、`test_streamable_resumption.c` |
| 10 | Tasks 扩展（SEP-2663：`tasks/get` 轮询 + `tasks/update`） | ✅ 服务端 manager + 客户端 3 方法 | TS v2.0.0 **明确不含** tasks（SEP-1686）；官方扩展非 Tier 必需 | `protocol/tasks.c`、`mcp_server_enable_tasks`、`test_tasks_extension.c` |
| 11 | Skills 扩展 | ✅ 注册表 + 客户端 list/get | Py/Ruby 文档有 Skills 扩展支持 | `protocol/skills.c`、`mcp_server_enable_skills`、`test_skills_extension.c` |
| 12 | MCP Apps（`ui://` + 结构化 CSP 默认拒绝 + 工具可见性 MODEL/APP/BOTH + 会话权限掩码） | ✅ 服务端完整实现 | TS v2 pluggable extension API 内置 Apps | `apps/ui.c`、`apps/csp.c`、`test_apps_e2e.c` |
| 13 | x-mcp-header 参数（SEP-2243） | ✅ 客户端自动镜像 `Mcp-Param-*` | 官方部分支持 | `client.h` `xmcp_param_view`、`test_sep2243_xmcp_header.c` |
| 14 | 工具 outputSchema + structuredContent（SEP-1613） | ✅ | 官方 Tier1 要求 | `tool.h:246/292` |
| 15 | JSON Schema 2020-12 方言字段保留（`$schema` 原样透传验证） | ⚠️ 仅部分（未实现 2020-12 方言保留） | 官方有测试（Py #1649） | `json/schema.c` 为通用 schema 构建器 |
| 16 | Icons 元数据（SEP-973：tool/resource/template/prompt 附 icon） | ❌ 缺失 | 2025-11-25 官方特性 | 全库 grep 无 `icon` 字段 |
| 17 | OAuth：PKCE(S256)、OIDC Discovery 1.0、RFC 8414/9728/9207(CIMD)、SEP-835 增量 scope、SEP-837 `application_type`、RFC 8693 token exchange、DCR 弃用头（Deprecation/Sunset） | ✅ 全量原语 + 门禁 | 官方各有 auth 层；mcpkit-c 覆盖面最广 | `auth.h`（41 符号）、`test_auth_rfc9207_cimds.c`、`test_http_9728_scp835.c`、`test_oauth_discovery_oidc.c` |
| 18 | 客户端完整 OAuth 流程编排（发现→授权→PKCE 换票→刷新→401 自动重试的即用驱动 + token 持久化抽象） | ⚠️ 只有构件（builder/parser/gate），流程由宿主拼 | TS `auth` provider 接口 + Py 客户端 auth 模块更接近"即用" | `src/core/auth/auth_client.c` 均为函数级 |
| 19 | Sampling / Roots / Logging（2026-07-28 起弃用但保留 12 个月） | ✅ 全部支持（含 toolChoice 采样参数） | 官方 Tier1 要求 | `sampling.h`、`mcp_server_request_roots`、`logging/setLevel` |
| 20 | 结构化内容 annotations（`_meta`、annotations 透传） | ✅ | 官方 Tier1 | `test_content_annotations.c` |

**矩阵结论**：协议特性面 mcpkit-c 达到并**部分超过** Tier 1 要求（Tasks/Skills/x-mcp-header/SSE 回放非官方 Tier 硬性要求）；
明确缺口为 **icons（#16）** 与 **JSON Schema 2020-12 保留（#15）**，以及客户端 OAuth 流程的"即用度"（#18）。

## §2 传输层对比

| 传输 | mcpkit-c | 官方现状 |
|---|---|---|
| stdio | ✅（4MB 行限） | 所有官方 SDK |
| Streamable HTTP **服务端** | ✅ + ETag + SSE GET + 会话映射 | 所有官方 Tier1 |
| Streamable HTTP **客户端** | ❌ **无内置**（宿主需自写 HTTP 客户端并注入 fetch 回调） | TS/Py/Go 均内置（Go：`StreamableClientTransport`；TS：client transport 族；Py：`streamablehttp_client`） |
| legacy SSE | ✅ parser + serve（官方 2026-07-28 起弃用） | TS/Py 保留（弃用标记） |
| **WebSocket**（RFC 6455 原生，含 client connect + 帧编解码 + 断连续传 + 随机掩码 fuzz） | ✅ **官方核心未含**（社区扩展） | 非官方核心 |
| **TCP socket + TLS(OpenSSL 可选)** | ✅ 自研 | 官方 SDK 无（语言各自生态提供） |
| **单端口统一异步服务端**（POST+SSE+WS 复用 + epoll/poll reactor + 背压计数 + 事件环） | ✅ 独有 | 官方无等价物（依赖宿主框架：axum/Starlette/ASP.NET/http.Handler） |
| 高并发性能件 | ✅ arena 29.4M alloc/s、流式序列化 15.2M QPS | 官方 SDK 未做此层（语言 GC/运行时特性） |

**传输层结论**：服务端能力与官方持平且多项领先；**最大单一缺口是没有内置 HTTP(S) 客户端传输**——
官方 SDK 的客户端体验（`StreamableClientTransport` / `streamablehttp_client` 一行连接）在 mcpkit-c 上需要宿主自行拼装。

## §3 语言工学与生态差距（C 的固有维度 + 可改进项）

| 维度 | mcpkit-c | 官方参照 | 性质 |
|---|---|---|---|
| 类型化 payload | ❌ 纯 JSON 树（`mcp_json_value_t`），手写 JSON-Schema 构建器 | TS：zod + 类；Py：pydantic + 装饰器自动派生 input/output schema；Go：反射 + struct tag；Rust：proc-macro + serde | 语言固有 + **可部分弥补**（宏/codegen 生成注册与 schema） |
| 声明式注册 | ❌ 显式 `mcp_tool_new_v2` + schema 对象 | Py `@mcp.tool()` 一行；Go `NewServerWithTools`；Rust `#[tool]` | 可用宏包一层降低样板 |
| 一致性测试（官方共享 conformance suite） | ❌ 自有 100 项 CTest（含 spec 用例复刻 `test_official_spec.c` 等），**未接入官方 conformance** | Tier1 降级条件：conformance 连续 4 周失败 | **可弥补**，且是进入官方生态的门票 |
| 分发渠道 | CMake install + pkg-config（`mcpkit.pc`）+ shared 变体 | npm/PyPI/crates.io/nuget/go mod/Maven | 可加 Conan/vcpkg |
| 调试工具 | `mcpkit-cli`（inspect/call/validate/test） | Py `mcp[cli]`、TS Inspector（UI + CLI） | 接近但无 UI |
| 文档 | Doxygen + module-reference + quickstart + 4 轮审计报告 | 各 SDK 文档站（mkdocs） | 可建在线文档站 |
| 语言定位 | **官方 10 语言无 C** → mcpkit-c 填补空白 | — | 独有生态位 |

## §4 mcpkit-c 领先项（官方"逆向差距"）

1. **原生 WebSocket 传输**：官方核心不含（WS 在生态中是扩展位）。
2. **TCP + TLS 裸传输**：官方 SDK 不做这层（靠语言生态）。
3. **单端口多协议统一异步服务端**（HTTP POST + SSE + WS 复用、背压、事件环、arena 零 malloc 请求路径）：官方依赖宿主框架，无此性能层。
4. **Tasks（SEP-2663）完整服务端**：TS v2.0.0 明确未含 tasks 扩展；Go v1.7 支持 2026-07-28 核心但扩展完成度各异。
5. **Skills 扩展**：官方仅 Py/Ruby 文档级支持。
6. **SSE 事件环 + Last-Event-ID 回放 + 410 Gone**：官方未强制。
7. **协议版本策略门控体系**（`mcp_proto_policy_*`）：把 2026-07-28 行为 gate 集中成 4 个查询 API，官方 SDK 分散在类型系统里。
8. **零依赖 C23 + ASan/UBSan 全绿 100 测试**：嵌入式/高可靠场景独有。

## §5 差距清单（按优先级）

**P0（功能缺口，影响"官方同级"结论）**
1. 内置 Streamable HTTP/SSE-over-HTTP **客户端**传输（零依赖 HTTP 客户端或提供 OpenSSL/curl 参考适配器）——与官方客户端体验差距最大的一项。
2. 官方 conformance suite 接入（机器可验证；申请 Tier 认证的前置）。
3. icons（SEP-973）：tool/resource/template/prompt 的 `icon` 元数据字段。
4. JSON Schema 2020-12 方言保留（SEP-1613 全量：`$schema`、`$defs`、`unevaluated*` 等未知关键字透传 + 测试）。
5. 客户端 OAuth 即用流程驱动（发现→CIMD/DCR→authorize→PKCE 换票→refresh→401 自动重试，含 token 存储回调）。

**P1（工学/可维护性）**
6. 宏或 codegen 声明式注册（`MCPKIT_TOOL(name, schema_literal, fn)` 生成注册 + schema 构建代码）。
7. Conan/vcpkg 打包 + CI 徽章 + SECURITY 流程对齐官方（已有 SECURITY.md，补 SLSA 类声明）。
8. 在线文档站（mkdocs 等价）。

**P2（生态）**
9. Inspector 类 UI 调试工具。
10. 官方组织认证（提交 PR 到 modelcontextprotocol conformance，争取 C 语言 Tier 立项——目前 10 语言无 C，属空白申请）。

## §6 总结

- **协议一致性**：mcpkit-c 0.3.0 已覆盖 2024-11-05→2026-07-28 全部 5 个版本的
  非实验特性，并完整实现 Tasks/Skills/MRTR/x-mcp-header/SEP-2549/2575 等官方
  "扩展非必需"能力；**差距仅 icons（SEP-973）与 JSON Schema 2020-12 保留（SEP-1613）两点硬缺口**。
- **传输**：服务端领先（原生 WS/TCP/TLS/单端口统一异步），**客户端缺 HTTP(S) 传输是最大单一差距**。
- **生态**：无 conformance 接入、无包管理渠道、无类型化/声明式注册（后者部分属语言固有属性）。
- 综合：与 Tier 1 官方 SDK 的"协议能力 + 服务端工程"已**基本同级并局部领先**；
  补齐 §5 P0 五项后可宣称"官方同级"，并凭 C 语言空位申请 Tier 立项。
