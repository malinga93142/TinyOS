#include "../include/blockdev.h"
#include "../include/kstring.h"
#include <stddef.h>


static struct blockdev *bd_table[BD_MAX];
int bd_register(struct blockdev *bd) {
 if (!bd || !bd->read || !bd->write || !bd->block_size || !bd->max_io_blks)
  return -1;
 for (int i = 0; i < BD_MAX; i++) {
  if (bd_table[i] && kmemcmp(bd_table[i]->name, bd->name, MAX_STRLEN) == 0) {
   return -1; // duplicate name
  }
 }
 for (int i = 0; i < BD_MAX; i++) {
  if (!bd_table[i]) { bd_table[i] = bd; return 0; }
 }
 return -1;
}

struct blockdev *bd_find(const char *name) {
 for (int i = 0; i < BD_MAX; i++) {
  if (bd_table[i] && kstrcmp(bd_table[i]->name, name) == 0)
   return bd_table[i];
 }
 return NULL;
}
static int bd_rw(struct blockdev *bd, int is_write, uint64_t lba, uint32_t n, void *buf)
{
	if (!bd || n == 0 || lba >= bd->block_count || n > bd->block_count - lba)
		return -1;
 
	uint8_t *p = buf;
	while (n) {
		uint32_t c = n < bd->max_io_blks ? n : bd->max_io_blks;
		int r = is_write ? bd->write(bd, lba, c, p) : bd->read(bd, lba, c, p);
		if (r)
			return -1;
		lba += c;
		n   -= c;
		p   += (size_t)c * bd->block_size;
	}
	return 0;
}
int bd_read(struct blockdev *bd, uint64_t lba, uint32_t n, void *buf) {
 return bd_rw(bd, 0, lba, n, buf); 
}
int bd_write(struct blockdev *bd, uint64_t lba, uint32_t n, const void *buf) {
 return bd_rw(bd, 1, lba, n, (void *)buf);
}