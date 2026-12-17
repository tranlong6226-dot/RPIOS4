#pragma once
#define memory_barrier() __asm__ volatile("dsb ishst" ::: "memory")
