#ifndef TEST_PRIV_H
#define TEST_PRIV_H

#include "mem_stats.h"
#include "test.h"

typedef struct tdata_s {
	t_scope_t scope;
	dst_t dst;
	wdst_t wdst;
	long long passed;
	long long failed;
	int depth;
	char *buf;
	size_t buf_size;
	size_t buf_len;
	const char *exp;
	size_t exp_len;
	size_t mem;
	mem_stats_t mem_stats;
	int filter_argc;
	char **filter_argv;
	char *filter_matched;
} tdata_t;

tdata_t t_get_data(void);
void t_set_data(tdata_t data);

#endif
