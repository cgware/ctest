#include "platform.h"
#include "test.h"
#include "type.h"

#include <stdio.h>
#include <string.h>

#define CW "\033[0m"
#define CR "\033[0;31m"
#define CG "\033[0;32m"

typedef struct {
	char data[32];
	size_t size;
} alloc_block_t;

typedef struct {
	alloc_block_t blocks[3];
	size_t used, calls, live;
	int reject, invalid;
} alloc_probe_t;

static void *probe_alloc(alloc_t *alloc, size_t size)
{
	alloc_probe_t *probe = alloc->priv;
	probe->calls++;
	if (probe->reject || probe->used == sizeof(probe->blocks) / sizeof(*probe->blocks) || size > sizeof(probe->blocks[0].data)) {
		return NULL;
	}

	alloc_block_t *block = &probe->blocks[probe->used++];
	block->size	     = size;
	probe->live++;
	memset(block->data, 0x55, size);
	return block->data;
}

static alloc_block_t *probe_find(alloc_t *alloc, void *ptr, size_t size)
{
	alloc_probe_t *probe = alloc->priv;
	for (size_t i = 0; i < probe->used; i++) {
		alloc_block_t *block = &probe->blocks[i];
		if (ptr == block->data && size && size == block->size) {
			return block;
		}
	}
	probe->invalid = 1;
	return NULL;
}

static void probe_free(alloc_t *alloc, void *ptr, size_t size)
{
	alloc_probe_t *probe = alloc->priv;
	alloc_block_t *block = probe_find(alloc, ptr, size);
	if (block) {
		block->size = 0;
		probe->live--;
	}
}

static int probe_realloc(alloc_t *alloc, void **ptr, size_t *old_size, size_t size)
{
	alloc_block_t *block = probe_find(alloc, *ptr, *old_size);
	if (block == NULL) {
		return 1;
	}

	void *next = probe_alloc(alloc, size);
	if (next == NULL) {
		return 1;
	}

	memcpy(next, block->data, size < *old_size ? size : *old_size);
	probe_free(alloc, *ptr, *old_size);
	*ptr	  = next;
	*old_size = size;
	return 0;
}

static alloc_t probe_allocator(alloc_probe_t *probe)
{
	return (alloc_t){.alloc = probe_alloc, .realloc = probe_realloc, .free = probe_free, .priv = probe};
}

TEST(t_init_finish)
{
	START;
	t_runner_t child;
	char buf[128];
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));
	EXPECT_EQ(t_finish(&child), 0);
	EXPECT_STR(buf, CG "PASS 0 TESTS" CW "\n");
	t_runner_free(&child);
	END;
}

TEST(t_init_args)
{
	START;
	char scratch[1];
	char *args[] = {"ctest", "one", "two"};
	t_runner_t child;
	t_runner_config_t config = {.scratch = scratch, .scratch_size = sizeof(scratch)};
	EXPECT_EQ(t_runner_init(&child, config, 3, args), -1);
	args[1] = NULL;
	EXPECT_EQ(t_runner_init(&child, config, 2, args), -1);
	EXPECT_EQ(t_runner_init(&child, config, 1, NULL), -1);
	alloc_t incomplete = {0};
	EXPECT_EQ(t_runner_init(&child, (t_runner_config_t){.alloc = &incomplete}, 0, NULL), -1);
	t_runner_free(&child);
	END;
}

TESTP(t_init_help, char *option)
{
	START;
	char buf[512];
	char *args[] = {"ctest", option};
	t_runner_t child;
	EXPECT_EQ(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 2, args), 1);
	EXPECT_STR(buf,
		   "Usage: ctest [filter...]\n"
		   "\n"
		   "Options:\n"
		   "  -h, --help  Print this help message.\n"
		   "\n"
		   "Filters:\n"
		   "  Each filter selects tests or suites by name prefix.\n"
		   "  Selecting a suite runs all tests under that suite.\n");

	t_runner_free(&child);
	END;
}

TESTP(t_init_help_filter, char *filter)
{
	START;
	char report[128] = {0};
	char scratch[1];
	char *args[] = {"ctest", filter};
	t_runner_t child;
	t_runner_config_t config = {.dst = DST_BUF(report), .scratch = scratch, .scratch_size = sizeof(scratch)};
	REQUIRE_OK(t_runner_init(&child, config, 2, args));
	EXPECT_STR(report, "");
	EXPECT_EQ(t_enter(&child, "unrelated"), -1);
	int state = t_enter(&child, filter);
	EXPECT_EQ(state, 0);
	t_leave(&child, state);
	EXPECT_EQ(t_finish(&child), 0);
	t_runner_free(&child);
	END;
}

typedef struct {
	int selected;
	int sibling;
} filter_calls_t;

TEST(t_filter_suite_count)
{
	START;
	filter_calls_t *calls = t_get_priv(runner);
	calls->selected++;
	END;
}

TEST(t_filter_suite_skip)
{
	START;
	filter_calls_t *calls = t_get_priv(runner);
	calls->sibling++;
	END;
}

TEST(t_filter_suite)
{
	SSTART;
	RUN(t_filter_suite_count);
	RUN(t_filter_suite_skip);
	SEND;
}

TESTP(t_run_filter, char *filter, int narrow, int sibling)
{
	START;
	char buf[512];
	char scratch[2];
	char *args[] = {"ctest", filter, "t_filter_suite_count"};
	t_runner_t child;
	filter_calls_t calls	 = {0};
	t_runner_config_t config = {.dst = DST_BUF(buf), .scratch = scratch, .scratch_size = sizeof(scratch)};
	REQUIRE_OK(t_runner_init(&child, config, narrow ? 3 : 2, args));
	t_set_priv(&child, &calls);
	EXPECT_EQ(t_run_named(&child, test_t_filter_suite, "t_filter_suite", 1), 0);
	EXPECT_EQ(t_run_named(&child, test_t_filter_suite_skip, "unrelated", 1), -1);
	EXPECT_EQ(t_finish(&child), 0);
	EXPECT_EQ(child.passed, 1 + sibling);
	EXPECT_EQ(child.failed, 0);
	EXPECT_EQ(calls.selected, 1);
	EXPECT_EQ(calls.sibling, sibling);
	EXPECT_NOT_NULL(strstr(buf, "PASS t_filter_suite_count"));
	EXPECT_EQ(strstr(buf, "PASS t_filter_suite_skip") != NULL, sibling);
	EXPECT_NULL(strstr(buf, "unrelated"));
	t_runner_free(&child);
	END;
}

TEST(t_runner_free_default_heap)
{
	START;
	char *args[]	     = {"test", "selected"};
	filter_calls_t calls = {0};
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){0}, 2, args));
	t_set_priv(&child, &calls);
	EXPECT_EQ(t_run_named(&child, test_t_filter_suite_count, "selected", 0), 0);
	EXPECT_EQ(t_run_named(&child, test_t_filter_suite_skip, "other", 0), -1);
	EXPECT_EQ(t_finish(&child), 0);
	t_runner_free(&child);

	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){0}, 0, NULL));
	t_set_priv(&child, &calls);
	EXPECT_EQ(t_run_named(&child, test_t_filter_suite_skip, "other", 0), 0);
	EXPECT_EQ(calls.selected, 1);
	EXPECT_EQ(calls.sibling, 1);
	t_runner_free(&child);
	END;
}

TEST(t_init_allocator_retry)
{
	START;
	t_runner_t child;
	alloc_probe_t probe	 = {.reject = 1};
	alloc_t alloc		 = probe_allocator(&probe);
	char report[256]	 = {0};
	char *args[]		 = {"test", "selected", "missing"};
	t_runner_config_t config = {.dst = DST_BUF(report), .alloc = &alloc};

	EXPECT_EQ(t_runner_init(&child, config, 3, args), -1);
	t_runner_free(&child);
	EXPECT_EQ(probe.live, 0u);

	probe.reject = 0;
	REQUIRE_OK(t_runner_init(&child, config, 3, args));
	filter_calls_t calls = {0};
	t_set_priv(&child, &calls);
	EXPECT_EQ(t_run_named(&child, test_t_filter_suite_count, "selected", 0), 0);
	EXPECT_EQ(t_finish(&child), 1);
	EXPECT_EQ(calls.selected, 1);
	EXPECT_NOT_NULL(strstr(report, "filter 'missing' matched no tests"));
	t_runner_free(&child);
	EXPECT_EQ(probe.calls, 2u);
	EXPECT_EQ(probe.live, 0u);
	EXPECT_EQ(probe.invalid, 0);
	END;
}

TEST(t_run_filter_parent)
{
	START;
	char buf[256];
	char scratch[1];
	char *args[] = {"ctest", "parent_child"};
	t_runner_t child;
	filter_calls_t calls = {0};
	REQUIRE_OK(t_runner_init(
		&child, (t_runner_config_t){.dst = DST_BUF(buf), .scratch = scratch, .scratch_size = sizeof(scratch)}, 2, args));
	t_set_priv(&child, &calls);
	EXPECT_EQ(t_run_named(&child, test_t_filter_suite_count, "parent", 0), 0);
	EXPECT_EQ(t_run_named(&child, test_t_filter_suite_skip, "other", 0), -1);
	EXPECT_EQ(t_finish(&child), 1);
	EXPECT_EQ(calls.selected, 1);
	EXPECT_EQ(calls.sibling, 0);
	EXPECT_STR(buf, CR "FAIL filter 'parent_child' matched no tests" CW "\n" CR "FAIL 1/2 TEST" CW "\n");
	t_runner_free(&child);
	END;
}

TEST(t_leave_restores_parent_filter)
{
	START;
	char scratch[1];
	char *args[] = {"ctest", "selected"};
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.scratch = scratch, .scratch_size = sizeof(scratch)}, 2, args));
	int skipped = t_enter(&child, "other");
	t_leave(&child, skipped);
	int parent = t_enter(&child, "selected");
	int nested = t_enter(&child, "nested");
	t_leave(&child, nested);
	EXPECT_EQ(t_enter(&child, "sibling"), 1);
	t_leave(&child, parent);
	EXPECT_EQ(t_enter(&child, "outside"), -1);
	EXPECT_EQ(skipped, -1);
	EXPECT_EQ(parent, 0);
	EXPECT_EQ(nested, 1);
	t_runner_free(&child);
	END;
}

TEST(t_priv)
{
	START;
	int a = 0;
	t_set_priv(runner, &a);
	EXPECT_PTR(t_get_priv(runner), &a);
	END;
}

static int setup(void *priv)
{
	(void)priv;
	return 0;
}

static int teardown(void *priv)
{
	(void)priv;
	return 0;
}

TEST(t_setup_teardown)
{
	START;

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){0}, 0, NULL));
	t_setup(&child, setup);
	t_teardown(&child, teardown);
	EXPECT_EQ(t_start(&child), 0);
	EXPECT_EQ(t_end(&child, 1, "file", "test_func", 0), 0);
	t_runner_free(&child);
	END;
}

typedef struct fixture_probe_s {
	int setups, bodies, teardowns;
	int setup_result, teardown_result;
	struct fixture_probe_s *child;
} fixture_probe_t;

static int probe_setup(void *priv)
{
	fixture_probe_t *probe = priv;
	probe->setups++;
	return probe->setup_result;
}

static int probe_teardown(void *priv)
{
	fixture_probe_t *probe = priv;
	probe->teardowns++;
	return probe->teardown_result;
}

TEST(fixture_prerequisite)
{
	START;
	fixture_probe_t *probe = t_get_priv(runner);
	REQUIRE_OK(probe_setup(probe));
	probe->bodies++;
	END;
}

TESTP(t_require_ok, int status, const char *diagnostic)
{
	START;
	t_runner_t child_runner;
	char report[512]      = {0};
	fixture_probe_t probe = {.setup_result = status};
	REQUIRE_OK(t_runner_init(&child_runner, (t_runner_config_t){.dst = DST_BUF(report)}, 0, NULL));
	t_set_fixture(&child_runner, (t_fixture_t){.teardown = probe_teardown, .priv = &probe});
	int result = t_run(&child_runner, test_fixture_prerequisite, 1);

	EXPECT_EQ(probe.setups, 1);
	EXPECT_EQ(probe.bodies, status == 0);
	EXPECT_EQ(probe.teardowns, 1);
	EXPECT_EQ(result, status != 0);
	EXPECT_EQ(child_runner.failed, status != 0);
	EXPECT_EQ(child_runner.passed, status == 0);
	EXPECT_NOT_NULL(strstr(report, diagnostic));
	t_runner_free(&child_runner);
	END;
}

TESTP(fixture_parameter, int fail)
{
	START;
	fixture_probe_t *probe = t_get_priv(runner);
	probe->bodies++;
	EXPECT(!fail);
	END;
}

TEST(fixture_parameters)
{
	SSTART;
	static const struct {
		const char *label;
		int fail;
	} cases[] = {{"lf", 0}, {"crlf", 1}};

	for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
		RUNP_NAMED(fixture_parameter, cases[i].label, cases[i].fail);
	}
	SEND;
}

TESTP(t_run_setup_failure, int teardown_result)
{
	START;
	t_runner_t child_runner;
	char report[512]      = {0};
	fixture_probe_t probe = {.setup_result = 1, .teardown_result = teardown_result};
	char *args[]	      = {"ctest", "fixture_parameter_lf"};
	char scratch[sizeof(args) / sizeof(*args) - 1];
	REQUIRE_OK(t_runner_init(&child_runner,
				 (t_runner_config_t){.dst = DST_BUF(report), .scratch = scratch, .scratch_size = sizeof(scratch)},
				 sizeof(args) / sizeof(*args),
				 args));
	t_set_fixture(&child_runner, (t_fixture_t){.setup = probe_setup, .teardown = probe_teardown, .priv = &probe});
	int result = t_run(&child_runner, test_fixture_parameters, 1);

	EXPECT_EQ(result, 1);
	EXPECT_EQ(probe.setups, 1);
	EXPECT_EQ(probe.bodies, 0);
	EXPECT_EQ(probe.teardowns, 1);
	EXPECT_EQ(child_runner.failed, 1);
	EXPECT_EQ(child_runner.passed, 0);
	EXPECT_NOT_NULL(strstr(report, "FAIL fixture_parameter_lf"));
	EXPECT_NOT_NULL(strstr(report, "setup failed"));
	EXPECT_EQ(strstr(report, "teardown failed") != NULL, teardown_result);
	t_runner_free(&child_runner);
	END;
}

TEST(fixture_child)
{
	SSTART;
	fixture_probe_t *parent = t_get_priv(runner);
	t_set_fixture(runner, (t_fixture_t){.teardown = probe_teardown, .priv = parent->child});
	RUNP_NAMED(fixture_parameter, "child", 1);
	SEND;
}

TEST(fixture_parent)
{
	SSTART;
	RUNP_NAMED(fixture_parameter, "before", 0);
	RUN(fixture_child);
	RUNP_NAMED(fixture_parameter, "after", 0);
	SEND;
}

TEST(t_run_scoped_fixture)
{
	START;
	t_runner_t child_runner;
	char report[1024]      = {0};
	fixture_probe_t child  = {0};
	fixture_probe_t parent = {.child = &child};
	REQUIRE_OK(t_runner_init(&child_runner, (t_runner_config_t){.dst = DST_BUF(report)}, 0, NULL));
	t_set_fixture(&child_runner, (t_fixture_t){.setup = probe_setup, .teardown = probe_teardown, .priv = &parent});
	int result = t_run(&child_runner, test_fixture_parent, 1);

	EXPECT_EQ(result, 1);
	EXPECT_EQ(parent.setups, 2);
	EXPECT_EQ(parent.bodies, 2);
	EXPECT_EQ(parent.teardowns, 2);
	EXPECT_EQ(child.setups, 0);
	EXPECT_EQ(child.bodies, 1);
	EXPECT_EQ(child.teardowns, 1);
	EXPECT_EQ(child_runner.failed, 1);
	EXPECT_EQ(child_runner.passed, 2);
	EXPECT_NOT_NULL(strstr(report, "PASS fixture_parameter_before"));
	EXPECT_NOT_NULL(strstr(report, "FAIL fixture_parameter_child"));
	EXPECT_NOT_NULL(strstr(report, "PASS fixture_parameter_after"));
	t_runner_free(&child_runner);
	END;
}

TEST(t_run_named_parameter_table)
{
	START;
	t_runner_t child_runner;
	char report[512]      = {0};
	fixture_probe_t probe = {0};
	REQUIRE_OK(t_runner_init(&child_runner, (t_runner_config_t){.dst = DST_BUF(report)}, 0, NULL));
	t_set_fixture(&child_runner, (t_fixture_t){.setup = probe_setup, .teardown = probe_teardown, .priv = &probe});
	int result = t_run(&child_runner, test_fixture_parameters, 1);

	EXPECT_EQ(result, 1);
	EXPECT_EQ(probe.setups, 2);
	EXPECT_EQ(probe.bodies, 2);
	EXPECT_EQ(probe.teardowns, 2);
	EXPECT_EQ(child_runner.passed, 1);
	EXPECT_EQ(child_runner.failed, 1);
	EXPECT_NOT_NULL(strstr(report, "PASS fixture_parameter_lf"));
	EXPECT_NOT_NULL(strstr(report, "FAIL fixture_parameter_crlf"));
	t_runner_free(&child_runner);
	END;
}

TEST(t_run_named_parameter_filter)
{
	START;
	t_runner_t child_runner;
	char report[512]      = {0};
	fixture_probe_t probe = {0};
	char *args[]	      = {"ctest", "fixture_parameter", "fixture_parameter_crlf"};
	char scratch[sizeof(args) / sizeof(*args) - 1];
	REQUIRE_OK(t_runner_init(&child_runner,
				 (t_runner_config_t){.dst = DST_BUF(report), .scratch = scratch, .scratch_size = sizeof(scratch)},
				 sizeof(args) / sizeof(*args),
				 args));
	t_set_fixture(&child_runner, (t_fixture_t){.setup = probe_setup, .teardown = probe_teardown, .priv = &probe});
	int result = t_run(&child_runner, test_fixture_parameters, 1);

	EXPECT_EQ(result, 1);
	EXPECT_EQ(t_finish(&child_runner), 1);
	EXPECT_EQ(probe.setups, 1);
	EXPECT_EQ(probe.bodies, 1);
	EXPECT_EQ(probe.teardowns, 1);
	EXPECT_NOT_NULL(strstr(report, "FAIL fixture_parameter_crlf"));
	EXPECT_NULL(strstr(report, "fixture_parameter_lf"));
	t_runner_free(&child_runner);
	END;
}

TEST(t_start_end)
{
	START;
	char buf[128];
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));
	EXPECT_EQ(t_start(&child), 0);
	EXPECT_EQ(t_end(&child, 1, "file", "test_func", 0), 0);
	EXPECT_STR(buf, "├─" CG "PASS func" CW "\n");
	t_runner_free(&child);
	END;
}

static int fail_teardown(void *priv)
{
	(void)priv;
	return 1;
}

TEST(t_end_failed_teardown)
{
	START;
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){0}, 0, NULL));
	t_teardown(&child, fail_teardown);
	EXPECT_EQ(t_end(&child, 1, "file", "test_func", 0), 1);
	EXPECT_EQ(child.failed, 1);
	EXPECT_EQ(child.passed, 0);
	t_runner_free(&child);
	END;
}

TEST(leaking_case)
{
	START;
	mem_stats_alloc(1);
	END;
}

TEST(releasing_case)
{
	START;
	mem_stats_free(1);
	END;
}

TEST(leak_cases)
{
	SSTART;
	RUN(leaking_case);
	RUN(releasing_case);
	SEND;
}

TEST(nested_leak_cases)
{
	SSTART;
	RUN(leak_cases);
	SEND;
}

TEST(t_end_leak)
{
	START;
	char buf[1024];
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));
	const mem_stats_t *parent_stats = mem_stats_get();
	EXPECT_EQ(t_run(&child, test_nested_leak_cases, 1), 1);
	EXPECT_PTR(mem_stats_get(), parent_stats);
	EXPECT_EQ(child.mem_stats.mem, 0u);
	EXPECT_EQ(child.failed, 2u);
	EXPECT_EQ(child.passed, 0u);
	EXPECT_NOT_NULL(strstr(buf, "│ ├─" CR "LEAK leaking_case" CW "\n│ │ " CR __FILE__ ":"));
	EXPECT_NOT_NULL(strstr(buf, ": 1 B" CW "\n│ ├─" CR "LEAK releasing_case" CW "\n│ │ " CR __FILE__ ":"));
	EXPECT_NOT_NULL(strstr(buf, ": -1 B" CW "\n│ └─" CR "FAIL 2/2 TESTS" CW));
	t_runner_free(&child);
	END;
}

TEST(t_cstart_cend)
{
	START;
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){0}, 0, NULL));
	t_cstart();
	EXPECT_EQ(t_cend(&child, 1, "func"), 0);
	t_cstart();
	EXPECT_EQ(t_cend(&child, 0, "func"), 1);
	EXPECT_EQ(child.passed, 1);
	EXPECT_EQ(child.failed, 1);
	t_runner_free(&child);
	END;
}

TEST(t_sstart)
{
	START;
	char buf[128];
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){0}, 0, NULL));
	t_sstart(&child, "test_outer");
	t_sstart(&child, "test_inner");
	t_set_dst(&child, DST_BUF(buf));
	t_sstart(&child, "test_func");
	EXPECT_STR(buf, "│ ├─func\n");
	t_runner_free(&child);
	END;
}

TESTP(t_send, int passed, int failed, const char *expected)
{
	START;
	char buf[128];
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));
	EXPECT_EQ(t_send(&child, passed, failed), failed != 0);
	EXPECT_STR(buf, expected);
	t_runner_free(&child);
	END;
}

TEST(t_expect_values)
{
	START;
	char report[256];
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(report)}, 0, NULL));

	t_expect_g(&child, 0, NULL, NULL, 0, "actual", 1, "expected", 2, "==", 1, 2);
	EXPECT_STR(report, "│ " CR "actual == expected (0001 == 0002)" CW "\n");
	t_runner_free(&child);
	END;
}

TEST(t_check_scan)
{
	START;

	unsigned int u = 0;

	EXPECT_EQ(t_scan("123", "%3u", &u), 1);
	EXPECT_EQ(t_scan("aaa", "%3u", &u), 0);

	END;
}

TEST(t_check_strcmp)
{
	START;
	EXPECT_EQ(t_strcmp(NULL, NULL), 0);
	EXPECT_EQ(t_strcmp("", NULL), 1);
	EXPECT_EQ(t_strcmp(NULL, ""), 1);
	EXPECT_EQ(t_strcmp("", ""), 0);
	EXPECT_EQ(t_strcmp("", " "), 1);
	EXPECT_EQ(t_strcmp(" ", ""), 1);
	EXPECT_EQ(t_strcmp("a", "a"), 0);
	EXPECT_EQ(t_strcmp("a", "b"), 1);
	EXPECT_EQ(t_strcmp("b", "a"), 1);

	END;
}

TEST(t_check_strncmp)
{
	START;
	EXPECT_EQ(t_strncmp(NULL, NULL, 0), 0);
	EXPECT_EQ(t_strncmp(NULL, NULL, 1), 1);
	EXPECT_EQ(t_strncmp("", NULL, 0), 1);
	EXPECT_EQ(t_strncmp(NULL, "", 0), 1);
	EXPECT_EQ(t_strncmp("", "", 0), 0);
	EXPECT_EQ(t_strncmp("", " ", 1), 1);
	EXPECT_EQ(t_strncmp(" ", "", 0), 0);
	EXPECT_EQ(t_strncmp("a", "a", 1), 0);
	EXPECT_EQ(t_strncmp("a", "b", 1), 1);
	EXPECT_EQ(t_strncmp("b", "a", 1), 1);

	END;
}

TEST(t_check_wstrcmp)
{
	START;
	EXPECT_EQ(t_wstrcmp(NULL, NULL), 0);
	EXPECT_EQ(t_wstrcmp(L"", NULL), 1);
	EXPECT_EQ(t_wstrcmp(NULL, L""), 1);
	EXPECT_EQ(t_wstrcmp(L"", L""), 0);
	EXPECT_EQ(t_wstrcmp(L"", L" "), 1);
	EXPECT_EQ(t_wstrcmp(L" ", L""), 1);
	EXPECT_EQ(t_wstrcmp(L"a", L"a"), 0);
	EXPECT_EQ(t_wstrcmp(L"a", L"b"), 1);
	EXPECT_EQ(t_wstrcmp(L"b", L"a"), 1);

	END;
}

TEST(t_check_wstrncmp)
{
	START;
	EXPECT_EQ(t_wstrncmp(NULL, NULL, 0), 0);
	EXPECT_EQ(t_wstrncmp(NULL, NULL, 1), 1);
	EXPECT_EQ(t_wstrncmp(L"", NULL, 0), 1);
	EXPECT_EQ(t_wstrncmp(NULL, L"", 0), 1);
	EXPECT_EQ(t_wstrncmp(L"", L"", 0), 0);
	EXPECT_EQ(t_wstrncmp(L"", L" ", 1), 1);
	EXPECT_EQ(t_wstrncmp(L" ", L"", 0), 0);
	EXPECT_EQ(t_wstrncmp(L"a", L"a", 1), 0);
	EXPECT_EQ(t_wstrncmp(L"a", L"b", 1), 1);
	EXPECT_EQ(t_wstrncmp(L"b", L"a", 1), 1);

	END;
}

TEST(t_check)
{
	SSTART;
	RUN(t_check_scan);
	RUN(t_check_strcmp);
	RUN(t_check_strncmp);
	RUN(t_check_wstrcmp);
	RUN(t_check_wstrncmp);
	SEND;
}

TEST(t_expect_ch)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_ch(&child, 0, NULL, NULL, 0, "check");
	EXPECT_STR(buf, "│ " CR "check" CW "\n");
	t_runner_free(&child);
	END;
}

TEST(t_expect_g)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_g(&child, 0, NULL, NULL, 0, "actual", 0, "expected", 0, "==", 0, 1);
	EXPECT_STR(buf, "│ " CR "actual == expected (0 == 1)" CW "\n");

	t_set_dst(&child, DST_BUF(buf));
	t_expect_g(&child, 0, NULL, NULL, 0, "actual", 1, "expected", 1, "==", U8_MIN, U8_MAX);
	EXPECT_STR(buf, "│ " CR "actual == expected (00000000 == 11111111)" CW "\n");

	t_set_dst(&child, DST_BUF(buf));
	t_expect_g(&child, 0, NULL, NULL, 0, "actual", 2, "expected", 2, "==", U16_MIN, U16_MAX);
	EXPECT_STR(buf, "│ " CR "actual == expected (0000 == FFFF)" CW "\n");

	t_set_dst(&child, DST_BUF(buf));
	t_expect_g(&child, 0, NULL, NULL, 0, "actual", 3, "expected", 3, "==", 0, 0);
	EXPECT_STR(buf, "│ " CR "actual == expected (Unsupported type of size: 3)" CW "\n");

	t_set_dst(&child, DST_BUF(buf));
	t_expect_g(&child, 0, NULL, NULL, 0, "actual", 4, "expected", 4, "==", U32_MIN, U32_MAX);
	EXPECT_STR(buf, "│ " CR "actual == expected (00000000 == FFFFFFFF)" CW "\n");

	t_set_dst(&child, DST_BUF(buf));
	t_expect_g(&child, 0, NULL, NULL, 0, "actual", 8, "expected", 8, "==", U64_MIN, U64_MAX);
	EXPECT_STR(buf, "│ " CR "actual == expected (0000000000000000 == FFFFFFFFFFFFFFFF)" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_m)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_m(&child, 0, NULL, NULL, 0, "actual", 0, "expected", 0, 0, "==", 0, 1);
	EXPECT_STR(buf, "│ " CR "actual == expected (0 == 1) & 00000000" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_p)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_p(&child, 0, NULL, NULL, 0, "actual", "expected", "==", (void *)1, NULL);
	EXPECT_STR(buf, "│ " CR "actual == expected (0000000000000001 == 0000000000000000)" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_str_null)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_str(&child, 0, NULL, NULL, 0, NULL, NULL);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");
	t_runner_free(&child);
	END;
}

TEST(t_expect_str_passed)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){0}, 0, NULL));
	t_sstart(&child, "test_outer");
	t_sstart(&child, "test_inner");
	t_set_dst(&child, DST_BUF(buf));

	t_expect_str(&child, 1, "file", "test_func", 0, NULL, NULL);
	EXPECT_STR(buf,
		   "│ ├─" CR "FAIL func" CW "\n"
		   "│ │ " CR "file:0: " CW "\n"
		   "│ │ " CR "exp:0: " CW "\n"
		   "│ │ " CR "act:0: " CW "\n"
		   "│ │ " CR "       ^" CW "\n");
	t_runner_free(&child);
	END;
}

TEST(t_expect_str_empty)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_str(&child, 0, NULL, NULL, 0, "", "");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_str_same)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_str(&child, 0, NULL, NULL, 0, "a", "a");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: a" CW "\n"
		   "│ " CR "act:0: a" CW "\n"
		   "│ " CR "        ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_str_same_nl)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_str(&child, 0, NULL, NULL, 0, "\n", "\n");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:1: " CW "\n"
		   "│ " CR "act:1: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_str_diff)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_str(&child, 0, NULL, NULL, 0, "a", "b");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: b" CW "\n"
		   "│ " CR "act:0: a" CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_str_diff_nl)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_str(&child, 0, NULL, NULL, 0, "a\na", "b\na");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: b\\n" CW "\n"
		   "│ " CR "act:0: a\\n" CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_str_diff_not_print)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_str(&child, 0, NULL, NULL, 0, "\r\t\033a", "\r\t\033b");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: \\r\\t\\033b" CW "\n"
		   "│ " CR "act:0: \\r\\t\\033a" CW "\n"
		   "│ " CR "               ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_str_exp_nl)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_str(&child, 0, NULL, NULL, 0, "a", "b\na");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: b\\n" CW "\n"
		   "│ " CR "act:0: a" CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_str_act_nl)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_str(&child, 0, NULL, NULL, 0, "b\na", "a");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: a" CW "\n"
		   "│ " CR "act:0: b\\n" CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_strn_null)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_strn(&child, 0, NULL, NULL, 0, NULL, NULL, 0);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_fmt_null)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_fmt(&child, 0, NULL, NULL, 0, "%u", "");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: %u" CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_str)
{
	SSTART;
	RUN(t_expect_str_null);
	RUN(t_expect_str_passed);
	RUN(t_expect_str_empty);
	RUN(t_expect_str_same);
	RUN(t_expect_str_same_nl);
	RUN(t_expect_str_diff);
	RUN(t_expect_str_diff_nl);
	RUN(t_expect_str_diff_not_print);
	RUN(t_expect_str_exp_nl);
	RUN(t_expect_str_act_nl);
	RUN(t_expect_strn_null);
	RUN(t_expect_fmt_null);
	SEND;
}

TEST(t_expect_wstr_null)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_wstr(&child, 0, NULL, NULL, 0, NULL, NULL);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_wstr_passed)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_wstr(&child, 1, "file", "test_func", 0, NULL, NULL);
	EXPECT_STR(buf,
		   "├─" CR "FAIL func" CW "\n"
		   "│ " CR "file:0: " CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");
	t_runner_free(&child);
	END;
}

TEST(t_expect_wstr_empty)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_wstr(&child, 0, NULL, NULL, 0, L"", L"");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_wstr_same)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_wstr(&child, 0, NULL, NULL, 0, L"a", L"a");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "        ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_wstr_same_nl)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_wstr(&child, 0, NULL, NULL, 0, L"\n", L"\n");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:1: " CW "\n"
		   "│ " CR "act:1: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_wstr_diff)
{
	START;

	char buf[1024] = {0};

	wchar_t wide[16] = {0};
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf), .wdst = WDST_BUF(wide)}, 0, NULL));

	t_expect_wstr(&child, 0, NULL, NULL, 0, L"a", L"b");
	EXPECT_WSTR(wide, L"ba");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_wstr_diff_nl)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_wstr(&child, 0, NULL, NULL, 0, L"a\na", L"b\na");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_wstr_diff_not_print)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_wstr(&child, 0, NULL, NULL, 0, L"\r\t\033a", L"\r\t\033b");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "               ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_wstr_exp_nl)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_wstr(&child, 0, NULL, NULL, 0, L"a", L"\n");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_wstr_act_nl)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_wstr(&child, 0, NULL, NULL, 0, L"\n", L"a");
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_wstrn_null)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_wstrn(&child, 0, NULL, NULL, 0, NULL, NULL, 0);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	t_runner_free(&child);
	END;
}

static void record_wide_begin(wdst_t wdst)
{
	dst_t *events = wdst.priv;
	events->off += dputf(*events, "begin %zu\n", wdst.off);
}

static void record_wide_end(wdst_t wdst)
{
	dst_t *events = wdst.priv;
	events->off += dputf(*events, "end %zu\n", wdst.off);
}

static wdst_t record_wide_hooks(wdst_t wdst, dst_t *events)
{
	wdst.priv  = events;
	wdst.begin = record_wide_begin;
	wdst.end   = record_wide_end;
	return wdst;
}

TEST(t_expect_wstr_hooks)
{
	START;
	char log[128]	 = {0};
	dst_t events	 = DST_BUF(log);
	wchar_t wide[16] = {0};
	wdst_t wdst	 = record_wide_hooks(WDST_BUF(wide), &events);

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.wdst = wdst}, 0, NULL));
	t_expect_wstr(&child, 0, NULL, NULL, 0, L"A\t", L"B");
	EXPECT_STR(log, "begin 0\nend 1\nbegin 1\nend 4\n");
	EXPECT_EQ(memcmp(wide, L"BA\\t", sizeof(L"BA\\t")), 0);
	t_runner_free(&child);
	END;
}

TEST(t_expect_wstr)
{
	SSTART;
	RUN(t_expect_wstr_null);
	RUN(t_expect_wstr_passed);
	RUN(t_expect_wstr_empty);
	RUN(t_expect_wstr_same);
	RUN(t_expect_wstr_same_nl);
	RUN(t_expect_wstr_diff);
	RUN(t_expect_wstr_diff_nl);
	RUN(t_expect_wstr_diff_not_print);
	RUN(t_expect_wstr_exp_nl);
	RUN(t_expect_wstr_act_nl);
	RUN(t_expect_wstr_hooks);
	RUN(t_expect_wstrn_null);
	SEND;
}

TEST(t_expect_fail)
{
	START;

	char buf[1024] = {0};

	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(buf)}, 0, NULL));

	t_expect_fail(&child, 0, "FAIL");
	EXPECT_STR(buf, "│ " CR "FAIL" CW "\n");

	t_runner_free(&child);
	END;
}

TEST(t_expect_fstr)
{
	START;

	char buf[1024] = {0};

	char scratch[3];
	t_runner_t child;
	REQUIRE_OK(t_runner_init(
		&child, (t_runner_config_t){.dst = DST_BUF(buf), .scratch = scratch, .scratch_size = sizeof(scratch)}, 0, NULL));
	t_expect_fstr_start(&child, "aa", 2);
	EXPECT_EQ(t_fprintf(&child, "%s", "bb"), 2);
	int res = t_expect_fstr_end(&child, 0, NULL, NULL, 0);
	t_runner_free(&child);
	EXPECT_EQ(res, 1);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: aa" CW "\n"
		   "│ " CR "act:0: bb" CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_fstr_start_capacity)
{
	START;
	char scratch[2];
	char report[256] = {0};
	t_runner_t child;
	t_runner_config_t config = {.dst = DST_BUF(report), .scratch = scratch, .scratch_size = sizeof(scratch)};
	REQUIRE_OK(t_runner_init(&child, config, 0, NULL));

	t_expect_fstr_start(&child, "ab", 2);
	EXPECT_EQ(t_fprintf(&child, "a"), -1);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 1);
	EXPECT_NOT_NULL(strstr(report, "exceeded scratch capacity"));

	t_expect_fstr_start(&child, "a", 1);
	EXPECT_EQ(t_fprintf(&child, "a"), 1);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 0);
	t_runner_free(&child);
	END;
}

TEST(t_expect_fstr_allocation_failure)
{
	START;
	char *args[]	    = {"test", "selected"};
	alloc_probe_t probe = {0};
	alloc_t alloc	    = probe_allocator(&probe);
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.alloc = &alloc}, 2, args));

	probe.reject = 1;
	t_expect_fstr_start(&child, "x", 1);
	EXPECT_EQ(t_fprintf(&child, "x"), -1);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 1);
	EXPECT_EQ(probe.live, 1u);
	t_runner_free(&child);
	EXPECT_EQ(probe.live, 0u);
	EXPECT_EQ(probe.invalid, 0);
	END;
}

TEST(t_expect_fprintf_growth)
{
	START;
	char report[512]    = {0};
	char *args[]	    = {"test", "selected"};
	alloc_probe_t probe = {0};
	alloc_t alloc	    = probe_allocator(&probe);
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(report), .alloc = &alloc}, 2, args));
	filter_calls_t calls = {0};
	t_set_priv(&child, &calls);
	EXPECT_EQ(t_run_named(&child, test_t_filter_suite_count, "selected", 0), 0);

	t_expect_fstr_start(&child, "ab", 2);
	EXPECT_EQ(t_fprintf(&child, "ab"), 2);
	EXPECT_EQ(t_fprintf(&child, "%d:%s", 7, "end"), 5);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 1);
	EXPECT_NOT_NULL(strstr(report, "act:0: ab7:end"));
	EXPECT_EQ(probe.live, 2u);
	EXPECT_EQ(t_finish(&child), 0);
	t_runner_free(&child);
	EXPECT_EQ(probe.live, 0u);
	EXPECT_EQ(probe.invalid, 0);
	END;
}

TEST(t_expect_fprintf_growth_retry)
{
	START;
	char report[256]    = {0};
	alloc_probe_t probe = {0};
	alloc_t alloc	    = probe_allocator(&probe);
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.dst = DST_BUF(report), .alloc = &alloc}, 0, NULL));

	t_expect_fstr_start(&child, "a", 1);
	EXPECT_EQ(t_fprintf(&child, "a"), 1);
	probe.reject = 1;
	EXPECT_EQ(t_fprintf(&child, "b"), -1);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 1);
	EXPECT_NOT_NULL(strstr(report, "could not be written"));
	EXPECT_EQ(probe.live, 1u);

	probe.reject = 0;
	t_expect_fstr_start(&child, "abc", 3);
	EXPECT_EQ(t_fprintf(&child, "abc"), 3);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 0);
	t_runner_free(&child);
	EXPECT_EQ(probe.live, 0u);
	EXPECT_EQ(probe.invalid, 0);
	END;
}

TEST(t_expect_fprintf_without_resize)
{
	START;
	alloc_probe_t probe = {0};
	alloc_t alloc	    = {.alloc = probe_alloc, .priv = &probe};
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, (t_runner_config_t){.alloc = &alloc}, 0, NULL));

	t_expect_fstr_start(&child, "x", 1);
	EXPECT_EQ(t_fprintf(&child, "xy"), -1);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 1);

	t_expect_fstr_start(&child, "x", 1);
	EXPECT_EQ(t_fprintf(&child, "x"), 1);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 0);
	t_runner_free(&child);
	EXPECT_EQ(probe.calls, 1u);
	EXPECT_EQ(probe.live, 1u);
	END;
}

TEST(t_fprintf_fixed_scratch)
{
	START;
	char scratch[]	    = "____!";
	char *args[]	    = {"test", "selected"};
	char report[256]    = {0};
	alloc_probe_t probe = {0};
	alloc_t alloc	    = probe_allocator(&probe);
	t_runner_t child;
	t_runner_config_t config = {.dst = DST_BUF(report), .scratch = scratch, .scratch_size = 4, .alloc = &alloc};
	REQUIRE_OK(t_runner_init(&child, config, 2, args));

	t_expect_fstr_start(&child, "ab", 2);
	EXPECT_EQ(t_fprintf(&child, "a"), 1);
	EXPECT_EQ(t_fprintf(&child, "bc"), -1);
	EXPECT_EQ(t_fprintf(&child, "d"), -1);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 1);
	EXPECT_NOT_NULL(strstr(report, "exceeded scratch capacity"));

	t_expect_fstr_start(&child, "ab", 2);
	EXPECT_EQ(t_fprintf(&child, "a"), 1);
	EXPECT_EQ(t_fprintf(&child, "b"), 1);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 0);
	EXPECT_EQ(scratch[4], '!');
	t_runner_free(&child);
	EXPECT_EQ(probe.calls, 0u);
	EXPECT_EQ(probe.invalid, 0);
	END;
}

#ifdef C_LINUX
TEST(t_expect_fprintf_count_overflow)
{
	START;
	char scratch[8];
	char report[256] = {0};
	t_runner_t child;
	t_runner_config_t config = {.dst = DST_BUF(report), .scratch = scratch, .scratch_size = sizeof(scratch)};
	REQUIRE_OK(t_runner_init(&child, config, 0, NULL));

	t_expect_fstr_start(&child, "ok", 2);
	EXPECT_EQ(t_fprintf(&child, "ok"), 2);
	EXPECT_EQ(t_fprintf(&child, "%2147483648s", "x"), -1);
	EXPECT_EQ(t_fprintf(&child, "x"), -1);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 1);
	EXPECT_NOT_NULL(strstr(report, "could not be written"));

	t_expect_fstr_start(&child, "ok", 2);
	EXPECT_EQ(t_fprintf(&child, "ok"), 2);
	EXPECT_EQ(t_expect_fstr_end(&child, 0, NULL, NULL, 0), 0);
	t_runner_free(&child);
	END;
}
#endif

TEST(wide_failure)
{
	START;
	EXPECT_WSTR(L"a", L"b");
	END;
}

TEST(t_run_named_output)
{
	START;
	char report[512]	 = {0};
	char log[128]		 = {0};
	dst_t events		 = DST_BUF(log);
	wchar_t wide[16]	 = {0};
	wdst_t wdst		 = record_wide_hooks(WDST_BUF(wide), &events);
	t_runner_config_t config = {.dst = DST_BUF(report), .wdst = wdst};
	t_runner_t child;
	REQUIRE_OK(t_runner_init(&child, config, 0, NULL));

	EXPECT_EQ(t_run_named(&child, test_wide_failure, "quiet", 0), 1);
	EXPECT_STR(report, "");
	EXPECT_WSTR(wide, L"");
	EXPECT_STR(log, "");

	EXPECT_EQ(t_run_named(&child, test_wide_failure, "visible", 1), 1);
	EXPECT_NOT_NULL(strstr(report, "FAIL visible"));
	EXPECT_WSTR(wide, L"ba");
	EXPECT_STR(log, "begin 0\nend 1\nbegin 1\nend 2\n");
	EXPECT_EQ(child.failed, 2);
	t_runner_free(&child);
	END;
}

TEST(t_expect)
{
	SSTART;
	RUN(t_expect_ch);
	RUN(t_expect_g);
	RUN(t_expect_m);
	RUN(t_expect_p);
	RUN(t_expect_str);
	RUN(t_expect_wstr);
	RUN(t_expect_fail);
	RUN(t_expect_fstr);
	RUN(t_expect_fstr_start_capacity);
	RUN(t_expect_fstr_allocation_failure);
	RUN(t_expect_fprintf_growth);
	RUN(t_expect_fprintf_growth_retry);
	RUN(t_expect_fprintf_without_resize);
	RUN(t_fprintf_fixed_scratch);
#ifdef C_LINUX
	RUN(t_expect_fprintf_count_overflow);
#endif
	SEND;
}

typedef struct wanrn_s {
	int usused;
} want_t;

static want_t *warn_fn()
{
	return NULL;
}

TEST(t_warnings)
{
	START;

	EXPECT_EQ(1, 1);
	EXPECT_NULL(warn_fn());

	END;
}

TEST(ctest)
{
	SSTART;

	RUN(t_init_finish);
	RUN(t_init_args);
	RUN(t_init_allocator_retry);
	RUN(t_runner_free_default_heap);
	RUNP_NAMED(t_init_help, "short", "-h");
	RUNP_NAMED(t_init_help, "long", "--help");
	RUNP_NAMED(t_init_help_filter, "short_with_suffix", "-help");
	RUNP_NAMED(t_init_help_filter, "long_prefix", "--hel");
	RUNP_NAMED(t_init_help_filter, "long_with_suffix", "--helper");
	RUNP_NAMED(t_run_filter, "single", "t_filter_suite_count", 0, 0);
	RUNP_NAMED(t_run_filter, "suite", "t_filter_suite", 0, 1);
	RUNP_NAMED(t_run_filter, "suite_child", "t_filter_suite", 1, 0);
	RUN(t_run_filter_parent);
	RUN(t_run_named_output);
	RUN(t_leave_restores_parent_filter);
	RUN(t_priv);
	RUN(t_setup_teardown);
	RUNP_NAMED(t_require_ok, "success", 0, "PASS fixture_prerequisite");
	RUNP_NAMED(t_require_ok, "positive_status", 7, "probe_setup(probe) returned 7 (expected 0)");
	RUNP_NAMED(t_require_ok, "negative_status", -3, "probe_setup(probe) returned -3 (expected 0)");
	RUN(t_start_end);
	RUNP_NAMED(t_run_setup_failure, "cleanup_succeeds", 0);
	RUNP_NAMED(t_run_setup_failure, "cleanup_fails", 1);
	RUN(t_run_scoped_fixture);
	RUN(t_run_named_parameter_table);
	RUN(t_run_named_parameter_filter);
	RUN(t_end_failed_teardown);
	RUN(t_end_leak);
	RUN(t_cstart_cend);
	RUN(t_sstart);
	RUN(t_expect_values);
	RUNP_NAMED(t_send, "one_failure", 0, 1, "└─" CR "FAIL 1/1 TEST" CW "\n");
	RUNP_NAMED(t_send, "two_failures", 1, 2, "└─" CR "FAIL 2/3 TESTS" CW "\n");
	RUNP_NAMED(t_send, "one_pass", 1, 0, "└─" CG "PASS 1 TEST" CW "\n");
	RUNP_NAMED(t_send, "two_passes", 2, 0, "└─" CG "PASS 2 TESTS" CW "\n");
	RUN(t_check);
	RUN(t_expect);
	RUN(t_warnings);

	SEND;
}

int main(int argc, char **argv)
{
	c_print_init();
	t_runner_t runner;
	t_runner_config_t config = {.dst = DST_STD(), .wdst = WDST_STD()};
	int status		 = t_runner_init(&runner, config, argc, argv);
	if (status != 0) {
		return status < 0;
	}
	t_run(&runner, test_ctest, 1);
	int ret = t_finish(&runner);
	t_runner_free(&runner);
	return ret;
}
