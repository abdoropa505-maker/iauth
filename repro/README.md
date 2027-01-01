# repro

Two small POSIX programs that show what the opens in `src/daemon_setup.h` and
`src/auth_compat.mm` do to a path in the bootstrap's world-writable `/tmp`. They are not part of
the package and nothing in the build reads them.

`src/daemon_setup.h:19` creates `<root>/tmp` with mode 01777, so any process on the device can
put a FIFO or a symlink at a log or cache path before the daemon or the tweak opens it. Both
programs plant one and time or compare the two opens.

## fifo-hang

`mkfifo` at a path, then the two opens `daemon_setup.h` uses for the stderr log:

- before the patch, `O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW`: the open never returns, because
  a FIFO with no reader has nothing to write to. The program runs it in a child and reports that
  it is still blocked when it gives up waiting.
- after the patch, the same flags plus `O_NONBLOCK`, then `fstat` and `S_ISREG`: the open fails
  at once, and the daemon carries on. A regular file at the same path is still accepted.

The number that matters is the pair of times: seconds of nothing, then zero.

## symlink-trunc

A file with contents, a symlink to it at the SINF cache path
(`idroid_sinf_<item id>.bin`), then the two opens `auth_compat.mm:4581` uses:

- before the patch, `O_WRONLY | O_CREAT | O_TRUNC`: the write goes through the link, so the file
  the link points at is truncated and overwritten. The writer never named that file.
- after the patch, the same flags plus `O_NOFOLLOW | O_CLOEXEC`: the open fails with `ELOOP` and
  the file the link points at is untouched.

## Running it

```sh
make -C repro run
```

Needs a C compiler and POSIX. It was run on Linux; it should behave the same on macOS. Nothing
here is iOS code, and it does not build the package: it reproduces the open flags and the check,
which is the whole of the change.
