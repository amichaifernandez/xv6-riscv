// appendtest: O_APPEND writes larger than one filewrite chunk.
// Every record must come out contiguous and complete.
#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "user/user.h"

#define BIG    8192  // large record: more than 2 chunks of 3072 bytes
#define NBIG   12    // large records per writer
#define SMALL  16    // small record
#define NSMALL 200   // small records
#define FNAME  "apt_file"

static char buf[2 * NBIG * BIG]; // whole file is read back into here
static char rec[BIG];

// One child: append n records of sz bytes, each sz-1 copies of c
// followed by '\n'. Each record is ONE write() call.
static void
appender(char c, int sz, int n)
{
  int fd = open(FNAME, O_WRONLY | O_APPEND);
  if (fd < 0)
    exit(1);
  memset(rec, c, sz);
  rec[sz - 1] = '\n';
  for (int i = 0; i < n; i++)
    if (write(fd, rec, sz) != sz)
      exit(1);
  close(fd);
  exit(0);
}

static int
readfile(char *path, char *b, int max)
{
  int fd = open(path, O_RDONLY);
  if (fd < 0)
    return -1;
  int n = 0, r;
  while (n < max && (r = read(fd, b + n, max - n)) > 0)
    n += r;
  close(fd);
  return n;
}

// Two writers append at the same time: n1 records of sz1 bytes ('c1')
// and n2 records of sz2 bytes ('c2'). Then walk the file record by
// record: each must be whole, and the counts must match.
static int
run(char *name, char c1, int sz1, int n1, char c2, int sz2, int n2)
{
  int s1, s2, n, p, sz, nc1 = 0, nc2 = 0;
  int expect = sz1 * n1 + sz2 * n2;

  printf("test %s: ", name);
  unlink(FNAME);
  close(open(FNAME, O_CREATE | O_WRONLY));

  if (fork() == 0)
    appender(c1, sz1, n1);
  if (fork() == 0)
    appender(c2, sz2, n2);
  wait(&s1);
  wait(&s2);
  if (s1 != 0 || s2 != 0) {
    printf("FAIL: a writer's write() failed\n");
    return 1;
  }

  n = readfile(FNAME, buf, sizeof(buf));
  if (n != expect) {
    printf("FAIL: file is %d bytes, expected %d\n", n, expect);
    return 1;
  }

  for (p = 0; p < n; p += sz) {
    char c = buf[p];
    if (c == c1)
      sz = sz1;
    else if (c == c2)
      sz = sz2;
    else {
      printf("FAIL: no record starts at offset %d\n", p);
      return 1;
    }
    if (p + sz > n) {
      printf("FAIL: record at offset %d is cut off\n", p);
      return 1;
    }
    for (int j = 0; j < sz - 1; j++) {
      if (buf[p + j] != c) {
        printf("FAIL: %c record at offset %d split after %d bytes"
               " (found %c)\n", c, p, j, buf[p + j]);
        return 1;
      }
    }
    if (buf[p + sz - 1] != '\n') {
      printf("FAIL: record at offset %d has no newline\n", p);
      return 1;
    }
    if (c == c1)
      nc1++;
    else
      nc2++;
  }
  if (nc1 != n1 || nc2 != n2) {
    printf("FAIL: counts %d and %d, expected %d and %d\n", nc1, nc2, n1, n2);
    return 1;
  }
  printf("OK (%d + %d records, %d bytes)\n", nc1, nc2, n);
  unlink(FNAME);
  return 0;
}

int
main(int argc, char *argv[])
{
  int failures = 0;

  // two processes, each appending 8 KB records
  failures += run("big_big", 'A', BIG, NBIG, 'B', BIG, NBIG);
  // one process appending 8 KB records, another appending 16-byte ones
  failures += run("big_small", 'L', BIG, NBIG, 's', SMALL, NSMALL);

  if (failures == 0)
    printf("appendtest: ALL 2 TESTS PASSED\n");
  else
    printf("appendtest: %d FAILURE(S)\n", failures);
  exit(failures != 0);
}
