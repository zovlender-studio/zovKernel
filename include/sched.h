#ifndef SCHED_H
#define SCHED_H

#include <stdint.h>

#define MAX_TASKS 16
#define TASK_STACK_SIZE 16384

typedef struct task {
    uint64_t rsp;
    int id;
    int state;
    void (*entry)(void);
    uint64_t cr3;
} task_t;

extern task_t *current_task;
extern volatile int need_resched;

void sched_init(void);
int  sched_create(void (*entry)(void));
void sched_yield(void);
void sched_exit(void);
int  sched_user_alive(void);
int  sched_kill_user(void);   /* 1 = убили, 0 = некого */
void sched_tick(void);
void sched_start(void);
uint64_t sched_pick_next(uint64_t old_rsp);

#endif

int sched_create_user(void (*entry)(void), uint64_t user_rsp, uint64_t cr3);

