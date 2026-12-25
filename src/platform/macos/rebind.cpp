#include "rebind.h"
#include <cstring>
#include <dlfcn.h>
#include <mach-o/nlist.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>

int RebindImport(const mach_header_64 *header, intptr_t slide, const char *symbol, void *replacement, void **original) {
    const segment_command_64 *linkedit = nullptr;
    const symtab_command *symtab = nullptr;
    const dysymtab_command *dysymtab = nullptr;

    auto *first = reinterpret_cast<const load_command *>(header + 1);
    auto *lc = first;
    for (uint32_t i = 0; i < header->ncmds; i++) {
        if (lc->cmd == LC_SEGMENT_64) {
            auto *seg = reinterpret_cast<const segment_command_64 *>(lc);
            if (!strcmp(seg->segname, SEG_LINKEDIT)) linkedit = seg;
        } else if (lc->cmd == LC_SYMTAB) {
            symtab = reinterpret_cast<const symtab_command *>(lc);
        } else if (lc->cmd == LC_DYSYMTAB) {
            dysymtab = reinterpret_cast<const dysymtab_command *>(lc);
        }
        lc = reinterpret_cast<const load_command *>(reinterpret_cast<const char *>(lc) + lc->cmdsize);
    }
    if (!linkedit || !symtab || !dysymtab) return 0;

    uintptr_t base = slide + linkedit->vmaddr - linkedit->fileoff;
    auto *symbols = reinterpret_cast<const nlist_64 *>(base + symtab->symoff);
    auto *strings = reinterpret_cast<const char *>(base + symtab->stroff);
    auto *indirect = reinterpret_cast<const uint32_t *>(base + dysymtab->indirectsymoff);

    int changed = 0;
    lc = first;
    for (uint32_t i = 0; i < header->ncmds; i++) {
        if (lc->cmd == LC_SEGMENT_64) {
            auto *seg = reinterpret_cast<const segment_command_64 *>(lc);
            auto *sec = reinterpret_cast<const section_64 *>(seg + 1);
            for (uint32_t s = 0; s < seg->nsects; s++, sec++) {
                uint32_t type = sec->flags & SECTION_TYPE;
                if (type != S_LAZY_SYMBOL_POINTERS && type != S_NON_LAZY_SYMBOL_POINTERS) continue;
                auto **slots = reinterpret_cast<void **>(slide + sec->addr);
                for (uint64_t k = 0; k < sec->size / sizeof(void *); k++) {
                    uint32_t idx = indirect[sec->reserved1 + k];
                    if (idx & (INDIRECT_SYMBOL_LOCAL | INDIRECT_SYMBOL_ABS)) continue;
                    const char *name = strings + symbols[idx].n_un.n_strx;
                    if (name[0] != '_' || strcmp(name + 1, symbol)) continue;
                    // The slot may still point at the lazy binding stub, so look the real function up.
                    if (original && !*original) *original = dlsym(RTLD_DEFAULT, symbol);
                    if (original && !*original) return changed;
                    auto addr = reinterpret_cast<mach_vm_address_t>(&slots[k]);
                    if (mach_vm_protect(mach_task_self(), addr, sizeof(void *), false,
                                        VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY) != KERN_SUCCESS) continue;
                    slots[k] = replacement;
                    changed++;
                }
            }
        }
        lc = reinterpret_cast<const load_command *>(reinterpret_cast<const char *>(lc) + lc->cmdsize);
    }
    return changed;
}
