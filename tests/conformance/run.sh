#!/usr/bin/env bash
# Run the official MCP conformance suite against the mcpkit-c fixture server.
# Requires: cmake, curl, node/npx (network access for the first npx fetch).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${MCPKIT_BUILD_DIR:-$ROOT/build}"
PORT="${MCPKIT_CONFORMANCE_PORT:-8765}"
CONFORMANCE_VERSION="${MCPKIT_CONFORMANCE_VERSION:-0.1.16}"
SERVER="$BUILD/examples/conformance-server"

if [[ ! -x "$SERVER" ]]; then
    echo "conformance: building fixture server" >&2
    cmake -S "$ROOT" -B "$BUILD" -DMCPKIT_BUILD_HTTP=ON
    cmake --build "$BUILD" --target conformance-server -j
fi

"$SERVER" "$PORT" &
PID=$!
cleanup() { kill "$PID" 2>/dev/null || true; wait "$PID" 2>/dev/null || true; }
trap cleanup EXIT

# Wait for the endpoint to accept an initialize request.
ready=0
for _ in $(seq 1 100); do
    if curl -sf -o /dev/null -X POST "http://127.0.0.1:$PORT/mcp" \
        -H 'Content-Type: application/json' \
        -H 'Accept: application/json, text/event-stream' \
        -d '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","clientInfo":{"name":"conformance-probe","version":"0"},"capabilities":{}}}' 2>/dev/null; then
        ready=1
        break
    fi
    sleep 0.1
done
if [[ "$ready" -ne 1 ]]; then
    echo "conformance: server did not become ready on port $PORT" >&2
    exit 1
fi

exec npx --yes "@modelcontextprotocol/conformance@$CONFORMANCE_VERSION" server \
    --url "http://127.0.0.1:$PORT/mcp" \
    --suite active \
    --expected-failures "$ROOT/tests/conformance/baseline.yml" \
    --output-dir "$BUILD/conformance-results"
