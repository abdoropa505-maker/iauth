// SPDX-License-Identifier: GPL-3.0-or-later
//
// What a symlink planted at the SINF cache path does to a write, with and without O_NOFOLLOW.
// auth_compat.mm:4581 opens <root>/tmp/idroid_sinf_<item id>.bin with
//
//   open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600)                  before the patch
//   open(path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600)   after it,
//   and reads it back at :4593 with dataWithContentsOfFile:
//
// The name is predictable and the directory is created 01777 (daemon_setup.h:19), so a link can
// be planted before the file exists. This program plants one over a file it owns and shows the
// file being emptied and overwritten through the link, then shows O_NOFOLLOW refusing it. POSIX
// C, not iOS code.

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ORIGINAL "an unrelated file's contents\n"
#define WRITTEN "what the writer put there\n"

static void fail(const char *what) {
  fprintf(stderr, "%s: %s\n", what, strerror(errno));
  exit(1);
}

static void write_file(const char *path, const char *text) {
  int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) fail("open for writing");
  size_t len = strlen(text);
  if (write(fd, text, len) != (ssize_t)len) fail("write");
  close(fd);
}

static void show(const char *label, const char *path) {
  char buf[256] = {0};
  int fd = open(path, O_RDONLY);
  if (fd < 0) fail("open for reading");
  ssize_t n = read(fd, buf, sizeof buf - 1);
  close(fd);
  if (n < 0) fail("read");
  while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
  struct stat st;
  if (stat(path, &st) != 0) fail("stat");
  printf("  %-22s %lld bytes: \"%s\"\n", label, (long long)st.st_size,
         n > 0 ? buf : "");
}

int main(void) {
  char dir[] = "/tmp/iauth-link-XXXXXX";
  if (!mkdtemp(dir)) fail("mkdtemp");

  char target[256], link[256];
  snprintf(target, sizeof target, "%s/somebody-elses-file", dir);
  snprintf(link, sizeof link, "%s/idroid_sinf_1234567890.bin", dir);

  write_file(target, ORIGINAL);
  if (symlink(target, link) != 0) fail("symlink");

  printf("planted a symlink at %s\n", link);
  printf("  it points at      %s\n\n", target);

  printf("before the patch: open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600)\n");
  int fd = open(link, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) {
    printf("  open REFUSED: %s - not what the old code does\n", strerror(errno));
  } else {
    size_t len = strlen(WRITTEN);
    if (write(fd, WRITTEN, len) != (ssize_t)len) fail("write through the link");
    close(fd);
    printf("  open SUCCEEDED through the link, wrote %zu bytes\n", len);
    show("the target file now", target);
    if (strcmp(ORIGINAL, WRITTEN) != 0) {
      printf("  the file the link pointed at was truncated and overwritten: the writer never\n");
      printf("  touched that path itself\n");
    }
  }

  printf("\n");
  write_file(target, ORIGINAL);
  show("target reset to", target);
  printf("\nafter the patch: the same open with O_NOFOLLOW | O_CLOEXEC\n");
  errno = 0;
  fd = open(link, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
  if (fd >= 0) {
    printf("  open RETURNED a descriptor: the link was followed - wrong\n");
    close(fd);
  } else {
    printf("  open refused it: %s\n", strerror(errno));
    show("the target file now", target);
    printf("  untouched\n");
  }

  unlink(link);
  unlink(target);
  rmdir(dir);
  return 0;
}
