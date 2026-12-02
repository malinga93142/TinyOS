#include "../include/pci.h"
#include "../include/nvme.h"
#include "../include/paging.h"
#include "../include/printk.h"
#include <stdint.h>

int nvme_probe(uint8_t bus, uint8_t dev, uint8_t func) {
 pci_write_word(bus, dev, func, 0x04, pci_read_word(bus, dev,  func,  0x4) | 0x06);
 uint32_t lo = pci_config_read(bus, dev, func, 0x10);
 uint32_t hi = pci_config_read(bus, dev, func, 0x14);
 if ((lo & 0x6) != 0x4) {
  kprintf("[NVMe] BAR0 is not 64-bit memory\n");
  return -1;
 }
 uint64_t pa = ((uint64_t)hi << 32) | (lo & 0xFFFFFFF0);
 for (int i = 0; i < 4; i++) {
  paging_map_page((uint64_t)PA_TO_VA_MMIO(pa + i * (PAGE_SIZE)),  pa + i * PAGE_SIZE, PAGE_PRESENT | PAGE_PWT | PAGE_PCD | PAGE_WRITE);
 }
 volatile uint32_t *r = (volatile uint32_t *)PA_TO_VA_MMIO(pa);
 uint32_t cap_lo = r[NVME_REG_CAP / 4], cap_hi = r[NVME_REG_CAP / 4 + 1];
 uint32_t vs = r[NVME_REG_VS / 4];

 kprintf("[NVMe] BAR0=%lx VS=%u.%u\n", pa, vs >> 0x10, (vs >> 0x8) & 0xff);
 kprintf("[NVMe] max queue entries=%u timeout=%u ms  doorbell stride=%u\n",
  (cap_lo & 0xffff)+1, ((cap_lo >> 0x18) & 0xff)*500, cap_hi & 0xf);
 kprintf("[NVMe] CC.EN=%u CSTS.RDY=%u\n", r[NVME_REG_CC / 4] & 1, r[NVME_REG_CSTS / 4] & 1);
 return nvme_init(r);
}

static inline void mmio_write32(volatile void *addr, uint32_t val) {
 __asm__ volatile("movl %0, (%1)"::"r"(val), "r"(addr):"memory");
}
static inline uint32_t mmio_read32(volatile void *addr) {
 uint32_t ret;
 __asm__ volatile("movl (%1), %0":"=r"(ret):"r"(addr):"memory");
 return ret;
}

static inline void mmio_write64(volatile void *addr, uint64_t val) {
 __asm__ volatile("movq %0, (%1)"::"r"(val), "r"(addr):"memory");
}
static inline uint64_t mmio_read64(volatile void *addr) {
 uint64_t ret;
 __asm__ volatile("movq (%1), %0":"=r"(ret):"r"(addr):"memory");
 return ret;
}

int nvme_submit_cmd(nvme_queue_t *q, nvme_sqe_t *cmd, uint32_t *out) {
 if (!q || !q->sq || !q->cq || q->size == 0) {
  kprintf("nvme: queue not initialized\n");
  return -3;
 }
 uint32_t cid = q->sq_tail;
 q->sq[q->sq_tail] = *cmd;
 q->sq_tail = (q->sq_tail + 1) % q->size;
 mmio_write32(q->sq_db, q->sq_tail);
 volatile nvme_cqe_t *cqe = &q->cq[q->cq_head];
 while ((cqe->status & 1) != q->phase) {
  __asm__ volatile("pause":::"memory");
 }
 uint16_t status_code = cqe->status >> 1;
 if (out) { 
  *out = cqe->result;
 }
 q->cq_head++;
 if (q->cq_head == q->size) {
  q->cq_head = 0;
  q->phase ^= 1;
 }
 mmio_write32(q->cq_db, q->cq_head);
 return (status_code == 0) ? 0: -1;
}
void nvme_fill_rw(nvme_sqe_t *c, uint8_t opcode, uint16_t cid, uint32_t nsid,
                  uint64_t lba, uint32_t nblocks, uint64_t prp1, uint64_t prp2)
{
	*c = (nvme_sqe_t){0};
	c->cdw0  = (uint32_t)opcode | ((uint32_t)cid << 16);
	c->nsid  = nsid;
	c->prp1  = prp1;
	c->prp2  = prp2;
	c->cdw10 = (uint32_t)lba;                     /* starting block, low 32 bits */
	c->cdw11 = (uint32_t)(lba >> 32);             /* starting block, high 32 bits */
	c->cdw12 = (nblocks - 1) & 0xFFFF;            /* count is zero-based */
}
