# Official conformance

mcpkit-c is validated against the official
[`@modelcontextprotocol/conformance`](https://github.com/modelcontextprotocol/conformance)
suite. The suite drives a running server over Streamable HTTP and checks every
JSON-RPC message on the wire against the specification's JSON Schema for the
negotiated revision.

## Running locally

```sh
cmake -S . -B build -DMCPKIT_BUILD_HTTP=ON
cmake --build build --target conformance-server -j
./tests/conformance/run.sh
```

`run.sh` starts `examples/conformance-server`, waits for `/mcp` to become
ready, runs the `active` suite and exits non-zero on any unexpected failure.
Results are written to `build/conformance-results/`.

Useful environment variables:

| Variable | Default | Purpose |
|---|---|---|
| `MCPKIT_CONFORMANCE_PORT` | `8765` | Local listener port |
| `MCPKIT_BUILD_DIR` | `<repo>/build` | Build directory |
| `MCPKIT_CONFORMANCE_VERSION` | `0.1.16` | Pinned conformance package version |

The same script runs in `.github/workflows/ci-conformance.yml` on every push
and pull request.

## Fixture server

`examples/conformance-server/main.c` implements the tools, resources,
templates and prompts named by the suite (`test_simple_text`,
`test_image_content`, `test_audio_content`, `test_embedded_resource`,
`test_multiple_content_types`, `test_error_handling`, `test://static-text`,
`test://static-binary`, `test://template/{id}/data`, `test_simple_prompt`, …).
It is a reference fixture, not a production server.

## Current status

At v0.3.0 the suite reports **24 passed / 7 failed**. The remaining scenarios
are tracked in `tests/conformance/baseline.yml`:

- `tools-call-with-progress`, `tools-call-with-logging` — the async server
  does not yet flush server-initiated status notifications into the
  Streamable HTTP response stream.
- `tools-call-sampling`, `tools-call-elicitation`,
  `elicitation-sep1034-defaults`, `elicitation-sep1330-enums` — require a
  host-side client provider and an outbox-draining HTTP response path.
- `dns-rebinding-protection` — the async server does not expose Host/Origin
  validation configuration.

A baselined scenario still runs. Conformance exits 1 when a baselined
scenario unexpectedly *passes* (a stale baseline), so entries must be removed
as support lands. This keeps CI green without hiding real regressions.

## Protocol fixes driven by conformance

Running the suite uncovered two genuine conformance defects that are now
fixed:

1. `resultType: "complete"` was injected into every result, including
   revisions with strict result schemas. It is now gated to negotiated
   `2026-07-28` peers (`src/server/routes.c`, `decorate_result`).
2. A `tools/call` without an `arguments` member was validated as JSON `null`
   and rejected. It is now validated as `{}` (`src/server/routes.c`,
   `route_tools_call`).
