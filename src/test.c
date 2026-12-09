#include "test.h"

#include "platform.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#if defined(C_WIN)
	#define vsscanf vsscanf_s
#endif

#define BYTE_TO_BIN_PATTERN "%c%c%c%c%c%c%c%c"
#define PTR_HEX_WIDTH	    16

#define TEST_PREFIX "test_"

// clang-format off
#define BYTE_TO_BIN(byte)  \
  (byte & 0x80 ? '1' : '0'), \
  (byte & 0x40 ? '1' : '0'), \
  (byte & 0x20 ? '1' : '0'), \
  (byte & 0x10 ? '1' : '0'), \
  (byte & 0x08 ? '1' : '0'), \
  (byte & 0x04 ? '1' : '0'), \
  (byte & 0x02 ? '1' : '0'), \
  (byte & 0x01 ? '1' : '0')
// clang-format on

static size_t t_printv(t_runner_t *runner, const char *fmt, va_list args)
{
	size_t off = runner->dst.off;
	runner->dst.off += dputv(runner->dst, fmt, args);
	return runner->dst.off - off;
}

static size_t t_printf(t_runner_t *runner, const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	size_t ret = t_printv(runner, fmt, args);
	va_end(args);
	return ret;
}

static size_t t_wprintv(t_runner_t *runner, const wchar_t *fmt, va_list args)
{
	size_t off = runner->wdst.off;
	runner->wdst.off += wdputv(runner->wdst, fmt, args);
	return runner->wdst.off - off;
}

static size_t t_wprintf(t_runner_t *runner, const wchar_t *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	size_t ret = t_wprintv(runner, fmt, args);
	va_end(args);
	return ret;
}

void t_set_fixture(t_runner_t *runner, t_fixture_t fixture)
{
	runner->scope.fixture = fixture;
}

void t_set_priv(t_runner_t *runner, void *priv)
{
	runner->scope.fixture.priv = priv;
}

void t_setup(t_runner_t *runner, setup_fn setup)
{
	runner->scope.fixture.setup = setup;
}

void t_teardown(t_runner_t *runner, teardown_fn teardown)
{
	runner->scope.fixture.teardown = teardown;
}

dst_t t_set_dst(t_runner_t *runner, dst_t dst)
{
	dst_t cur   = runner->dst;
	runner->dst = dst;
	return cur;
}

wdst_t t_set_wdst(t_runner_t *runner, wdst_t dst)
{
	wdst_t cur   = runner->wdst;
	runner->wdst = dst;
	return cur;
}

void *t_get_priv(t_runner_t *runner)
{
	return runner->scope.fixture.priv;
}

static inline int pur(t_runner_t *runner)
{
	t_printf(runner, "└─");
	return 2;
}

static inline int pv(t_runner_t *runner)
{
	t_printf(runner, "│ ");
	return 2;
}

static inline int pvr(t_runner_t *runner)
{
	t_printf(runner, "├─");
	return 2;
}

static void *t_alloc(alloc_t *alloc, size_t size)
{
	return alloc ? alloc_alloc(alloc, size) : malloc(size);
}

static void t_free(alloc_t *alloc, void *ptr, size_t size)
{
	if (ptr == NULL) {
		return;
	}

	if (alloc) {
		alloc_free(alloc, ptr, size);
	} else {
		free(ptr);
	}
}

int t_runner_init(t_runner_t *runner, t_runner_config_t config, int argc, char *const *argv)
{
	*runner = (t_runner_t){0};
	if (argc < 0 || (argc > 0 && argv == NULL) || (config.scratch_size && config.scratch == NULL)) {
		return -1;
	}

	if (!config.scratch && config.alloc && config.alloc->alloc == NULL) {
		return -1;
	}

	for (int i = 1; i < argc; i++) {
		if (argv[i] == NULL) {
			return -1;
		}
		if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
			const char *program = argv[0] ? argv[0] : "test";

			dputf(config.dst,
			      "Usage: %s [filter...]\n"
			      "\n"
			      "Options:\n"
			      "  -h, --help  Print this help message.\n"
			      "\n"
			      "Filters:\n"
			      "  Each filter selects tests or suites by name prefix.\n"
			      "  Selecting a suite runs all tests under that suite.\n",
			      program);

			return 1;
		}
	}

	size_t filters = argc > 1 ? (size_t)(argc - 1) : 0;
	if (config.scratch && config.scratch_size < filters) {
		return -1;
	}

	char *matched = config.scratch;
	if (filters) {
		if (matched == NULL) {
			matched = t_alloc(config.alloc, filters);
			if (matched == NULL) {
				return -1;
			}
		}
		memset(matched, 0, filters);
	}

	*runner = (t_runner_t){
		.dst		= config.dst,
		.wdst		= config.wdst,
		.depth		= -1,
		.filter_argc	= (int)filters,
		.filter_argv	= filters ? argv + 1 : NULL,
		.filter_matched = matched,
		.fixed_scratch	= config.scratch != NULL,
		.buf		= config.scratch ? config.scratch + filters : NULL,
		.buf_size	= config.scratch ? config.scratch_size - filters : 0,
		.alloc		= config.alloc,
	};

	return 0;
}

void t_runner_free(t_runner_t *runner)
{
	if (!runner->fixed_scratch) {
		t_free(runner->alloc, runner->buf, runner->buf_size);
		t_free(runner->alloc, runner->filter_matched, (size_t)runner->filter_argc);
	}
	*runner = (t_runner_t){0};
}

static size_t t_strlen(const char *str)
{
	size_t len = 0;
	while (*str++) {
		len++;
	}
	return len;
}

typedef enum {
	FILTER_NONE,
	FILTER_PREFIX,
	FILTER_EXACT,
	FILTER_CHILD,
} filter_match_t;

static filter_match_t t_match_filter(const char *name, const char *label, const char *filter)
{
	for (;;) {
		while (*name && *name == *filter) {
			name++;
			filter++;
		}
		if (!*filter) {
			return *name || label ? FILTER_PREFIX : FILTER_EXACT;
		}
		if (*name || *filter != '_') {
			return FILTER_NONE;
		}
		if (label == NULL) {
			return FILTER_CHILD;
		}
		name  = label;
		label = NULL;
		filter++;
	}
}

static int t_filter_has_child(t_runner_t *runner, int index)
{
	for (int i = 0; i < runner->filter_argc; i++) {
		if (t_match_filter(runner->filter_argv[index], NULL, runner->filter_argv[i]) == FILTER_CHILD) {
			return 1;
		}
	}
	return 0;
}

int t_finish(t_runner_t *runner)
{
	unsigned long long failed = runner->failed;
	for (int i = 0; i < runner->filter_argc; i++) {
		if (!runner->filter_matched[i]) {
			t_printf(runner, "\033[0;31mFAIL filter '%s' matched no tests\033[0m\n", runner->filter_argv[i]);
			failed++;
		}
	}

	if (failed == 0) {
		t_printf(runner, "\033[0;32mPASS %llu %s\033[0m\n", runner->passed, runner->passed == 1 ? "TEST" : "TESTS");
	} else {
		t_printf(runner, "\033[0;31mFAIL %llu/%llu %s\033[0m\n", failed, failed + runner->passed, failed == 1 ? "TEST" : "TESTS");
	}

	return (int)failed;
}

static int t_enter_case(t_runner_t *runner, const char *name, const char *label)
{
	int state = runner->scope.filter_run_all;
	if (runner->filter_argc == 0 || name == NULL) {
		return state;
	}

	int run = state;
	for (int i = 0; i < runner->filter_argc; i++) {
		filter_match_t match = t_match_filter(name, label, runner->filter_argv[i]);
		if (match == FILTER_PREFIX || match == FILTER_EXACT) {
			runner->filter_matched[i] = 1;
			if (!t_filter_has_child(runner, i)) {
				runner->scope.filter_run_all = 1;
				run			     = 1;
			} else if (match == FILTER_EXACT) {
				run = 1;
			}
		} else if (match == FILTER_CHILD) {
			run = 1;
		}
	}
	return run ? state : -1;
}

int t_enter(t_runner_t *runner, const char *name)
{
	return t_enter_case(runner, name, NULL);
}

void t_leave(t_runner_t *runner, int state)
{
	if (state >= 0) {
		runner->scope.filter_run_all = state;
	}
}

int t_scope_enter(t_runner_t *runner, t_scope_t *saved, const char *name, const char *label)
{
	*saved = runner->scope;
	if (t_enter_case(runner, name, label) < 0) {
		return 0;
	}

	runner->scope.name  = name;
	runner->scope.label = label;
	return 1;
}

void t_scope_leave(t_runner_t *runner, const t_scope_t *saved)
{
	runner->scope = *saved;
}

int t_run_named(t_runner_t *runner, test_fn fn, const char *name, int print)
{
	dst_t dst   = {0};
	wdst_t wdst = {0};

	t_scope_t saved;
	if (!t_scope_enter(runner, &saved, name, NULL)) {
		return -1;
	}

	if (print == 0) {
		dst  = t_set_dst(runner, DST_NONE());
		wdst = t_set_wdst(runner, WDST_NONE());
	}

	mem_stats_scope_t stats_scope;
	mem_stats_scope_enter(&stats_scope, &runner->mem_stats);
	size_t mem  = runner->mem;
	int ret	    = fn(runner);
	runner->mem = mem;
	mem_stats_scope_leave(&stats_scope);

	t_scope_leave(runner, &saved);

	if (print == 0) {
		t_set_dst(runner, dst);
		t_set_wdst(runner, wdst);
	}

	return ret;
}

int t_run(t_runner_t *runner, test_fn fn, int print)
{
	return t_run_named(runner, fn, NULL, print);
}

int t_start(t_runner_t *runner)
{
	runner->mem = runner->mem_stats.mem;

	return runner->scope.fixture.setup ? runner->scope.fixture.setup(runner->scope.fixture.priv) : 0;
}

static void t_print_name(t_runner_t *runner, const char *prefix, const char *func, const char *suffix)
{
	const char *name  = runner->scope.name ? runner->scope.name : func + sizeof(TEST_PREFIX) - 1;
	const char *label = runner->scope.label;
	t_printf(runner, "%s%s%s%s%s\n", prefix, name, label ? "_" : "", label ? label : "", suffix);
}

int t_end(t_runner_t *runner, int passed, const char *file, const char *func, int line)
{
	if (runner->scope.fixture.teardown && runner->scope.fixture.teardown(runner->scope.fixture.priv)) {
		t_expect_ch(runner, passed, file, func, line, "teardown failed");
		passed = 0;
	}

	if (!passed) {
		runner->failed++;
		return 1;
	}

	for (int i = 0; i < runner->depth; i++) {
		pv(runner);
	}
	pvr(runner);

	if (runner->mem != runner->mem_stats.mem) {
		t_print_name(runner, "\033[0;31mLEAK ", func, "\033[0m");

		for (int i = 0; i < runner->depth; i++) {
			pv(runner);
		}
		pv(runner);

		size_t bytes = runner->mem_stats.mem;
		t_printf(runner,
			 "\033[0;31m%s:%d: %s%zu B\033[0m\n",
			 file,
			 line,
			 bytes < runner->mem ? "-" : "",
			 bytes < runner->mem ? runner->mem - bytes : bytes - runner->mem);

		runner->failed++;
		return 1;
	}

	t_print_name(runner, "\033[0;32mPASS ", func, "\033[0m");

	runner->passed++;
	return 0;
}

void t_cstart(void)
{
}

int t_cend(t_runner_t *runner, int passed, const char *func)
{
	(void)func;

	if (!passed) {
		runner->failed++;
		return 1;
	}

	runner->passed++;
	return 0;
}

void t_sstart(t_runner_t *runner, const char *func)
{
	for (int i = 0; i < runner->depth; i++) {
		pv(runner);
	}
	if (runner->depth >= 0) {
		pvr(runner);
	}

	t_print_name(runner, "", func, "");
	runner->depth++;
}

int t_send(t_runner_t *runner, int passed, int failed)
{
	for (int i = 0; i < runner->depth; i++) {
		pv(runner);
	}
	pur(runner);
	if (failed == 0) {
		t_printf(runner, "\033[0;32mPASS %d %s\033[0m\n", passed, passed == 1 ? "TEST" : "TESTS");
	} else {
		t_printf(runner, "\033[0;31mFAIL %d/%d %s\033[0m\n", failed, failed + passed, failed == 1 ? "TEST" : "TESTS");
	}
	runner->depth--;
	return failed > 0;
}

int t_scan(const char *str, const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	const int ret = vsscanf(str, fmt, args);
	va_end(args);
	return ret;
}

int t_strcmp(const char *act, const char *exp)
{
	if (act == NULL && exp == NULL) {
		return 0;
	}
	if (act == NULL || exp == NULL) {
		return 1;
	}

	size_t act_len = t_strlen(act);
	size_t exp_len = t_strlen(exp);

	if (act_len != exp_len) {
		return 1;
	}

	return memcmp(act, exp, exp_len) == 0 ? 0 : 1;
}

int t_strncmp(const char *act, const char *exp, size_t len)
{
	if (act == NULL && exp == NULL && len == 0) {
		return 0;
	}
	if (act == NULL || exp == NULL || t_strlen(exp) != len) {
		return 1;
	}

	return memcmp(act, exp, len) == 0 ? 0 : 1;
}

int t_wstrcmp(const wchar_t *act, const wchar_t *exp)
{
	if (act == NULL && exp == NULL) {
		return 0;
	}
	if (act == NULL || exp == NULL) {
		return 1;
	}

	size_t act_len = wcslen(act);
	size_t exp_len = wcslen(exp);

	if (act_len != exp_len) {
		return 1;
	}

	return memcmp(act, exp, exp_len) == 0 ? 0 : 1;
}

int t_wstrncmp(const wchar_t *act, const wchar_t *exp, size_t len)
{
	if (act == NULL && exp == NULL && len == 0) {
		return 0;
	}
	if (act == NULL || exp == NULL || wcslen(exp) != len) {
		return 1;
	}
	return memcmp(act, exp, len) == 0 ? 0 : 1;
}

static void print_header(t_runner_t *runner, int passed, const char *file, const char *func, int line)
{
	if (passed && func) {
		for (int i = 0; i < runner->depth; i++) {
			pv(runner);
		}
		pvr(runner);
		t_print_name(runner, "\033[0;31mFAIL ", func, "\033[0m");
	}

	for (int i = 0; i < runner->depth; i++) {
		pv(runner);
	}
	pv(runner);

	t_printf(runner, "\033[0;31m");

	if (file == NULL) {
		return;
	}

	t_printf(runner, "%s:%d: ", file, line);
}

// clang-format off
#define get_char(_size, _args) \
	(char)va_arg(_args, int)

#define get_short(_size, _args)                  \
	_size == 1 ? (short)va_arg(_args, int) : \
	_size == 2 ? (short)va_arg(_args, int) : \
		     0

#define get_int(_size, _args)                  \
	_size == 1 ? (int)va_arg(_args, int) : \
	_size == 2 ? (int)va_arg(_args, int) : \
	_size == 4 ? (int)va_arg(_args, int) : \
		     0
// clang-format on

#define get_long(_size, _args)                                                                                                             \
	_size == 1   ? (long long)va_arg(_args, int)                                                                                       \
	: _size == 2 ? (long long)va_arg(_args, int)                                                                                       \
	: _size == 4 ? (long long)va_arg(_args, int)                                                                                       \
	: _size == 8 ? (long long)va_arg(_args, long long)                                                                                 \
		     : 0

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

static void print_values(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, size_t act_size,
			 const char *exp, size_t exp_size, const char *cond, va_list args)
{
	print_header(runner, passed, file, func, line);
	t_printf(runner, "%s %s %s (", act, cond, exp);

	int max_size = MAX((int)act_size, (int)exp_size);

	switch (max_size) {
	case 0: {
		const unsigned char a = get_char(act_size, args);
		const unsigned char b = get_char(exp_size, args);

		t_printf(runner, "%c %s %c", a ? '1' : '0', cond, b ? '1' : '0');
		break;
	}
	case 1: {
		const unsigned char a = get_char(act_size, args);
		const unsigned char b = get_char(exp_size, args);

		t_printf(runner, BYTE_TO_BIN_PATTERN " %s " BYTE_TO_BIN_PATTERN, BYTE_TO_BIN(a), cond, BYTE_TO_BIN(b));
		break;
	}
	case 2: {
		const unsigned short a = get_short(act_size, args);
		const unsigned short b = get_short(exp_size, args);

		t_printf(runner, "%04X %s %04X", a, cond, b);
		break;
	}
	case 4: {
		const int a = get_int(act_size, args);
		const int b = get_int(exp_size, args);

		t_printf(runner, "%08X %s %08X", a, cond, b);
		break;
	}
	case 8: {
		const long long a = get_long(act_size, args);
		const long long b = get_long(exp_size, args);

		t_printf(runner, "%016llX %s %016llX", a, cond, b);
		break;
	}
	default:
		t_printf(runner, "Unsupported type of size: %zu", act_size);
		break;
	}

	t_printf(runner, ")");
}

int t_require_ok(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *call, int status)
{
	if (status != 0) {
		print_header(runner, passed, file, func, line);
		t_printf(runner, "%s returned %d (expected 0)\033[0m\n", call, status);
	}
	return status;
}

void t_expect_ch(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *check)
{
	print_header(runner, passed, file, func, line);
	t_printf(runner, "%s\033[0m\n", check);
}

void t_expect_g(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, size_t act_size,
		const char *exp, size_t exp_size, const char *cond, ...)
{
	va_list args;
	va_start(args, cond);
	print_values(runner, passed, file, func, line, act, act_size, exp, exp_size, cond, args);
	va_end(args);

	t_printf(runner, "\033[0m\n");
}

void t_expect_m(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, size_t act_size,
		const char *exp, size_t exp_size, unsigned char mask, const char *cond, ...)
{
	va_list args;
	va_start(args, cond);
	print_values(runner, passed, file, func, line, act, act_size, exp, exp_size, cond, args);
	va_end(args);

	t_printf(runner, " & " BYTE_TO_BIN_PATTERN "\033[0m\n", BYTE_TO_BIN(mask));
}

void t_expect_p(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, const char *exp,
		const char *cond, const void *act_ptr, const void *exp_ptr)
{
	print_header(runner, passed, file, func, line);
	t_printf(runner,
		 "%s %s %s (%0*" PRIXPTR " %s %0*" PRIXPTR ")\033[0m\n",
		 act,
		 cond,
		 exp,
		 PTR_HEX_WIDTH,
		 (uintptr_t)act_ptr,
		 cond,
		 PTR_HEX_WIDTH,
		 (uintptr_t)exp_ptr);
}

static int print_line(t_runner_t *runner, int passed, const char *h, const char *str, size_t ln, size_t col, size_t line_start,
		      size_t line_end, size_t *h_len)
{
	print_header(runner, passed, NULL, NULL, 0);

	int app = 0;
	*h_len	= t_printf(runner, "%s:%zu: ", h, ln);
	for (size_t i = 0; i < line_end - line_start; i++) {
		char c = str[line_start + i];
		// clang-format off
		switch (c) {
		case '\n': t_printf(runner, "\\n"); app += (i <= col ? 1 : 0); break;
		case '\r': t_printf(runner, "\\r"); app += (i <= col ? 1 : 0); break;
		case '\t': t_printf(runner, "\\t"); app += (i <= col ? 1 : 0); break;
		case '\033': t_printf(runner, "\\033"); app += (i <= col ? 3 : 0); break;
		default: t_printf(runner, "%c", c); break;
		}
		// clang-format on
	}

	t_printf(runner, "\033[0m\n");

	return app;
}

static void print_str(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act_str,
		      const char *exp_str, size_t act_len, size_t exp_len)
{
	size_t ln	    = 0;
	size_t col	    = 0;
	size_t line_start   = 0;
	size_t exp_line_end = 0;
	size_t act_line_end = 0;
	int diff	    = 0;

	for (size_t i = 0; i < MAX(exp_len, act_len); i++) {
		char exp = i < exp_len ? exp_str[i] : '\0';
		char act = i < act_len ? act_str[i] : '\0';

		diff |= act != exp;

		if (diff) {
			if (exp == '\n' && exp_line_end == 0) {
				exp_line_end = i + 1;
			}
			if (act == '\n' && act_line_end == 0) {
				act_line_end = i + 1;
			}
			if (exp_line_end != 0 && act_line_end != 0) {
				break;
			}
		} else if (exp == '\n') {
			col = 0;
			ln++;
			line_start = i + 1;
		} else {
			col++;
		}
	}

	print_header(runner, passed, file, func, line);
	t_printf(runner, "\033[0m\n");

	size_t h_len;
	int exp_app = print_line(runner, passed, "exp", exp_str, ln, col, line_start, exp_line_end == 0 ? exp_len : exp_line_end, &h_len);
	int act_app = print_line(runner, passed, "act", act_str, ln, col, line_start, act_line_end == 0 ? act_len : act_line_end, &h_len);

	print_header(runner, passed, NULL, NULL, 0);
	t_printf(runner, "%*s^\033[0m\n", (int)h_len + MIN(act_app, exp_app) + col, "");
}

static int print_wline(t_runner_t *runner, int passed, const char *h, const wchar_t *str, size_t ln, size_t col, size_t line_start,
		       size_t line_end, size_t *h_len)
{
	print_header(runner, passed, NULL, NULL, 0);

	int app = 0;
	*h_len	= t_printf(runner, "%s:%zu: ", h, ln);
	if (runner->wdst.begin) {
		runner->wdst.begin(runner->wdst);
	}
	for (size_t i = 0; i < line_end - line_start; i++) {
		wchar_t c = str[line_start + i];
		// clang-format off
		switch (c) {
		case L'\n': t_wprintf(runner, L"\\n"); app += (i <= col ? 1 : 0); break;
		case L'\r': t_wprintf(runner, L"\\r"); app += (i <= col ? 1 : 0); break;
		case L'\t': t_wprintf(runner, L"\\t"); app += (i <= col ? 1 : 0); break;
		case L'\033': t_wprintf(runner, L"\\033"); app += (i <= col ? 3 : 0); break;
		default: t_wprintf(runner, L"%c", c); break;
		}
		// clang-format on
	}
	if (runner->wdst.end) {
		runner->wdst.end(runner->wdst);
	}

	t_printf(runner, "\033[0m\n");

	return app;
}

static void print_wstr(t_runner_t *runner, int passed, const char *file, const char *func, int line, const wchar_t *act_str,
		       const wchar_t *exp_str, size_t act_len, size_t exp_len)
{
	size_t ln	    = 0;
	size_t col	    = 0;
	size_t line_start   = 0;
	size_t exp_line_end = 0;
	size_t act_line_end = 0;
	int diff	    = 0;

	for (size_t i = 0; i < MAX(exp_len, act_len); i++) {
		wchar_t exp = i < exp_len ? exp_str[i] : '\0';
		wchar_t act = i < act_len ? act_str[i] : '\0';

		diff |= act != exp;

		if (diff) {
			if (exp == '\n' && exp_line_end == 0) {
				exp_line_end = i + 1;
			}
			if (act == '\n' && act_line_end == 0) {
				act_line_end = i + 1;
			}
			if (exp_line_end != 0 && act_line_end != 0) {
				break;
			}
		} else if (exp == '\n') {
			col = 0;
			ln++;
			line_start = i + 1;
		} else {
			col++;
		}
	}

	print_header(runner, passed, file, func, line);
	t_printf(runner, "\033[0m\n");

	size_t h_len;
	int exp_app = print_wline(runner, passed, "exp", exp_str, ln, col, line_start, exp_line_end == 0 ? exp_len : exp_line_end, &h_len);
	int act_app = print_wline(runner, passed, "act", act_str, ln, col, line_start, act_line_end == 0 ? act_len : act_line_end, &h_len);

	print_header(runner, passed, NULL, NULL, 0);
	t_printf(runner, "%*s^\033[0m\n", (int)h_len + MIN(act_app, exp_app) + col, "");
}

void t_expect_str(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, const char *exp)
{
	print_str(runner, passed, file, func, line, act, exp, act == NULL ? 0 : t_strlen(act), exp == NULL ? 0 : t_strlen(exp));
}

void t_expect_strn(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, const char *exp,
		   size_t len)
{
	print_str(runner, passed, file, func, line, act, exp, MIN(len, act == NULL ? 0 : t_strlen(act)), exp == NULL ? 0 : t_strlen(exp));
}

void t_expect_fmt(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, ...)
{
	va_list args;
	va_start(args, act);
	const char *exp = va_arg(args, const char *);
	va_end(args);

	print_str(runner, passed, file, func, line, act, exp, t_strlen(act), t_strlen(exp));
}

void t_expect_wstr(t_runner_t *runner, int passed, const char *file, const char *func, int line, const wchar_t *act, const wchar_t *exp)
{
	print_wstr(runner, passed, file, func, line, act, exp, act == NULL ? 0 : wcslen(act), exp == NULL ? 0 : wcslen(exp));
}

void t_expect_wstrn(t_runner_t *runner, int passed, const char *file, const char *func, int line, const wchar_t *act, const wchar_t *exp,
		    size_t len)
{
	print_wstr(runner, passed, file, func, line, act, exp, MIN(len, act == NULL ? 0 : wcslen(act)), exp == NULL ? 0 : wcslen(exp));
}

void t_expect_fail(t_runner_t *runner, int passed, const char *fmt, ...)
{
	print_header(runner, passed, NULL, NULL, 0);

	va_list args;
	va_start(args, fmt);
	t_printv(runner, fmt, args);
	va_end(args);

	t_printf(runner, "\033[0m\n");
}

static int t_capture_reserve(t_runner_t *runner, size_t length)
{
	if (length < runner->buf_size) {
		return 0;
	}

	if (runner->fixed_scratch || length == SIZE_MAX) {
		return 1;
	}

	void *buf   = runner->buf;
	size_t size = length + 1;
	if (buf && runner->alloc) {
		size_t capacity = runner->buf_size;
		if (alloc_realloc(runner->alloc, &buf, &capacity, size)) {
			return 1;
		}
		size = capacity;
	} else {
		buf = buf ? realloc(buf, size) : t_alloc(runner->alloc, size);
	}
	if (buf == NULL) {
		return 1;
	}

	runner->buf	 = buf;
	runner->buf_size = size;
	return 0;
}

int t_fprintf(void *priv, const char *fmt, ...)
{
	t_runner_t *runner = priv;
	if (runner == NULL || runner->capture_failed) {
		return -1;
	}

	size_t available = runner->buf_size - runner->buf_len;
	va_list args;
	va_start(args, fmt);
	int ret = vsnprintf(available ? runner->buf + runner->buf_len : NULL, available, fmt, args);
	va_end(args);

	if (ret >= 0 && (size_t)ret >= available) {
		if ((size_t)ret > SIZE_MAX - runner->buf_len || t_capture_reserve(runner, runner->buf_len + (size_t)ret)) {
			runner->capture_failed = 1;
			return -1;
		}

		available = runner->buf_size - runner->buf_len;
		va_start(args, fmt);
		ret = vsnprintf(runner->buf + runner->buf_len, available, fmt, args);
		va_end(args);
	}

	if (ret < 0 || (size_t)ret >= available) {
		runner->capture_failed = 1;
		return -1;
	}

	runner->buf_len += (size_t)ret;
	return ret;
}

void t_expect_fstr_start(t_runner_t *runner, const char *exp, size_t len)
{
	runner->exp	       = exp;
	runner->exp_len	       = len;
	runner->buf_len	       = 0;
	runner->capture_failed = t_capture_reserve(runner, len);
	if (!runner->capture_failed) {
		runner->buf[0] = 0;
	}
}

int t_expect_fstr_end(t_runner_t *runner, int passed, const char *file, const char *func, int line)
{
	if (runner->capture_failed) {
		t_expect_ch(runner, passed, file, func, line, "formatted output exceeded scratch capacity or could not be written");
		return 1;
	}

	const int ret = t_strcmp(runner->buf, runner->exp);
	if (ret) {
		print_str(runner, passed, file, func, line, runner->buf, runner->exp, runner->buf_len, runner->exp_len);
	}

	return ret;
}
