/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef LTP_POSIX_RUNTIME_OPTION_H
#define LTP_POSIX_RUNTIME_OPTION_H

#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include "posixtest.h"

static inline int pts_check_runtime_option(int selector, long advertised,
					    const char *description)
{
	long supported;

	errno = 0;
	supported = sysconf(selector);
	if (supported == -1) {
		if (errno) {
			perror(description);
			return PTS_UNRESOLVED;
		}
		if (advertised > 0) {
			printf("%s contradicts the advertised option\n", description);
			return PTS_FAIL;
		}
		return PTS_UNSUPPORTED;
	}
	if (supported > 0 && advertised >= 0)
		return PTS_PASS;

	printf("Unexpected %s result: %ld (compile-time option: %ld)\n",
	       description, supported, advertised);
	return PTS_UNRESOLVED;
}

#endif
