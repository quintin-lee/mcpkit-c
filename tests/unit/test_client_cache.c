/**
 * @file test_client_cache.c
 * @brief SEP-2549 transparent response cache and pagination cap tests.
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
    int tools_list_count;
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
    if (method != NULL && strcmp(method, "tools/list") == 0) p->tools_list_count++;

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

static mcp_status_t noop_handler(mcp_context_t *ctx, mcp_session_t *s,
                                 const mcp_json_value_t *args, void *ud,
                                 mcp_json_value_t **out) {
    (void)s; (void)args; (void)ud;
    *out = mcp_json_object_new(ctx);
    return MCP_OK;
}

/* Queue a server-initiated notification for the client to read before the
 * next response, exercising cache invalidation in roundtrip(). */
static void inject_notification(pump_t *p, const char *json) {
    CHECK(fseek(p->s2c, 0, SEEK_END) == 0);
    CHECK(fputs(json, p->s2c) != EOF && fputc('\n', p->s2c) != EOF);
    CHECK(fflush(p->s2c) == 0);
}

static void test_cache_hit_and_invalidation(void) {
    mcp_context_t *ctx = mcp_context_create(NULL);
    CHECK(ctx != NULL);
    mcp_server_t *srv = mcp_server_create(ctx, "cache-srv", "1.0.0");
    CHECK(srv != NULL);
    CHECK(mcp_server_set_list_cache(ctx, srv, 60000, "session") == MCP_OK);
    CHECK(mcp_server_add_tool(ctx, srv,
          mcp_tool_new(ctx, "noop", "noop", mcp_schema_object_new(ctx),
                       noop_handler, NULL)) == MCP_OK);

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
    CHECK(mcp_client_connect(ctx, c) == MCP_OK);
    CHECK(mcp_client_initialize(ctx, c, "cache-client", "1", NULL) == MCP_OK);
    CHECK(mcp_client_response_cache_enabled(c));

    mcp_json_value_t *tools = NULL;
    CHECK(mcp_client_list_tools(ctx, c, &tools) == MCP_OK && tools != NULL);
    CHECK(pump.tools_list_count == 1);
    CHECK(mcp_client_response_cache_size(c) == 1);
    mcp_json_destroy(ctx, tools);

    /* Second read is served from cache: no new tools/list on the wire. */
    CHECK(mcp_client_list_tools(ctx, c, &tools) == MCP_OK && tools != NULL);
    CHECK(pump.tools_list_count == 1);
    CHECK(mcp_client_response_cache_hits(c) >= 1);
    mcp_json_destroy(ctx, tools);

    /* list_changed notification invalidates the cached list. */
    inject_notification(&pump,
        "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/tools/list_changed\"}");
    /* A network read is required to observe the queued notification; ping
     * is not cacheable so it drives that read. */
    CHECK(mcp_client_ping(ctx, c) == MCP_OK);
    CHECK(mcp_client_list_tools(ctx, c, &tools) == MCP_OK && tools != NULL);
    CHECK(pump.tools_list_count == 2);
    mcp_json_destroy(ctx, tools);

    /* Disabling the cache clears entries and stops storing new ones. */
    mcp_client_set_response_cache_enabled(ctx, c, false);
    CHECK(!mcp_client_response_cache_enabled(c));
    CHECK(mcp_client_response_cache_size(c) == 0);
    CHECK(mcp_client_list_tools(ctx, c, &tools) == MCP_OK && tools != NULL);
    CHECK(pump.tools_list_count == 3);
    CHECK(mcp_client_response_cache_size(c) == 0);
    mcp_json_destroy(ctx, tools);

    mcp_client_destroy(ctx, c);
    mcp_transport_destroy(ctx, t);
    fclose(pump.c2s);
    fclose(pump.s2c);
    mcp_server_destroy_session(ctx, srv, pump.sess);
    mcp_server_destroy(ctx, srv);
    mcp_context_destroy(ctx);
    printf("PASS: test_cache_hit_and_invalidation\n");
}

int main(void) {
    test_cache_hit_and_invalidation();
    printf("test_client_cache OK\n");
    return 0;
}
