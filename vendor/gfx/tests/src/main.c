
/* A friendly warning from bake.test
 * ----------------------------------------------------------------------------
 * This file is generated. To add/remove testcases modify the 'project.json' of
 * the test project. ANY CHANGE TO THIS FILE IS LOST AFTER (RE)BUILDING!
 * ----------------------------------------------------------------------------
 */

#include <bake_test.h>

// Testsuite 'GfxValidator'
void GfxValidator_test_execute_preflight(void);
void GfxValidator_test_tier1_preflight(void);
void GfxValidator_test_boundaries(void);
void GfxValidator_test_bytebuf_append(void);
void GfxValidator_test_stream_push(void);
void GfxValidator_test_stream_push_unsafe(void);
void GfxValidator_test_push_transitions(void);
void GfxValidator_test_push_failures_and_reset(void);
void GfxValidator_test_push_payload_sizes(void);
void GfxValidator_test_fixed_commands(void);
void GfxValidator_test_payloads(void);
void GfxValidator_test_order(void);

bake_test_case GfxValidator_testcases[] = {
    {
        "test_execute_preflight",
        GfxValidator_test_execute_preflight
    },
    {
        "test_tier1_preflight",
        GfxValidator_test_tier1_preflight
    },
    {
        "test_boundaries",
        GfxValidator_test_boundaries
    },
    {
        "test_bytebuf_append",
        GfxValidator_test_bytebuf_append
    },
    {
        "test_stream_push",
        GfxValidator_test_stream_push
    },
    {
        "test_stream_push_unsafe",
        GfxValidator_test_stream_push_unsafe
    },
    {
        "test_push_transitions",
        GfxValidator_test_push_transitions
    },
    {
        "test_push_failures_and_reset",
        GfxValidator_test_push_failures_and_reset
    },
    {
        "test_push_payload_sizes",
        GfxValidator_test_push_payload_sizes
    },
    {
        "test_fixed_commands",
        GfxValidator_test_fixed_commands
    },
    {
        "test_payloads",
        GfxValidator_test_payloads
    },
    {
        "test_order",
        GfxValidator_test_order
    }
};

static bake_test_suite suites[] = {
    {
        "GfxValidator",
        NULL,
        NULL,
        12,
        GfxValidator_testcases
    }
};

int main(int argc, char *argv[]) {
    return bake_test_run("gfx_validator_tests", argc, argv, suites, 1);
}
