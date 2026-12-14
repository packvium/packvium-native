/*
 * The smallest useful call through the C ABI: one request in, one result out.
 *
 * Build the library, then compile and run this file from the repository root:
 *
 *     cargo build --release --locked -p packvium-ffi
 *     cc examples/basic.c -Iinclude -Ltarget/release -lpackvium_ffi \
 *        -Wl,-rpath,target/release -o basic
 *     ./basic
 */
#include <stdio.h>
#include <string.h>

#include "packvium.h"

/* Five small parts and one box. The explicit time_limit_ms is a safety fuse, not a search
 * limit: without it the answer would depend on how busy the host is. */
static const char *REQUEST =
    "{\"units\":{\"length\":\"mm\"},"
    "\"configuration\":{\"solver_profile\":\"balanced\",\"time_limit_ms\":300000,"
    "\"effort_budget\":{\"max_candidates_evaluated\":1000000,"
    "\"max_placement_attempts\":1000000,\"max_search_nodes\":1000000}},"
    "\"items\":["
    "{\"id\":\"bolt\",\"quantity\":1,\"dimensions\":{\"length\":\"9\",\"width\":\"8\",\"height\":\"7\"},"
    "\"weight\":{\"value\":\"1\",\"unit\":\"g\"}},"
    "{\"id\":\"strip\",\"quantity\":1,\"dimensions\":{\"length\":\"4\",\"width\":\"25\",\"height\":\"1\"},"
    "\"weight\":{\"value\":\"1\",\"unit\":\"g\"}},"
    "{\"id\":\"clip\",\"quantity\":1,\"dimensions\":{\"length\":\"2\",\"width\":\"13\",\"height\":\"5\"},"
    "\"weight\":{\"value\":\"1\",\"unit\":\"g\"}},"
    "{\"id\":\"nut\",\"quantity\":1,\"dimensions\":{\"length\":\"7\",\"width\":\"5\",\"height\":\"4\"},"
    "\"weight\":{\"value\":\"1\",\"unit\":\"g\"}},"
    "{\"id\":\"washer\",\"quantity\":1,\"dimensions\":{\"length\":\"10\",\"width\":\"5\",\"height\":\"2\"},"
    "\"weight\":{\"value\":\"1\",\"unit\":\"g\"}}],"
    "\"containers\":[{\"id\":\"box\","
    "\"inner_dimensions\":{\"length\":\"30\",\"width\":\"10\",\"height\":\"15\"},"
    "\"max_payload\":{\"value\":\"99\",\"unit\":\"g\"}}]}";

/* A request the engine refuses: a container without dimensions. */
static const char *MALFORMED =
    "{\"units\":{\"length\":\"mm\"},\"configuration\":{\"time_limit_ms\":1000},"
    "\"items\":[{\"id\":\"bolt\",\"quantity\":1,"
    "\"dimensions\":{\"length\":\"9\",\"width\":\"8\",\"height\":\"7\"}}],"
    "\"containers\":[{\"id\":\"box\"}]}";

/*
 * Copies the string value of the last `"key":"..."` in `json` into `out`.
 *
 * A real host hands the result to its JSON library. This example stays dependency free,
 * and it can, because every engine emits object keys sorted at every level: the top-level
 * `status` and `summary` come after `alternatives`, so the last match is the top-level one.
 */
static int last_string(const char *json, const char *key, char *out, size_t size) {
    const char *found = NULL;
    for (const char *at = strstr(json, key); at != NULL; at = strstr(at + 1, key)) {
        found = at;
    }
    if (found == NULL) {
        return 0;
    }
    const char *start = found + strlen(key);
    const char *end = strchr(start, '"');
    size_t length = end == NULL ? 0 : (size_t)(end - start);
    if (end == NULL || length >= size) {
        return 0;
    }
    memcpy(out, start, length);
    out[length] = '\0';
    return 1;
}

/* The same rule for a number, for `summary.packed_item_count`. */
static long last_number(const char *json, const char *key) {
    const char *found = NULL;
    for (const char *at = strstr(json, key); at != NULL; at = strstr(at + 1, key)) {
        found = at;
    }
    long value = -1;
    if (found != NULL && sscanf(found + strlen(key), "%ld", &value) != 1) {
        value = -1;
    }
    return value;
}

static int solve(const char *label, const char *request) {
    char *result = packvium_solve_json(request);
    if (result == NULL) {
        fprintf(stderr, "%s: no result\n", label);
        return 1;
    }

    char status[64], code[128];
    int ok = last_string(result, "\"status\":\"", status, sizeof status);
    if (ok && strcmp(status, "error") == 0) {
        /* A refusal is JSON too, with a stable code the caller can branch on. */
        if (!last_string(result, "\"code\":\"", code, sizeof code)) {
            strcpy(code, "unknown");
        }
        printf("%s: status=error code=%s\n", label, code);
    } else if (ok) {
        printf("%s: status=%s placements=%ld\n", label, status,
               last_number(result, "\"packed_item_count\":"));
    }

    /* The library allocated the string, so only the library may free it. */
    packvium_free_string(result);
    return ok ? 0 : 1;
}

int main(void) {
    char *version = packvium_version();
    printf("packvium %s\n", version);
    packvium_free_string(version);

    int failed = solve("five parts", REQUEST);
    failed |= solve("malformed", MALFORMED);
    return failed;
}
