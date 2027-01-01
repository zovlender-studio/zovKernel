#include "sched.h"
#include "pmm.h"
#include "vmm.h"
#include "spinlock.h"
#include "vga.h"

static task_t tasks[MAX_TASKS];
static int task_count = 0;
static int current_idx = 0;
static int user_idx = -1;

task_t *current_task = 0;
volatile int need_resched = 0;

static uint64_t setup_stack(void (*entry)(void), uint8_t *stack) {
    uint64_t *sp = (uint64_t *)(stack + TASK_STACK_SIZE);

    /* iretq-фрейм (5 qword) для возврата в kernel-режим задачи */
    *--sp = 0x10;                /* ss */
    *--sp = (uint64_t)stack + TASK_STACK_SIZE - 64; /* rsp */
    *--sp = 0x202;               /* rflags */
    *--sp = 0x08;                /* cs */
    *--sp = (uint64_t)entry;     /* rip */

    /* vector + error_code */
    *--sp = 0;                   /* vector */
    *--sp = 0;                   /* error_code */

    /* 15 регистров как в isr_common (порядок push: rax..r15, значит pop r15..rax) */
    *--sp = 0; /* rax */
    *--sp = 0; /* rbx */
    *--sp = 0; /* rcx */
    *--sp = 0; /* rdx */
    *--sp = 0; /* rsi */
    *--sp = 0; /* rdi */
    *--sp = 0; /* rbp */
    *--sp = 0; /* r8 */
    *--sp = 0; /* r9 */
    *--sp = 0; /* r10 */
    *--sp = 0; /* r11 */
    *--sp = 0; /* r12 */
    *--sp = 0; /* r13 */
    *--sp = 0; /* r14 */
    *--sp = 0; /* r15 */

    return (uint64_t)sp;
}

void sched_init(void) {
    task_count = 0;
    current_idx = 0;
    user_idx = -1;
    current_task = 0;
    need_resched = 0;
    vga_puts("SCHED: initialized\n");
}

int sched_create(void (*entry)(void)) {
    if (task_count >= MAX_TASKS) return -1;

    int pages = TASK_STACK_SIZE / PAGE_SIZE;
    uint8_t *stack = (uint8_t *)pmm_alloc();
    for (int i = 1; i < pages; i++) (void)pmm_alloc();

    int id = task_count++;
    tasks[id].id = id;
    tasks[id].entry = entry;
    tasks[id].state = 0;
    tasks[id].rsp = setup_stack(entry, stack);
    tasks[id].cr3 = vmm_create_address_space();

    vga_printf("SCHED: created task %d (entry=%p, rsp=%p)\n",
               id, (void *)entry, (void *)tasks[id].rsp);
    return id;
}

void sched_tick(void) {
    static int counter = 0;
    if (task_count < 2) return;
    uint64_t flags = irq_save();
    counter++;
    if (counter >= 10) {
        counter = 0;
        need_resched = 1;
    }
    irq_restore(flags);
}

uint64_t sched_pick_next(uint64_t old_rsp) {
    if (!need_resched) return old_rsp;
    need_resched = 0;

    tasks[current_idx].rsp = old_rsp;

    int next = current_idx;
    do {
        next = (next + 1) % task_count;
    } while (tasks[next].state == 1 && next != current_idx);
    current_idx = next;
    current_task = &tasks[next];

    /* переключаем адресное пространство, если отличается */
    uint64_t cr3 = tasks[next].cr3;
    if (cr3) {
        uint64_t cur_cr3;
        __asm__ volatile ("mov %%cr3, %0" : "=r"(cur_cr3));
        if (cur_cr3 != cr3)
            vmm_switch(cr3);
    }

    return tasks[next].rsp;
}

/* задача больше не получает процессор; уйдём с неё на ближайшем тике */
void sched_exit(void) {
    if (!current_task) return;
    current_task->state = 1;
    need_resched = 1;
}

int sched_user_alive(void) {
    return user_idx >= 0 && tasks[user_idx].state != 1;
}

int sched_kill_user(void) {
    if (user_idx < 0 || tasks[user_idx].state == 1) return 0;
    tasks[user_idx].state = 1;
    if (current_task == &tasks[user_idx]) need_resched = 1;
    return 1;
}

void sched_yield(void) {
    sched_tick();
}

void sched_start(void) {
    if (task_count == 0) return;
    current_idx = 0;
    current_task = &tasks[0];

    uint64_t rsp = tasks[0].rsp;
    __asm__ volatile (
        "mov %0, %%rsp\n"
        "pop %%r15\n"
        "pop %%r14\n"
        "pop %%r13\n"
        "pop %%r12\n"
        "pop %%r11\n"
        "pop %%r10\n"
        "pop %%r9\n"
        "pop %%r8\n"
        "pop %%rbp\n"
        "pop %%rdi\n"
        "pop %%rsi\n"
        "pop %%rdx\n"
        "pop %%rcx\n"
        "pop %%rbx\n"
        "pop %%rax\n"
        "add $16, %%rsp\n"
        "iretq\n"
        : : "r"(rsp)
    );
}

int sched_create_user(void (*entry)(void), uint64_t user_rsp, uint64_t cr3) {
    /* слот завершённой программы используем заново */
    int id = user_idx >= 0 && tasks[user_idx].state == 1 ? user_idx : task_count;
    if (id >= MAX_TASKS) return -1;
    if (id == task_count) task_count++;
    tasks[id].id = id;
    tasks[id].entry = entry;
    tasks[id].state = 0;
    tasks[id].cr3 = cr3;
    user_idx = id;

    static uint8_t kern_stack[8192] __attribute__((aligned(16)));
    uint64_t *k = (uint64_t *)(kern_stack + sizeof(kern_stack));

    *--k = 0x23;             /* ss */
    *--k = user_rsp;         /* rsp */
    *--k = 0x202;            /* rflags */
    *--k = 0x1B;             /* cs */
    *--k = (uint64_t)entry;  /* rip */

    *--k = 0;                /* vector */
    *--k = 0;                /* error_code */

    for (int i = 0; i < 15; i++) *--k = 0;

    tasks[id].rsp = (uint64_t)k;

    vga_printf("SCHED: created user task %d (entry=%p, rsp=%p, cr3=%p)\n",
               id, (void *)entry, (void *)user_rsp, (void *)cr3);
    return id;
}
