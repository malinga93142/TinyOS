#ifndef BLOCKDEV_H
#define BLOCKDEV_H
#include <stdint.h>
#define MAX_STRLEN 0x10
struct blockdev {
 char name[16];
 uint32_t block_size;
 uint32_t block_count;
 uint32_t max_io_blks;
 void *ctx;
 int (*read)(struct blockdev *, uint64_t lba, uint32_t n, void *buf);
 int (*write)(struct blockdev*, uint64_t lba, uint32_t n, const void *buf);
};

#define BD_MAX 0x10
// extern struct blockdev *bd_table[BD_MAX];
int bd_register(struct blockdev *bd);
struct blockdev *bd_find(const char *name);
int bd_read(struct blockdev *, uint64_t lba, uint32_t n, void *buf);
int bd_write(struct blockdev*, uint64_t lba, uint32_t n, const void *buf);
int bd_partition(struct blockdev *parent, const char *name,
 uint64_t first, uint64_t count, struct blockdev *out);
#endif // BLOCKDEV_H