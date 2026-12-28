// Looks into this program itself, as the library looks into the files of the game.
#include "../src/platform/class_table.h"
#include <cstdint>
#include <cstdio>
#include <initializer_list>

struct Walks { virtual ~Walks() {} virtual int Legs() { return 0; } };
struct Barks { virtual ~Barks() {} virtual int Volume() { return 1; } };
struct Dog : Walks, Barks {
    long age = 3;
    int Legs() override { return 4; }
    int Volume() override { return 9; }
};
struct BigDog : Dog { int Legs() override { return 5; } };

static int g_failed = 0;
static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}

int main() {
    BigDog big;
    Dog dog;
    void **first = *reinterpret_cast<void ***>(static_cast<Walks *>(&dog)), **second = *reinterpret_cast<void ***>(static_cast<Barks *>(&dog));
    const long offset = reinterpret_cast<char *>(static_cast<Barks *>(&dog)) - reinterpret_cast<char *>(&dog);
    Expect("finds the first table of a class", platform::FindClassTable("class_table_test", "3Dog", 0) == first);
    Expect("finds the table of another base", platform::FindClassTable("class_table_test", "3Dog", offset) == second);
    Expect("does not mix up classes", platform::FindClassTable("class_table_test", "6BigDog", 0) == *reinterpret_cast<void ***>(static_cast<Walks *>(&big)));
    Expect("reports a missing class", !platform::FindClassTable("class_table_test", "3Cat", 0));
    Expect("reports a missing base", !platform::FindClassTable("class_table_test", "3Dog", 4096));
    Expect("reports a missing file", !platform::FindClassTable("nothing", "3Dog", 0));
    Expect("knows its own functions", platform::InSameFile(first, first[2]) && !platform::InSameFile(first, reinterpret_cast<void *>(puts)));
    Expect("asks only for objects of the file", platform::CanBeObject(static_cast<Barks *>(&dog)) && !platform::WholeObject("nothing", static_cast<Barks *>(&dog)));
    for (const uintptr_t number : {uintptr_t(0), uintptr_t(7), uintptr_t(0xffff), ~uintptr_t(0), uintptr_t(0x7f0000000001)})
        Expect("a number is no object", !platform::WholeObject("client", reinterpret_cast<void *>(number)));
    return g_failed != 0;
}
