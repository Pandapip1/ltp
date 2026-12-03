/*
 * Copyright (c) 2002, Intel Corporation. All rights reserved.
 * Created by:  julie.n.fleischer REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.
 *
 * Test that clock_settime() sets errno=EINVAL if tp has a nsec value < 0 or
 * >= 1000 million.
 *
 * The clock_id CLOCK_REALTIME is used.
 */
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <time.h>
#include "posixtest.h"

static const long invalid_tests[] = {
	LONG_MIN, -1, 1000000000L, 1000000001L, LONG_MAX
};

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	struct timespec tsset;
	size_t i;
	int failure = 0;

	if (clock_gettime(CLOCK_REALTIME, &tsset) != 0) {
		printf("clock_gettime() did not return success\n");
		return PTS_UNRESOLVED;
	}

	for (i = 0; i < sizeof(invalid_tests) / sizeof(invalid_tests[0]); i++) {
		tsset.tv_nsec = invalid_tests[i];

		if (clock_settime(CLOCK_REALTIME, &tsset) != -1) {
			printf("clock_settime() accepted tv_nsec=%ld\n", tsset.tv_nsec);
			failure = 1;
		} else if (errno != EINVAL) {
			printf("clock_settime() returned errno %d for tv_nsec=%ld\n",
			       errno, tsset.tv_nsec);
			failure = 1;
		}
	}

	if (failure)
		return PTS_FAIL;

	printf("All tests PASSED\n");
	return PTS_PASS;
}
