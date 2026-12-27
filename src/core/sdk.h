// Minimal ABI declarations for the 64-bit macOS build of CS:GO (1.38.8.1).
// Written for this project; slot numbers were checked against libvstdlib.dylib.
#pragma once
#include <cstdint>

namespace sdk {

using CreateInterfaceFn = void *(*)(const char *name, int *returnCode);

struct CCommand {
    int argc;
    int argv0Size;
    char argSBuffer[512];
    char argvBuffer[512];
    const char *argv[64];
    const char *Arg(int i) const { return (i >= 0 && i < argc) ? argv[i] : ""; }
    // As it was typed. In argv the game makes words of their own of : ' ( ) { }.
    const char *AllArgs() const { return argv0Size ? argSBuffer + argv0Size : ""; }
};

// Virtual order must match the engine (Itanium ABI: the destructor takes slots 0 and 1).
class ConCommandBase {
public:
    virtual ~ConCommandBase() {}
    virtual bool IsCommand() const { return true; }                         // 2
    virtual bool IsFlagSet(int f) const { return (flags_ & f) != 0; }       // 3
    virtual void AddFlags(int f) { flags_ |= f; }                           // 4
    virtual void RemoveFlags(int f) { flags_ &= ~f; }                       // 5
    virtual int GetFlags() const { return flags_; }                         // 6
    virtual const char *GetName() const { return name_; }                   // 7
    virtual const char *GetHelpText() const { return help_; }               // 8
    virtual bool IsRegistered() const { return registered_; }               // 9
    virtual int GetDLLIdentifier() const { return dllId; }                  // 10
    virtual void Create(const char *, const char *, int) {}                 // 11
    virtual void Init() {}                                                  // 12

    static int dllId;

protected:
    ConCommandBase *next_ = nullptr;   // 0x08
    bool registered_ = false;          // 0x10
    const char *name_ = nullptr;       // 0x18
    const char *help_ = nullptr;       // 0x20
    int flags_ = 0;                    // 0x28
};

using CommandCallback = void (*)(const CCommand &);

class ConCommand : public ConCommandBase {
public:
    ConCommand(const char *name, const char *help, CommandCallback cb) : callback_(cb) {
        name_ = name;
        help_ = help;
    }
    virtual int AutoCompleteSuggest(const char *, void *) { return 0; }     // 13
    virtual bool CanAutoComplete() { return false; }                        // 14
    virtual void Dispatch(const CCommand &cmd) { callback_(cmd); }          // 15

private:
    CommandCallback callback_;         // 0x30
    [[maybe_unused]] void *completion_ = nullptr; // 0x38
    [[maybe_unused]] int bits_ = 0;   // 0x40
};

// ICvar ("VEngineCvar007") slots.
enum CvarSlot { kAllocateDLLIdentifier = 9, kRegisterConCommand = 10, kUnregisterConCommand = 11,
                kFindVar = 16, kFindCommand = 18 };

template <typename R, typename... A> R VCall(void *obj, int slot, A... args) {
    auto fn = reinterpret_cast<R (*)(void *, A...)>((*reinterpret_cast<void ***>(obj))[slot]);
    return fn(obj, args...);
}

} // namespace sdk
