// Host shim for the pinned ASF USB headers. Tests run on little-endian Macs.
#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
typedef uint16_t le16_t;
typedef uint32_t le32_t;
typedef uint32_t iram_size_t;
typedef unsigned irqflags_t;
#define cpu_irq_save() 0
#define cpu_irq_restore(x) ((void)(x))
#define COMPILER_PACK_SET(n) _Pragma("pack(push, 1)")
#define COMPILER_PACK_RESET() _Pragma("pack(pop)")
#define Assert(x) assert(x)
#define UNUSED(x) ((void)(x))
#define le16_to_cpu(x) (x)
#define cpu_to_le16(x) (x)
#define LE16(x) (x)
