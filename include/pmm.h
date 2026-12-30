#ifndef PMM_H
#define PMM_H

#include <stdint.h>
#include <stddef.h>

#define PAGE_SIZE 4096

void pmm_init(uint32_t magic, uint32_t mbi_addr);
void *pmm_alloc(void);
void pmm_free(void *addr);
uint64_t pmm_total_pages(void);
uint64_t pmm_free_pages(void);

void pmm_print_map(uint32_t magic, uint32_t mbi_addr);
#endif
