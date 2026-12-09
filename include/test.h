#ifndef TEST_H
#define TEST_H

#include "allocator.h"
#include "dst.h"
#include "mem_stats.h"
#include "print.h"
#include "wdst.h"
#include "wprint.h"

typedef int (*setup_fn)(void *priv);
typedef int (*teardown_fn)(void *priv);

typedef struct {
	setup_fn setup;
	teardown_fn teardown;
	void *priv;
} t_fixture_t;

typedef struct {
	t_fixture_t fixture;
	const char *name;
	const char *label;
	int filter_run_all;
} t_scope_t;

typedef struct {
	dst_t dst;
	wdst_t wdst;
	char *scratch;
	size_t scratch_size;
	alloc_t *alloc;
} t_runner_config_t;

typedef struct t_runner_s {
	t_scope_t scope;
	dst_t dst;
	wdst_t wdst;
	unsigned long long passed;
	unsigned long long failed;
	int depth;
	char *buf;
	size_t buf_size;
	size_t buf_len;
	const char *exp;
	size_t exp_len;
	size_t mem;
	mem_stats_t mem_stats;
	int filter_argc;
	char *const *filter_argv;
	char *filter_matched;
	int fixed_scratch;
	int capture_failed;
	alloc_t *alloc;
} t_runner_t;

typedef int (*test_fn)(t_runner_t *runner);

int t_runner_init(t_runner_t *runner, t_runner_config_t config, int argc, char *const *argv);
void t_runner_free(t_runner_t *runner);
int t_finish(t_runner_t *runner);
int t_run(t_runner_t *runner, test_fn fn, int print);
int t_run_named(t_runner_t *runner, test_fn fn, const char *name, int print);

int t_enter(t_runner_t *runner, const char *name);
void t_leave(t_runner_t *runner, int state);
int t_scope_enter(t_runner_t *runner, t_scope_t *saved, const char *name, const char *label);
void t_scope_leave(t_runner_t *runner, const t_scope_t *saved);

void t_set_fixture(t_runner_t *runner, t_fixture_t fixture);
void t_set_priv(t_runner_t *runner, void *priv);
void t_setup(t_runner_t *runner, setup_fn setup);
void t_teardown(t_runner_t *runner, teardown_fn teardown);

dst_t t_set_dst(t_runner_t *runner, dst_t dst);
wdst_t t_set_wdst(t_runner_t *runner, wdst_t dst);

void *t_get_priv(t_runner_t *runner);

int t_start(t_runner_t *runner);
int t_end(t_runner_t *runner, int passed, const char *file, const char *func, int line);

void t_cstart(void);
int t_cend(t_runner_t *runner, int passed, const char *func);

void t_sstart(t_runner_t *runner, const char *func);
int t_send(t_runner_t *runner, int passed, int failed);

int t_scan(const char *str, const char *fmt, ...);
int t_strcmp(const char *act, const char *exp);
int t_strncmp(const char *act, const char *exp, size_t len);

int t_wstrcmp(const wchar_t *act, const wchar_t *exp);
int t_wstrncmp(const wchar_t *act, const wchar_t *exp, size_t len);

int t_require_ok(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *call, int status);

void t_expect_ch(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *check);

void t_expect_g(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, size_t act_size,
		const char *exp, size_t exp_size, const char *cond, ...);
void t_expect_m(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, size_t act_size,
		const char *exp, size_t exp_size, unsigned char mask, const char *cond, ...);
void t_expect_p(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, const char *exp,
		const char *cond, const void *act_ptr, const void *exp_ptr);

void t_expect_str(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, const char *exp);
void t_expect_strn(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, const char *exp,
		   size_t len);
void t_expect_fmt(t_runner_t *runner, int passed, const char *file, const char *func, int line, const char *act, ...);

void t_expect_wstr(t_runner_t *runner, int passed, const char *file, const char *func, int line, const wchar_t *act, const wchar_t *exp);
void t_expect_wstrn(t_runner_t *runner, int passed, const char *file, const char *func, int line, const wchar_t *act, const wchar_t *exp,
		    size_t len);

void t_expect_fail(t_runner_t *runner, int passed, const char *fmt, ...);

int t_fprintf(void *priv, const char *fmt, ...);
void t_expect_fstr_start(t_runner_t *runner, const char *exp, size_t len);
int t_expect_fstr_end(t_runner_t *runner, int passed, const char *file, const char *func, int line);

// Declare subtest
#define STEST(_name)	   int test_##_name(t_runner_t *runner)
#define STESTP(_name, ...) int test_##_name(t_runner_t *runner, __VA_ARGS__)

// Declare test
#define TEST(_name)	  static inline int test_##_name(t_runner_t *runner)
#define TESTP(_name, ...) static inline int test_##_name(t_runner_t *runner, __VA_ARGS__)

// Test start
#define START                                                                                                                              \
	int _passed = 1;                                                                                                                   \
	if (t_start(runner)) {                                                                                                             \
		t_expect_ch(runner, 1, __FILE__, __func__, __LINE__, "setup failed");                                                      \
		return t_end(runner, 0, __FILE__, __func__, __LINE__);                                                                     \
	}

// Test result
#define RES t_end(runner, _passed, __FILE__, __func__, __LINE__)

// Test end
#define END return RES

/* A nonzero status ends the case and runs fixture teardown. */
#define REQUIRE_OK(_call)                                                                                                                  \
	do {                                                                                                                               \
		if (t_require_ok(runner, _passed, __FILE__, __func__, __LINE__, #_call, (_call))) {                                        \
			return t_end(runner, 0, __FILE__, __func__, __LINE__);                                                             \
		}                                                                                                                          \
	} while (0)

// Callback start
#define CSTART                                                                                                                             \
	int _passed = 1;                                                                                                                   \
	t_cstart();

// Callback end
#define CEND t_cend(runner, _passed, __func__)

// Subtests start
#define SSTART                                                                                                                             \
	int _spassed = 0;                                                                                                                  \
	int _sfailed = 0;                                                                                                                  \
	t_sstart(runner, __func__)

// Run test
#define T_RUN_CASE(_name, _label, _call)                                                                                                   \
	do {                                                                                                                               \
		t_scope_t _t_saved;                                                                                                        \
		if (t_scope_enter(runner, &_t_saved, (_name), (_label))) {                                                                 \
			int _t_ret = (_call);                                                                                              \
			t_scope_leave(runner, &_t_saved);                                                                                  \
			if (_t_ret > 0) {                                                                                                  \
				_sfailed++;                                                                                                \
			} else if (_t_ret == 0) {                                                                                          \
				_spassed++;                                                                                                \
			}                                                                                                                  \
		}                                                                                                                          \
	} while (0)

#define T_RUN_NAMED(_name, _call)    T_RUN_CASE(_name, NULL, _call)
#define T_RUN(_fn, _call)	     T_RUN_NAMED(#_fn, _call)
#define RUN(_fn)		     T_RUN(_fn, test_##_fn(runner))
#define RUNP(_fn, ...)		     T_RUN(_fn, test_##_fn(runner, __VA_ARGS__))
#define RUNP_NAMED(_fn, _label, ...) T_RUN_CASE(#_fn, _label, test_##_fn(runner, __VA_ARGS__))

// Subtests end
#define SEND return t_send(runner, _spassed, _sfailed)

#define EXPECT(_check)                                                                                                                     \
	if (!(_check)) {                                                                                                                   \
		t_expect_ch(runner, _passed, __FILE__, __func__, __LINE__, #_check);                                                       \
		_passed = 0;                                                                                                               \
	}

#define T_EXPECT_G(_actual, _expected, _cond, _failed)                                                                                     \
	do {                                                                                                                               \
		__extension__ __typeof__(1 ? (_actual) : (_actual)) _t_actual_orig	    = (_actual);                                   \
		__extension__ __typeof__(1 ? (_expected) : (_expected)) _t_expected_orig    = (_expected);                                 \
		__extension__ __typeof__(1 ? _t_actual_orig : _t_expected_orig) _t_actual   = _t_actual_orig;                              \
		__extension__ __typeof__(1 ? _t_actual_orig : _t_expected_orig) _t_expected = _t_expected_orig;                            \
		if (_failed) {                                                                                                             \
			t_expect_g(runner,                                                                                                 \
				   _passed,                                                                                                \
				   __FILE__,                                                                                               \
				   __func__,                                                                                               \
				   __LINE__,                                                                                               \
				   #_actual,                                                                                               \
				   sizeof(_t_actual_orig),                                                                                 \
				   #_expected,                                                                                             \
				   sizeof(_t_expected_orig),                                                                               \
				   _cond,                                                                                                  \
				   _t_actual_orig,                                                                                         \
				   _t_expected_orig);                                                                                      \
			_passed = 0;                                                                                                       \
		}                                                                                                                          \
	} while (0)

#define T_EXPECT_M(_actual, _expected, _mask, _cond, _failed)                                                                              \
	do {                                                                                                                               \
		__extension__ __typeof__(1 ? (_actual) : (_actual)) _t_actual	    = (_actual);                                           \
		__extension__ __typeof__(1 ? (_expected) : (_expected)) _t_expected = (_expected);                                         \
		__extension__ __typeof__(1 ? (_mask) : (_mask)) _t_mask		    = (_mask);                                             \
		if (_failed) {                                                                                                             \
			t_expect_m(runner,                                                                                                 \
				   _passed,                                                                                                \
				   __FILE__,                                                                                               \
				   __func__,                                                                                               \
				   __LINE__,                                                                                               \
				   #_actual,                                                                                               \
				   sizeof(_t_actual),                                                                                      \
				   #_expected,                                                                                             \
				   sizeof(_t_expected),                                                                                    \
				   _t_mask,                                                                                                \
				   _cond,                                                                                                  \
				   _t_actual,                                                                                              \
				   _t_expected);                                                                                           \
			_passed = 0;                                                                                                       \
		}                                                                                                                          \
	} while (0)

#define EXPECT_PTR(_actual, _expected)                                                                                                     \
	do {                                                                                                                               \
		const void *_t_actual	= (_actual);                                                                                       \
		const void *_t_expected = (_expected);                                                                                     \
		if (_t_actual != _t_expected) {                                                                                            \
			t_expect_p(runner, _passed, __FILE__, __func__, __LINE__, #_actual, #_expected, "==", _t_actual, _t_expected);     \
			_passed = 0;                                                                                                       \
		}                                                                                                                          \
	} while (0)

#define EXPECT_PTR_NE(_actual, _expected)                                                                                                  \
	do {                                                                                                                               \
		const void *_t_actual	= (_actual);                                                                                       \
		const void *_t_expected = (_expected);                                                                                     \
		if (_t_actual == _t_expected) {                                                                                            \
			t_expect_p(runner, _passed, __FILE__, __func__, __LINE__, #_actual, #_expected, "!=", _t_actual, _t_expected);     \
			_passed = 0;                                                                                                       \
		}                                                                                                                          \
	} while (0)

#define EXPECT_EQ(_actual, _expected)	      T_EXPECT_G(_actual, _expected, "==", _t_actual != _t_expected)
#define EXPECT_EQM(_actual, _expected, _mask) T_EXPECT_M(_actual, _expected, _mask, "==", ((_t_actual) ^ (_t_expected)) & (_t_mask))
#define EXPECT_NE(_actual, _expected)	      T_EXPECT_G(_actual, _expected, "!=", _t_actual == _t_expected)
#define EXPECT_NEM(_actual, _expected, _mask) T_EXPECT_M(_actual, _expected, _mask, "!=", !(((_t_actual) ^ (_t_expected)) & (_t_mask)))
#define EXPECT_NULL(_actual)		      EXPECT_PTR(_actual, NULL)
#define EXPECT_NOT_NULL(_actual)	      EXPECT_PTR_NE(_actual, NULL)
#define EXPECT_GT(_actual, _expected)	      T_EXPECT_G(_actual, _expected, "> ", _t_actual <= _t_expected)
#define EXPECT_GE(_actual, _expected)	      T_EXPECT_G(_actual, _expected, ">=", _t_actual < _t_expected)
#define EXPECT_LT(_actual, _expected)	      T_EXPECT_G(_actual, _expected, "< ", _t_actual >= _t_expected)
#define EXPECT_LE(_actual, _expected)	      T_EXPECT_G(_actual, _expected, "<=", _t_actual > _t_expected)

#define EXPECT_EQB(_actual, _expected)                                                                                                     \
	if ((_actual) != (_expected)) {                                                                                                    \
		t_expect_g(runner, _passed, __FILE__, __func__, __LINE__, #_actual, 0, #_expected, 0, "==", _actual, _expected);           \
		_passed = 0;                                                                                                               \
	}

#define EXPECT_NEB(_actual, _expected)                                                                                                     \
	if ((_actual) == (_expected)) {                                                                                                    \
		t_expect_g(runner, _passed, __FILE__, __func__, __LINE__, #_actual, 0, #_expected, 0, "!=", _actual, _expected);           \
		_passed = 0;                                                                                                               \
	}

#define EXPECT_STR(_actual, _expected)                                                                                                     \
	if (t_strcmp(_actual, _expected)) {                                                                                                \
		t_expect_str(runner, _passed, __FILE__, __func__, __LINE__, _actual, _expected);                                           \
		_passed = 0;                                                                                                               \
	}

#define EXPECT_STRN(_actual, _expected, _len)                                                                                              \
	if (t_strncmp(_actual, _expected, _len)) {                                                                                         \
		t_expect_strn(runner, _passed, __FILE__, __func__, __LINE__, _actual, _expected, _len);                                    \
		_passed = 0;                                                                                                               \
	}

#define EXPECT_FMT(_str, _cnt, ...)                                                                                                        \
	if ((_cnt) != t_scan(_str, __VA_ARGS__)) {                                                                                         \
		t_expect_fmt(runner, _passed, __FILE__, __func__, __LINE__, _str, __VA_ARGS__);                                            \
		_passed = 0;                                                                                                               \
	}

#define EXPECT_WSTR(_actual, _expected)                                                                                                    \
	if (t_wstrcmp(_actual, _expected)) {                                                                                               \
		t_expect_wstr(runner, _passed, __FILE__, __func__, __LINE__, _actual, _expected);                                          \
		_passed = 0;                                                                                                               \
	}

#define EXPECT_WSTRN(_actual, _expected, _len)                                                                                             \
	if (t_wstrncmp(_actual, _expected, _len)) {                                                                                        \
		t_expect_wstrn(runner, _passed, __FILE__, __func__, __LINE__, _actual, _expected, _len);                                   \
		_passed = 0;                                                                                                               \
	}

#define EXPECT_FAIL(_fmt, ...)                                                                                                             \
	t_expect_fail(runner, _passed, _fmt, __VA_ARGS__);                                                                                 \
	_passed = 0;

#define EXPECT_FSTR(_print, _expected, _len)                                                                                               \
	t_expect_fstr_start(runner, _expected, _len);                                                                                      \
	_print;                                                                                                                            \
	if (t_expect_fstr_end(runner, _passed, __FILE__, __func__, __LINE__) != 0) {                                                       \
		_passed = 0;                                                                                                               \
	}

#endif
