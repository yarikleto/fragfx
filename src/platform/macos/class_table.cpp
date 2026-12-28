#include "../class_table.h"
#include <cstdint>
#include <cstring>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <string>
#include <sys/mman.h>
#include <unordered_map>
#include <unistd.h>
#include <vector>

namespace {

struct Range {
    const char *begin, *end;
};

// Text and constants, but not the machine code.
std::vector<Range> Data(const mach_header_64 *header, intptr_t slide) {
    std::vector<Range> ranges;
    auto *lc = reinterpret_cast<const load_command *>(header + 1);
    for (uint32_t i = 0; i < header->ncmds; i++) {
        if (lc->cmd == LC_SEGMENT_64) {
            auto *seg = reinterpret_cast<const segment_command_64 *>(lc);
            auto *sec = reinterpret_cast<const section_64 *>(seg + 1);
            for (uint32_t s = 0; s < seg->nsects; s++, sec++) {
                const uint32_t type = sec->flags & SECTION_TYPE;
                if (sec->flags & S_ATTR_PURE_INSTRUCTIONS || (type != S_REGULAR && type != S_CSTRING_LITERALS && type != S_COALESCED)) continue;
                auto *begin = reinterpret_cast<const char *>(slide + sec->addr);
                ranges.push_back({begin, begin + sec->size});
            }
        }
        lc = reinterpret_cast<const load_command *>(reinterpret_cast<const char *>(lc) + lc->cmdsize);
    }
    return ranges;
}

template <typename Accept> void *const *FindPointer(const std::vector<Range> &data, const void *wanted, Accept accept) {
    for (const Range &r : data)
        for (auto *at = reinterpret_cast<void *const *>((uintptr_t(r.begin) + 7) & ~uintptr_t(7)); reinterpret_cast<const char *>(at + 1) <= r.end; at++)
            if (*at == wanted && accept(at)) return at;
    return nullptr;
}

// The type information begins with a pointer of its own, then the name. A table begins with the offset, then the type
// information, then the functions.
void **FindTable(const std::vector<Range> &data, const char *name, long offset) {
    void *const *typeName = FindPointer(data, name, [](void *const *) { return true; });
    if (!typeName) return nullptr;
    void *const *type = FindPointer(data, typeName - 1, [&](void *const *at) {
        return reinterpret_cast<intptr_t>(at[-1]) == -offset && platform::InSameFile(at[1], at);
    });
    return const_cast<void **>(type ? type + 1 : nullptr);
}

struct TypeInfo {
    const void *functions;
    const char *name;
};
struct Class {
    std::string file;
    const char *name;
};
const Class &ClassOf(const void *object) {
    static std::unordered_map<const void *, Class> known;
    void *const *table = object ? *static_cast<void *const *const *>(object) : nullptr;
    const auto [at, isNew] = known.try_emplace(table, Class{"", ""});
    Dl_info info;
    if (!isNew || !table || !dladdr(table, &info) || !info.dli_fname) return at->second;
    const char *file = strrchr(info.dli_fname, '/');
    auto *type = static_cast<const TypeInfo *>(table[-1]);
    if (type && dladdr(type, &info) && type->name) at->second = {file ? file + 1 : info.dli_fname, type->name};
    return at->second;
}

} // namespace

namespace platform {

bool CanBeObject(const void *value) {
    const auto address = uintptr_t(value);
    return address >> 32 && !(address >> 47) && address % alignof(void *) == 0;
}

const char *ClassName(const void *object) { return ClassOf(object).name; }

void *WholeObject(const char *file, void *part) {
    if (!CanBeObject(part) || ClassOf(part).file != std::string(file) + ".dylib") return nullptr;
    return static_cast<char *>(part) + reinterpret_cast<intptr_t>((*static_cast<void ***>(part))[-2]);
}

bool InSameFile(const void *a, const void *b) {
    Dl_info first, second;
    return dladdr(a, &first) && dladdr(b, &second) && first.dli_fbase == second.dli_fbase;
}

bool ReplaceEntry(void **entry, void *replacement, void **original) {
    if (!InSameFile(entry, *entry)) return false;
    const uintptr_t page = uintptr_t(sysconf(_SC_PAGESIZE)), first = uintptr_t(entry) & ~(page - 1);
    if (mprotect(reinterpret_cast<void *>(first), uintptr_t(entry + 1) - first, PROT_READ | PROT_WRITE)) return false;
    *original = *entry;
    *entry = replacement;
    return true;
}

void **FindClassTable(const char *file, const char *name, long offset) {
    const std::string ending = std::string("/") + file + ".dylib";
    for (uint32_t i = 0; i < _dyld_image_count(); i++) {
        const std::string path = _dyld_get_image_name(i);
        if (path.size() < ending.size() || path.compare(path.size() - ending.size(), ending.size(), ending)) continue;
        const std::vector<Range> data = Data(reinterpret_cast<const mach_header_64 *>(_dyld_get_image_header(i)), _dyld_get_image_vmaddr_slide(i));
        // The text can also be the end of a longer name, so every place is tried.
        for (const Range &r : data)
            for (const char *text = r.begin; (text = static_cast<const char *>(memmem(text, size_t(r.end - text), name, strlen(name) + 1))); text++)
                if (void **table = FindTable(data, text, offset)) return table;
    }
    return nullptr;
}

} // namespace platform
