#include "test_priv.h"
#include "type.h"

#include <memory.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CW "\033[0m"
#define CR "\033[0;31m"
#define CG "\033[0;32m"

TEST(t_init_finish)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();

	t_init(0, NULL);

	tdata_t tmp = {0};
	tmp.dst	    = DST_BUF(buf);

	t_set_data(tmp);
	EXPECT_EQ(t_finish(), 0);
	t_set_data(data);
	EXPECT_STR(buf, CG "PASS 0 TESTS" CW "\n");

	t_init(0, NULL);

	tmp.failed = 1;
	t_set_data(tmp);
	EXPECT_EQ(t_finish(), 1);
	t_set_data(data);
	EXPECT_STR(buf, CR "FAIL 1/1 TEST" CW "\n");

	END;
}

TEST(t_init_args)
{
	START;

	tdata_t data = t_get_data();
	tdata_t base = data;

	base.filter_argc	  = 0;
	base.filter_argv	  = NULL;
	base.filter_matched	  = NULL;
	base.scope.filter_run_all = 0;

	char *args[] = {"ctest", "missing"};

	t_set_data(base);
	EXPECT_EQ(t_init(2, args), 0);

	tdata_t tmp = t_get_data();
	EXPECT_EQ(tmp.filter_argc, 1);
	EXPECT_PTR(tmp.filter_argv, args + 1);
	EXPECT_NOT_NULL(tmp.filter_matched);

	free(tmp.buf);
	free(tmp.filter_matched);

	char *null_args[] = {"ctest", NULL};

	t_set_data(base);
	EXPECT_EQ(t_init(2, null_args), 0);

	tmp = t_get_data();
	EXPECT_EQ(tmp.filter_argc, 1);
	EXPECT_PTR(tmp.filter_argv, null_args + 1);
	EXPECT_NOT_NULL(tmp.filter_matched);

	free(tmp.buf);
	free(tmp.filter_matched);
	t_set_data(data);

	END;
}

TEST(t_init_help)
{
	START;

	char buf[512] = {0};
	char *args[]  = {"ctest", "-h"};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	EXPECT_EQ(t_init(2, args), 1);
	t_set_data(data);

	EXPECT_STR(buf,
		   "Usage: ctest [filter...]\n"
		   "\n"
		   "Options:\n"
		   "  -h, --help  Print this help message.\n"
		   "\n"
		   "Filters:\n"
		   "  Each filter selects tests or suites by name prefix.\n"
		   "  Selecting a suite runs all tests under that suite.\n");

	END;
}

static int empty_test(void)
{
	return 1;
}

TEST(t_run)
{
	START;

	tdata_t data = t_get_data();

	EXPECT_EQ(t_run(empty_test, 0), 1);
	EXPECT_EQ(t_run(empty_test, 1), 1);

	tdata_t tmp = t_get_data();

	t_set_data(data);
	EXPECT_EQ(data.dst.putv, tmp.dst.putv);
	EXPECT_EQ(data.wdst.wputv, tmp.wdst.wputv);

	END;
}

static int t_filter_calls;
static int t_filter_skips;

static int test_t_filter_suite_count(void)
{
	START;

	t_filter_calls++;

	END;
}

static int test_t_filter_suite_skip(void)
{
	START;

	t_filter_skips++;

	END;
}

TEST(t_filter_suite)
{
	SSTART;
	RUN(t_filter_suite_count);
	RUN(t_filter_suite_skip);
	SEND;
}

static void t_test_filter(int argc, char **argv)
{
	tdata_t data = t_get_data();

	if (data.filter_matched) {
		free(data.filter_matched);
	}

	data.filter_argc	  = argc;
	data.filter_argv	  = argv;
	data.filter_matched	  = NULL;
	data.scope.filter_run_all = 0;

	if (argc > 0) {
		data.filter_matched = calloc((size_t)argc, sizeof(*data.filter_matched));
	}

	t_set_data(data);
}

TEST(t_run_filter)
{
	START;

	tdata_t data = t_get_data();
	tdata_t tmp  = data;

	char buf[1024] = {0};
	char *args[]   = {"ctest", "t_filter_suite_count"};

	tmp.dst		   = DST_BUF(buf);
	tmp.passed	   = 0;
	tmp.failed	   = 0;
	tmp.depth	   = 0;
	tmp.filter_argc	   = 0;
	tmp.filter_argv	   = NULL;
	tmp.filter_matched = NULL;

	t_filter_calls = 0;
	t_filter_skips = 0;
	t_set_data(tmp);
	t_test_filter(1, args + 1);

	EXPECT_EQ(t_run_named(test_t_filter_suite_count, "t_filter_suite_count", 1), 0);
	EXPECT_EQ(t_filter_calls, 1);
	EXPECT_EQ(t_run_named(test_t_filter_suite_count, "empty", 1), -1);
	EXPECT_EQ(t_filter_calls, 1);
	EXPECT_EQ(t_filter_skips, 0);
	EXPECT_STR(buf, "├─" CG "PASS t_filter_suite_count" CW "\n");

	t_test_filter(0, NULL);
	t_set_data(data);

	END;
}

TEST(t_run_filter_suite)
{
	START;

	tdata_t data = t_get_data();
	tdata_t tmp  = data;

	char buf[1024] = {0};
	char *args[]   = {"ctest", "t_filter_suite"};

	tmp.dst			 = DST_BUF(buf);
	tmp.passed		 = 0;
	tmp.failed		 = 0;
	tmp.depth		 = 0;
	tmp.filter_argc		 = 0;
	tmp.filter_argv		 = NULL;
	tmp.filter_matched	 = NULL;
	tmp.scope.filter_run_all = 0;

	t_filter_calls = 0;
	t_filter_skips = 0;
	t_set_data(tmp);
	t_test_filter(1, args + 1);

	EXPECT_EQ(t_run_named(test_t_filter_suite, "t_filter_suite", 1), 0);
	EXPECT_EQ(t_filter_calls, 1);
	EXPECT_EQ(t_filter_skips, 1);
	EXPECT_STR(buf,
		   "├─t_filter_suite\n"
		   "│ ├─" CG "PASS t_filter_suite_count" CW "\n"
		   "│ ├─" CG "PASS t_filter_suite_skip" CW "\n"
		   "│ └─" CG "PASS 2 TESTS" CW "\n");

	t_test_filter(0, NULL);
	t_set_data(data);

	END;
}

TEST(t_run_filter_suite_child)
{
	START;

	tdata_t data = t_get_data();
	tdata_t tmp  = data;

	char buf[1024] = {0};
	char *args[]   = {"ctest", "t_filter_suite", "t_filter_suite_count"};

	tmp.dst			 = DST_BUF(buf);
	tmp.passed		 = 0;
	tmp.failed		 = 0;
	tmp.depth		 = 0;
	tmp.filter_argc		 = 0;
	tmp.filter_argv		 = NULL;
	tmp.filter_matched	 = NULL;
	tmp.scope.filter_run_all = 0;

	t_filter_calls = 0;
	t_filter_skips = 0;
	t_set_data(tmp);
	t_test_filter(2, args + 1);

	EXPECT_EQ(t_run_named(test_t_filter_suite, "t_filter_suite", 1), 0);
	EXPECT_EQ(t_filter_calls, 1);
	EXPECT_EQ(t_filter_skips, 0);
	tmp = t_get_data();
	EXPECT_EQ(tmp.filter_matched[0], 1);
	EXPECT_EQ(tmp.filter_matched[1], 1);
	EXPECT_STR(buf,
		   "├─t_filter_suite\n"
		   "│ ├─" CG "PASS t_filter_suite_count" CW "\n"
		   "│ └─" CG "PASS 1 TEST" CW "\n");

	t_test_filter(0, NULL);
	t_set_data(data);

	END;
}

TEST(t_run_filter_parent)
{
	START;

	tdata_t data = t_get_data();
	tdata_t tmp  = data;

	char *args[] = {"ctest", "parent_child"};

	tmp.passed		 = 0;
	tmp.failed		 = 0;
	tmp.depth		 = 0;
	tmp.filter_argc		 = 0;
	tmp.filter_argv		 = NULL;
	tmp.filter_matched	 = NULL;
	tmp.scope.filter_run_all = 0;

	t_filter_calls = 0;
	t_set_data(tmp);
	t_test_filter(1, args + 1);

	EXPECT_EQ(t_run_named(test_t_filter_suite_count, "parent", 0), 0);
	EXPECT_EQ(t_run_named(test_t_filter_suite_count, "other", 0), -1);
	EXPECT_EQ(t_filter_calls, 1);
	tmp = t_get_data();
	EXPECT_EQ(tmp.filter_matched[0], 0);

	t_test_filter(0, NULL);
	t_set_data(data);

	END;
}

TEST(t_leave_restores_parent_filter)
{
	START;
	tdata_t saved	= t_get_data();
	char *filters[] = {"selected"};
	char matched	= 0;
	t_set_data((tdata_t){.filter_argc = 1, .filter_argv = filters, .filter_matched = &matched});

	int parent = t_enter("selected");
	int child  = t_enter("child");
	t_leave(child);
	int sibling = t_enter("sibling");
	t_leave(sibling);
	t_leave(parent);
	int outside = t_enter("outside");
	t_set_data(saved);

	EXPECT_EQ(parent, 0);
	EXPECT_EQ(child, 1);
	EXPECT_EQ(sibling, 1);
	EXPECT_EQ(outside, -1);
	END;
}

TEST(t_leave_skipped_case)
{
	START;
	tdata_t saved	= t_get_data();
	char *filters[] = {"selected"};
	char matched	= 0;
	t_set_data((tdata_t){.filter_argc = 1, .filter_argv = filters, .filter_matched = &matched});

	int skipped = t_enter("other");
	t_leave(skipped);
	int selected = t_enter("selected");
	t_set_data(saved);

	EXPECT_EQ(skipped, -1);
	EXPECT_EQ(selected, 0);
	END;
}

TEST(t_filter_finish_unmatched)
{
	START;

	tdata_t data = t_get_data();
	tdata_t tmp  = data;

	char buf[1024] = {0};
	char *args[]   = {"ctest", "missing"};

	tmp.dst			 = DST_BUF(buf);
	tmp.passed		 = 0;
	tmp.failed		 = 0;
	tmp.depth		 = 0;
	tmp.buf			 = malloc(tmp.buf_size);
	tmp.filter_argc		 = 0;
	tmp.filter_argv		 = NULL;
	tmp.filter_matched	 = NULL;
	tmp.scope.filter_run_all = 0;

	t_set_data(tmp);
	t_test_filter(1, args + 1);
	EXPECT_EQ(t_finish(), 1);
	t_set_data(data);

	EXPECT_STR(buf, CR "FAIL filter 'missing' matched no tests" CW "\n" CR "FAIL 1/1 TEST" CW "\n");

	END;
}

TEST(t_priv)
{
	START;

	tdata_t data = t_get_data();

	int a = 0;
	t_set_priv(&a);
	EXPECT_PTR(t_get_priv(), &a);

	t_set_data(data);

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

	tdata_t data = t_get_data();

	tdata_t tmp = {0};
	t_set_data(tmp);

	t_setup(setup);
	t_teardown(teardown);

	t_start();
	t_end(0, "", "", 0);

	t_set_data(data);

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
	fixture_probe_t *probe = t_get_priv();
	REQUIRE_OK(probe_setup(probe));
	probe->bodies++;
	END;
}

TESTP(t_require_ok, int status, const char *diagnostic)
{
	START;
	tdata_t saved	      = t_get_data();
	char report[512]      = {0};
	fixture_probe_t probe = {.setup_result = status};
	t_set_data((tdata_t){.dst = DST_BUF(report)});
	t_set_fixture((t_fixture_t){.teardown = probe_teardown, .priv = &probe});
	int result  = t_run(test_fixture_prerequisite, 1);
	tdata_t run = t_get_data();
	t_set_data(saved);

	EXPECT_EQ(probe.setups, 1);
	EXPECT_EQ(probe.bodies, status == 0);
	EXPECT_EQ(probe.teardowns, 1);
	EXPECT_EQ(result, status != 0);
	EXPECT_EQ(run.failed, status != 0);
	EXPECT_EQ(run.passed, status == 0);
	EXPECT_NOT_NULL(strstr(report, diagnostic));
	END;
}

TESTP(fixture_parameter, int fail)
{
	START;
	fixture_probe_t *probe = t_get_priv();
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
	tdata_t saved	      = t_get_data();
	char report[512]      = {0};
	fixture_probe_t probe = {.setup_result = 1, .teardown_result = teardown_result};
	char *filters[]	      = {"fixture_parameter_lf"};
	char matched	      = 0;
	t_set_data((tdata_t){.dst = DST_BUF(report), .filter_argc = 1, .filter_argv = filters, .filter_matched = &matched});
	t_set_fixture((t_fixture_t){.setup = probe_setup, .teardown = probe_teardown, .priv = &probe});
	int result  = t_run(test_fixture_parameters, 1);
	tdata_t run = t_get_data();
	t_set_data(saved);

	EXPECT_EQ(result, 1);
	EXPECT_EQ(probe.setups, 1);
	EXPECT_EQ(probe.bodies, 0);
	EXPECT_EQ(probe.teardowns, 1);
	EXPECT_EQ(run.failed, 1);
	EXPECT_EQ(run.passed, 0);
	EXPECT_NOT_NULL(strstr(report, "FAIL fixture_parameter_lf"));
	EXPECT_NOT_NULL(strstr(report, "setup failed"));
	EXPECT_EQ(strstr(report, "teardown failed") != NULL, teardown_result);
	END;
}

TEST(fixture_child)
{
	SSTART;
	fixture_probe_t *parent = t_get_priv();
	t_set_fixture((t_fixture_t){.teardown = probe_teardown, .priv = parent->child});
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
	tdata_t saved	       = t_get_data();
	char report[1024]      = {0};
	fixture_probe_t child  = {0};
	fixture_probe_t parent = {.child = &child};
	t_set_data((tdata_t){.dst = DST_BUF(report)});
	t_set_fixture((t_fixture_t){.setup = probe_setup, .teardown = probe_teardown, .priv = &parent});
	int result  = t_run(test_fixture_parent, 1);
	tdata_t run = t_get_data();
	t_set_data(saved);

	EXPECT_EQ(result, 1);
	EXPECT_EQ(parent.setups, 2);
	EXPECT_EQ(parent.bodies, 2);
	EXPECT_EQ(parent.teardowns, 2);
	EXPECT_EQ(child.setups, 0);
	EXPECT_EQ(child.bodies, 1);
	EXPECT_EQ(child.teardowns, 1);
	EXPECT_EQ(run.failed, 1);
	EXPECT_EQ(run.passed, 2);
	EXPECT_NOT_NULL(strstr(report, "PASS fixture_parameter_before"));
	EXPECT_NOT_NULL(strstr(report, "FAIL fixture_parameter_child"));
	EXPECT_NOT_NULL(strstr(report, "PASS fixture_parameter_after"));
	END;
}

TEST(t_run_named_parameter_table)
{
	START;
	tdata_t saved	      = t_get_data();
	char report[512]      = {0};
	fixture_probe_t probe = {0};
	t_set_data((tdata_t){.dst = DST_BUF(report)});
	t_set_fixture((t_fixture_t){.setup = probe_setup, .teardown = probe_teardown, .priv = &probe});
	int result  = t_run(test_fixture_parameters, 1);
	tdata_t run = t_get_data();
	t_set_data(saved);

	EXPECT_EQ(result, 1);
	EXPECT_EQ(probe.setups, 2);
	EXPECT_EQ(probe.bodies, 2);
	EXPECT_EQ(probe.teardowns, 2);
	EXPECT_EQ(run.passed, 1);
	EXPECT_EQ(run.failed, 1);
	EXPECT_NOT_NULL(strstr(report, "PASS fixture_parameter_lf"));
	EXPECT_NOT_NULL(strstr(report, "FAIL fixture_parameter_crlf"));
	END;
}

TEST(t_run_named_parameter_filter)
{
	START;
	tdata_t saved	      = t_get_data();
	char report[512]      = {0};
	fixture_probe_t probe = {0};
	char *filters[]	      = {"fixture_parameter", "fixture_parameter_crlf"};
	char matched[2]	      = {0};
	t_set_data((tdata_t){.dst = DST_BUF(report), .filter_argc = 2, .filter_argv = filters, .filter_matched = matched});
	t_set_fixture((t_fixture_t){.setup = probe_setup, .teardown = probe_teardown, .priv = &probe});
	int result = t_run(test_fixture_parameters, 1);
	t_set_data(saved);

	EXPECT_EQ(result, 1);
	EXPECT_EQ(matched[0], 1);
	EXPECT_EQ(matched[1], 1);
	EXPECT_EQ(probe.setups, 1);
	EXPECT_EQ(probe.bodies, 1);
	EXPECT_EQ(probe.teardowns, 1);
	EXPECT_NOT_NULL(strstr(report, "FAIL fixture_parameter_crlf"));
	EXPECT_NULL(strstr(report, "fixture_parameter_lf"));
	END;
}

TEST(t_start_end)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	int res;

	tmp.dst.off = 0;
	t_set_data(tmp);
	t_start();
	res = t_end(1, "file", "test_func", 0);
	t_set_data(data);
	EXPECT_EQ(res, 0);
	EXPECT_STR(buf, "├─" CG "PASS func" CW "\n");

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
	char buf[256] = {0};
	tdata_t data  = t_get_data();
	tdata_t tmp   = {.dst = DST_BUF(buf), .scope.fixture.teardown = fail_teardown};
	t_set_data(tmp);
	int result = t_end(1, "file", "test_func", 0);
	tmp	   = t_get_data();
	t_set_data(data);
	EXPECT_EQ(result, 1);
	EXPECT_EQ(tmp.failed, 1);
	EXPECT_EQ(tmp.passed, 0);
	END;
}

TEST(t_end_leak)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = data;
	tmp.dst	     = DST_BUF(buf);
	tmp.depth    = 1;
	tmp.mem -= 1;
	tmp.scope.name = NULL;
	t_set_data(tmp);

	int res;

	res = t_end(1, "file", "test_func", 0);

	t_set_data(data);
	EXPECT_EQ(res, 1);
	EXPECT_STR(buf,
		   "│ ├─" CR "LEAK func" CW "\n"
		   "│ │ " CR "file:0: 1 B" CW "\n");

	END;
}

TEST(t_cstart_cend)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	int res;

	t_set_data(tmp);
	t_cstart();
	res = t_cend(1, "func");
	t_set_data(data);
	EXPECT_EQ(res, 0);
	EXPECT_STR(buf, "");

	t_set_data(tmp);
	t_cstart();
	res = t_cend(0, "func");
	t_set_data(data);
	EXPECT_EQ(res, 1);
	EXPECT_STR(buf, "");

	END;
}

TEST(t_sstart)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);
	tmp.depth    = 1;

	t_set_data(tmp);
	t_sstart("test_func");
	t_set_data(data);

	EXPECT_STR(buf, "│ ├─func\n");

	END;
}

TEST(t_send)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	int res;

	t_set_data(tmp);
	res = t_send(0, 1);
	t_set_data(data);
	EXPECT_EQ(res, 1);
	EXPECT_STR(buf, "└─" CR "FAIL 1/1 TEST" CW "\n");

	t_set_data(tmp);
	res = t_send(1, 2);
	t_set_data(data);
	EXPECT_EQ(res, 1);
	EXPECT_STR(buf, "└─" CR "FAIL 2/3 TESTS" CW "\n");

	t_set_data(tmp);
	res = t_send(1, 0);
	t_set_data(data);
	EXPECT_EQ(res, 0);
	EXPECT_STR(buf, "└─" CG "PASS 1 TEST" CW "\n");

	t_set_data(tmp);
	res = t_send(2, 0);
	t_set_data(data);
	EXPECT_EQ(res, 0);
	EXPECT_STR(buf, "└─" CG "PASS 2 TESTS" CW "\n");

	END;
}

TEST(t_expect_values)
{
	START;

	tdata_t tdata = t_get_data();

	t_set_dst(DST_NONE());
	t_set_wdst(WDST_NONE());

	t_expect_g(1, __FILE__, __func__, __LINE__, "", 2, "", 0, "==");
	t_expect_g(1, __FILE__, __func__, __LINE__, "", 4, "", 3, "==");
	t_expect_g(1, __FILE__, __func__, __LINE__, "", 8, "", 7, "==");
	t_expect_g(1, __FILE__, __func__, __LINE__, "", 7, "", 7, "==");

	t_set_data(tdata);

	END;
}

TEST(t_set_print)
{
	START;

	tdata_t tdata = t_get_data();

	t_set_dst(DST_NONE());
	t_set_wdst(WDST_NONE());

	t_set_data(tdata);
	_passed = 1;

	END;
}

TEST(t_finish)
{
	START;

	tdata_t tdata = t_get_data();
	tdata_t tmp   = tdata;

	tmp.dst			 = DST_NONE();
	tmp.wdst		 = WDST_NONE();
	tmp.filter_argc		 = 0;
	tmp.filter_argv		 = NULL;
	tmp.filter_matched	 = NULL;
	tmp.scope.filter_run_all = 0;

	tmp.failed = 1;
	tmp.buf	   = malloc(tmp.buf_size);
	t_set_data(tmp);
	t_finish();

	tmp.failed = 0;
	tmp.buf	   = malloc(tmp.buf_size);
	t_set_data(tmp);
	t_finish();

	t_set_data(tdata);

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

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_ch(0, NULL, NULL, 0, "check");
	t_set_data(data);
	EXPECT_STR(buf, "│ " CR "check" CW "\n");
	END;
}

TEST(t_expect_g)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_g(0, NULL, NULL, 0, NULL, 0, NULL, 0, "==", 0, 1);
	t_set_data(data);
	EXPECT_STR(buf, "│ " CR "(null) == (null) (0 == 1)" CW "\n");

	t_set_data(tmp);
	t_expect_g(0, NULL, NULL, 0, NULL, 1, NULL, 1, "==", U8_MIN, U8_MAX);
	t_set_data(data);
	EXPECT_STR(buf, "│ " CR "(null) == (null) (00000000 == 11111111)" CW "\n");

	t_set_data(tmp);
	t_expect_g(0, NULL, NULL, 0, NULL, 2, NULL, 2, "==", U16_MIN, U16_MAX);
	t_set_data(data);
	EXPECT_STR(buf, "│ " CR "(null) == (null) (0000 == FFFF)" CW "\n");

	t_set_data(tmp);
	t_expect_g(0, NULL, NULL, 0, NULL, 3, NULL, 3, "==", 0, 0);
	t_set_data(data);
	EXPECT_STR(buf, "│ " CR "(null) == (null) (Unsupported type of size: 3)" CW "\n");

	t_set_data(tmp);
	t_expect_g(0, NULL, NULL, 0, NULL, 4, NULL, 4, "==", U32_MIN, U32_MAX);
	t_set_data(data);
	EXPECT_STR(buf, "│ " CR "(null) == (null) (00000000 == FFFFFFFF)" CW "\n");

	t_set_data(tmp);
	t_expect_g(0, NULL, NULL, 0, NULL, 8, NULL, 8, "==", U64_MIN, U64_MAX);
	t_set_data(data);
	EXPECT_STR(buf, "│ " CR "(null) == (null) (0000000000000000 == FFFFFFFFFFFFFFFF)" CW "\n");

	END;
}

TEST(t_expect_m)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_m(0, NULL, NULL, 0, NULL, 0, NULL, 0, 0, "==", 0, 1);
	t_set_data(data);
	EXPECT_STR(buf, "│ " CR "(null) == (null) (0 == 1) & 00000000" CW "\n");

	END;
}

TEST(t_expect_p)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_p(0, NULL, NULL, 0, NULL, NULL, "==", (void *)1, NULL);
	t_set_data(data);
	EXPECT_STR(buf, "│ " CR "(null) == (null) (0000000000000001 == 0000000000000000)" CW "\n");

	END;
}

TEST(t_expect_str_null)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_str(0, NULL, NULL, 0, NULL, NULL);
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");
	END;
}

TEST(t_expect_str_passed)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);
	tmp.depth    = 1;

	t_set_data(tmp);
	t_expect_str(1, "file", "test_func", 0, NULL, NULL);
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ ├─" CR "FAIL func" CW "\n"
		   "│ │ " CR "file:0: " CW "\n"
		   "│ │ " CR "exp:0: " CW "\n"
		   "│ │ " CR "act:0: " CW "\n"
		   "│ │ " CR "       ^" CW "\n");
	END;
}

TEST(t_expect_str_empty)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_str(0, NULL, NULL, 0, "", "");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_str_same)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_str(0, NULL, NULL, 0, "a", "a");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: a" CW "\n"
		   "│ " CR "act:0: a" CW "\n"
		   "│ " CR "        ^" CW "\n");

	END;
}

TEST(t_expect_str_same_nl)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_str(0, NULL, NULL, 0, "\n", "\n");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:1: " CW "\n"
		   "│ " CR "act:1: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_str_diff)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_str(0, NULL, NULL, 0, "a", "b");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: b" CW "\n"
		   "│ " CR "act:0: a" CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_str_diff_nl)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_str(0, NULL, NULL, 0, "a\na", "b\na");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: b\\n" CW "\n"
		   "│ " CR "act:0: a\\n" CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_str_diff_not_print)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_str(0, NULL, NULL, 0, "\r\t\033a", "\r\t\033b");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: \\r\\t\\033b" CW "\n"
		   "│ " CR "act:0: \\r\\t\\033a" CW "\n"
		   "│ " CR "               ^" CW "\n");

	END;
}

TEST(t_expect_str_exp_nl)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_str(0, NULL, NULL, 0, "a", "b\na");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: b\\n" CW "\n"
		   "│ " CR "act:0: a" CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_str_act_nl)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_str(0, NULL, NULL, 0, "b\na", "a");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: a" CW "\n"
		   "│ " CR "act:0: b\\n" CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_strn_null)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_strn(0, NULL, NULL, 0, NULL, NULL, 0);
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_fmt_null)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	unsigned int u = 0;

	t_set_data(tmp);
	t_expect_fmt(0, NULL, NULL, 0, "%u", &u);
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: %u" CW "\n"
		   "│ " CR "       ^" CW "\n");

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

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstr(0, NULL, NULL, 0, NULL, NULL);
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_wstr_passed)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstr(1, "file", "test_func", 0, NULL, NULL);
	t_set_data(data);
	EXPECT_STR(buf,
		   "├─" CR "FAIL func" CW "\n"
		   "│ " CR "file:0: " CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");
	END;
}

TEST(t_expect_wstr_empty)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstr(0, NULL, NULL, 0, L"", L"");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_wstr_same)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstr(0, NULL, NULL, 0, L"a", L"a");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "        ^" CW "\n");

	END;
}

TEST(t_expect_wstr_same_nl)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstr(0, NULL, NULL, 0, L"\n", L"\n");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:1: " CW "\n"
		   "│ " CR "act:1: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_wstr_diff)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstr(0, NULL, NULL, 0, L"a", L"b");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_wstr_diff_nl)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstr(0, NULL, NULL, 0, L"a\na", L"b\na");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_wstr_diff_not_print)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstr(0, NULL, NULL, 0, L"\r\t\033a", L"\r\t\033b");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "               ^" CW "\n");

	END;
}

TEST(t_expect_wstr_exp_nl)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstr(0, NULL, NULL, 0, L"a", L"\n");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_wstr_act_nl)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstr(0, NULL, NULL, 0, L"\n", L"a");
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

	END;
}

TEST(t_expect_wstrn_null)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_wstrn(0, NULL, NULL, 0, NULL, NULL, 0);
	t_set_data(data);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: " CW "\n"
		   "│ " CR "act:0: " CW "\n"
		   "│ " CR "       ^" CW "\n");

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
	RUN(t_expect_wstrn_null);
	SEND;
}

TEST(t_expect_fail)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);

	t_set_data(tmp);
	t_expect_fail(0, "FAIL");
	t_set_data(data);
	EXPECT_STR(buf, "│ " CR "FAIL" CW "\n");

	END;
}

TEST(t_expect_fstr)
{
	START;

	char buf[1024] = {0};

	tdata_t data = t_get_data();
	tdata_t tmp  = {0};
	tmp.dst	     = DST_BUF(buf);
	tmp.buf	     = malloc(1);
	tmp.buf_size = 1;
	tmp.buf_len  = 0;

	t_set_data(tmp);
	t_expect_fstr_start("aa", 2);
	EXPECT_EQ(t_fprintf(NULL, "%s", "bb"), 2);
	int res = t_expect_fstr_end(0, NULL, NULL, 0);

	tmp = t_get_data();
	free(tmp.buf);

	t_set_data(data);
	EXPECT_EQ(res, 1);
	EXPECT_STR(buf,
		   "│ " CR CW "\n"
		   "│ " CR "exp:0: aa" CW "\n"
		   "│ " CR "act:0: bb" CW "\n"
		   "│ " CR "       ^" CW "\n");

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
	RUN(t_init_help);
	RUN(t_run);
	RUN(t_run_filter);
	RUN(t_run_filter_suite);
	RUN(t_run_filter_suite_child);
	RUN(t_run_filter_parent);
	RUN(t_leave_restores_parent_filter);
	RUN(t_leave_skipped_case);
	RUN(t_filter_finish_unmatched);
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
	RUN(t_send);
	RUN(t_expect_values);
	RUN(t_set_print);
	RUN(t_send);
	RUN(t_finish);
	RUN(t_check);
	RUN(t_expect);
	RUN(t_warnings);

	SEND;
}

int main(int argc, char **argv)
{
	c_print_init();
	if (t_init(argc, argv)) {
		return 0;
	}
	t_run(test_ctest, 1);
	return t_finish();
}
