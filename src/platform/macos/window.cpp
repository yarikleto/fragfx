#include "window.h"
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <objc/runtime.h>
#include <pthread.h>

namespace {

using UpdateFn = void (*)(id, SEL);
UpdateFn g_update = nullptr;
SEL g_selector = nullptr;

void UpdateOnMainThread(void *context) {
    g_update(static_cast<id>(context), g_selector);
    CFRelease(context);
}

void UpdateWithoutWaiting(id context, SEL selector) {
    if (pthread_main_np()) return g_update(context, selector);
    dispatch_async_f(dispatch_get_main_queue(), const_cast<void *>(CFRetain(context)), UpdateOnMainThread);
}

}

void KeepRunningWhenMoved() {
    g_selector = sel_registerName("explicitUpdate");
    Class context = objc_getClass("SDLOpenGLContext");
    Method method = context ? class_getInstanceMethod(context, g_selector) : nullptr;
    if (!method) return;
    g_update = reinterpret_cast<UpdateFn>(method_getImplementation(method));
    method_setImplementation(method, reinterpret_cast<IMP>(UpdateWithoutWaiting));
}
