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
    const char *AllArgs() const { return argv0Size ? argSBuffer + argv0Size : ""; }
};

class ConCommandBase {
public:
    virtual ~ConCommandBase() {}
    virtual bool IsCommand() const { return true; }
    virtual bool IsFlagSet(int f) const { return (flags_ & f) != 0; }
    virtual void AddFlags(int f) { flags_ |= f; }
    virtual void RemoveFlags(int f) { flags_ &= ~f; }
    virtual int GetFlags() const { return flags_; }
    virtual const char *GetName() const { return name_; }
    virtual const char *GetHelpText() const { return help_; }
    virtual bool IsRegistered() const { return registered_; }
    virtual int GetDLLIdentifier() const { return dllId; }
    virtual void Create(const char *, const char *, int) {}
    virtual void Init() {}

    static int dllId;

protected:
    ConCommandBase *next_ = nullptr;
    bool registered_ = false;
    const char *name_ = nullptr;
    const char *help_ = nullptr;
    int flags_ = 0;
};

using CommandCallback = void (*)(const CCommand &);

class ConCommand : public ConCommandBase {
public:
    ConCommand(const char *name, const char *help, CommandCallback cb) : callback_(cb) {
        name_ = name;
        help_ = help;
    }
    virtual int AutoCompleteSuggest(const char *, void *) { return 0; }
    virtual bool CanAutoComplete() { return false; }
    virtual void Dispatch(const CCommand &cmd) { callback_(cmd); }

private:
    CommandCallback callback_;
    [[maybe_unused]] void *completion_ = nullptr;
    [[maybe_unused]] int bits_ = 0;
};

enum CvarSlot { kAllocateDLLIdentifier = 9, kRegisterConCommand = 10, kUnregisterConCommand = 11,
                kFindVar = 16, kFindCommand = 18 };

template <typename R, typename... A> R VCall(void *obj, int slot, A... args) {
    auto fn = reinterpret_cast<R (*)(void *, A...)>((*reinterpret_cast<void ***>(obj))[slot]);
    return fn(obj, args...);
}

}
