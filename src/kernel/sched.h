#pragma once
#include "task.h"
#include "result.h"

DonResult sched_init();
void sched_add(Task *t);
void schedule();
Task* sched_current();
