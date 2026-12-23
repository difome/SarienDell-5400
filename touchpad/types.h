#pragma once
#include <stddef.h>
#ifdef _KERNEL_MODE
typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
#else
#include <stdint.h>
#endif
