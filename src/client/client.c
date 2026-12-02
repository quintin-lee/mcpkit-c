/**
 * @file client.c
 *
 * High-level MCP client. All roundtrip results are deep-cloned
 * (mcp_json_clone) so the caller owns the result independently of
 * the transport buffer. The request id counter starts at 1.0.
 *
 * On both success and failure the client TAKES ownership of `args`;
 * the caller must not free `args` after calling.
 */
#define _POSIX_C_SOURCE 200809L

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "mcpkit/core/auth.h"
#include "mcpkit/core/context.h"
#include "mcpkit/json/array.h"
#include "mcpkit/json/json.h"
#include "mcpkit/json/object.h"
#include "mcpkit/json/value.h"
#include "mcpkit/protocol/initialize.h"
#include "mcpkit/protocol/message.h"
#include "mcpkit/protocol/mrtr.h"
#include "mcpkit/protocol/version.h"
#include "mcpkit/transport/transport.h"

#include "internals.h"

static const mcp_allocator_t *alloc_of(mcp_context_t *ctx) {
    return ctx != NULL ? mcp_context_allocator(ctx) : mcp_default_allocator();
}

static char *copy_c_string(mcp_context_t *ctx, const char *s);
static void cache_clear(mcp_context_t *ctx, mcp_client_t *c);

mcp_client_t *mcp_client_create(mcp_context_t *ctx, mcp_transport_t *transport) {
    if (transport == NULL) {
        return NULL;
    }
    const mcp_allocator_t *a = alloc_of(ctx);
    mcp_client_t *c = a->malloc_fn(sizeof(*c), a->userdata);
    if (c == NULL) {
        return NULL;
    }
    c->ctx = ctx;
    c->t = transport;
    c->next_id = 1.0;
    c->version = NULL;
    c->lifecycle = MCP_CLIENT_LIFECYCLE_INITIALIZE;
    c->client_name = NULL;
    c->client_version = NULL;
    c->roots_fn = NULL;
    c->roots_ud = NULL;
    c->sample_fn = NULL;
    c->sample_ud = NULL;
    c->elicitation_fn = NULL;
    c->elicitation_ud = NULL;
    c->mrtr_elicit_fn = NULL;
    c->mrtr_elicit_ud = NULL;
    c->notification_handler = NULL;
    c->notification_ud = NULL;
    c->server_instructions = NULL;
    c->custom_capabilities = NULL;
    c->bearer_token = NULL;
    c->cache = NULL;
    c->cache_count = 0;
    c->cache_cap = 0;
    c->cache_hits = 0;
    c->cache_enabled = true;
    c->schema_cache.tool_names = NULL;
    c->schema_cache.schemas = NULL;
    c->schema_cache.n = 0;
    c->schema_cache.cap = 0;
    c->xmcp_params = NULL;
    c->n_xmcp_params = 0;
    c->cap_xmcp_params = 0;
    return c;
}

void mcp_client_destroy(mcp_context_t *ctx, mcp_client_t *client) {
    if (client == NULL) {
        return;
    }
    const mcp_allocator_t *a = alloc_of(ctx);
    if (client->version != NULL) {
        a->free_fn(client->version, a->userdata);
    }
    if (client->client_name != NULL) {
        a->free_fn(client->client_name, a->userdata);
    }
    if (client->client_version != NULL) {
        a->free_fn(client->client_version, a->userdata);
    }
    if (client->server_instructions != NULL) {
        a->free_fn(client->server_instructions, a->userdata);
    }
    if (client->custom_capabilities != NULL) {
        mcp_json_destroy(ctx, client->custom_capabilities);
    }
    if (client->bearer_token != NULL) {
        a->free_fn(client->bearer_token, a->userdata);
    }
    cache_clear(ctx, client);
    if (client->cache != NULL) {
        a->free_fn(client->cache, a->userdata);
    }
    /* P4-a T4: free schema cache */
    if (client->schema_cache.tool_names != NULL) {
        for (size_t i = 0; i < client->schema_cache.n; i++) {
            if (client->schema_cache.tool_names[i] != NULL) {
                a->free_fn(client->schema_cache.tool_names[i], a->userdata);
            }
            if (client->schema_cache.schemas[i] != NULL) {
                mcp_json_destroy(ctx, client->schema_cache.schemas[i]);
            }
        }
        a->free_fn(client->schema_cache.tool_names, a->userdata);
        a->free_fn(client->schema_cache.schemas, a->userdata);
    }
    /* P4-a T4: free pending Mcp-Param-* headers */
    if (client->xmcp_params != NULL) {
        for (size_t i = 0; i < client->n_xmcp_params; i++) {
            if (client->xmcp_params[i].name != NULL) {
                a->free_fn(client->xmcp_params[i].name, a->userdata);
            }
            if (client->xmcp_params[i].value != NULL) {
                a->free_fn(client->xmcp_params[i].value, a->userdata);
            }
        }
        a->free_fn(client->xmcp_params, a->userdata);
    }
    a->free_fn(client, a->userdata);
}

mcp_status_t mcp_client_connect(mcp_context_t *ctx, mcp_client_t *client) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    return mcp_transport_start(ctx, client->t);
}

mcp_status_t mcp_client_disconnect(mcp_context_t *ctx, mcp_client_t *client) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    return mcp_transport_stop(ctx, client->t);
}

void mcp_client_set_response_cache_enabled(mcp_context_t *ctx, mcp_client_t *client,
                                           bool enabled) {
    if (client == NULL) return;
    client->cache_enabled = enabled;
    if (!enabled) cache_clear(ctx, client);
}

bool mcp_client_response_cache_enabled(const mcp_client_t *client) {
    return client != NULL && client->cache_enabled;
}

size_t mcp_client_response_cache_size(const mcp_client_t *client) {
    return client != NULL ? client->cache_count : 0;
}

size_t mcp_client_response_cache_hits(const mcp_client_t *client) {
    return client != NULL ? client->cache_hits : 0;
}

void mcp_client_clear_response_cache(mcp_context_t *ctx, mcp_client_t *client) {
    if (client != NULL) cache_clear(ctx, client);
}

const char *mcp_client_protocol_version(mcp_context_t *ctx, const mcp_client_t *client) {
    (void)ctx;
    return client != NULL ? client->version : NULL;
}

/* --- SEP-2549 transparent response cache ------------------------------- */

static int64_t cache_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + (int64_t)ts.tv_nsec / 1000000;
}

static bool is_cacheable_method(const char *m) {
    return m != NULL &&
        (strcmp(m, "server/discover") == 0 ||
         strcmp(m, "tools/list") == 0 ||
         strcmp(m, "prompts/list") == 0 ||
         strcmp(m, "resources/list") == 0 ||
         strcmp(m, "resources/templates/list") == 0 ||
         strcmp(m, "resources/read") == 0);
}

static void cache_free_entry(mcp_context_t *ctx, mcp_client_cache_entry_t *e) {
    const mcp_allocator_t *a = alloc_of(ctx);
    if (e->key != NULL) a->free_fn(e->key, a->userdata);
    if (e->scope != NULL) a->free_fn(e->scope, a->userdata);
    if (e->result != NULL) mcp_json_destroy(ctx, e->result);
}

static char *cache_key_for(mcp_context_t *ctx, const char *method,
                           const mcp_json_value_t *params) {
    const mcp_allocator_t *a = alloc_of(ctx);
    char *ps = params != NULL ? mcp_json_serialize(ctx, params) : NULL;
    size_t n = strlen(method) + (ps != NULL ? strlen(ps) : 0) + 3;
    char *key = a->malloc_fn(n, a->userdata);
    if (key != NULL) {
        snprintf(key, n, "%s|%s", method, ps != NULL ? ps : "");
    }
    if (ps != NULL) mcp_json_free_string(ctx, ps);
    return key;
}

static mcp_json_value_t *cache_lookup(mcp_context_t *ctx, mcp_client_t *c, const char *key) {
    if (!c->cache_enabled) return NULL;
    int64_t now = cache_now_ms();
    for (size_t i = 0; i < c->cache_count; i++) {
        mcp_client_cache_entry_t *e = &c->cache[i];
        if (strcmp(e->key, key) != 0) continue;
        if (e->expires_ms <= now) {
            cache_free_entry(ctx, e);
            if (i + 1 < c->cache_count) {
                c->cache[i] = c->cache[c->cache_count - 1];
            }
            c->cache_count--;
            return NULL;
        }
        c->cache_hits++;
        return mcp_json_clone(ctx, e->result);
    }
    return NULL;
}

static void cache_store(mcp_context_t *ctx, mcp_client_t *c, const char *key,
                        const mcp_json_value_t *result) {
    if (!c->cache_enabled) return;
    const mcp_json_value_t *ttl = mcp_json_object_get(ctx, result, "ttlMs");
    double d = 0.0;
    if (ttl == NULL || mcp_json_type(ctx, ttl) != MCP_JSON_NUMBER ||
        mcp_json_number_value(ctx, ttl, &d) != MCP_OK || d <= 0.0) {
        return;  /* no positive freshness hint: do not cache */
    }
    const mcp_allocator_t *a = alloc_of(ctx);
    for (size_t i = 0; i < c->cache_count; i++) {
        if (strcmp(c->cache[i].key, key) == 0) {
            cache_free_entry(ctx, &c->cache[i]);
            c->cache[i].key = NULL;
            c->cache[i].result = NULL;
            c->cache[i].scope = NULL;
            break;
        }
    }
    size_t slot = c->cache_count;
    if (slot >= c->cache_cap) {
        if (c->cache_cap == 0) {
            size_t ncap = 16;
            mcp_client_cache_entry_t *arr =
                a->malloc_fn(ncap * sizeof(*arr), a->userdata);
            if (arr == NULL) return;
            memset(arr, 0, ncap * sizeof(*arr));
            c->cache = arr;
            c->cache_cap = ncap;
        } else {
            /* Bounded LRU-ish eviction: drop the oldest entry. */
            cache_free_entry(ctx, &c->cache[0]);
            memmove(&c->cache[0], &c->cache[1],
                    (c->cache_count - 1) * sizeof(c->cache[0]));
            slot = c->cache_count - 1;
            memset(&c->cache[slot], 0, sizeof(c->cache[slot]));
        }
    } else {
        memset(&c->cache[slot], 0, sizeof(c->cache[slot]));
    }
    c->cache[slot].key = copy_c_string(ctx, key);
    mcp_json_value_t *clone = mcp_json_clone(ctx, result);
    const mcp_json_value_t *scope = mcp_json_object_get(ctx, result, "cacheScope");
    const char *scope_s = NULL;
    if (scope != NULL && mcp_json_string_value(ctx, scope, &scope_s) == MCP_OK && scope_s != NULL) {
        c->cache[slot].scope = copy_c_string(ctx, scope_s);
    }
    c->cache[slot].result = clone;
    c->cache[slot].expires_ms = cache_now_ms() + (int64_t)d;
    if (c->cache[slot].key == NULL || clone == NULL) {
        cache_free_entry(ctx, &c->cache[slot]);
        memset(&c->cache[slot], 0, sizeof(c->cache[slot]));
        return;
    }
    if (slot == c->cache_count) c->cache_count++;
}

static void cache_clear(mcp_context_t *ctx, mcp_client_t *c) {
    for (size_t i = 0; i < c->cache_count; i++) {
        cache_free_entry(ctx, &c->cache[i]);
    }
    c->cache_count = 0;
}

/* Invalidate on SEP-2575 list-changed / resource-updated notifications. */
static void cache_on_notification(mcp_context_t *ctx, mcp_client_t *c,
                                  const char *method) {
    if (!c->cache_enabled || method == NULL) return;
    if (strstr(method, "list_changed") != NULL ||
        strcmp(method, "notifications/resources/updated") == 0) {
        cache_clear(ctx, c);
    }
}

/* Build the per-request _meta carried by stateless (2026-07-28) clients. */
static mcp_json_value_t *build_request_meta(mcp_context_t *ctx, mcp_client_t *c) {
    mcp_json_value_t *meta = mcp_json_object_new(ctx);
    mcp_json_value_t *pv = meta != NULL
        ? mcp_json_string_new(ctx, c->version != NULL ? c->version
                                                     : MCP_PROTOCOL_VERSION_2026_07_28)
        : NULL;
    mcp_json_value_t *info = pv != NULL ? mcp_json_object_new(ctx) : NULL;
    mcp_json_value_t *name = info != NULL && c->client_name != NULL
        ? mcp_json_string_new(ctx, c->client_name) : NULL;
    mcp_json_value_t *ver = info != NULL && c->client_version != NULL
        ? mcp_json_string_new(ctx, c->client_version) : NULL;
    mcp_json_value_t *caps = (name != NULL && ver != NULL)
        ? (c->custom_capabilities != NULL ? mcp_json_clone(ctx, c->custom_capabilities)
                                          : mcp_json_object_new(ctx))
        : NULL;

    if (meta == NULL || pv == NULL || info == NULL || name == NULL || ver == NULL ||
        caps == NULL) {
        mcp_json_destroy(ctx, meta);
        mcp_json_destroy(ctx, pv);
        mcp_json_destroy(ctx, info);
        mcp_json_destroy(ctx, name);
        mcp_json_destroy(ctx, ver);
        mcp_json_destroy(ctx, caps);
        return NULL;
    }
    if (mcp_json_object_set_take(ctx, info, "name", name) != MCP_OK ||
        mcp_json_object_set_take(ctx, info, "version", ver) != MCP_OK ||
        mcp_json_object_set_take(ctx, meta, "io.modelcontextprotocol/protocolVersion", pv) != MCP_OK ||
        mcp_json_object_set_take(ctx, meta, "io.modelcontextprotocol/clientInfo", info) != MCP_OK ||
        mcp_json_object_set_take(ctx, meta, "io.modelcontextprotocol/capabilities", caps) != MCP_OK) {
        /* set_take consumes each value on every path; meta owns what was set. */
        mcp_json_destroy(ctx, meta);
        return NULL;
    }
    return meta;
}

// One request/response exchange. Returns the parsed response (owned, caller
// destroys) or NULL with a protocol status on the way out.
static mcp_status_t roundtrip(mcp_context_t *ctx, mcp_client_t *c, const char *method,
                              mcp_json_value_t *params, mcp_message_t **resp_out) {
    double id = c->next_id;
    c->next_id += 1.0;
    // Client takes params even on failure: no leak on any path below.
    mcp_message_t *req = mcp_request_new_number_id(ctx, id, method, params);
    if (req == NULL) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    if (c->lifecycle == MCP_CLIENT_LIFECYCLE_DISCOVER && c->version != NULL) {
        mcp_json_value_t *meta = build_request_meta(ctx, c);
        if (meta == NULL) {
            mcp_message_destroy(ctx, req);
            return MCP_ERR_NOMEM;
        }
        if (mcp_message_set_meta(ctx, req, meta) != MCP_OK) {
            mcp_message_destroy(ctx, req);
            return MCP_ERR_NOMEM;
        }
    }
    char *out = mcp_message_serialize(ctx, req);
    mcp_message_destroy(ctx, req);
    if (out == NULL) {
        return MCP_ERR_NOMEM;
    }
    mcp_status_t st = mcp_transport_send(ctx, c->t, out, strlen(out));
    mcp_json_free_string(ctx, out);
    if (st != MCP_OK) {
        return st;
    }
    for (;;) {
        char *line = NULL;
        st = mcp_transport_recv(ctx, c->t, &line);
        if (st != MCP_OK) {
            return st;
        }
        mcp_message_t *resp = mcp_message_parse(ctx, line, strlen(line));
        mcp_json_free_string(ctx, line);
        if (resp == NULL) {
            return MCP_ERR_PROTOCOL;
        }
        if (mcp_message_kind(ctx, resp) == MCP_MSG_NOTIFICATION) {
            cache_on_notification(ctx, c, mcp_message_method(ctx, resp));
            if (c->notification_handler != NULL) {
                c->notification_handler(c, mcp_message_method(ctx, resp),
                                        mcp_message_params(ctx, resp), c->notification_ud);
            }
            mcp_message_destroy(ctx, resp);
            continue;
        }
        if (mcp_message_kind(ctx, resp) != MCP_MSG_RESPONSE) {
            mcp_message_destroy(ctx, resp);
            return MCP_ERR_PROTOCOL;
        }
        double got = 0.0;
        if (mcp_message_id_number(ctx, resp, &got) != MCP_OK || got != id) {
            mcp_message_destroy(ctx, resp);
            return MCP_ERR_PROTOCOL;
        }
        *resp_out = resp;
        return MCP_OK;
    }

}

mcp_status_t mcp_client_request(mcp_context_t *ctx, mcp_client_t *client,
                                const char *method, mcp_json_value_t *params,
                                mcp_json_value_t **result_out) {
    if (client == NULL || method == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    if (result_out != NULL) {
        *result_out = NULL;
    }
    const mcp_allocator_t *a = alloc_of(ctx);
    char *cache_key = NULL;
    if (result_out != NULL && is_cacheable_method(method)) {
        cache_key = cache_key_for(ctx, method, params);
        if (cache_key != NULL) {
            mcp_json_value_t *cached = cache_lookup(ctx, client, cache_key);
            if (cached != NULL) {
                if (params != NULL) mcp_json_destroy(ctx, params);
                a->free_fn(cache_key, a->userdata);
                *result_out = cached;
                return MCP_OK;
            }
        }
    }
    mcp_message_t *resp = NULL;
    mcp_status_t st = roundtrip(ctx, client, method, params, &resp);
    if (st != MCP_OK) {
        if (cache_key != NULL) a->free_fn(cache_key, a->userdata);
        return st;
    }
    int code = 0;
    if (mcp_message_error_code(ctx, resp, &code) == MCP_OK) {
        mcp_message_destroy(ctx, resp);
        if (cache_key != NULL) a->free_fn(cache_key, a->userdata);
        return mcp_rpc_code_to_status(code);
    }
    if (result_out != NULL) {
        const mcp_json_value_t *result = mcp_message_result(ctx, resp);
        mcp_json_value_t *clone = mcp_json_clone(ctx, result);
        if (cache_key != NULL) {
            if (result != NULL) cache_store(ctx, client, cache_key, result);
            a->free_fn(cache_key, a->userdata);
        }
        mcp_message_destroy(ctx, resp);
        if (clone == NULL) {
            return MCP_ERR_NOMEM;
        }
        *result_out = clone;
        return MCP_OK;
    }
    mcp_message_destroy(ctx, resp);
    if (cache_key != NULL) a->free_fn(cache_key, a->userdata);
    return MCP_OK;
}

static mcp_status_t initialize_impl(mcp_context_t *ctx, mcp_client_t *client,
                                    const char *client_name, const char *client_version,
                                    const char *proto_version,
                                    mcp_json_value_t **server_info_out) {
    if (client == NULL || client_name == NULL || client_version == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    if (server_info_out != NULL) {
        *server_info_out = NULL;
    }
    mcp_json_value_t *params = mcp_initialize_params_new_v(
        ctx, proto_version != NULL ? proto_version : MCP_PROTOCOL_VERSION_LATEST,
        client_name, client_version);
    if (params == NULL) {
        return MCP_ERR_NOMEM;
    }
    mcp_json_value_t *caps = (mcp_json_value_t *)mcp_json_object_get(ctx, params, "capabilities");
    if (caps != NULL) {
        if (client->roots_fn != NULL) {
            mcp_json_value_t *rc = mcp_json_object_new(ctx);
            if (rc != NULL) {
                mcp_json_object_set_take(ctx, rc, "listChanged", mcp_json_bool_new(ctx, true));
                mcp_json_object_set_take(ctx, caps, "roots", rc);
            }
        }
        if (client->sample_fn != NULL) {
            mcp_json_value_t *sc = mcp_json_object_new(ctx);
            if (sc != NULL) {
                mcp_json_object_set_take(ctx, caps, "sampling", sc);
            }
        }
        if (client->custom_capabilities != NULL) {
            size_t n_c = mcp_json_object_size(ctx, client->custom_capabilities);
            for (size_t i = 0; i < n_c; i++) {
                const char *k = mcp_json_object_key_at(ctx, client->custom_capabilities, i);
                const mcp_json_value_t *v = mcp_json_object_get(ctx, client->custom_capabilities, k);
                if (k != NULL && v != NULL) {
                    mcp_json_value_t *v_clone = mcp_json_clone(ctx, v);
                    if (v_clone != NULL) {
                        mcp_json_object_set_take(ctx, caps, k, v_clone);
                    }
                }
            }
        }
    }
    mcp_message_t *resp = NULL;
    mcp_status_t st = roundtrip(ctx, client, "initialize", params, &resp);
    if (st != MCP_OK) {
        return st;
    }
    int code = 0;
    if (mcp_message_error_code(ctx, resp, &code) == MCP_OK) {
        mcp_message_destroy(ctx, resp);
        return mcp_rpc_code_to_status(code);
    }
    const mcp_json_value_t *result = mcp_message_result(ctx, resp);
    const mcp_json_value_t *pv =
        result != NULL ? mcp_json_object_get(ctx, result, "protocolVersion") : NULL;
    const char *version = NULL;
    if (pv == NULL || mcp_json_string_value(ctx, pv, &version) != MCP_OK || version == NULL) {
        mcp_message_destroy(ctx, resp);
        return MCP_ERR_PROTOCOL;
    }
    const mcp_allocator_t *a = alloc_of(ctx);
    size_t n = strlen(version) + 1;
    char *copy = a->malloc_fn(n, a->userdata);
    if (copy == NULL) {
        mcp_message_destroy(ctx, resp);
        return MCP_ERR_NOMEM;
    }
    memcpy(copy, version, n);
    if (server_info_out != NULL) {
        mcp_json_value_t *info = mcp_json_clone(ctx, mcp_json_object_get(ctx, result, "serverInfo"));
        if (info == NULL) {
            a->free_fn(copy, a->userdata);
            mcp_message_destroy(ctx, resp);
            return MCP_ERR_NOMEM;
        }
        *server_info_out = info;
    }
    const mcp_json_value_t *inst_val = mcp_json_object_get(ctx, result, "instructions");
    const char *inst_str = NULL;
    if (inst_val != NULL && mcp_json_string_value(ctx, inst_val, &inst_str) == MCP_OK && inst_str != NULL) {
        if (client->server_instructions != NULL) {
            a->free_fn(client->server_instructions, a->userdata);
            client->server_instructions = NULL;
        }
        size_t inst_len = strlen(inst_str) + 1;
        client->server_instructions = a->malloc_fn(inst_len, a->userdata);
        if (client->server_instructions != NULL) {
            memcpy(client->server_instructions, inst_str, inst_len);
        }
    }
    if (client->version != NULL) {
        a->free_fn(client->version, a->userdata);
    }
    client->version = copy;
    mcp_message_destroy(ctx, resp);
    mcp_message_t *ntf = mcp_initialized_notification_new(ctx);
    if (ntf == NULL) {
        return MCP_ERR_NOMEM;
    }
    char *out = mcp_message_serialize(ctx, ntf);
    mcp_message_destroy(ctx, ntf);
    if (out == NULL) {
        return MCP_ERR_NOMEM;
    }
    st = mcp_transport_send(ctx, client->t, out, strlen(out));
    mcp_json_free_string(ctx, out);
    return st;
}

mcp_status_t mcp_client_initialize(mcp_context_t *ctx, mcp_client_t *client,
                                   const char *client_name, const char *client_version,
                                   mcp_json_value_t **server_info_out) {
    return initialize_impl(ctx, client, client_name, client_version, NULL, server_info_out);
}

static char *copy_c_string(mcp_context_t *ctx, const char *s) {
    if (s == NULL) return NULL;
    const mcp_allocator_t *a = alloc_of(ctx);
    size_t n = strlen(s) + 1;
    char *p = a->malloc_fn(n, a->userdata);
    if (p != NULL) memcpy(p, s, n);
    return p;
}

mcp_status_t mcp_client_connect_ex(mcp_context_t *ctx, mcp_client_t *client,
                                   mcp_client_lifecycle_t lifecycle,
                                   const char *client_name, const char *client_version,
                                   const char *preferred_version) {
    if (client == NULL || client_name == NULL || client_version == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    if (lifecycle != MCP_CLIENT_LIFECYCLE_INITIALIZE &&
        lifecycle != MCP_CLIENT_LIFECYCLE_DISCOVER &&
        lifecycle != MCP_CLIENT_LIFECYCLE_AUTO) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_status_t st = mcp_transport_start(ctx, client->t);
    if (st != MCP_OK) return st;

    const mcp_allocator_t *a = alloc_of(ctx);
    char *name_copy = copy_c_string(ctx, client_name);
    char *ver_copy = copy_c_string(ctx, client_version);
    if (name_copy == NULL || ver_copy == NULL) {
        if (name_copy != NULL) a->free_fn(name_copy, a->userdata);
        if (ver_copy != NULL) a->free_fn(ver_copy, a->userdata);
        return MCP_ERR_NOMEM;
    }
    if (client->client_name != NULL) a->free_fn(client->client_name, a->userdata);
    if (client->client_version != NULL) a->free_fn(client->client_version, a->userdata);
    client->client_name = name_copy;
    client->client_version = ver_copy;

    if (lifecycle == MCP_CLIENT_LIFECYCLE_INITIALIZE) {
        client->lifecycle = MCP_CLIENT_LIFECYCLE_INITIALIZE;
        return initialize_impl(ctx, client, name_copy, ver_copy, preferred_version, NULL);
    }

    /* Discover lifecycle: no initialize/initialized; every request carries
     * the per-request _meta built in roundtrip(). */
    const char *offer = preferred_version != NULL ? preferred_version
                                                  : MCP_PROTOCOL_VERSION_2026_07_28;
    char *offer_copy = copy_c_string(ctx, offer);
    if (offer_copy == NULL) return MCP_ERR_NOMEM;
    if (client->version != NULL) a->free_fn(client->version, a->userdata);
    client->version = offer_copy;
    client->lifecycle = MCP_CLIENT_LIFECYCLE_DISCOVER;

    mcp_json_value_t *result = NULL;
    st = mcp_client_request(ctx, client, "server/discover", NULL, &result);
    if (st == MCP_OK && result != NULL) {
        const mcp_json_value_t *pv = mcp_json_object_get(ctx, result, "protocolVersion");
        const char *negotiated = NULL;
        if (pv != NULL && mcp_json_string_value(ctx, pv, &negotiated) == MCP_OK &&
            negotiated != NULL) {
            char *negotiated_copy = copy_c_string(ctx, negotiated);
            if (negotiated_copy != NULL) {
                a->free_fn(client->version, a->userdata);
                client->version = negotiated_copy;
            }
        }
        mcp_json_destroy(ctx, result);
        return MCP_OK;
    }
    if (result != NULL) mcp_json_destroy(ctx, result);

    if (lifecycle == MCP_CLIENT_LIFECYCLE_AUTO) {
        /* Server does not implement server/discover: fall back to the
         * stateful lifecycle for compatibility with older revisions. */
        client->lifecycle = MCP_CLIENT_LIFECYCLE_INITIALIZE;
        return initialize_impl(ctx, client, name_copy, ver_copy,
                               preferred_version != NULL ? preferred_version
                                                         : MCP_PROTOCOL_VERSION_LATEST,
                               NULL);
    }
    return st;
}

mcp_status_t mcp_client_set_capabilities(mcp_context_t *ctx, mcp_client_t *client,
                                         const mcp_json_value_t *capabilities) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *clone = (capabilities != NULL) ? mcp_json_clone(ctx, capabilities) : NULL;
    if (capabilities != NULL && clone == NULL) {
        return MCP_ERR_NOMEM;
    }
    if (client->custom_capabilities != NULL) {
        mcp_json_destroy(ctx, client->custom_capabilities);
    }
    client->custom_capabilities = clone;
    return MCP_OK;
}

const char *mcp_client_get_server_instructions(const mcp_client_t *client) {
    return client != NULL ? client->server_instructions : NULL;
}

mcp_status_t mcp_client_ping(mcp_context_t *ctx, mcp_client_t *client) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    return mcp_client_request(ctx, client, "ping", NULL, NULL);
}

mcp_status_t mcp_client_discover(mcp_context_t *ctx, mcp_client_t *client,
                                 mcp_json_value_t **result_out) {
    if (client == NULL || result_out == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    return mcp_client_request(ctx, client, "server/discover", NULL, result_out);
}

mcp_status_t mcp_client_list_tools(mcp_context_t *ctx, mcp_client_t *client,
                                   mcp_json_value_t **tools_out) {
    if (client == NULL || tools_out == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    *tools_out = NULL;
    mcp_json_value_t *acc = mcp_json_array_new(ctx);
    if (acc == NULL) {
        return MCP_ERR_NOMEM;
    }
    mcp_json_value_t *params = NULL;
    size_t pages = 0;
    for (;;) {
        if (++pages > MCP_CLIENT_LIST_MAX_PAGES) {
            /* A server that keeps returning nextCursor is misbehaving;
             * do not follow it forever. */
            mcp_json_destroy(ctx, acc);
            return MCP_ERR_PROTOCOL;
        }
        mcp_json_value_t *page = NULL;
        mcp_status_t st = mcp_client_request(ctx, client, "tools/list", params, &page);
        params = NULL;
        if (st != MCP_OK) {
            mcp_json_destroy(ctx, acc);
            return st;
        }
        const mcp_json_value_t *arr = mcp_json_object_get(ctx, page, "tools");
        if (arr != NULL && mcp_json_type(ctx, arr) == MCP_JSON_ARRAY) {
            size_t n = mcp_json_array_size(ctx, arr);
            for (size_t i = 0; i < n; i++) {
                mcp_json_value_t *copy = mcp_json_clone(ctx, mcp_json_array_get(ctx, arr, i));
                if (copy == NULL || mcp_json_array_append(ctx, acc, copy) != MCP_OK) {
                    mcp_json_destroy(ctx, copy);
                    mcp_json_destroy(ctx, page);
                    mcp_json_destroy(ctx, acc);
                    return MCP_ERR_NOMEM;
                }
            }
        }
        const mcp_json_value_t *nc = mcp_json_object_get(ctx, page, "nextCursor");
        const char *cursor = NULL;
        if (nc == NULL || mcp_json_type(ctx, nc) != MCP_JSON_STRING ||
            mcp_json_string_value(ctx, nc, &cursor) != MCP_OK || cursor == NULL) {
            mcp_json_destroy(ctx, page);
            break;
        }
        mcp_json_value_t *next = mcp_json_object_new(ctx);
        mcp_json_value_t *cv = next != NULL ? mcp_json_string_new(ctx, cursor) : NULL;
        if (next == NULL || cv == NULL ||
            mcp_json_object_set_take(ctx, next, "cursor", cv) != MCP_OK) {
            mcp_json_destroy(ctx, next);
            mcp_json_destroy(ctx, page);
            mcp_json_destroy(ctx, acc);
            return MCP_ERR_NOMEM;
        }
        mcp_json_destroy(ctx, page);
        params = next;
    }
    mcp_json_value_t *result = mcp_json_object_new(ctx);
    if (result == NULL || mcp_json_object_set_take(ctx, result, "tools", acc) != MCP_OK) {
        /* set_take destroys acc on failure; only result may need freeing here. */
        if (result != NULL) {
            mcp_json_destroy(ctx, result);
        }
        return MCP_ERR_NOMEM;
    }
    *tools_out = result;
    return MCP_OK;
}

/* P4-a T4: forward declaration of the mirroring helper, defined at the
 * end of this file.  Called from mcp_client_call_tool before the request
 * is sent, so the transport can pick up the computed Mcp-Param-* headers. */
static mcp_status_t xmcp_mirror_headers(mcp_context_t *ctx, mcp_client_t *client,
                                        const char *tool_name,
                                        const mcp_json_value_t *args);

mcp_status_t mcp_client_call_tool(mcp_context_t *ctx, mcp_client_t *client,
                                  const char *name, mcp_json_value_t *args,
                                  mcp_json_value_t **result_out) {
    if (client == NULL || name == NULL) {
        if (args != NULL) {
            mcp_json_destroy(ctx, args);
        }
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    mcp_json_value_t *nv = params != NULL ? mcp_json_string_new(ctx, name) : NULL;
    if (params == NULL || nv == NULL) {
        if (params != NULL) {
            mcp_json_destroy(ctx, params);
        }
        if (args != NULL) {
            mcp_json_destroy(ctx, args);
        }
        return MCP_ERR_NOMEM;
    }
    if (mcp_json_object_set_take(ctx, params, "name", nv) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        if (args != NULL) {
            mcp_json_destroy(ctx, args);
        }
        return MCP_ERR_NOMEM;
    }
    if (args != NULL && mcp_json_object_set_take(ctx, params, "arguments", args) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        mcp_json_destroy(ctx, args);
        return MCP_ERR_NOMEM;
    }
    /* P4-a T4: compute Mcp-Param-* headers from cached schema before sending */
    mcp_status_t mirror_st = xmcp_mirror_headers(ctx, client, name, args);
    if (mirror_st != MCP_OK) {
        mcp_json_destroy(ctx, params);
        return mirror_st;
    }
    return mcp_client_request(ctx, client, "tools/call", params, result_out);
}

mcp_status_t mcp_client_call_tool_text(mcp_context_t *ctx,
                                       mcp_client_t *client,
                                       const char *tool_name,
                                       const char *json_args_str,
                                       char **out_text,
                                       bool *out_is_error) {
    if (out_text != NULL) {
        *out_text = NULL;
    }
    if (out_is_error != NULL) {
        *out_is_error = false;
    }
    if (client == NULL || tool_name == NULL || out_text == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }

    mcp_json_value_t *args = NULL;
    if (json_args_str != NULL && json_args_str[0] != '\0') {
        args = mcp_json_parse(ctx, json_args_str, strlen(json_args_str));
        if (args == NULL) {
            return MCP_ERR_PROTOCOL;
        }
        if (mcp_json_type(ctx, args) != MCP_JSON_OBJECT) {
            mcp_json_destroy(ctx, args);
            return MCP_ERR_PROTOCOL;
        }
    }

    mcp_json_value_t *result = NULL;
    mcp_status_t st = mcp_client_call_tool(ctx, client, tool_name, args, &result);
    if (st != MCP_OK) {
        return st;
    }

    if (result == NULL || mcp_json_type(ctx, result) != MCP_JSON_OBJECT) {
        if (result != NULL) {
            mcp_json_destroy(ctx, result);
        }
        return MCP_ERR_PROTOCOL;
    }

    bool is_error = false;
    const mcp_json_value_t *is_err_val = mcp_json_object_get(ctx, result, "isError");
    if (is_err_val != NULL) {
        (void)mcp_json_bool_value(ctx, is_err_val, &is_error);
    }
    if (out_is_error != NULL) {
        *out_is_error = is_error;
    }

    const mcp_json_value_t *content = mcp_json_object_get(ctx, result, "content");
    if (content == NULL || mcp_json_type(ctx, content) != MCP_JSON_ARRAY) {
        mcp_json_destroy(ctx, result);
        return MCP_ERR_PROTOCOL;
    }

    size_t count = mcp_json_array_size(ctx, content);
    const char *extracted_str = NULL;
    for (size_t i = 0; i < count; i++) {
        const mcp_json_value_t *item = mcp_json_array_get(ctx, content, i);
        if (item == NULL || mcp_json_type(ctx, item) != MCP_JSON_OBJECT) {
            continue;
        }
        const mcp_json_value_t *type_val = mcp_json_object_get(ctx, item, "type");
        const char *type_str = NULL;
        if (type_val != NULL && mcp_json_string_value(ctx, type_val, &type_str) == MCP_OK &&
            type_str != NULL && strcmp(type_str, "text") == 0) {
            const mcp_json_value_t *text_val = mcp_json_object_get(ctx, item, "text");
            if (text_val != NULL && mcp_json_string_value(ctx, text_val, &extracted_str) == MCP_OK) {
                break;
            }
        }
    }

    if (extracted_str == NULL) {
        mcp_json_destroy(ctx, result);
        return MCP_ERR_PROTOCOL;
    }

    size_t len = strlen(extracted_str);
    const mcp_allocator_t *a = mcp_context_allocator(ctx);
    char *copy = (char *)a->malloc_fn(len + 1, a->userdata);
    if (copy == NULL) {
        mcp_json_destroy(ctx, result);
        return MCP_ERR_NOMEM;
    }
    memcpy(copy, extracted_str, len + 1);
    *out_text = copy;

    mcp_json_destroy(ctx, result);
    return MCP_OK;
}

mcp_status_t mcp_client_call_tool_json(mcp_context_t *ctx,
                                       mcp_client_t *client,
                                       const char *tool_name,
                                       const mcp_json_value_t *args_obj,
                                       mcp_json_value_t **out_result) {
    if (out_result != NULL) {
        *out_result = NULL;
    }
    if (client == NULL || tool_name == NULL || out_result == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    if (args_obj != NULL && mcp_json_type(ctx, args_obj) != MCP_JSON_OBJECT) {
        return MCP_ERR_INVALID_ARGUMENT;
    }

    mcp_json_value_t *cloned_args = NULL;
    if (args_obj != NULL) {
        cloned_args = mcp_json_clone(ctx, args_obj);
        if (cloned_args == NULL) {
            return MCP_ERR_NOMEM;
        }
    }

    return mcp_client_call_tool(ctx, client, tool_name, cloned_args, out_result);
}

void mcp_client_set_mrtr_elicit_handler(mcp_context_t *ctx, mcp_client_t *client,
                                        mcp_client_mrtr_elicit_fn fn, void *user_data) {
    (void)ctx;
    if (client == NULL) return;
    client->mrtr_elicit_fn = fn;
    client->mrtr_elicit_ud = user_data;
}

mcp_status_t mcp_client_call_tool_mrtr(mcp_context_t *ctx, mcp_client_t *client,
                                        const char *name, mcp_json_value_t *args,
                                        mcp_json_value_t **result_out) {
    if (client == NULL || name == NULL) {
        mcp_json_destroy(ctx, args);
        return MCP_ERR_INVALID_ARGUMENT;
    }

    /* Pending inputResponses and requestState for the next hop (owned). */
    mcp_json_value_t *pending_responses = NULL; /* owned JSON array  */
    char *pending_state = NULL;                 /* owned string copy */

    mcp_json_value_t *result = NULL;
    mcp_status_t st = MCP_OK;

    for (int hop = 0; hop <= MCP_MRTR_MAX_HOPS; hop++) {
        /* Build params for this hop */
        mcp_json_value_t *params = mcp_json_object_new(ctx);
        mcp_json_value_t *nv = params != NULL ? mcp_json_string_new(ctx, name) : NULL;
        if (params == NULL || nv == NULL) {
            mcp_json_destroy(ctx, params);
            mcp_json_destroy(ctx, args);
            mcp_json_destroy(ctx, pending_responses);
            if (pending_state != NULL) {
                const mcp_allocator_t *a = ctx != NULL
                    ? mcp_context_allocator(ctx) : mcp_default_allocator();
                a->free_fn(pending_state, a->userdata);
            }
            return MCP_ERR_NOMEM;
        }
        if (mcp_json_object_set_take(ctx, params, "name", nv) != MCP_OK) {
            mcp_json_destroy(ctx, params);
            mcp_json_destroy(ctx, args);
            mcp_json_destroy(ctx, pending_responses);
            if (pending_state != NULL) {
                const mcp_allocator_t *a = ctx != NULL
                    ? mcp_context_allocator(ctx) : mcp_default_allocator();
                a->free_fn(pending_state, a->userdata);
            }
            return MCP_ERR_NOMEM;
        }
        /* On first hop, attach the original args (caller-owned, consumed). */
        if (hop == 0 && args != NULL) {
            if (mcp_json_object_set_take(ctx, params, "arguments", args) != MCP_OK) {
                mcp_json_destroy(ctx, params);
                mcp_json_destroy(ctx, args);
                mcp_json_destroy(ctx, pending_responses);
                if (pending_state != NULL) {
                    const mcp_allocator_t *a = ctx != NULL
                        ? mcp_context_allocator(ctx) : mcp_default_allocator();
                    a->free_fn(pending_state, a->userdata);
                }
                return MCP_ERR_NOMEM;
            }
            args = NULL; /* consumed */
        }
        /* On retry hops, attach inputResponses (owned by us, consumed). */
        if (pending_responses != NULL) {
            if (mcp_json_object_set_take(ctx, params, "inputResponses",
                                         pending_responses) != MCP_OK) {
                mcp_json_destroy(ctx, params);
                mcp_json_destroy(ctx, pending_responses);
                if (pending_state != NULL) {
                    const mcp_allocator_t *a = ctx != NULL
                        ? mcp_context_allocator(ctx) : mcp_default_allocator();
                    a->free_fn(pending_state, a->userdata);
                }
                return MCP_ERR_NOMEM;
            }
            pending_responses = NULL; /* consumed */
        }
        /* On retry hops, attach requestState string. */
        if (pending_state != NULL) {
            mcp_json_value_t *sv = mcp_json_string_new(ctx, pending_state);
            const mcp_allocator_t *a = ctx != NULL
                ? mcp_context_allocator(ctx) : mcp_default_allocator();
            a->free_fn(pending_state, a->userdata);
            pending_state = NULL;
            if (sv == NULL) {
                mcp_json_destroy(ctx, params);
                return MCP_ERR_NOMEM;
            }
            if (mcp_json_object_set_take(ctx, params, "requestState", sv) != MCP_OK) {
                mcp_json_destroy(ctx, params);
                return MCP_ERR_NOMEM;
            }
        }

        result = NULL;
        st = mcp_client_request(ctx, client, "tools/call", params, &result);
        if (st != MCP_OK) {
            /* params consumed by mcp_client_request */
            break;
        }

        /* Check for InputRequiredResult */
        if (!mcp_mrtr_is_input_required(ctx, result)) {
            /* Done — complete result */
            break;
        }

        /* No elicitation handler → return the InputRequiredResult as-is */
        if (client->mrtr_elicit_fn == NULL) {
            break;
        }

        if (hop == MCP_MRTR_MAX_HOPS) {
            /* Too many hops */
            mcp_json_destroy(ctx, result);
            result = NULL;
            st = MCP_ERR_PROTOCOL;
            break;
        }

        /* Extract state for next hop */
        const char *rs = mcp_mrtr_get_request_state(ctx, result);
        if (rs != NULL) {
            const mcp_allocator_t *a = ctx != NULL
                ? mcp_context_allocator(ctx) : mcp_default_allocator();
            pending_state = (char *)a->malloc_fn(strlen(rs) + 1, a->userdata);
            if (pending_state == NULL) {
                mcp_json_destroy(ctx, result);
                result = NULL;
                st = MCP_ERR_NOMEM;
                break;
            }
            memcpy(pending_state, rs, strlen(rs) + 1);
        }

        const mcp_json_value_t *reqs = mcp_mrtr_get_input_requests(ctx, result);
        pending_responses = client->mrtr_elicit_fn(ctx, reqs, pending_state,
                                                   client->mrtr_elicit_ud);
        mcp_json_destroy(ctx, result);
        result = NULL;

        if (pending_responses == NULL) {
            /* User cancelled */
            if (pending_state != NULL) {
                const mcp_allocator_t *a = ctx != NULL
                    ? mcp_context_allocator(ctx) : mcp_default_allocator();
                a->free_fn(pending_state, a->userdata);
                pending_state = NULL;
            }
            st = MCP_ERR_CANCELLED;
            break;
        }
    }

    if (result_out != NULL) {
        *result_out = result;
    } else {
        mcp_json_destroy(ctx, result);
    }
    return st;
}

mcp_status_t mcp_client_read_resource(mcp_context_t *ctx, mcp_client_t *client,
                                      const char *uri, mcp_json_value_t **result_out) {
    if (client == NULL || uri == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    mcp_json_value_t *uv = params != NULL ? mcp_json_string_new(ctx, uri) : NULL;
    if (params == NULL || uv == NULL) {
        if (params != NULL) {
            mcp_json_destroy(ctx, params);
        }
        return MCP_ERR_NOMEM;
    }
    if (mcp_json_object_set_take(ctx, params, "uri", uv) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    return mcp_client_request(ctx, client, "resources/read", params, result_out);
}

mcp_status_t mcp_client_get_prompt(mcp_context_t *ctx, mcp_client_t *client,
                                   const char *name, mcp_json_value_t *args,
                                   mcp_json_value_t **result_out) {
    if (client == NULL || name == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    mcp_json_value_t *nv = params != NULL ? mcp_json_string_new(ctx, name) : NULL;
    if (params == NULL || nv == NULL) {
        if (params != NULL) {
            mcp_json_destroy(ctx, params);
        }
        return MCP_ERR_NOMEM;
    }
    if (mcp_json_object_set_take(ctx, params, "name", nv) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    if (args != NULL && mcp_json_object_set_take(ctx, params, "arguments", args) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    return mcp_client_request(ctx, client, "prompts/get", params, result_out);
}

mcp_status_t mcp_client_complete(mcp_context_t *ctx, mcp_client_t *client,
                                 const char *ref, mcp_json_value_t *args,
                                 mcp_json_value_t **result_out) {
    if (client == NULL || ref == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    // ref is a JSON object {"type":"ref","value":ref}; args is a JSON object.
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    mcp_json_value_t *ref_obj = params != NULL ? mcp_json_object_new(ctx) : NULL;
    if (params == NULL || ref_obj == NULL) {
        mcp_json_destroy(ctx, params);
        mcp_json_destroy(ctx, ref_obj);
        return MCP_ERR_NOMEM;
    }
    mcp_json_value_t *type_v = mcp_json_string_new(ctx, "ref");
    mcp_json_value_t *val_v = mcp_json_string_new(ctx, ref);
    if (type_v == NULL || val_v == NULL) {
        mcp_json_destroy(ctx, type_v);
        mcp_json_destroy(ctx, val_v);
        mcp_json_destroy(ctx, params);
        mcp_json_destroy(ctx, ref_obj);
        return MCP_ERR_NOMEM;
    }
    if (mcp_json_object_set_take(ctx, ref_obj, "type", type_v) != MCP_OK) {
        mcp_json_destroy(ctx, val_v); /* unattached; type_v consumed */
        mcp_json_destroy(ctx, ref_obj);
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    if (mcp_json_object_set_take(ctx, ref_obj, "value", val_v) != MCP_OK) {
        mcp_json_destroy(ctx, ref_obj); /* frees attached type_v */
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    if (mcp_json_object_set_take(ctx, params, "ref", ref_obj) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    if (args != NULL && mcp_json_object_set_take(ctx, params, "argument", args) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    return mcp_client_request(ctx, client, "completion/complete", params, result_out);
}

mcp_status_t mcp_client_complete_prompt(mcp_context_t *ctx, mcp_client_t *client,
                                        const char *prompt_name, const char *arg_name,
                                        const char *arg_value, mcp_json_value_t **result_out) {
    if (client == NULL || prompt_name == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    mcp_json_value_t *ref_obj = params != NULL ? mcp_json_object_new(ctx) : NULL;
    if (params == NULL || ref_obj == NULL) {
        mcp_json_destroy(ctx, params);
        mcp_json_destroy(ctx, ref_obj);
        return MCP_ERR_NOMEM;
    }
    mcp_json_object_set_take(ctx, ref_obj, "type", mcp_json_string_new(ctx, "ref/prompt"));
    mcp_json_object_set_take(ctx, ref_obj, "name", mcp_json_string_new(ctx, prompt_name));
    mcp_json_object_set_take(ctx, params, "ref", ref_obj);

    if (arg_name != NULL) {
        mcp_json_value_t *arg_obj = mcp_json_object_new(ctx);
        if (arg_obj != NULL) {
            mcp_json_object_set_take(ctx, arg_obj, "name", mcp_json_string_new(ctx, arg_name));
            if (arg_value != NULL) {
                mcp_json_object_set_take(ctx, arg_obj, "value", mcp_json_string_new(ctx, arg_value));
            }
            mcp_json_object_set_take(ctx, params, "argument", arg_obj);
        }
    }
    return mcp_client_request(ctx, client, "completion/complete", params, result_out);
}

mcp_status_t mcp_client_complete_resource(mcp_context_t *ctx, mcp_client_t *client,
                                          const char *resource_uri, const char *arg_name,
                                          const char *arg_value, mcp_json_value_t **result_out) {
    if (client == NULL || resource_uri == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    mcp_json_value_t *ref_obj = params != NULL ? mcp_json_object_new(ctx) : NULL;
    if (params == NULL || ref_obj == NULL) {
        mcp_json_destroy(ctx, params);
        mcp_json_destroy(ctx, ref_obj);
        return MCP_ERR_NOMEM;
    }
    mcp_json_object_set_take(ctx, ref_obj, "type", mcp_json_string_new(ctx, "ref/resource"));
    mcp_json_object_set_take(ctx, ref_obj, "uri", mcp_json_string_new(ctx, resource_uri));
    mcp_json_object_set_take(ctx, params, "ref", ref_obj);

    if (arg_name != NULL) {
        mcp_json_value_t *arg_obj = mcp_json_object_new(ctx);
        if (arg_obj != NULL) {
            mcp_json_object_set_take(ctx, arg_obj, "name", mcp_json_string_new(ctx, arg_name));
            if (arg_value != NULL) {
                mcp_json_object_set_take(ctx, arg_obj, "value", mcp_json_string_new(ctx, arg_value));
            }
            mcp_json_object_set_take(ctx, params, "argument", arg_obj);
        }
    }
    return mcp_client_request(ctx, client, "completion/complete", params, result_out);
}


mcp_status_t mcp_client_tasks_get(mcp_context_t *ctx, mcp_client_t *client,
                                  const char *task_id, mcp_json_value_t **result_out) {
    if (client == NULL || task_id == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    mcp_json_value_t *tv = params != NULL ? mcp_json_string_new(ctx, task_id) : NULL;
    if (params == NULL || tv == NULL) {
        if (params != NULL) {
            mcp_json_destroy(ctx, params);
        }
        return MCP_ERR_NOMEM;
    }
    if (mcp_json_object_set_take(ctx, params, "taskId", tv) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    return mcp_client_request(ctx, client, "tasks/get", params, result_out);
}

mcp_status_t mcp_client_tasks_update(mcp_context_t *ctx, mcp_client_t *client,
                                     const char *task_id, mcp_json_value_t *input_responses,
                                     mcp_json_value_t **result_out) {
    if (client == NULL || task_id == NULL) {
        if (input_responses != NULL) {
            mcp_json_destroy(ctx, input_responses);
        }
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    mcp_json_value_t *tv = params != NULL ? mcp_json_string_new(ctx, task_id) : NULL;
    if (params == NULL || tv == NULL) {
        if (params != NULL) {
            mcp_json_destroy(ctx, params);
        }
        if (input_responses != NULL) {
            mcp_json_destroy(ctx, input_responses);
        }
        return MCP_ERR_NOMEM;
    }
    if (mcp_json_object_set_take(ctx, params, "taskId", tv) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        if (input_responses != NULL) {
            mcp_json_destroy(ctx, input_responses);
        }
        return MCP_ERR_NOMEM;
    }
    if (input_responses != NULL &&
        mcp_json_object_set_take(ctx, params, "inputResponses", input_responses) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    return mcp_client_request(ctx, client, "tasks/update", params, result_out);
}

mcp_status_t mcp_client_tasks_cancel(mcp_context_t *ctx, mcp_client_t *client,
                                     const char *task_id, mcp_json_value_t **result_out) {
    if (client == NULL || task_id == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    mcp_json_value_t *tv = params != NULL ? mcp_json_string_new(ctx, task_id) : NULL;
    if (params == NULL || tv == NULL) {
        if (params != NULL) {
            mcp_json_destroy(ctx, params);
        }
        return MCP_ERR_NOMEM;
    }
    if (mcp_json_object_set_take(ctx, params, "taskId", tv) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    return mcp_client_request(ctx, client, "tasks/cancel", params, result_out);
}

mcp_status_t mcp_client_skills_list(mcp_context_t *ctx, mcp_client_t *client,
                                    const char *cursor, mcp_json_value_t **result_out) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = NULL;
    if (cursor != NULL) {
        params = mcp_json_object_new(ctx);
        mcp_json_value_t *cv = params != NULL ? mcp_json_string_new(ctx, cursor) : NULL;
        if (params == NULL || cv == NULL) {
            if (params != NULL) {
                mcp_json_destroy(ctx, params);
            }
            return MCP_ERR_NOMEM;
        }
        if (mcp_json_object_set_take(ctx, params, "cursor", cv) != MCP_OK) {
            mcp_json_destroy(ctx, params);
            return MCP_ERR_NOMEM;
        }
    }
    return mcp_client_request(ctx, client, "skills/list", params, result_out);
}

mcp_status_t mcp_client_skills_get(mcp_context_t *ctx, mcp_client_t *client,
                                   const char *name_or_uri, mcp_json_value_t **result_out) {
    if (client == NULL || name_or_uri == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    mcp_json_value_t *val = params != NULL ? mcp_json_string_new(ctx, name_or_uri) : NULL;
    if (params == NULL || val == NULL) {
        if (params != NULL) {
            mcp_json_destroy(ctx, params);
        }
        return MCP_ERR_NOMEM;
    }
    const char *key = (strstr(name_or_uri, "://") != NULL) ? "uri" : "name";
    if (mcp_json_object_set_take(ctx, params, key, val) != MCP_OK) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    return mcp_client_request(ctx, client, "skills/get", params, result_out);
}

mcp_status_t mcp_client_subscriptions_listen(mcp_context_t *ctx, mcp_client_t *client,
                                             mcp_json_value_t *notifications_filter,
                                             mcp_message_t **ack_out) {
    if (client == NULL) {
        if (notifications_filter != NULL) {
            mcp_json_destroy(ctx, notifications_filter);
        }
        return MCP_ERR_INVALID_ARGUMENT;
    }
    if (ack_out != NULL) {
        *ack_out = NULL;
    }

    mcp_json_value_t *params = mcp_json_object_new(ctx);
    if (params == NULL) {
        if (notifications_filter != NULL) {
            mcp_json_destroy(ctx, notifications_filter);
        }
        return MCP_ERR_NOMEM;
    }
    if (notifications_filter != NULL) {
        if (mcp_json_object_set_take(ctx, params, "notifications", notifications_filter) != MCP_OK) {
            mcp_json_destroy(ctx, notifications_filter);
            mcp_json_destroy(ctx, params);
            return MCP_ERR_NOMEM;
        }
    }

    double id = client->next_id;
    client->next_id += 1.0;

    mcp_message_t *req = mcp_request_new_number_id(ctx, id, "subscriptions/listen", params);
    if (req == NULL) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    char *out = mcp_message_serialize(ctx, req);
    mcp_message_destroy(ctx, req);
    if (out == NULL) {
        return MCP_ERR_NOMEM;
    }
    mcp_status_t st = mcp_transport_send(ctx, client->t, out, strlen(out));
    mcp_json_free_string(ctx, out);
    if (st != MCP_OK) {
        return st;
    }

    char *line = NULL;
    st = mcp_transport_recv(ctx, client->t, &line);
    if (st != MCP_OK) {
        return st;
    }
    mcp_message_t *msg = mcp_message_parse(ctx, line, strlen(line));
    mcp_json_free_string(ctx, line);
    if (msg == NULL) {
        return MCP_ERR_PROTOCOL;
    }

    if (mcp_message_kind(ctx, msg) == MCP_MSG_RESPONSE) {
        int code = 0;
        if (mcp_message_error_code(ctx, msg, &code) == MCP_OK) {
            mcp_message_destroy(ctx, msg);
            return mcp_rpc_code_to_status(code);
        }
        mcp_message_destroy(ctx, msg);
        return MCP_ERR_PROTOCOL;
    }

    if (mcp_message_kind(ctx, msg) == MCP_MSG_NOTIFICATION) {
        const char *method = mcp_message_method(ctx, msg);
        if (method == NULL || strcmp(method, "notifications/subscriptions/acknowledged") != 0) {
            mcp_message_destroy(ctx, msg);
            return MCP_ERR_PROTOCOL;
        }
        const mcp_json_value_t *ack_p = mcp_message_params(ctx, msg);
        if (ack_p == NULL) {
            mcp_message_destroy(ctx, msg);
            return MCP_ERR_PROTOCOL;
        }
        const mcp_json_value_t *meta = mcp_json_object_get(ctx, ack_p, "_meta");
        if (meta == NULL || mcp_json_object_get(ctx, meta, "io.modelcontextprotocol/subscriptionId") == NULL) {
            mcp_message_destroy(ctx, msg);
            return MCP_ERR_PROTOCOL;
        }
        if (ack_out != NULL) {
            *ack_out = msg;
        } else {
            mcp_message_destroy(ctx, msg);
        }
        return MCP_OK;
    }

    mcp_message_destroy(ctx, msg);
    return MCP_ERR_PROTOCOL;
}

mcp_status_t mcp_client_cancel_subscription(mcp_context_t *ctx, mcp_client_t *client,
                                            const char *subscription_id) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = NULL;
    if (subscription_id != NULL) {
        params = mcp_json_object_new(ctx);
        mcp_json_value_t *meta = mcp_json_object_new(ctx);
        mcp_json_value_t *sub_v = mcp_json_string_new(ctx, subscription_id);
        if (params == NULL || meta == NULL || sub_v == NULL) {
            mcp_json_destroy(ctx, params);
            mcp_json_destroy(ctx, meta);
            mcp_json_destroy(ctx, sub_v);
            return MCP_ERR_NOMEM;
        }
        if (mcp_json_object_set_take(ctx, meta, "io.modelcontextprotocol/subscriptionId", sub_v) != MCP_OK ||
            mcp_json_object_set_take(ctx, params, "_meta", meta) != MCP_OK) {
            mcp_json_destroy(ctx, sub_v);
            mcp_json_destroy(ctx, meta);
            mcp_json_destroy(ctx, params);
            return MCP_ERR_NOMEM;
        }
    }
    mcp_message_t *ntf = mcp_notification_new(ctx, "notifications/cancelled", params);
    if (ntf == NULL) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    char *out = mcp_message_serialize(ctx, ntf);
    mcp_message_destroy(ctx, ntf);
    if (out == NULL) {
        return MCP_ERR_NOMEM;
    }
    mcp_status_t st = mcp_transport_send(ctx, client->t, out, strlen(out));
    mcp_json_free_string(ctx, out);
    return st;
}

mcp_status_t mcp_client_cancel_request(mcp_context_t *ctx, mcp_client_t *client,
                                       const char *req_id_str, double req_id_num,
                                       const char *reason) {
    if (client == NULL || (req_id_str == NULL && req_id_num == 0)) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    if (params == NULL) {
        return MCP_ERR_NOMEM;
    }
    mcp_json_value_t *id_val = req_id_str != NULL ? mcp_json_string_new(ctx, req_id_str)
                                                  : mcp_json_number_new(ctx, req_id_num);
    if (id_val == NULL) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    mcp_json_object_set_take(ctx, params, "requestId", id_val);

    if (reason != NULL) {
        mcp_json_value_t *r_val = mcp_json_string_new(ctx, reason);
        if (r_val != NULL) {
            mcp_json_object_set_take(ctx, params, "reason", r_val);
        }
    }

    mcp_message_t *ntf = mcp_notification_new(ctx, "notifications/cancelled", params);
    if (ntf == NULL) {
        mcp_json_destroy(ctx, params);
        return MCP_ERR_NOMEM;
    }
    char *out = mcp_message_serialize(ctx, ntf);
    mcp_message_destroy(ctx, ntf);
    if (out == NULL) {
        return MCP_ERR_NOMEM;
    }
    mcp_status_t st = mcp_transport_send(ctx, client->t, out, strlen(out));
    mcp_json_free_string(ctx, out);
    return st;
}


mcp_status_t mcp_client_recv_message(mcp_context_t *ctx, mcp_client_t *client,
                                     mcp_message_t **msg_out) {
    if (client == NULL || msg_out == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    *msg_out = NULL;
    char *line = NULL;
    mcp_status_t st = mcp_transport_recv(ctx, client->t, &line);
    if (st != MCP_OK) {
        return st;
    }
    mcp_message_t *msg = mcp_message_parse(ctx, line, strlen(line));
    mcp_json_free_string(ctx, line);
    if (msg == NULL) {
        return MCP_ERR_PROTOCOL;
    }
    if (mcp_message_kind(ctx, msg) == MCP_MSG_NOTIFICATION && client->notification_handler != NULL) {
        client->notification_handler(client, mcp_message_method(ctx, msg),
                                     mcp_message_params(ctx, msg), client->notification_ud);
    }
    *msg_out = msg;
    return MCP_OK;

}

mcp_status_t mcp_client_listen_stream(mcp_context_t *ctx,
                                      mcp_client_t *client,
                                      const char *filter_mask,
                                      int inactivity_timeout_ms,
                                      size_t max_events,
                                      mcp_client_notification_fn callback,
                                      void *user_data) {
    if (client == NULL || callback == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }

    mcp_json_value_t *filter = NULL;
    if (filter_mask != NULL && filter_mask[0] != '\0') {
        if (filter_mask[0] == '{') {
            filter = mcp_json_parse(ctx, filter_mask, strlen(filter_mask));
            if (filter == NULL || mcp_json_type(ctx, filter) != MCP_JSON_OBJECT) {
                if (filter != NULL) {
                    mcp_json_destroy(ctx, filter);
                }
                return MCP_ERR_INVALID_ARGUMENT;
            }
        } else if (strcmp(filter_mask, "all") != 0) {
            filter = mcp_json_object_new(ctx);
            if (filter == NULL) {
                return MCP_ERR_NOMEM;
            }
            if (strstr(filter_mask, "tools") != NULL) {
                mcp_json_value_t *bv = mcp_json_bool_new(ctx, true);
                if (bv == NULL || mcp_json_object_set_take(ctx, filter, "toolsListChanged", bv) != MCP_OK) {
                    mcp_json_destroy(ctx, bv);
                    mcp_json_destroy(ctx, filter);
                    return MCP_ERR_NOMEM;
                }
            }
            if (strstr(filter_mask, "prompts") != NULL) {
                mcp_json_value_t *bv = mcp_json_bool_new(ctx, true);
                if (bv == NULL || mcp_json_object_set_take(ctx, filter, "promptsListChanged", bv) != MCP_OK) {
                    mcp_json_destroy(ctx, bv);
                    mcp_json_destroy(ctx, filter);
                    return MCP_ERR_NOMEM;
                }
            }
            if (strstr(filter_mask, "resources") != NULL) {
                mcp_json_value_t *bv = mcp_json_bool_new(ctx, true);
                if (bv == NULL || mcp_json_object_set_take(ctx, filter, "resourcesListChanged", bv) != MCP_OK) {
                    mcp_json_destroy(ctx, bv);
                    mcp_json_destroy(ctx, filter);
                    return MCP_ERR_NOMEM;
                }
            }
        }
    }

    /* Start subscription */
    mcp_message_t *ack = NULL;
    mcp_status_t st = mcp_client_subscriptions_listen(ctx, client, filter, &ack);
    if (st != MCP_OK) {
        return st;
    }

    char *sub_id_str = NULL;
    if (ack != NULL) {
        const mcp_json_value_t *ack_p = mcp_message_params(ctx, ack);
        if (ack_p != NULL) {
            const mcp_json_value_t *meta = mcp_json_object_get(ctx, ack_p, "_meta");
            if (meta != NULL) {
                const mcp_json_value_t *sub_v = mcp_json_object_get(ctx, meta, "io.modelcontextprotocol/subscriptionId");
                const char *raw_id = NULL;
                if (sub_v != NULL && mcp_json_string_value(ctx, sub_v, &raw_id) == MCP_OK && raw_id != NULL) {
                    size_t id_len = strlen(raw_id);
                    const mcp_allocator_t *a = mcp_context_allocator(ctx);
                    sub_id_str = (char *)a->malloc_fn(id_len + 1, a->userdata);
                    if (sub_id_str != NULL) {
                        memcpy(sub_id_str, raw_id, id_len + 1);
                    }
                }
            }
        }
        mcp_message_destroy(ctx, ack);
    }

    /* Save and configure transport timeout */
    uint64_t saved_read_ms = 0;
    uint64_t saved_write_ms = 0;
    bool timeout_saved = (mcp_transport_get_timeout(ctx, client->t, &saved_read_ms, &saved_write_ms) == MCP_OK);
    if (inactivity_timeout_ms >= 0) {
        (void)mcp_transport_set_timeout(ctx, client->t, (uint64_t)inactivity_timeout_ms, saved_write_ms);
    }

    size_t events_processed = 0;
    mcp_status_t loop_st = MCP_OK;

    while (max_events == 0 || events_processed < max_events) {
        mcp_message_t *msg = NULL;
        mcp_status_t recv_st = mcp_client_recv_message(ctx, client, &msg);
        if (recv_st != MCP_OK) {
            loop_st = recv_st;
            break;
        }
        if (mcp_message_kind(ctx, msg) == MCP_MSG_NOTIFICATION) {
            const char *method = mcp_message_method(ctx, msg);
            const mcp_json_value_t *params = mcp_message_params(ctx, msg);
            bool cont = callback(client, method, params, user_data);
            events_processed++;
            mcp_message_destroy(ctx, msg);
            if (!cont) {
                loop_st = MCP_OK;
                break;
            }
        } else {
            mcp_message_destroy(ctx, msg);
        }
    }

    /* Cancel subscription upon loop exit */
    (void)mcp_client_cancel_subscription(ctx, client, sub_id_str);

    if (sub_id_str != NULL) {
        mcp_free(ctx, sub_id_str);
    }

    if (timeout_saved) {
        (void)mcp_transport_set_timeout(ctx, client->t, saved_read_ms, saved_write_ms);
    }

    return loop_st;
}

void mcp_client_set_roots_provider(mcp_context_t *ctx, mcp_client_t *c,
                                   mcp_client_roots_fn fn, void *user_data) {
    (void)ctx;
    if (c == NULL) {
        return;
    }
    c->roots_fn = fn;
    c->roots_ud = user_data;
}

mcp_status_t mcp_client_notify_roots_list_changed(mcp_context_t *ctx, mcp_client_t *client) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_message_t *ntf = mcp_notification_new(ctx, "notifications/roots/list_changed", NULL);
    if (ntf == NULL) {
        return MCP_ERR_NOMEM;
    }
    char *out = mcp_message_serialize(ctx, ntf);
    mcp_message_destroy(ctx, ntf);
    if (out == NULL) {
        return MCP_ERR_NOMEM;
    }
    mcp_status_t st = mcp_transport_send(ctx, client->t, out, strlen(out));
    mcp_json_free_string(ctx, out);
    return st;
}

void mcp_client_set_sample_provider(mcp_context_t *ctx, mcp_client_t *c,
                                    mcp_client_sample_fn fn, void *user_data) {
    (void)ctx;
    if (c == NULL) {
        return;
    }
    c->sample_fn = fn;
    c->sample_ud = user_data;
}

void mcp_client_set_elicitation_provider(mcp_context_t *ctx, mcp_client_t *c,
                                        mcp_client_elicitation_fn fn, void *user_data) {
    (void)ctx;
    if (c == NULL) {
        return;
    }
    c->elicitation_fn = fn;
    c->elicitation_ud = user_data;
}

mcp_status_t mcp_client_handle_server_request(mcp_context_t *ctx, mcp_client_t *c,
                                              const mcp_message_t *req,
                                              mcp_message_t **resp_out) {
    if (c == NULL || req == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    *resp_out = NULL;

    const char *method = mcp_message_method(ctx, req);
    if (method == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }

    const mcp_json_value_t *params = mcp_message_params(ctx, req);

    if (strcmp(method, "ping") == 0) {
        mcp_json_value_t *result = mcp_json_object_new(ctx);
        if (result == NULL) {
            return MCP_ERR_NOMEM;
        }
        *resp_out = mcp_response_ok_new(ctx, req, result);
        if (*resp_out == NULL) {
            mcp_json_destroy(ctx, result);
            return MCP_ERR_NOMEM;
        }
        return MCP_OK;
    }

    if (strcmp(method, "roots/list") == 0) {
        if (c->roots_fn == NULL) {
            *resp_out = mcp_response_err_new(ctx, req, MCP_RPC_METHOD_NOT_FOUND,
                                             "roots not supported", NULL);
            return *resp_out != NULL ? MCP_OK : MCP_ERR_NOMEM;
        }
        mcp_json_value_t *result = c->roots_fn(ctx, c->roots_ud);
        if (result == NULL) {
            *resp_out = mcp_response_err_new(ctx, req, MCP_RPC_METHOD_NOT_FOUND,
                                             "roots not supported", NULL);
            return *resp_out != NULL ? MCP_OK : MCP_ERR_NOMEM;
        }
        *resp_out = mcp_response_ok_new(ctx, req, result);
        if (*resp_out == NULL) {
            mcp_json_destroy(ctx, result);
            return MCP_ERR_NOMEM;
        }
        return MCP_OK;
    }

    if (strcmp(method, "sampling/createMessage") == 0) {
        if (c->sample_fn == NULL) {
            *resp_out = mcp_response_err_new(ctx, req, MCP_RPC_METHOD_NOT_FOUND,
                                             "sampling not supported", NULL);
            return *resp_out != NULL ? MCP_OK : MCP_ERR_NOMEM;
        }
        mcp_json_value_t *result = c->sample_fn(ctx, params, c->sample_ud);
        if (result == NULL) {
            *resp_out = mcp_response_err_new(ctx, req, MCP_RPC_METHOD_NOT_FOUND,
                                             "sampling not supported", NULL);
            return *resp_out != NULL ? MCP_OK : MCP_ERR_NOMEM;
        }
        *resp_out = mcp_response_ok_new(ctx, req, result);
        if (*resp_out == NULL) {
            mcp_json_destroy(ctx, result);
            return MCP_ERR_NOMEM;
        }
        return MCP_OK;
    }

    if (strcmp(method, "elicitation/create") == 0) {
        if (c->elicitation_fn == NULL) {
            *resp_out = mcp_response_err_new(ctx, req, MCP_RPC_METHOD_NOT_FOUND,
                                             "elicitation not supported", NULL);
            return *resp_out != NULL ? MCP_OK : MCP_ERR_NOMEM;
        }
        mcp_json_value_t *result = c->elicitation_fn(ctx, params, c->elicitation_ud);
        if (result == NULL) {
            *resp_out = mcp_response_err_new(ctx, req, MCP_RPC_METHOD_NOT_FOUND,
                                             "elicitation not supported", NULL);
            return *resp_out != NULL ? MCP_OK : MCP_ERR_NOMEM;
        }
        *resp_out = mcp_response_ok_new(ctx, req, result);
        if (*resp_out == NULL) {
            mcp_json_destroy(ctx, result);
            return MCP_ERR_NOMEM;
        }
        return MCP_OK;
    }

    *resp_out = mcp_response_err_new(ctx, req, MCP_RPC_METHOD_NOT_FOUND,
                                     "unknown method", NULL);
    return *resp_out != NULL ? MCP_OK : MCP_ERR_NOMEM;
}

mcp_status_t mcp_client_set_bearer_token(mcp_context_t *ctx, mcp_client_t *client,
                                         const char *bearer_token) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    const mcp_allocator_t *a = alloc_of(ctx != NULL ? ctx : client->ctx);
    if (client->bearer_token != NULL) {
        a->free_fn(client->bearer_token, a->userdata);
        client->bearer_token = NULL;
    }
    if (bearer_token != NULL) {
        size_t len = strlen(bearer_token);
        client->bearer_token = a->malloc_fn(len + 1, a->userdata);
        if (client->bearer_token == NULL) {
            return MCP_ERR_NOMEM;
        }
        memcpy(client->bearer_token, bearer_token, len + 1);
    }
    return MCP_OK;
}

const char *mcp_client_get_bearer_token(mcp_context_t *ctx, const mcp_client_t *client) {
    (void)ctx;
    if (client == NULL) {
        return NULL;
    }
    return client->bearer_token;
}

/* ------------------------------------------------------------------------
 * P4-a T4: SEP-2243 client-side Mcp-Param-* mirroring
 *
 * When a 2026-07-28 client has a cached tool schema with x-mcp-header
 * annotations, mcp_client_call_tool walks the schema before sending,
 * extracts the argument values, applies the 5-step encoding, and stores
 * the result on the client handle.  The host HTTP transport reads them
 * via mcp_client_get_xmcp_params() and calls
 * mcp_http_request_set_xmcp_param() per entry.
 *
 * 5-step encoding:
 *   1. Type conversion (string as-is, number via %.17g, bool "true"/"false")
 *   2. Leading/trailing whitespace -> base64 sentinel
 *   3. Non-ASCII byte -> base64 sentinel
 *   4. Control char (< 0x20 or 0x7f) -> base64 sentinel
 *   5. Otherwise: plain header value
 *
 * Gate: client->version must be "2026-07-28".  2025-11-25 and earlier
 * skip mirroring entirely even if a schema is set.
 */

/* Check whether the client negotiated the 2026-07-28 protocol version. */
static bool client_version_is_2026(const mcp_client_t *c) {
    return c->version != NULL &&
           strcmp(c->version, MCP_PROTOCOL_VERSION_2026_07_28) == 0;
}

/* --- schema walk: collect x-mcp-header annotations --------------------- */

typedef struct {
    const char *param_name;  /* property key, e.g. "region" (borrowed) */
    const char *header_name; /* x-mcp-header value, e.g. "Region" (borrowed) */
} xmcp_anno_t;

/* Collect annotations from `properties` in `schema`.
 * Writes up to cap entries to out; returns the count written.
 * Each out entry has param_name and header_name as borrowed pointers. */
static size_t xmcp_collect_anno(mcp_context_t *ctx, const mcp_json_value_t *schema,
                                xmcp_anno_t *out, size_t cap) {
    if (schema == NULL || cap == 0) {
        return 0;
    }
    const mcp_json_value_t *props = mcp_json_object_get(ctx, schema, "properties");
    if (props == NULL || mcp_json_type(ctx, props) != MCP_JSON_OBJECT) {
        return 0;
    }
    size_t n = mcp_json_object_size(ctx, props);
    size_t written = 0;
    for (size_t i = 0; i < n && written < cap; i++) {
        const char *key = mcp_json_object_key_at(ctx, props, i);
        if (key == NULL) {
            continue;
        }
        const mcp_json_value_t *child = mcp_json_object_get(ctx, props, key);
        if (child == NULL || mcp_json_type(ctx, child) != MCP_JSON_OBJECT) {
            continue;
        }
        if (mcp_json_object_has(ctx, child, "x-mcp-header")) {
            const mcp_json_value_t *hdr_v = mcp_json_object_get(ctx, child, "x-mcp-header");
            const char *hdr_str = NULL;
            if (hdr_v != NULL &&
                mcp_json_string_value(ctx, hdr_v, &hdr_str) == MCP_OK &&
                hdr_str != NULL) {
                out[written].param_name  = key;
                out[written].header_name = hdr_str;
                written++;
            }
        }
    }
    return written;
}

/* --- 5-step encoding ---------------------------------------------------- */

/* Encode a JSON argument value into the header value string.
 * Returns a caller-owned string (free with a->free_fn), or NULL if the
 * value is null / missing / non-encodable. */
static char *xmcp_encode_value(mcp_context_t *ctx, const mcp_json_value_t *v) {
    if (v == NULL || mcp_json_type(ctx, v) == MCP_JSON_NULL) {
        return NULL;
    }
    const mcp_allocator_t *a = alloc_of(ctx);
    char tmp[64];
    const char *plain = NULL;
    size_t plain_len = 0;
    bool need_sentinel = false;

    switch (mcp_json_type(ctx, v)) {
    case MCP_JSON_STRING: {
        const char *s;
        if (mcp_json_string_value(ctx, v, &s) != MCP_OK || s == NULL) {
            return NULL;
        }
        plain = s;
        plain_len = strlen(s);
        /* Step 2: leading/trailing whitespace */
        if (plain_len > 0 &&
            (plain[0] == ' ' || plain[0] == '\t' ||
             plain[plain_len - 1] == ' ' || plain[plain_len - 1] == '\t')) {
            need_sentinel = true;
        }
        /* Step 3: non-ASCII byte */
        if (!need_sentinel) {
            for (size_t i = 0; i < plain_len; i++) {
                if ((unsigned char)plain[i] >= 0x80u) {
                    need_sentinel = true;
                    break;
                }
            }
        }
        /* Step 4: control characters (< 0x20 or 0x7f) */
        if (!need_sentinel) {
            for (size_t i = 0; i < plain_len; i++) {
                unsigned char c = (unsigned char)plain[i];
                if (c < 0x20u || c == 0x7fu) {
                    need_sentinel = true;
                    break;
                }
            }
        }
        break;
    }
    case MCP_JSON_NUMBER: {
        double d;
        if (mcp_json_number_value(ctx, v, &d) != MCP_OK) {
            return NULL;
        }
        snprintf(tmp, sizeof(tmp), "%.17g", d);
        plain = tmp;
        plain_len = strlen(tmp);
        /* Number representations rarely need a sentinel; check anyway. */
        for (size_t i = 0; i < plain_len; i++) {
            unsigned char c = (unsigned char)plain[i];
            if (c < 0x20u || c == 0x7fu) {
                need_sentinel = true;
                break;
            }
        }
        break;
    }
    case MCP_JSON_BOOL: {
        bool b;
        if (mcp_json_bool_value(ctx, v, &b) != MCP_OK) {
            return NULL;
        }
        plain = b ? "true" : "false";
        plain_len = strlen(plain);
        /* "true"/"false" never need a sentinel. */
        break;
    }
    default:
        return NULL; /* arrays / objects: no scalar header value */
    }

    if (need_sentinel) {
        /* Build =?base64?<b64>?= */
        char *b64 = mcp_base64_encode(ctx, (const uint8_t *)plain, plain_len);
        if (b64 == NULL) {
            return NULL;
        }
        size_t b64_len = strlen(b64);
        /* "=?base64?" (9) + b64 + "?=" (2) + NUL */
        size_t out_cap = 9 + b64_len + 2 + 1;
        char *out = a->malloc_fn(out_cap, a->userdata);
        if (out == NULL) {
            mcp_oauth_free_string(ctx, b64);
            return NULL;
        }
        int n = snprintf(out, out_cap, "=?base64?%s?=", b64);
        mcp_oauth_free_string(ctx, b64);
        if (n < 0 || (size_t)n >= out_cap) {
            a->free_fn(out, a->userdata);
            return NULL;
        }
        return out;
    }

    char *out = a->malloc_fn(plain_len + 1, a->userdata);
    if (out == NULL) {
        return NULL;
    }
    memcpy(out, plain, plain_len + 1);
    return out;
}

/* --- client storage helpers --------------------------------------------- */

/* Free all stored xmcp_params entries (used by mirror and destroy). */
static void xmcp_clear_params(mcp_context_t *ctx, mcp_client_t *client) {
    if (client->xmcp_params == NULL) {
        return;
    }
    const mcp_allocator_t *a = alloc_of(ctx);
    for (size_t i = 0; i < client->n_xmcp_params; i++) {
        if (client->xmcp_params[i].name != NULL) {
            a->free_fn(client->xmcp_params[i].name, a->userdata);
        }
        if (client->xmcp_params[i].value != NULL) {
            a->free_fn(client->xmcp_params[i].value, a->userdata);
        }
    }
    a->free_fn(client->xmcp_params, a->userdata);
    client->xmcp_params = NULL;
    client->n_xmcp_params = 0;
    client->cap_xmcp_params = 0;
}

/* Deep-copy a string using the ctx allocator. */
static char *xmcp_strdup(mcp_context_t *ctx, const char *s) {
    if (s == NULL) {
        return NULL;
    }
    const mcp_allocator_t *a = alloc_of(ctx);
    size_t len = strlen(s);
    char *out = a->malloc_fn(len + 1, a->userdata);
    if (out == NULL) {
        return NULL;
    }
    memcpy(out, s, len + 1);
    return out;
}

/* Compute and store Mcp-Param-* headers for a tools/call.
 * Gated: 2026 only; no schema -> no-op.
 * On MCP_OK the client's xmcp_params list is rebuilt (previous freed). */
static mcp_status_t xmcp_mirror_headers(mcp_context_t *ctx, mcp_client_t *client,
                                        const char *tool_name,
                                        const mcp_json_value_t *args) {
    /* Clear any previous pending headers first. */
    xmcp_clear_params(ctx, client);

    if (!client_version_is_2026(client)) {
        return MCP_OK;
    }

    /* Look up cached schema for this tool. */
    const mcp_json_value_t *schema = NULL;
    for (size_t i = 0; i < client->schema_cache.n; i++) {
        if (strcmp(client->schema_cache.tool_names[i], tool_name) == 0) {
            schema = client->schema_cache.schemas[i];
            break;
        }
    }
    if (schema == NULL) {
        return MCP_OK; /* no cached schema -> no headers */
    }

    xmcp_anno_t annos[32];
    size_t n_anno = xmcp_collect_anno(ctx, schema, annos, 32);
    if (n_anno == 0) {
        return MCP_OK; /* no annotations -> no headers */
    }

    const mcp_allocator_t *a = alloc_of(ctx);
    for (size_t i = 0; i < n_anno; i++) {
        const char *param_name  = annos[i].param_name;
        const char *header_name = annos[i].header_name;
        if (param_name == NULL || header_name == NULL) {
            continue;
        }
        /* Extract the argument value (NULL if missing). */
        const mcp_json_value_t *arg_v =
            (args != NULL) ? mcp_json_object_get(ctx, args, param_name) : NULL;
        char *encoded = xmcp_encode_value(ctx, arg_v);
        if (encoded == NULL) {
            continue; /* null / missing / non-scalar -> no header */
        }

        /* Ensure capacity. */
        if (client->n_xmcp_params >= client->cap_xmcp_params) {
            size_t newcap = client->cap_xmcp_params == 0 ? 4 : client->cap_xmcp_params * 2;
            mcp_client_xmcp_param_t *new_params = a->realloc_fn(
                client->xmcp_params, newcap * sizeof(*new_params), a->userdata);
            if (new_params == NULL) {
                a->free_fn(encoded, a->userdata);
                return MCP_ERR_NOMEM;
            }
            client->xmcp_params = new_params;
            client->cap_xmcp_params = newcap;
        }

        char *name_copy  = xmcp_strdup(ctx, header_name);
        char *value_copy = xmcp_strdup(ctx, encoded);
        a->free_fn(encoded, a->userdata);
        if (name_copy == NULL || value_copy == NULL) {
            if (name_copy != NULL)  a->free_fn(name_copy,  a->userdata);
            if (value_copy != NULL) a->free_fn(value_copy, a->userdata);
            return MCP_ERR_NOMEM;
        }
        client->xmcp_params[client->n_xmcp_params].name  = name_copy;
        client->xmcp_params[client->n_xmcp_params].value = value_copy;
        client->n_xmcp_params++;
    }
    return MCP_OK;
}

/* --- public API --------------------------------------------------------- */

mcp_status_t mcp_client_set_tool_schema(mcp_context_t *ctx, mcp_client_t *client,
                                       const char *tool_name,
                                       const mcp_json_value_t *input_schema) {
    if (client == NULL || tool_name == NULL || input_schema == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *clone = mcp_json_clone(ctx, input_schema);
    if (clone == NULL) {
        return MCP_ERR_NOMEM;
    }
    const mcp_allocator_t *a = alloc_of(ctx);

    /* Grow the schema_cache arrays on demand. */
    if (client->schema_cache.n >= client->schema_cache.cap) {
        size_t newcap = client->schema_cache.cap == 0 ? 4 : client->schema_cache.cap * 2;
        char **new_names = a->realloc_fn(
            client->schema_cache.tool_names, newcap * sizeof(char *), a->userdata);
        if (new_names == NULL) {
            mcp_json_destroy(ctx, clone);
            return MCP_ERR_NOMEM;
        }
        mcp_json_value_t **new_schemas = a->realloc_fn(
            client->schema_cache.schemas, newcap * sizeof(mcp_json_value_t *), a->userdata);
        if (new_schemas == NULL) {
            a->free_fn(new_names, a->userdata);
            mcp_json_destroy(ctx, clone);
            return MCP_ERR_NOMEM;
        }
        client->schema_cache.tool_names = new_names;
        client->schema_cache.schemas    = new_schemas;
        client->schema_cache.cap        = newcap;
    }

    /* Replace existing entry or append. */
    bool found = false;
    for (size_t i = 0; i < client->schema_cache.n; i++) {
        if (strcmp(client->schema_cache.tool_names[i], tool_name) == 0) {
            a->free_fn(client->schema_cache.tool_names[i], a->userdata);
            mcp_json_destroy(ctx, client->schema_cache.schemas[i]);
            client->schema_cache.tool_names[i] = xmcp_strdup(ctx, tool_name);
            if (client->schema_cache.tool_names[i] == NULL) {
                mcp_json_destroy(ctx, clone);
                return MCP_ERR_NOMEM;
            }
            client->schema_cache.schemas[i] = clone;
            found = true;
            break;
        }
    }
    if (!found) {
        char *name_copy = xmcp_strdup(ctx, tool_name);
        if (name_copy == NULL) {
            mcp_json_destroy(ctx, clone);
            return MCP_ERR_NOMEM;
        }
        client->schema_cache.tool_names[client->schema_cache.n] = name_copy;
        client->schema_cache.schemas[client->schema_cache.n]    = clone;
        client->schema_cache.n++;
    }
    return MCP_OK;
}

const mcp_client_xmcp_param_view_t *mcp_client_get_xmcp_params(
    const mcp_client_t *client, size_t *n_out) {
    if (n_out != NULL) {
        *n_out = (client != NULL) ? client->n_xmcp_params : 0;
    }
    if (client == NULL || client->xmcp_params == NULL) {
        return NULL;
    }
    /* The layout of mcp_client_xmcp_param_t (internals.h) and
     * mcp_client_xmcp_param_view_t (client.h) is intentionally identical
     * (two char* fields), so a pointer cast is safe. */
    return (const mcp_client_xmcp_param_view_t *)(void *)&client->xmcp_params[0];
}

mcp_status_t mcp_client_list_resources(mcp_context_t *ctx, mcp_client_t *client,
                                       const char *cursor, mcp_json_value_t **result_out) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = NULL;
    if (cursor != NULL) {
        params = mcp_json_object_new(ctx);
        if (params == NULL) return MCP_ERR_NOMEM;
        mcp_json_object_set_take(ctx, params, "cursor", mcp_json_string_new(ctx, cursor));
    }
    return mcp_client_request(ctx, client, "resources/list", params, result_out);
}

mcp_status_t mcp_client_list_resource_templates(mcp_context_t *ctx, mcp_client_t *client,
                                                const char *cursor, mcp_json_value_t **result_out) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = NULL;
    if (cursor != NULL) {
        params = mcp_json_object_new(ctx);
        if (params == NULL) return MCP_ERR_NOMEM;
        mcp_json_object_set_take(ctx, params, "cursor", mcp_json_string_new(ctx, cursor));
    }
    return mcp_client_request(ctx, client, "resources/templates/list", params, result_out);
}

mcp_status_t mcp_client_subscribe_resource(mcp_context_t *ctx, mcp_client_t *client,
                                           const char *uri, mcp_json_value_t **result_out) {
    if (client == NULL || uri == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    if (params == NULL) return MCP_ERR_NOMEM;
    mcp_json_object_set_take(ctx, params, "uri", mcp_json_string_new(ctx, uri));
    return mcp_client_request(ctx, client, "resources/subscribe", params, result_out);
}

mcp_status_t mcp_client_unsubscribe_resource(mcp_context_t *ctx, mcp_client_t *client,
                                             const char *uri, mcp_json_value_t **result_out) {
    if (client == NULL || uri == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    if (params == NULL) return MCP_ERR_NOMEM;
    mcp_json_object_set_take(ctx, params, "uri", mcp_json_string_new(ctx, uri));
    return mcp_client_request(ctx, client, "resources/unsubscribe", params, result_out);
}

mcp_status_t mcp_client_list_prompts(mcp_context_t *ctx, mcp_client_t *client,
                                     const char *cursor, mcp_json_value_t **result_out) {
    if (client == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = NULL;
    if (cursor != NULL) {
        params = mcp_json_object_new(ctx);
        if (params == NULL) return MCP_ERR_NOMEM;
        mcp_json_object_set_take(ctx, params, "cursor", mcp_json_string_new(ctx, cursor));
    }
    return mcp_client_request(ctx, client, "prompts/list", params, result_out);
}

mcp_status_t mcp_client_set_logging_level(mcp_context_t *ctx, mcp_client_t *client,
                                          const char *level_str, mcp_json_value_t **result_out) {
    if (client == NULL || level_str == NULL) {
        return MCP_ERR_INVALID_ARGUMENT;
    }
    mcp_json_value_t *params = mcp_json_object_new(ctx);
    if (params == NULL) return MCP_ERR_NOMEM;
    mcp_json_object_set_take(ctx, params, "level", mcp_json_string_new(ctx, level_str));
    return mcp_client_request(ctx, client, "logging/setLevel", params, result_out);
}

void mcp_client_set_notification_handler(mcp_context_t *ctx,
                                         mcp_client_t *client,
                                         mcp_client_notification_fn handler,
                                         void *user_data) {
    (void)ctx;
    if (client != NULL) {
        client->notification_handler = handler;
        client->notification_ud = user_data;
    }
}

