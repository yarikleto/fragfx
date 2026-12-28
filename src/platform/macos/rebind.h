#pragma once
#include <cstdint>
#include <mach-o/loader.h>

int RebindImport(const mach_header_64 *header, intptr_t slide, const char *symbol, void *replacement, void **original);
