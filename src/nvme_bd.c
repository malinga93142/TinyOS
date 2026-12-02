/*
 * nvme_bd.c - exposes one NVMe namespace as the block device "nvme0".
 *
 * What it does: implements read and write for struct blockdev on top of the
 * NVMe I/O queue. Each request is copied through one page-aligned bounce
 * buffer, so the caller's buffer can be any kernel memory.
 *
 * How to use: call nvme_bd_setup() once after nvme_init() has created the I/O
 * queue, passing the namespace id, block size, block count and a zeroed,
 * mapped page-aligned frame for the bounce buffer. After that, do not call
 * this file directly: use bd_find("nvme0"), then bd_read() / bd_write() from
 * bdev.h with an lba, a block count and a buffer of count * block_size bytes.
 * All of them return 0 on success and -1 on failure.
 */
#include <stdint.h>
#include <string.h>
#include "../include/nvme.h"
#include "../include/blockdev.h"
#include "../include/kstring.h"
extern nvme_queue_t nvme_io_q;
int  nvme_submit_cmd(nvme_queue_t *q, nvme_sqe_t *cmd, uint32_t *out);
void nvme_fill_rw(nvme_sqe_t *c, uint8_t opcode, uint16_t cid, uint32_t nsid,
		  uint64_t lba, uint32_t nblocks, uint64_t prp1, uint64_t prp2);

#define NVME_BOUNCE_SIZE 4096u

static struct blockdev nvme_bd;
static uint8_t  *bounce;
static uint64_t  bounce_pa;
static uint32_t  ns_id;

static int nvme_bd_rw(struct blockdev *bd, uint8_t op, uint64_t lba, uint32_t n, void *buf) {
	uint32_t bytes = n * bd->block_size;
	if (bytes > NVME_BOUNCE_SIZE)
		return -1;

	if (op == NVME_IO_WRITE)
		kmemcpy(bounce, buf, bytes);

	nvme_sqe_t c;
	nvme_fill_rw(&c, op, 0, ns_id, lba, n, bounce_pa, 0);
	if (nvme_submit_cmd(&nvme_io_q, &c, NULL) != 0)
		return -1;

	if (op == NVME_IO_READ)
		kmemcpy(buf, bounce, bytes);
	return 0;
}

static int nvme_bd_read(struct blockdev *bd, uint64_t lba, uint32_t n, void *buf) {
	return nvme_bd_rw(bd, NVME_IO_READ, lba, n, buf);
}

static int nvme_bd_write(struct blockdev *bd, uint64_t lba, uint32_t n, const void *buf) {
	return nvme_bd_rw(bd, NVME_IO_WRITE, lba, n, (void *)buf);
}

int nvme_bd_setup(uint32_t nsid, uint32_t block_size, uint64_t block_count,
		  void *bounce_va, uint64_t bounce_phys) {
	if (bounce)
		return -1;
	if (!bounce_va || block_size < 512 || block_size > NVME_BOUNCE_SIZE ||
	    (block_size & (block_size - 1)))
		return -1;
	bounce    = bounce_va;
	bounce_pa = bounce_phys;
	ns_id     = nsid;
	kmemcpy(nvme_bd.name, "nvme0", 6);
	nvme_bd.block_size    = block_size;
	nvme_bd.block_count   = block_count;
	nvme_bd.max_io_blks = NVME_BOUNCE_SIZE / block_size;
	nvme_bd.ctx           = NULL;
	nvme_bd.read          = nvme_bd_read;
	nvme_bd.write         = nvme_bd_write;
	return bd_register(&nvme_bd);
}
