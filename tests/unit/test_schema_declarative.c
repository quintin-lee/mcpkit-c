/**
 * @file test_schema_declarative.c
 * @brief Declarative draft 2020-12 schema builders from field tables.
 */
#include "test_check.h"
#include <stdio.h>
#include <string.h>

#include "mcpkit/mcpkit.h"

static const mcp_schema_field_t kFields[] = {
    MCP_SCHEMA_FIELD("name", "string", true, "User name"),
    MCP_SCHEMA_FIELD("age", "integer", false, "Age in years"),
    MCP_SCHEMA_FIELD_ENUM("mode", "string", true, "Operation mode", "fast", "slow"),
    MCP_SCHEMA_FIELD_ARRAY("tags", "string", false, "Optional tags"),
};

static const char *const kTypes[] = { "string", "number", "null", NULL };

static void test_from_fields(void) {
    mcp_context_t *ctx = mcp_context_create(NULL);
    CHECK(ctx != NULL);
    mcp_json_value_t *schema = mcp_schema_from_fields(ctx, kFields,
                                      sizeof(kFields) / sizeof(kFields[0]));
    CHECK(schema != NULL);

    const mcp_json_value_t *dialect = mcp_json_object_get(ctx, schema, "$schema");
    const char *d = NULL;
    CHECK(dialect != NULL && mcp_json_string_value(ctx, dialect, &d) == MCP_OK);
    CHECK(strcmp(d, MCP_JSON_SCHEMA_DRAFT_2020_12) == 0);

    const mcp_json_value_t *props = mcp_json_object_get(ctx, schema, "properties");
    CHECK(props != NULL && mcp_json_object_size(ctx, props) == 4);
    const mcp_json_value_t *mode = mcp_json_object_get(ctx, props, "mode");
    CHECK(mode != NULL);
    const mcp_json_value_t *en = mcp_json_object_get(ctx, mode, "enum");
    CHECK(en != NULL && mcp_json_array_size(ctx, en) == 2);
    const mcp_json_value_t *tags = mcp_json_object_get(ctx, props, "tags");
    CHECK(tags != NULL);
    const mcp_json_value_t *items = mcp_json_object_get(ctx, tags, "items");
    const char *ty = NULL;
    CHECK(items != NULL &&
          mcp_json_string_value(ctx, mcp_json_object_get(ctx, items, "type"), &ty) == MCP_OK &&
          strcmp(ty, "string") == 0);

    const mcp_json_value_t *req = mcp_json_object_get(ctx, schema, "required");
    CHECK(req != NULL && mcp_json_array_size(ctx, req) == 2);

    /* Valid instance. */
    mcp_json_value_t *ok = mcp_json_object_new(ctx);
    CHECK(ok != NULL);
    mcp_json_object_set_take(ctx, ok, "name", mcp_json_string_new(ctx, "Ada"));
    mcp_json_object_set_take(ctx, ok, "mode", mcp_json_string_new(ctx, "fast"));
    CHECK(mcp_schema_validate(ctx, schema, ok) == MCP_OK);
    mcp_json_destroy(ctx, ok);

    /* Missing required property. */
    mcp_json_value_t *bad = mcp_json_object_new(ctx);
    CHECK(bad != NULL);
    mcp_json_object_set_take(ctx, bad, "mode", mcp_json_string_new(ctx, "fast"));
    CHECK(mcp_schema_validate(ctx, schema, bad) == MCP_ERR_INVALID_ARGUMENT);
    mcp_json_destroy(ctx, bad);

    /* Enum violation. */
    mcp_json_value_t *bad2 = mcp_json_object_new(ctx);
    CHECK(bad2 != NULL);
    mcp_json_object_set_take(ctx, bad2, "name", mcp_json_string_new(ctx, "Ada"));
    mcp_json_object_set_take(ctx, bad2, "mode", mcp_json_string_new(ctx, "medium"));
    CHECK(mcp_schema_validate(ctx, schema, bad2) == MCP_ERR_INVALID_ARGUMENT);
    mcp_json_destroy(ctx, bad2);

    mcp_json_destroy(ctx, schema);
    mcp_context_destroy(ctx);
    printf("PASS: test_from_fields\n");
}

static void test_from_types(void) {
    mcp_context_t *ctx = mcp_context_create(NULL);
    CHECK(ctx != NULL);
    mcp_json_value_t *schema = mcp_schema_from_types(ctx, kTypes);
    CHECK(schema != NULL);
    const mcp_json_value_t *types = mcp_json_object_get(ctx, schema, "type");
    CHECK(types != NULL && mcp_json_array_size(ctx, types) == 3);
    const char *v = NULL;
    CHECK(mcp_json_string_value(ctx, mcp_json_array_get(ctx, types, 2), &v) == MCP_OK &&
          strcmp(v, "null") == 0);

    /* A number and a null string both satisfy the union; an object does not. */
    mcp_json_value_t *num = mcp_json_number_new(ctx, 42.0);
    CHECK(mcp_schema_validate(ctx, schema, num) == MCP_OK);
    mcp_json_destroy(ctx, num);
    mcp_json_value_t *str = mcp_json_string_new(ctx, "x");
    CHECK(mcp_schema_validate(ctx, schema, str) == MCP_OK);
    mcp_json_destroy(ctx, str);
    mcp_json_value_t *obj = mcp_json_object_new(ctx);
    CHECK(mcp_schema_validate(ctx, schema, obj) == MCP_ERR_INVALID_ARGUMENT);
    mcp_json_destroy(ctx, obj);

    mcp_json_destroy(ctx, schema);

    /* NULL => unconstrained {} schema. */
    schema = mcp_schema_from_types(ctx, NULL);
    CHECK(schema != NULL && mcp_json_object_size(ctx, schema) == 0);
    mcp_json_destroy(ctx, schema);
    mcp_context_destroy(ctx);
    printf("PASS: test_from_types\n");
}

int main(void) {
    test_from_fields();
    test_from_types();
    printf("test_schema_declarative OK\n");
    return 0;
}
