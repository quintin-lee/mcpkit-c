/**
 * @file main.c
 * @brief Reference MCP server implementing the fixtures required by the
 *        official `@modelcontextprotocol/conformance` server scenarios.
 *
 * Run with:
 *   ./conformance-server [port]        (default 8080)
 *
 * The endpoint is POST /mcp (Streamable HTTP).  It exposes the tools,
 * resources, templates and prompts named by the conformance suite so that
 * the suite exercises the SDK protocol implementation rather than a demo
 * catalogue.  Any scenario that depends on host-side LLM/elicitation
 * providers is listed in tests/conformance/baseline.yml.
 */
#define _DEFAULT_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mcpkit/mcpkit.h"
#include "mcpkit/transport/async_server.h"

/* Minimal 1x1 PNG and a 44-byte empty PCM WAV, base64 encoded. */
static const char k_png_b64[] =
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8AAAwAB/gFwI7FnAAAAAElFTkSuQmCC";
static const char k_wav_b64[] =
    "UklGRiQAAABXQVZFZm10IBAAAAABAAEAQB8AAIA+AAACABAAZGF0YQAAAAA=";

static void on_signal(int sig) {
    (void)sig;
    mcp_request_shutdown();
}

/* Build {"content": [...]} from an owned content array. */
static mcp_json_value_t *result_with_content(mcp_context_t *ctx,
                                             mcp_json_value_t *content) {
    if (content == NULL) return NULL;
    mcp_json_value_t *result = mcp_json_object_new(ctx);
    if (result == NULL || mcp_json_object_set_take(ctx, result, "content", content) != MCP_OK) {
        mcp_json_destroy(ctx, content);
        mcp_json_destroy(ctx, result);
        return NULL;
    }
    return result;
}

static mcp_status_t text_result(mcp_context_t *ctx, const char *text,
                                mcp_json_value_t **out) {
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    if (arr == NULL) return MCP_ERR_NOMEM;
    mcp_json_value_t *item = mcp_content_text_new(ctx, text);
    if (item == NULL || mcp_json_array_append(ctx, arr, item) != MCP_OK) {
        mcp_json_destroy(ctx, item);
        mcp_json_destroy(ctx, arr);
        return MCP_ERR_NOMEM;
    }
    mcp_json_value_t *result = result_with_content(ctx, arr);
    if (result == NULL) return MCP_ERR_NOMEM;
    *out = result;
    return MCP_OK;
}

/* --- Tools ------------------------------------------------------------- */

static mcp_status_t tool_simple_text(mcp_context_t *ctx, mcp_session_t *s,
                                     const mcp_json_value_t *args, void *ud,
                                     mcp_json_value_t **out) {
    (void)s; (void)args; (void)ud;
    return text_result(ctx, "This is a simple text response for testing.", out);
}

static mcp_status_t tool_image(mcp_context_t *ctx, mcp_session_t *s,
                               const mcp_json_value_t *args, void *ud,
                               mcp_json_value_t **out) {
    (void)s; (void)args; (void)ud;
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    mcp_json_value_t *item = mcp_content_image_new(ctx, k_png_b64, "image/png");
    if (arr == NULL || item == NULL || mcp_json_array_append(ctx, arr, item) != MCP_OK) {
        mcp_json_destroy(ctx, item);
        mcp_json_destroy(ctx, arr);
        return MCP_ERR_NOMEM;
    }
    mcp_json_value_t *r = result_with_content(ctx, arr);
    if (r == NULL) return MCP_ERR_NOMEM;
    *out = r;
    return MCP_OK;
}

static mcp_status_t tool_audio(mcp_context_t *ctx, mcp_session_t *s,
                               const mcp_json_value_t *args, void *ud,
                               mcp_json_value_t **out) {
    (void)s; (void)args; (void)ud;
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    mcp_json_value_t *item = mcp_content_audio_new(ctx, k_wav_b64, "audio/wav");
    if (arr == NULL || item == NULL || mcp_json_array_append(ctx, arr, item) != MCP_OK) {
        mcp_json_destroy(ctx, item);
        mcp_json_destroy(ctx, arr);
        return MCP_ERR_NOMEM;
    }
    mcp_json_value_t *r = result_with_content(ctx, arr);
    if (r == NULL) return MCP_ERR_NOMEM;
    *out = r;
    return MCP_OK;
}

static mcp_status_t tool_embedded_resource(mcp_context_t *ctx, mcp_session_t *s,
                                           const mcp_json_value_t *args, void *ud,
                                           mcp_json_value_t **out) {
    (void)s; (void)args; (void)ud;
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    mcp_json_value_t *item = mcp_content_resource_new(
        ctx, "test://embedded-resource", "text/plain",
        "This is an embedded resource content.", false);
    if (arr == NULL || item == NULL || mcp_json_array_append(ctx, arr, item) != MCP_OK) {
        mcp_json_destroy(ctx, item);
        mcp_json_destroy(ctx, arr);
        return MCP_ERR_NOMEM;
    }
    mcp_json_value_t *r = result_with_content(ctx, arr);
    if (r == NULL) return MCP_ERR_NOMEM;
    *out = r;
    return MCP_OK;
}

static mcp_status_t tool_mixed(mcp_context_t *ctx, mcp_session_t *s,
                               const mcp_json_value_t *args, void *ud,
                               mcp_json_value_t **out) {
    (void)s; (void)args; (void)ud;
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    if (arr == NULL) return MCP_ERR_NOMEM;
    mcp_json_value_t *a = mcp_content_text_new(ctx, "Multiple content types test:");
    mcp_json_value_t *b = mcp_content_image_new(ctx, k_png_b64, "image/png");
    mcp_json_value_t *c = mcp_content_resource_new(
        ctx, "test://mixed-content-resource", "application/json",
        "{\"key\":\"value\"}", false);
    if (a == NULL || b == NULL || c == NULL ||
        mcp_json_array_append(ctx, arr, a) != MCP_OK ||
        mcp_json_array_append(ctx, arr, b) != MCP_OK ||
        mcp_json_array_append(ctx, arr, c) != MCP_OK) {
        mcp_json_destroy(ctx, a); mcp_json_destroy(ctx, b); mcp_json_destroy(ctx, c);
        mcp_json_destroy(ctx, arr);
        return MCP_ERR_NOMEM;
    }
    mcp_json_value_t *r = result_with_content(ctx, arr);
    if (r == NULL) return MCP_ERR_NOMEM;
    *out = r;
    return MCP_OK;
}

static mcp_status_t tool_error(mcp_context_t *ctx, mcp_session_t *s,
                               const mcp_json_value_t *args, void *ud,
                               mcp_json_value_t **out) {
    (void)s; (void)args; (void)ud;
    mcp_json_value_t *r = mcp_tool_result_error_new(
        ctx, "This tool intentionally returns an error for testing");
    if (r == NULL) return MCP_ERR_NOMEM;
    *out = r;
    return MCP_OK;
}

/* V2 handlers receive progressToken/cancellation via mcp_tool_call_ctx_t. */
static mcp_status_t tool_with_progress(mcp_context_t *ctx, mcp_session_t *s,
                                       const mcp_tool_call_ctx_t *call, void *ud,
                                       mcp_json_value_t **out) {
    (void)s; (void)ud;
    if (call != NULL && call->progress_token != NULL) {
        (void)mcp_tool_report_progress(ctx, call, 0.0, 100.0, "starting");
        (void)mcp_tool_report_progress(ctx, call, 50.0, 100.0, "halfway");
        (void)mcp_tool_report_progress(ctx, call, 100.0, 100.0, "done");
    }
    return text_result(ctx, "Progress tool executed successfully.", out);
}

static mcp_status_t tool_with_logging(mcp_context_t *ctx, mcp_session_t *s,
                                      const mcp_tool_call_ctx_t *call, void *ud,
                                      mcp_json_value_t **out) {
    (void)call;
    mcp_server_t *srv = (mcp_server_t *)ud;
    if (s != NULL && srv != NULL) {
        (void)mcp_server_send_log_text(ctx, srv, s, MCP_LOG_INFO,
                                       "conformance", "Tool execution started");
        (void)mcp_server_send_log_text(ctx, srv, s, MCP_LOG_INFO,
                                       "conformance", "Tool processing data");
        (void)mcp_server_send_log_text(ctx, srv, s, MCP_LOG_INFO,
                                       "conformance", "Tool execution completed");
    }
    return text_result(ctx, "Logging tool executed successfully.", out);
}

static mcp_status_t tool_echo_arg(mcp_context_t *ctx, mcp_session_t *s,
                                  const mcp_json_value_t *args, void *ud,
                                  mcp_json_value_t **out) {
    (void)s; (void)ud;
    const char *key = (const char *)ud;
    const mcp_json_value_t *v = args != NULL ? mcp_json_object_get(ctx, args, key) : NULL;
    const char *str = NULL;
    char buf[512];
    if (v != NULL && mcp_json_string_value(ctx, v, &str) == MCP_OK && str != NULL) {
        snprintf(buf, sizeof(buf), "LLM response: %s", str);
    } else {
        snprintf(buf, sizeof(buf), "LLM response: (no input)");
    }
    return text_result(ctx, buf, out);
}

/* --- Resources --------------------------------------------------------- */

static mcp_status_t make_resource_contents(mcp_context_t *ctx, const char *uri,
                                           const char *mime, const char *text,
                                           mcp_json_value_t **out) {
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    mcp_json_value_t *item = mcp_json_object_new(ctx);
    if (arr == NULL || item == NULL) {
        mcp_json_destroy(ctx, arr); mcp_json_destroy(ctx, item);
        return MCP_ERR_NOMEM;
    }
    mcp_json_object_set_take(ctx, item, "uri", mcp_json_string_new(ctx, uri));
    mcp_json_object_set_take(ctx, item, "mimeType", mcp_json_string_new(ctx, mime));
    if (strcmp(mime, "image/png") == 0) {
        mcp_json_object_set_take(ctx, item, "blob", mcp_json_string_new(ctx, text));
    } else {
        mcp_json_object_set_take(ctx, item, "text", mcp_json_string_new(ctx, text));
    }
    mcp_json_array_append(ctx, arr, item);
    *out = arr;
    return MCP_OK;
}

static mcp_status_t read_resource(mcp_context_t *ctx, mcp_session_t *s,
                                  const char *uri, void *ud,
                                  mcp_json_value_t **out) {
    (void)s; (void)ud;
    const char *mime = "text/plain";
    const char *text = "";
    if (strcmp(uri, "test://static-text") == 0) {
        text = "This is the content of the static text resource.";
    } else if (strcmp(uri, "test://static-binary") == 0) {
        mime = "image/png";
        text = k_png_b64;
    } else if (strncmp(uri, "test://template/", 16) == 0) {
        mime = "application/json";
        const char *id = uri + 16;
        const char *slash = strchr(id, '/');
        static char buf[256];
        char idbuf[64];
        size_t n = slash != NULL ? (size_t)(slash - id) : strlen(id);
        if (n >= sizeof(idbuf)) n = sizeof(idbuf) - 1;
        memcpy(idbuf, id, n);
        idbuf[n] = '\0';
        snprintf(buf, sizeof(buf),
                 "{\"id\":\"%s\",\"templateTest\":true,\"data\":\"Data for ID: %s\"}",
                 idbuf, idbuf);
        text = buf;
    } else {
        return MCP_ERR_NOT_FOUND;
    }
    return make_resource_contents(ctx, uri, mime, text, out);
}

static mcp_status_t read_template(mcp_context_t *ctx, mcp_session_t *s,
                                  const char *uri, const mcp_json_value_t *vars,
                                  void *ud, mcp_json_value_t **out) {
    (void)vars;
    return read_resource(ctx, s, uri, ud, out);
}

/* --- Prompts ----------------------------------------------------------- */

static mcp_status_t prompt_simple(mcp_context_t *ctx, mcp_session_t *s,
                                  const mcp_json_value_t *args, void *ud,
                                  mcp_json_value_t **out) {
    (void)s; (void)args; (void)ud;
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    mcp_json_value_t *msg = mcp_prompt_message_new_text(
        ctx, "user", "This is a simple prompt for testing.");
    if (arr == NULL || msg == NULL || mcp_json_array_append(ctx, arr, msg) != MCP_OK) {
        mcp_json_destroy(ctx, msg); mcp_json_destroy(ctx, arr);
        return MCP_ERR_NOMEM;
    }
    *out = arr;
    return MCP_OK;
}

static mcp_status_t prompt_with_args(mcp_context_t *ctx, mcp_session_t *s,
                                     const mcp_json_value_t *args, void *ud,
                                     mcp_json_value_t **out) {
    (void)s; (void)ud;
    const char *arg1 = "test";
    const char *arg2 = "test";
    if (args != NULL) {
        const mcp_json_value_t *v1 = mcp_json_object_get(ctx, args, "arg1");
        const mcp_json_value_t *v2 = mcp_json_object_get(ctx, args, "arg2");
        const char *tmp = NULL;
        if (v1 != NULL && mcp_json_string_value(ctx, v1, &tmp) == MCP_OK && tmp != NULL) arg1 = tmp;
        tmp = NULL;
        if (v2 != NULL && mcp_json_string_value(ctx, v2, &tmp) == MCP_OK && tmp != NULL) arg2 = tmp;
    }
    char buf[256];
    snprintf(buf, sizeof(buf), "Prompt with arguments: arg1='%s', arg2='%s'", arg1, arg2);
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    mcp_json_value_t *msg = mcp_prompt_message_new_text(ctx, "user", buf);
    if (arr == NULL || msg == NULL || mcp_json_array_append(ctx, arr, msg) != MCP_OK) {
        mcp_json_destroy(ctx, msg); mcp_json_destroy(ctx, arr);
        return MCP_ERR_NOMEM;
    }
    *out = arr;
    return MCP_OK;
}

static mcp_status_t prompt_with_image(mcp_context_t *ctx, mcp_session_t *s,
                                      const mcp_json_value_t *args, void *ud,
                                      mcp_json_value_t **out) {
    (void)s; (void)args; (void)ud;
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    mcp_json_value_t *img = mcp_content_image_new(ctx, k_png_b64, "image/png");
    mcp_json_value_t *m1 = mcp_json_object_new(ctx);
    mcp_json_value_t *m2 = mcp_prompt_message_new_text(ctx, "user", "Please analyze the image above.");
    if (arr == NULL || img == NULL || m1 == NULL || m2 == NULL ||
        mcp_json_object_set_take(ctx, m1, "role", mcp_json_string_new(ctx, "user")) != MCP_OK ||
        mcp_json_object_set_take(ctx, m1, "content", img) != MCP_OK ||
        mcp_json_array_append(ctx, arr, m1) != MCP_OK ||
        mcp_json_array_append(ctx, arr, m2) != MCP_OK) {
        mcp_json_destroy(ctx, m1); mcp_json_destroy(ctx, m2); mcp_json_destroy(ctx, arr);
        return MCP_ERR_NOMEM;
    }
    *out = arr;
    return MCP_OK;
}

static mcp_status_t prompt_with_resource(mcp_context_t *ctx, mcp_session_t *s,
                                         const mcp_json_value_t *args, void *ud,
                                         mcp_json_value_t **out) {
    (void)s; (void)ud;
    const char *uri = "test://embedded-resource";
    if (args != NULL) {
        const mcp_json_value_t *v = mcp_json_object_get(ctx, args, "resourceUri");
        const char *tmp = NULL;
        if (v != NULL && mcp_json_string_value(ctx, v, &tmp) == MCP_OK && tmp != NULL) uri = tmp;
    }
    mcp_json_value_t *res = mcp_content_resource_new(
        ctx, uri, "text/plain", "Embedded resource content for testing.", false);
    mcp_json_value_t *msg = mcp_json_object_new(ctx);
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    if (res == NULL || msg == NULL || arr == NULL ||
        mcp_json_object_set_take(ctx, msg, "role", mcp_json_string_new(ctx, "user")) != MCP_OK ||
        mcp_json_object_set_take(ctx, msg, "content", res) != MCP_OK ||
        mcp_json_array_append(ctx, arr, msg) != MCP_OK) {
        mcp_json_destroy(ctx, msg); mcp_json_destroy(ctx, arr);
        return MCP_ERR_NOMEM;
    }
    *out = arr;
    return MCP_OK;
}

static mcp_json_value_t *completion_provider(mcp_context_t *ctx, mcp_session_t *s,
                                             const mcp_json_value_t *ref, void *ud) {
    (void)s; (void)ref; (void)ud;
    const char *values[] = {"paris", "park", "party", "part"} ;
    mcp_json_value_t *arr = mcp_json_array_new(ctx);
    if (arr == NULL) return NULL;
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        mcp_json_value_t *v = mcp_json_string_new(ctx, values[i]);
        if (v == NULL || mcp_json_array_append(ctx, arr, v) != MCP_OK) {
            mcp_json_destroy(ctx, v);
            mcp_json_destroy(ctx, arr);
            return NULL;
        }
    }
    return arr;
}

/* --- Registration helpers ---------------------------------------------- */

static mcp_status_t add_tool(mcp_context_t *ctx, mcp_server_t *srv, const char *name,
                             const char *desc, mcp_tool_handler_fn fn, void *ud) {
    mcp_json_value_t *schema = mcp_schema_object_new(ctx);
    if (schema == NULL) return MCP_ERR_NOMEM;
    return mcp_server_add_tool(ctx, srv,
                               mcp_tool_new(ctx, name, desc, schema, fn, ud));
}

static mcp_status_t add_tool_v2(mcp_context_t *ctx, mcp_server_t *srv, const char *name,
                                const char *desc, mcp_tool_handler_v2_fn fn, void *ud) {
    mcp_json_value_t *schema = mcp_schema_object_new(ctx);
    if (schema == NULL) return MCP_ERR_NOMEM;
    return mcp_server_add_tool(ctx, srv,
                               mcp_tool_new_v2(ctx, name, desc, schema, fn, ud));
}

static char *dup_arg(mcp_context_t *ctx, const char *s) {
    size_t n = strlen(s) + 1;
    char *p = (char *)mcp_context_allocator(ctx)->malloc_fn(n,
                  mcp_context_allocator(ctx)->userdata);
    if (p != NULL) memcpy(p, s, n);
    return p;
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    uint16_t port = (argc > 1) ? (uint16_t)atoi(argv[1]) : 8080;
    mcp_context_t *ctx = mcp_context_create(NULL);
    if (ctx == NULL) return 1;
    mcp_server_t *srv = mcp_server_create(ctx, "mcpkit-conformance-server", "0.3.0");
    if (srv == NULL) { mcp_context_destroy(ctx); return 1; }

    /* Tools required by the conformance server scenarios. */
    add_tool(ctx, srv, "test_simple_text", "Returns simple text", tool_simple_text, NULL);
    add_tool(ctx, srv, "test_image_content", "Returns image content", tool_image, NULL);
    add_tool(ctx, srv, "test_audio_content", "Returns audio content", tool_audio, NULL);
    add_tool(ctx, srv, "test_embedded_resource", "Returns embedded resource", tool_embedded_resource, NULL);
    add_tool(ctx, srv, "test_multiple_content_types", "Returns mixed content", tool_mixed, NULL);
    add_tool(ctx, srv, "test_error_handling", "Returns a tool error", tool_error, NULL);
    add_tool_v2(ctx, srv, "test_tool_with_progress", "Reports progress", tool_with_progress, NULL);
    add_tool_v2(ctx, srv, "test_tool_with_logging", "Sends log notifications", tool_with_logging, srv);
    /* Sampling/elicitation fixtures return a deterministic response; full
     * server-initiated RPCs require a host client provider (see baseline). */
    add_tool(ctx, srv, "test_sampling", "Sampling fixture", tool_echo_arg,
             dup_arg(ctx, "prompt"));
    add_tool(ctx, srv, "test_elicitation", "Elicitation fixture", tool_echo_arg,
             dup_arg(ctx, "message"));
    add_tool(ctx, srv, "test_elicitation_sep1034_defaults", "Elicitation defaults fixture",
             tool_echo_arg, dup_arg(ctx, "message"));
    add_tool(ctx, srv, "test_elicitation_sep1330_enums", "Elicitation enums fixture",
             tool_echo_arg, dup_arg(ctx, "message"));

    /* Resources and resource template. */
    mcp_server_add_resource(ctx, srv,
        mcp_resource_new(ctx, "test://static-text", "Static text", "text/plain",
                         read_resource, NULL));
    mcp_server_add_resource(ctx, srv,
        mcp_resource_new(ctx, "test://static-binary", "Static binary", "image/png",
                         read_resource, NULL));
    mcp_server_add_resource_template(ctx, srv,
        mcp_resource_template_new(ctx, "test://template/{id}/data", "Template data",
                                  "Template fixture", "application/json",
                                  read_template, NULL));

    /* Prompts. */
    mcp_prompt_t *p;
    p = mcp_prompt_new(ctx, "test_simple_prompt", "Simple prompt", prompt_simple, NULL);
    mcp_server_add_prompt(ctx, srv, p);
    p = mcp_prompt_new(ctx, "test_prompt_with_arguments", "Prompt with args", prompt_with_args, NULL);
    mcp_prompt_add_argument(ctx, p, "arg1", "First test argument", true);
    mcp_prompt_add_argument(ctx, p, "arg2", "Second test argument", true);
    mcp_server_add_prompt(ctx, srv, p);
    p = mcp_prompt_new(ctx, "test_prompt_with_image", "Prompt with image", prompt_with_image, NULL);
    mcp_server_add_prompt(ctx, srv, p);
    p = mcp_prompt_new(ctx, "test_prompt_with_embedded_resource", "Prompt with resource",
                       prompt_with_resource, NULL);
    mcp_prompt_add_argument(ctx, p, "resourceUri", "Resource URI", true);
    mcp_server_add_prompt(ctx, srv, p);

    mcp_server_register_completion_provider(ctx, srv, "test_prompt", completion_provider, NULL);

    mcp_executor_t *pool = mcp_threadpool_create(ctx, 4);
    mcp_async_server_config_t cfg = {
        .bind_addr = "127.0.0.1",
        .port = port,
        .enable_websocket = false,
        .enable_sse = true,
        .max_connections = 512,
    };
    mcp_async_server_t *asrv = mcp_async_server_create(ctx, srv, pool, &cfg);
    if (asrv == NULL) {
        fprintf(stderr, "Failed to create async server\n");
        return 1;
    }
    printf("MCP conformance fixture server on http://127.0.0.1:%u/mcp\n",
           mcp_async_server_get_port(asrv));
    fflush(stdout);

    mcp_status_t st = mcp_async_server_run(ctx, asrv);
    mcp_async_server_destroy(ctx, asrv);
    mcp_executor_destroy(ctx, pool);
    mcp_server_destroy(ctx, srv);
    mcp_context_destroy(ctx);
    return st == MCP_OK ? 0 : 1;
}
