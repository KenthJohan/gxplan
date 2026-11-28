
/* A friendly warning from bake.test
 * ----------------------------------------------------------------------------
 * This file is generated. To add/remove testcases modify the 'project.json' of
 * the test project. ANY CHANGE TO THIS FILE IS LOST AFTER (RE)BUILDING!
 * ----------------------------------------------------------------------------
 */

#include <bake_test.h>

// Testsuite 'GfxGpu'
void GfxGpu_setup(void);
void GfxGpu_teardown(void);
void GfxGpu_test_demo(void);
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

bake_test_case GfxGpu_testcases[] = {
    {
        "test_demo",
        GfxGpu_test_demo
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
        "GfxGpu",
        GfxGpu_setup,
        GfxGpu_teardown,
        12,
        GfxGpu_testcases
    }
};

int main(int argc, char *argv[]) {
    return bake_test_run("gfx_gpu_tests", argc, argv, suites, 1);
}
