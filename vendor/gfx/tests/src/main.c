
/* A friendly warning from bake.test
 * ----------------------------------------------------------------------------
 * This file is generated. To add/remove testcases modify the 'project.json' of
 * the test project. ANY CHANGE TO THIS FILE IS LOST AFTER (RE)BUILDING!
 * ----------------------------------------------------------------------------
 */

#include <bake_test.h>

// Testsuite 'GfxValidator'
void GfxValidator_test_iterator(void);
void GfxValidator_test_tier1_preflight(void);
void GfxValidator_test_boundaries(void);
void GfxValidator_test_bytebuf_append(void);
void GfxValidator_test_stream_push(void);
void GfxValidator_test_cmd_push(void);
void GfxValidator_test_stream_push_unsafe(void);
void GfxValidator_test_stream_pushv(void);
void GfxValidator_test_command_append_errors(void);
void GfxValidator_test_validation_transitions(void);
void GfxValidator_test_deferred_payload_sizes(void);
void GfxValidator_test_fixed_commands(void);
void GfxValidator_test_payloads(void);
void GfxValidator_test_data_ids(void);
void GfxValidator_test_data_limits(void);
void GfxValidator_test_large_data_index(void);
void GfxValidator_test_order(void);

// Testsuite 'GfxTier1'
void GfxTier1_test_lowering(void);
void GfxTier1_test_mixed_passes(void);
void GfxTier1_test_deferred_validation(void);
void GfxTier1_test_validation_errors(void);
void GfxTier1_test_transient(void);
void GfxTier1_test_transient_errors(void);
void GfxTier1_test_layer_sorting(void);
void GfxTier1_test_capacity(void);
void GfxTier1_test_execution_mapping(void);
void GfxTier1_test_stateful_lifecycle(void);
void GfxTier1_test_compile_api(void);

// Testsuite 'GfxMeta'
void GfxMeta_test_builtin_registration(void);
void GfxMeta_test_nested_structs(void);
void GfxMeta_test_descriptor_errors(void);
void GfxMeta_test_parse_errors(void);
void GfxMeta_test_round_trip(void);
void GfxMeta_test_data_and_symbols(void);
void GfxMeta_test_print_compiled(void);

// Testsuite 'GfxGpu'
void GfxGpu_setup(void);
void GfxGpu_teardown(void);
void GfxGpu_test_demo(void);
void GfxGpu_test_tier1(void);
void GfxGpu_test_transient(void);
void GfxGpu_test_sequential_lifecycle(void);
void GfxGpu_test_scratch_growth(void);
void GfxGpu_test_tier1_multiple_windows(void);
void GfxGpu_test_baseline(void);
void GfxGpu_test_baseline_image(void);
void GfxGpu_test_upload_batching(void);
void GfxGpu_test_upload_batch_failures(void);
void GfxGpu_test_preflight(void);
void GfxGpu_test_frame_failure(void);
void GfxGpu_test_invalid_upload(void);
void GfxGpu_test_acquire_outcomes(void);
void GfxGpu_test_injected_failures(void);
void GfxGpu_test_invalid_draw_and_duplicate_handle(void);
void GfxGpu_test_separate_handle_namespaces(void);
void GfxGpu_test_handle_boundaries(void);
void GfxGpu_test_window_ownership(void);

bake_test_case GfxValidator_testcases[] = {
    {
        "test_iterator",
        GfxValidator_test_iterator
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
        "test_cmd_push",
        GfxValidator_test_cmd_push
    },
    {
        "test_stream_push_unsafe",
        GfxValidator_test_stream_push_unsafe
    },
    {
        "test_stream_pushv",
        GfxValidator_test_stream_pushv
    },
    {
        "test_command_append_errors",
        GfxValidator_test_command_append_errors
    },
    {
        "test_validation_transitions",
        GfxValidator_test_validation_transitions
    },
    {
        "test_deferred_payload_sizes",
        GfxValidator_test_deferred_payload_sizes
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
        "test_data_ids",
        GfxValidator_test_data_ids
    },
    {
        "test_data_limits",
        GfxValidator_test_data_limits
    },
    {
        "test_large_data_index",
        GfxValidator_test_large_data_index
    },
    {
        "test_order",
        GfxValidator_test_order
    }
};

bake_test_case GfxTier1_testcases[] = {
    {
        "test_lowering",
        GfxTier1_test_lowering
    },
    {
        "test_mixed_passes",
        GfxTier1_test_mixed_passes
    },
    {
        "test_deferred_validation",
        GfxTier1_test_deferred_validation
    },
    {
        "test_validation_errors",
        GfxTier1_test_validation_errors
    },
    {
        "test_transient",
        GfxTier1_test_transient
    },
    {
        "test_transient_errors",
        GfxTier1_test_transient_errors
    },
    {
        "test_layer_sorting",
        GfxTier1_test_layer_sorting
    },
    {
        "test_capacity",
        GfxTier1_test_capacity
    },
    {
        "test_execution_mapping",
        GfxTier1_test_execution_mapping
    },
    {
        "test_stateful_lifecycle",
        GfxTier1_test_stateful_lifecycle
    },
    {
        "test_compile_api",
        GfxTier1_test_compile_api
    }
};

bake_test_case GfxMeta_testcases[] = {
    {
        "test_builtin_registration",
        GfxMeta_test_builtin_registration
    },
    {
        "test_nested_structs",
        GfxMeta_test_nested_structs
    },
    {
        "test_descriptor_errors",
        GfxMeta_test_descriptor_errors
    },
    {
        "test_parse_errors",
        GfxMeta_test_parse_errors
    },
    {
        "test_round_trip",
        GfxMeta_test_round_trip
    },
    {
        "test_data_and_symbols",
        GfxMeta_test_data_and_symbols
    },
    {
        "test_print_compiled",
        GfxMeta_test_print_compiled
    }
};

bake_test_case GfxGpu_testcases[] = {
    {
        "test_demo",
        GfxGpu_test_demo
    },
    {
        "test_tier1",
        GfxGpu_test_tier1
    },
    {
        "test_transient",
        GfxGpu_test_transient
    },
    {
        "test_sequential_lifecycle",
        GfxGpu_test_sequential_lifecycle
    },
    {
        "test_scratch_growth",
        GfxGpu_test_scratch_growth
    },
    {
        "test_tier1_multiple_windows",
        GfxGpu_test_tier1_multiple_windows
    },
    {
        "test_baseline",
        GfxGpu_test_baseline
    },
    {
        "test_baseline_image",
        GfxGpu_test_baseline_image
    },
    {
        "test_upload_batching",
        GfxGpu_test_upload_batching
    },
    {
        "test_upload_batch_failures",
        GfxGpu_test_upload_batch_failures
    },
    {
        "test_preflight",
        GfxGpu_test_preflight
    },
    {
        "test_frame_failure",
        GfxGpu_test_frame_failure
    },
    {
        "test_invalid_upload",
        GfxGpu_test_invalid_upload
    },
    {
        "test_acquire_outcomes",
        GfxGpu_test_acquire_outcomes
    },
    {
        "test_injected_failures",
        GfxGpu_test_injected_failures
    },
    {
        "test_invalid_draw_and_duplicate_handle",
        GfxGpu_test_invalid_draw_and_duplicate_handle
    },
    {
        "test_separate_handle_namespaces",
        GfxGpu_test_separate_handle_namespaces
    },
    {
        "test_handle_boundaries",
        GfxGpu_test_handle_boundaries
    },
    {
        "test_window_ownership",
        GfxGpu_test_window_ownership
    }
};

static bake_test_suite suites[] = {
    {
        "GfxValidator",
        NULL,
        NULL,
        17,
        GfxValidator_testcases
    },
    {
        "GfxTier1",
        NULL,
        NULL,
        11,
        GfxTier1_testcases
    },
    {
        "GfxMeta",
        NULL,
        NULL,
        7,
        GfxMeta_testcases
    },
    {
        "GfxGpu",
        GfxGpu_setup,
        GfxGpu_teardown,
        19,
        GfxGpu_testcases
    }
};

int main(int argc, char *argv[]) {
    return bake_test_run("gfx_tests", argc, argv, suites, 4);
}
