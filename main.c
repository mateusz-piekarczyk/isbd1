// Mateusz Piekarczyk
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>

size_t block_size = 8 * 1024 * 1024;

unsigned long long ns_diff(struct timespec a, struct timespec b) {
  unsigned long long sec = b.tv_sec - a.tv_sec;
  long long nsec = b.tv_nsec - a.tv_nsec;
  if (nsec < 0) {
    nsec += 1000000000LL;
    --sec;
  }
  if (sec < 0) return 0;
  return sec * 1000000000ULL + (unsigned long long)nsec;
}

unsigned long long count_bits(const unsigned char *buf, size_t len) {
  unsigned long long sum = 0;
  for (size_t i = 0; i < len; ++i) {
    sum += __builtin_popcount(buf[i]);
  }
  return sum;
}

void read_seq(int fd, off_t fsize, unsigned long long *time_ns, unsigned long long *sum_bits) {
  lseek(fd, 0, SEEK_SET);
  unsigned char *buf = malloc(block_size);
  if (!buf) {
    perror("malloc failed");
    exit(1);
  }

  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC, &t0);

  off_t left = fsize;
  unsigned long long sum = 0;
  while (left > 0) {
    size_t n = (left > (off_t)block_size) ? block_size : (size_t)left;
    ssize_t r = read(fd, buf, n);
    if (r <= 0) break;
    sum += count_bits(buf, (size_t)r);
    left -= r;
  }

  clock_gettime(CLOCK_MONOTONIC, &t1);
  *time_ns = ns_diff(t0, t1);
  *sum_bits = sum;
  free(buf);
}

void read_alt(int fd, off_t fsize, unsigned long long *time_ns, unsigned long long *sum_bits) {
  unsigned long long nblocks = (fsize + block_size - 1) / block_size;
  unsigned char *buf = malloc(block_size);
  if (!buf) {
    perror("malloc failed");
    exit(1);
  }

  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC, &t0);

  unsigned long long left = 0, right = nblocks - 1;
  bool front = true;
  unsigned long long sum = 0;

  for (unsigned long long i = 0; i < nblocks; ++i) {
    unsigned long long bi = front ? left++ : right--;
    front = !front;
    off_t off = bi * block_size;
    size_t n = ((off + block_size) > fsize) ? (size_t)(fsize - off) : block_size;
    lseek(fd, off, SEEK_SET);
    ssize_t r = read(fd, buf, n);
    if (r <= 0) break;
    sum += count_bits(buf, (size_t)r);
  }

  clock_gettime(CLOCK_MONOTONIC, &t1);
  *time_ns = ns_diff(t0, t1);
  *sum_bits = sum;
  free(buf);
}

void mmap_seq(int fd, off_t fsize, unsigned long long *time_ns, unsigned long long *sum_bits) {
  unsigned char *map = mmap(NULL, fsize, PROT_READ, MAP_PRIVATE, fd, 0);
  if (map == MAP_FAILED) {
    perror("mmap failed");
    exit(1);
  }

  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC, &t0);

  unsigned long long sum = 0;
  for (off_t off = 0; off < fsize; off += block_size) {
    size_t n = ((off + block_size) > fsize) ? (size_t)(fsize - off) : block_size;
    sum += count_bits(map + off, n);
  }

  clock_gettime(CLOCK_MONOTONIC, &t1);
  *time_ns = ns_diff(t0, t1);
  *sum_bits = sum;
  munmap(map, fsize);
}

void mmap_alt(int fd, off_t fsize, unsigned long long *time_ns, unsigned long long *sum_bits) {
  unsigned char *map = mmap(NULL, fsize, PROT_READ, MAP_PRIVATE, fd, 0);
  if (map == MAP_FAILED) {
    perror("mmap failed");
    exit(1);
  }

  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC, &t0);

  unsigned long long nblocks = (fsize + block_size - 1) / block_size;
  unsigned long long left = 0, right = nblocks - 1;
  bool front = true;
  unsigned long long sum = 0;

  for (unsigned long long i = 0; i < nblocks; ++i) {
    unsigned long long bi = front ? left++ : right--;
    front = !front;
    off_t off = bi * block_size;
    size_t n = ((off + block_size) > fsize) ? (size_t)(fsize - off) : block_size;
    sum += count_bits(map + off, n);
  }

  clock_gettime(CLOCK_MONOTONIC, &t1);
  *time_ns = ns_diff(t0, t1);
  *sum_bits = sum;
  munmap(map, fsize);
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "./main <nazwa_pliku>\n");
    return 1;
  }

  const char *file = argv[1];
  int fd = open(file, O_RDONLY);
  if (fd < 0) {
    perror("open failed");
    return 1;
  }

  struct stat st;
  fstat(fd, &st);
  off_t fsize = st.st_size;

  if (fsize == 0) {
    perror("zero length file");
    return 1;
  }

  unsigned long long t1,h1,t2,h2,t3,h3,t4,h4;

  read_seq(fd, fsize, &t1, &h1);
  read_alt(fd, fsize, &t2, &h2);
  mmap_seq(fd, fsize, &t3, &h3);
  mmap_alt(fd, fsize, &t4, &h4);

  close(fd);

  printf("1) read()  sekwencyjnie:  %12llu ns,  suma zapalonych bitów: %llu\n", t1, h1);
  printf("2) read()  losowo:        %12llu ns,  suma zapalonych bitów: %llu\n", t2, h2);
  printf("3) mmap()  sekwencyjnie:  %12llu ns,  suma zapalonych bitów: %llu\n", t3, h3);
  printf("4) mmap()  losowo:        %12llu ns,  suma zapalonych bitów: %llu\n", t4, h4);

  return 0;
}
