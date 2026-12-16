#pragma once
#ifdef HOST_TEST
#define memory_barrier() __asm__ volatile("" ::: "memory")
#else
#define memory_barrier() __asm__ volatile("dsb ishst" ::: "memory")
#endif
