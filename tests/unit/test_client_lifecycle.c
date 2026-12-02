/**
 * @file test_client_lifecycle.c
 * @brief 2026-07-28 stateless client lifecycle (server/discover + per-request
 *        _meta) and legacy version-negotiation regression tests.
 */
#include "test_check.h"
#include <stdio.h>
#include <string.h>

#include "mcpkit/mcpkit.h"

typedef struct {
    FILE *c2s;
    FILE *s2c;
    long cpos;
    long rpos;
    mcp_server_t *srv;
    mcp_session_t *sess;
    mcp_context_t *ctx;
    int initialize_count;
    int discover_count;
    int meta_count;
} pump_t;

static void server_step(pump_t *p) {
    mcp_context_t *ctx = p->ctx;
    CHECK(fseek(p->c2s, p->cpos, SEEK_SET) == 0);
    static char buf[16384];
    CHECK(fgets(buf, (int)sizeof(buf), p->c2s) != NULL);
    p->cpos = ftell(p->c2s);
    mcp_message_t *msg = mcp_message_parse(ctx, buf, strlen(buf));
    CHECK(msg != NULL);
    const char *method = mcp_message_method(ctx, msg);
    if (method != NULL && strcmp(method, "initialize") == 0) p->initialize_count++;
    if (method != NULL && strcmp(method, "server/discover") == 0) p->discover_count++;
    if (mcp_message_meta(ctx, msg) != NULL) p->meta_count++;

    mcp_message_t *resp = NULL;
    if (mcp_message_kind(ctx, msg) == MCP_MSG_NOTIFICATION) {
        CHECK(mcp_server_notify(ctx, p->srv, p->sess, msg) == MCP_OK);
        mcp_message_destroy(ctx, msg);
        return;
    }
    CHECK(mcp_server_dispatch(ctx, p->srv, p->sess, msg, &resp) == MCP_OK && resp != NULL);
    mcp_message_destroy(ctx, msg);
    char *out = mcp_message_serialize(ctx, resp);
    mcp_message_destroy(ctx, resp);
    CHECK(out != NULL);
    CHECK(fseek(p->s2c, 0, SEEK_END) == 0);
    CHECK(fputs(out, p->s2c) != EOF && fputc('\n', p->s2c) != EOF);
    CHECK(fflush(p->s2c) == 0);
    mcp_json_free_string(ctx, out);
}

static mcp_status_t pump_start(mcp_context_t *ctx, mcp_transport_t *t) {
    (void)ctx; (void)t; return MCP_OK;
}
static mcp_status_t pump_send(mcp_context_t *ctx, mcp_transport_t *t,
                              const char *data, size_t len) {
    pump_t *p = (pump_t *)mcp_transport_backend(ctx, t);
    CHECK(fseek(p->c2s, 0, SEEK_END) == 0);
    CHECK(fwrite(data, 1, len, p->c2s) == len);
    CHECK(fputc('\n', p->c2s) != EOF && fflush(p->c2s) == 0);
    server_step(p);
    return MCP_OK;
}
static mcp_status_t pump_recv(mcp_context_t *ctx, mcp_transport_t *t, char **line_out) {
    pump_t *p = (pump_t *)mcp_transport_backend(ctx, t);
    CHECK(fseek(p->s2c, p->rpos, SEEK_SET) == 0);
    static char buf[16384];
    CHECK(fgets(buf, (int)sizeof(buf), p->s2c) != NULL);
    p->rpos = ftell(p->s2c);
    size_t n = strlen(buf) + 1;
    const mcp_allocator_t *a = mcp_context_allocator(ctx);
    char *line = a->malloc_fn(n, a->userdata);
    CHECK(line != NULL);
    memcpy(line, buf, n);
    *line_out = line;
    return MCP_OK;
}
static mcp_status_t pump_stop(mcp_context_t *ctx, mcp_transport_t *t) {
    (void)ctx; (void)t; return MCP_OK;
}
static const mcp_transport_ops_t kPump = { pump_start, pump_send, pump_recv, pump_stop };

static void test_discover_lifecycle(void) {
    mcp_context_t *ctx = mcp_context_create(NULL);
    CHECK(ctx != NULL);
    mcp_server_t *srv = mcp_server_create(ctx, "lifecycle-srv", "1.0.0");
    CHECK(srv != NULL);

    pump_t pump;
    memset(&pump, 0, sizeof(pump));
    pump.c2s = tmpfile();
    pump.s2c = tmpfile();
    CHECK(pump.c2s != NULL && pump.s2c != NULL);
    pump.ctx = ctx;
    pump.srv = srv;
    pump.sess = mcp_server_create_session(ctx, srv);
    CHECK(pump.sess != NULL);

    mcp_transport_t *t = mcp_transport_create(ctx, &kPump, &pump);
    CHECK(t != NULL);
    mcp_client_t *c = mcp_client_create(ctx, t);
    CHECK(c != NULL);

    CHECK(mcp_client_connect_ex(ctx, c, MCP_CLIENT_LIFECYCLE_DISCOVER,
                                "discover-client", "0.1.0",
                                MCP_PROTOCOL_VERSION_2026_07_28) == MCP_OK);
    CHECK(pump.discover_count == 1);
    CHECK(pump.initialize_count == 0);
    CHECK(pump.meta_count == 1);
    CHECK(strcmp(mcp_client_protocol_version(ctx, c),
                 MCP_PROTOCOL_VERSION_2026_07_28) == 0);

    /* Every subsequent request also carries _meta. */
    mcp_json_value_t *tools = NULL;
    CHECK(mcp_client_list_tools(ctx, c, &tools) == MCP_OK && tools != NULL);
    CHECK(pump.meta_count == 2);
    CHECK(pump.initialize_count == 0);
    mcp_json_destroy(ctx, tools);

    mcp_client_destroy(ctx, c);
    mcp_transport_destroy(ctx, t);
    fclose(pump.c2s);
    fclose(pump.s2c);
    mcp_server_destroy_session(ctx, srv, pump.sess);
    mcp_server_destroy(ctx, srv);
    mcp_context_destroy(ctx);
    printf("PASS: test_discover_lifecycle\n");
}

static void test_negotiate_2026(void) {
    CHECK(strcmp(mcp_protocol_negotiate(NULL, MCP_PROTOCOL_VERSION_2026_07_28),
                 MCP_PROTOCOL_VERSION_2026_07_28) == 0);
    CHECK(strcmp(mcp_protocol_negotiate(NULL, MCP_PROTOCOL_VERSION_2025_11_25),
                 MCP_PROTOCOL_VERSION_2025_11_25) == 0);
    CHECK(mcp_protocol_negotiate(NULL, "not-a-version") == NULL);
    printf("PASS: test_negotiate_2026\n");
}

static void test_message_set_meta(void) {
    mcp_context_t *ctx = mcp_context_create(NULL);
    CHECK(ctx != NULL);
    mcp_message_t *req = mcp_request_new_number_id(ctx, 1.0, "ping", NULL);
    CHECK(req != NULL);
    CHECK(mcp_message_meta(ctx, req) == NULL);
    mcp_json_value_t *meta = mcp_json_object_new(ctx);
    CHECK(meta != NULL);
    CHECK(mcp_json_object_set_take(ctx, meta, "protocolVersion",
                                   mcp_json_string_new(ctx, "2026-07-28")) == MCP_OK);
    CHECK(mcp_message_set_meta(ctx, req, meta) == MCP_OK);
    const mcp_json_value_t *seen = mcp_message_meta(ctx, req);
    CHECK(seen != NULL);
    const char *v = NULL;
    CHECK(mcp_json_string_value(ctx, mcp_json_object_get(ctx, seen, "protocolVersion"),
                                &v) == MCP_OK && strcmp(v, "2026-07-28") == 0);
    CHECK(mcp_message_set_meta(ctx, req, NULL) == MCP_ERR_INVALID_ARGUMENT);
    mcp_message_destroy(ctx, req);
    mcp_context_destroy(ctx);
    printf("PASS: test_message_set_meta\n");
}

int main(void) {
    test_negotiate_2026();
    test_message_set_meta();
    test_discover_lifecycle();
    printf("test_client_lifecycle OK\n");
    return 0;
}
