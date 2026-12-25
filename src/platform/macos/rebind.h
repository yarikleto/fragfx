#pragma once
#include <cstdint>
#include <mach-o/loader.h>

// Redirects an imported symbol of one loaded image by rewriting its symbol pointers.
// Returns the number of pointers changed. *original receives the real function.
int RebindImport(const mach_header_64 *header, intptr_t slide, const char *symbol, void *replacement, void **original);
