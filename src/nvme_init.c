/* nvme_init.c: bring up the controller, admin queue, one I/O queue pair.
 *
 * Needs (from your kernel): pmm_alloc_frame, paging_map_page, PA_TO_VA, PAGE_PRESENT,
 * PAGE_WRITE, kprintf, kmemset/kmemcpy.
 */
#include <stdint.h>
#include "../include/nvme.h"
#include "../include/paging.h"
#include "../include/printk.h"
#include "../include/pmm.h"
#include "../include/kstring.h"
int nvme_submit_cmd(nvme_queue_t *q, nvme_sqe_t *cmd, uint32_t *out);
int nvme_bd_setup(uint32_t nsid, uint32_t block_size, uint64_t block_count,
		  void *bounce_va, uint64_t bounce_phys);
/* Change this one macro if RAM frames are reached through a different mapping. */
#define NVME_DMA_VA(pa)   ((void *)PA_TO_VA_MMIO(pa))

#define NVME_QSIZE        64u             /* 64 * 64 B = exactly one page for the SQ */
#define NVME_SPIN         100000000UL
#define NVME_REG_INTMS    0x0C
#define NVME_CSTS_CFS     (1u << 1)

nvme_queue_t nvme_admin_q, nvme_io_q;     /* add "extern" declarations to nvme.h */

static volatile uint32_t *regs;           /* mapped BAR0 */

static uint32_t rd32(uint32_t off)             { return regs[off / 4]; }
static void     wr32(uint32_t off, uint32_t v) { regs[off / 4] = v; }

static int wait_rdy(uint32_t want)
{
	for (unsigned long i = 0; i < NVME_SPIN; i++) {
		uint32_t s = rd32(NVME_REG_CSTS);
		if (want && (s & NVME_CSTS_CFS))
			return -1;                      /* controller reports fatal status */
		if ((s & NVME_CSTS_READY) == want)
			return 0;
	}
	return -1;
}

/* One zeroed, page-aligned frame the controller can DMA to. */
static void *dma_page(uint64_t *pa)
{
	*pa = pmm_alloc_frame();
	void *va = NVME_DMA_VA(*pa);
	paging_map_page((uint64_t)va, *pa, PAGE_PRESENT | PAGE_WRITE);  /* drop if already direct-mapped */
	kmemset(va, 0, 4096);
	return va;
}

static void queue_setup(nvme_queue_t *q, uint16_t qid, uint32_t dstrd)
{
	q->sq = dma_page(&q->sq_pa);
	q->cq = dma_page(&q->cq_pa);
	q->qid = qid;
	q->size = NVME_QSIZE;
	q->sq_tail = 0;
	q->cq_head = 0;
	q->phase = 1;                           /* CQ is zeroed, controller starts at phase 1 */
	q->sq_db = (volatile uint32_t *)((volatile uint8_t *)regs + NVME_SQ_TAIL_DB(qid, dstrd));
	q->cq_db = (volatile uint32_t *)((volatile uint8_t *)regs + NVME_CQ_HEAD_DB(qid, dstrd));
}

static int admin(uint8_t op, uint32_t nsid, uint64_t prp1, uint32_t cdw10, uint32_t cdw11)
{
	nvme_sqe_t c;
	kmemset(&c, 0, sizeof c);
	c.cdw0  = op;
	c.nsid  = nsid;
	c.prp1  = prp1;
	c.cdw10 = cdw10;
	c.cdw11 = cdw11;
	return nvme_submit_cmd(&nvme_admin_q, &c, NULL);
}

int nvme_init(volatile uint32_t *r)
{
	regs = r;

	uint64_t cap = ((uint64_t)rd32(NVME_REG_CAP + 4) << 32) | rd32(NVME_REG_CAP);
	uint32_t dstrd = (uint32_t)NVME_CAP_DSTRD(cap);
	if (NVME_QSIZE > NVME_CAP_MQES(cap) + 1) {
		kprintf("[NVMe] queue size %u exceeds controller max\n", NVME_QSIZE);
		return -1;
	}

	/* 1. disable and wait until it is really off */
	wr32(NVME_REG_CC, 0);
	if (wait_rdy(0)) { kprintf("[NVMe] timeout waiting for RDY=0\n"); return -1; }
	wr32(NVME_REG_INTMS, 0xFFFFFFFFu);      /* we poll: mask all interrupt vectors */

	/* 2. admin queue: sizes (zero-based) and physical addresses */
	queue_setup(&nvme_admin_q, 0, dstrd);
	wr32(NVME_REG_AQA, ((NVME_QSIZE - 1) << 16) | (NVME_QSIZE - 1));
	wr32(NVME_REG_ASQ,     (uint32_t)nvme_admin_q.sq_pa);
	wr32(NVME_REG_ASQ + 4, (uint32_t)(nvme_admin_q.sq_pa >> 32));
	wr32(NVME_REG_ACQ,     (uint32_t)nvme_admin_q.cq_pa);
	wr32(NVME_REG_ACQ + 4, (uint32_t)(nvme_admin_q.cq_pa >> 32));

	/* 3. enable: 64-byte SQ entries (2^6), 16-byte CQ entries (2^4), 4 KiB pages */
	wr32(NVME_REG_CC, NVME_CC_EN | NVME_CC_IOSQES(6) | NVME_CC_IOCQES(4));
	if (wait_rdy(1)) { kprintf("[NVMe] timeout or fatal status waiting for RDY=1\n"); return -1; }
	kprintf("[NVMe] controller ready\n");
	/* 4. I/O queue pair 1: create the CQ first, then the SQ that points at it */
	queue_setup(&nvme_io_q, 1, dstrd);
	if (admin(NVME_ADM_CREATE_CQ, 0, nvme_io_q.cq_pa,
		  ((NVME_QSIZE - 1) << 16) | 1,      /* size-1 | qid */
		  1)) {                              /* PC=1 (contiguous), IEN=0 */
		kprintf("[NVMe] Create I/O CQ failed\n");
		return -1;
	}
	if (admin(NVME_ADM_CREATE_SQ, 0, nvme_io_q.sq_pa,
		  ((NVME_QSIZE - 1) << 16) | 1,
		  1 | (1u << 16))) {                 /* PC=1, CQID=1 */
		kprintf("[NVMe] Create I/O SQ failed\n");
		return -1;
	}

	/* 5. sanity check the whole pipeline: Identify Namespace 1 */
	uint64_t id_pa;
	uint8_t *id = dma_page(&id_pa);
	if (admin(NVME_ADM_IDENTIFY, 1, id_pa, 0, 0)) {
		kprintf("[NVMe] Identify namespace failed\n");
		return -1;
	}
	uint64_t nsze;
	uint32_t lbaf;
	kmemcpy(&nsze, id, 8);
	kmemcpy(&lbaf, id + 128 + 4 * (id[26] & 0x0F), 4);
	uint32_t bsize = 1u << ((lbaf >> 0x10) & 0xff);
	kprintf("[NVMe] ns1: blocks=%lx block_size=%u\n", nsze, 1u << ((lbaf >> 16) & 0xFF));


	uint64_t bounce_pa;
	void *bounce_va = dma_page(&bounce_pa);
	if (nvme_bd_setup(1, bsize, nsze, bounce_va, bounce_pa)) {
	 kprintf("[NVMe] registering nvme0 failed\n");
	 return -1;
	}
	kprintf("[NVMe] registered block device nvme0\n");
	return 0;
}