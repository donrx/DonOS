#pragma once
#include <stdint.h>

extern volatile uint32_t pit_ticks; // incremented every IRQ0

void pit_init(uint32_t hz); // program the PIT
void pit_tick();
void pit_sleep(uint32_t ms);