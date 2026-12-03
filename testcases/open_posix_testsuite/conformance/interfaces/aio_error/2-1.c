/*
 * Copyright (c) 2004, Bull SA. All rights reserved.
 * Created by:  Laurent.Vivier@bull.net
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.
 */

/*
 * aio_error() shall return EINPROGRESS while a request is pending.
 * Read from an empty pipe so the request cannot complete before the
 * pending status is observed. Then supply a byte and reap the request.
 */

#include <aio.h>
#include <errno.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

#include "posixtest.h"

#define TNAME "aio_error/2-1.c"

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	int fd[2], pending, status, write_ok;
	char byte;
	ssize_t received;
	struct aiocb cb = { 0 };
	const struct aiocb *requests[] = { &cb };
	const struct timespec limit = { 5, 0 };

	if (sysconf(_SC_ASYNCHRONOUS_IO) < 200112L)
		return PTS_UNSUPPORTED;

	if (pipe(fd) == -1) {
		perror(TNAME " pipe");
		return PTS_UNRESOLVED;
	}
	cb.aio_fildes = fd[0];
	cb.aio_buf = &byte;
	cb.aio_nbytes = 1;
	cb.aio_sigevent.sigev_notify = SIGEV_NONE;
	if (aio_read(&cb) == -1) {
		perror(TNAME " aio_read");
		close(fd[1]);
		close(fd[0]);
		return PTS_FAIL;
	}

	pending = aio_error(&cb);
	write_ok = write(fd[1], "x", 1) == 1;
	close(fd[1]);
	while ((status = aio_error(&cb)) == EINPROGRESS) {
		if (aio_suspend(requests, 1, &limit) == -1 && errno != EINTR) {
			perror(TNAME " aio_suspend");
			close(fd[0]);
			return PTS_FAIL;
		}
	}
	received = aio_return(&cb);
	close(fd[0]);

	if (pending != EINPROGRESS) {
		printf(TNAME " expected EINPROGRESS, got %d\n", pending);
		return PTS_FAIL;
	}
	if (!write_ok || status != 0 || received != 1 || byte != 'x') {
		printf(TNAME " pipe read did not complete successfully\n");
		return PTS_FAIL;
	}

	return PTS_PASS;
}
