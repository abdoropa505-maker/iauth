// SPDX-License-Identifier: GPL-3.0-or-later
//
// What a FIFO planted at a daemon's log path does to open(), with and without the flags the
// daemon uses. daemon_setup.h opens <root>/tmp/<name>-stderr.log with
//
//   O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW                      before the patch
//   O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW | O_NONBLOCK          after it,
//   then fstat() and S_ISREG() on the descriptor
//
// The bootstrap's /tmp is created 01777 (daemon_setup.h:19), so any process on the device can
// plant a FIFO at that path. This program plants one and times both opens. It is POSIX C, not
// iOS code: the flags and the check are the whole of what it reproduces.

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static double now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void fail(const char *what) {
  fprintf(stderr, "%s: %s\n", what, strerror(errno));
  exit(1);
}

/* The open the daemon did before the patch: no O_NONBLOCK, so a FIFO with no reader waits. */
static int open_before(const char *path) {
  return open(path, O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW, 0644);
}

/* The open the patch uses: O_NONBLOCK, and only a regular file is accepted. */
static int open_after(const char *path) {
  int fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW | O_NONBLOCK, 0644);
  if (fd < 0) return -1;
  struct stat st;
  if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
    close(fd);
    errno = EINVAL;
    return -1;
  }
  return fd;
}

/* open_before() in a child, so the parent can say how long it stays blocked instead of hanging. */
static void time_open_before(const char *path, double wait_ms) {
  int pipefd[2];
  if (pipe(pipefd) != 0) fail("pipe");

  double started = now_ms();
  pid_t pid = fork();
  if (pid < 0) fail("fork");
  if (pid == 0) {
    close(pipefd[0]);
    int fd = open_before(path);
    double took = now_ms() - started;
    char msg[160];
    int n = snprintf(msg, sizeof msg, "%s|%.1f", fd >= 0 ? "returned" : "failed", took);
    if (fd >= 0) close(fd);
    (void)!write(pipefd[1], msg, (size_t)n);
    _exit(0);
  }

  close(pipefd[1]);
  fd_set set;
  FD_ZERO(&set);
  FD_SET(pipefd[0], &set);
  struct timeval tv;
  tv.tv_sec = (time_t)(wait_ms / 1000.0);
  tv.tv_usec = (suseconds_t)((long)wait_ms % 1000 * 1000);

  int ready = select(pipefd[0] + 1, &set, NULL, NULL, &tv);
  double elapsed = now_ms() - started;

  if (ready == 0) {
    printf("  before the patch: open() with no O_NONBLOCK is STILL BLOCKED after %.1f ms\n", elapsed);
    printf("                    the FIFO has no reader, so the open never returns: the daemon\n");
    printf("                    never reaches its accept loop\n");
    kill(pid, SIGKILL);
    waitpid(pid, NULL, 0);
    close(pipefd[0]);
    return;
  }

  char buf[160] = {0};
  ssize_t n = read(pipefd[0], buf, sizeof buf - 1);
  close(pipefd[0]);
  waitpid(pid, NULL, 0);
  if (n > 0) printf("  before the patch: open() %s after %.1f ms (%s)\n", buf, elapsed, strerror(errno));
  else printf("  before the patch: open() returned after %.1f ms\n", elapsed);
}

int main(void) {
  char dir[] = "/tmp/iauth-fifo-XXXXXX";
  if (!mkdtemp(dir)) fail("mkdtemp");

  char path[256];
  snprintf(path, sizeof path, "%s/idroid-stderr.log", dir);

  if (mkfifo(path, 0644) != 0) fail("mkfifo");
  struct stat planted;
  if (stat(path, &planted) != 0) fail("stat");
  printf("planted a FIFO at %s (%s)\n\n", path, S_ISFIFO(planted.st_mode) ? "a FIFO" : "NOT a FIFO");

  time_open_before(path, 1000.0);

  printf("\n");
  double started = now_ms();
  errno = 0;
  int fd = open_after(path);
  double took = now_ms() - started;
  if (fd >= 0) {
    printf("  after the patch: open() RETURNED a descriptor after %.1f ms - wrong, the FIFO was accepted\n", took);
    close(fd);
  } else {
    printf("  after the patch: open() refused it after %.1f ms: %s\n", took, strerror(errno));
    printf("                   O_NONBLOCK has nothing to wait for, so the daemon carries on\n");
  }

  printf("\n");
  char regular[256];
  snprintf(regular, sizeof regular, "%s/regular.log", dir);
  started = now_ms();
  fd = open_after(regular);
  took = now_ms() - started;
  if (fd < 0) {
    printf("  a regular file at the same path: REFUSED after %.1f ms: %s - wrong\n", took, strerror(errno));
  } else {
    printf("  a regular file at the same path: accepted after %.1f ms, as before\n", took);
    close(fd);
  }

  unlink(path);
  unlink(regular);
  rmdir(dir);
  return 0;
}
