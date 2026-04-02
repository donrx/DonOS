#pragma once
#include "task.h"

void sched_init();
void sched_add(Task *t);
void schedule();
Task* sched_current();
