#pragma once

#if RPI_VERSION == 3
#define PBASE 0x3F000000
#define DEVICE_BASE 0x3F000000

#elif RPI_VERSION == 4
#define PBASE 0xffff0000FE000000
#define DEVICE_BASE 0xFC000000

#else
#error RPI_VERSION not supported
#endif

