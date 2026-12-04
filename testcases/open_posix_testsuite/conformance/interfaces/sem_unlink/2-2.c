/*
* Copyright (c) 2005, Bull S.A..  All rights reserved.
* Created by: Sebastien Decugis

* This program is free software; you can redistribute it and/or modify it
* under the terms of version 2 of the GNU General Public License as
* published by the Free Software Foundation.
*
* This program is distributed in the hope that it would be useful, but
* WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
*
* You should have received a copy of the GNU General Public License along
* with this program; if not, write the Free Software Foundation, Inc.,
* 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

*/

/* Each child opens the semaphore before the parent removes its name. Its
 * open reference must remain usable until sem_close(), _exit() or exec. */

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "posixtest.h"

enum child_mode { CHILD_CLOSE, CHILD_EXIT, CHILD_EXEC, CHILD_COUNT };
#define EXEC_DONE 42

static void run_child(enum child_mode mode, const char *name, int ready,
		      char *program)
{
	sigset_t alarm_set;
	unsigned char byte = mode;
	sem_t *sem;
	ssize_t written;
	int result;

	sem = sem_open(name, 0);
	if (sem == SEM_FAILED)
		_exit(PTS_UNRESOLVED);
	if (signal(SIGALRM, SIG_DFL) == SIG_ERR ||
	    sigemptyset(&alarm_set) == -1 || sigaddset(&alarm_set, SIGALRM) == -1 ||
	    sigprocmask(SIG_UNBLOCK, &alarm_set, NULL) == -1)
		_exit(PTS_UNRESOLVED);
	alarm(30);
	do {
		written = write(ready, &byte, 1);
	} while (written == -1 && errno == EINTR);
	if (written != 1 || close(ready) == -1)
		_exit(PTS_UNRESOLVED);

	do {
		result = sem_wait(sem);
	} while (result == -1 && errno == EINTR);
	if (result == -1 || sem_post(sem) == -1)
		_exit(PTS_FAIL);

	if (mode == CHILD_CLOSE && sem_close(sem) == -1)
		_exit(PTS_FAIL);
	if (mode == CHILD_EXEC) {
		char *args[] = {program, "--after-exec", NULL};

		execvp(program, args);
		_exit(PTS_UNRESOLVED);
	}
	_exit(0);
}

static int wait_ready(int fd)
{
	struct pollfd descriptor = {fd, POLLIN, 0};
	unsigned int seen = 0;

	for (int i = 0; i < CHILD_COUNT; i++) {
		unsigned char mode;

		if (poll(&descriptor, 1, 5000) != 1 ||
		    !(descriptor.revents & POLLIN) ||
		    read(fd, &mode, 1) != 1 ||
		    mode >= CHILD_COUNT || (seen & (1U << mode)))
			return -1;
		seen |= 1U << mode;
	}
	return 0;
}

static pid_t reap(pid_t child, int *status)
{
	pid_t result;

	do {
		result = waitpid(child, status, 0);
	} while (result == -1 && errno == EINTR);
	return result;
}

int test_main(int argc, char **argv)
{
	char name[16];
	pid_t children[CHILD_COUNT] = {0};
	int pipefd[2] = {-1, -1};
	int result = PTS_UNRESOLVED;
	int named = 1;
	int length;
	sem_t *sem;

	if (argc == 2 && strcmp(argv[1], "--after-exec") == 0)
		return EXEC_DONE;
	if (argc < 1 || argv[0] == NULL || argv[0][0] == '\0')
		return PTS_UNRESOLVED;
	length = snprintf(name, sizeof(name), "/su22%08lx",
			  (unsigned long)getpid() & 0xffffffffUL);
	if (length < 0 || (size_t)length >= sizeof(name))
		return PTS_UNRESOLVED;
	sem = sem_open(name, O_CREAT | O_EXCL, (mode_t)0600, 0U);
	if (sem == SEM_FAILED) {
		perror("sem_open");
		return PTS_UNRESOLVED;
	}
	if (pipe(pipefd) == -1)
		goto done;

	for (int i = 0; i < CHILD_COUNT; i++) {
		children[i] = fork();
		if (children[i] == -1)
			goto done;
		if (children[i] == 0) {
			close(pipefd[0]);
			run_child(i, name, pipefd[1], argv[0]);
		}
	}
	close(pipefd[1]);
	pipefd[1] = -1;
	if (wait_ready(pipefd[0]) == -1) {
		puts("Did not receive readiness from each semaphore holder");
		goto done;
	}
	if (sem_unlink(name) == -1) {
		perror("sem_unlink");
		goto done;
	}
	named = 0;
	if (sem_post(sem) == -1 || sem_close(sem) == -1)
		goto done;
	sem = SEM_FAILED;

	result = PTS_PASS;
	for (int i = 0; i < CHILD_COUNT; i++) {
		int status;
		int expected = i == CHILD_EXEC ? EXEC_DONE : 0;

		if (reap(children[i], &status) != children[i]) {
			result = PTS_UNRESOLVED;
			continue;
		}
		children[i] = 0;
		if (!WIFEXITED(status) || WEXITSTATUS(status) != expected) {
			printf("Semaphore holder %d returned unexpected status %d\n",
			       i, status);
			result = PTS_FAIL;
		}
	}

done:
	for (int i = 0; i < CHILD_COUNT; i++) {
		if (children[i] > 0) {
			kill(children[i], SIGKILL);
			reap(children[i], NULL);
		}
	}
	if (pipefd[0] != -1)
		close(pipefd[0]);
	if (pipefd[1] != -1)
		close(pipefd[1]);
	if (named)
		sem_unlink(name);
	if (sem != SEM_FAILED)
		sem_close(sem);
	if (result == PTS_PASS)
		puts("TEST PASSED");
	return result;
}
