/*
 * Copyright (c) 2004, Bull SA. All rights reserved.
 * Created by:  Laurent.Vivier@bull.net
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.
 */

#ifndef PTS_AIO_PRIORITY_REJECTION_H
#define PTS_AIO_PRIORITY_REJECTION_H

#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <aio.h>

#include "posixtest.h"
#include "tempfile.h"

static int check_priority_rejection(int (*submit)(struct aiocb *),
				    const char *case_name, int expected_error)

{
	struct aiocb aiocb = {0};
	char path[PATH_MAX], byte = 0;
	long aio, priority;
	int fd, result, error;

	errno = 0;
	aio = sysconf(_SC_ASYNCHRONOUS_IO);
	if (aio == -1 && errno == 0)
		return PTS_UNSUPPORTED;
	if (aio <= 0) {
		fprintf(stderr, "%s: invalid asynchronous I/O option: %ld (errno %d)\n", case_name,
		        aio, errno);
		return PTS_UNRESOLVED;
	}

	errno = 0;
	priority = sysconf(_SC_PRIORITIZED_IO);
	if (priority == -1 && errno == 0)
		return PTS_UNSUPPORTED;
	if (priority <= 0) {
		fprintf(stderr, "%s: invalid prioritized I/O option: %ld (errno %d)\n", case_name,
		        priority, errno);
		return PTS_UNRESOLVED;
	}

	PTS_GET_TMP_FILENAME(path, "pts_aio_priority");
	fd = open(path, O_CREAT | O_EXCL | O_RDWR, S_IRUSR | S_IWUSR);
	if (fd < 0) {
		perror("open");
		return PTS_UNRESOLVED;
	}

	aiocb.aio_fildes = fd;
	aiocb.aio_buf = &byte;
	aiocb.aio_nbytes = 1;
	aiocb.aio_sigevent.sigev_notify = SIGEV_NONE;
	aiocb.aio_reqprio = -1;
	errno = 0;
	result = submit(&aiocb);
	error = errno;

	if (result != -1) {
		/* Keep the control block and buffer alive until the unexpected
		 * request completes. */
		const struct aiocb *pending = &aiocb;
		while (aio_error(&aiocb) == EINPROGRESS)
			aio_suspend(&pending, 1, NULL);
		aio_return(&aiocb);
	}
	close(fd);
	unlink(path);

	if (result != -1 || error == 0 || (expected_error && error != expected_error)) {
		fprintf(stderr, "%s: negative priority was not rejected as expected (errno %d)\n",
		        case_name, error);
		return PTS_FAIL;
	}
	puts("Test PASSED");
	return PTS_PASS;
}

#endif
