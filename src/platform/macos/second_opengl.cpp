#include "../second_opengl.h"
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <OpenGL/CGLIOSurface.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>

namespace platform {
namespace {

CGLContextObj Context() {
    static const CGLContextObj context = [] {
        const CGLPixelFormatAttribute wanted[] = {kCGLPFAAccelerated, kCGLPFAAllowOfflineRenderers, kCGLPFAOpenGLProfile,
                                                  CGLPixelFormatAttribute(kCGLOGLPVersion_GL4_Core), CGLPixelFormatAttribute(0)};
        CGLPixelFormatObj format = nullptr;
        CGLContextObj made = nullptr;
        GLint formats = 0;
        if (!CGLChoosePixelFormat(wanted, &format, &formats) && format) CGLCreateContext(format, nullptr, &made);
        if (format) CGLReleasePixelFormat(format);
        return made;
    }();
    return context;
}

}

SecondOpenGl::SecondOpenGl() : before_(CGLGetCurrentContext()) { CGLSetCurrentContext(Context()); }
SecondOpenGl::~SecondOpenGl() { CGLSetCurrentContext(static_cast<CGLContextObj>(before_)); }
bool SecondOpenGl::IsThere() { return Context(); }

SharedPicture::SharedPicture(int width, int height, Kind kind) : width_(width), height_(height), kind_(kind) {
    CFMutableDictionaryRef wanted = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const std::pair<CFStringRef, int> values[] = {{kIOSurfaceWidth, width}, {kIOSurfaceHeight, height}, {kIOSurfaceBytesPerElement, 4},
                                                  {kIOSurfacePixelFormat, kind == Color ? 'BGRA' : 'L00f'}};
    for (const auto &[name, value] : values) {
        CFNumberRef number = CFNumberCreate(nullptr, kCFNumberIntType, &value);
        CFDictionarySetValue(wanted, name, number);
        CFRelease(number);
    }
    surface_ = IOSurfaceCreate(wanted);
    CFRelease(wanted);
}
SharedPicture::~SharedPicture() {
    if (surface_) CFRelease(surface_);
}

bool SharedPicture::Bind(unsigned texture) const {
    const bool color = kind_ == Color;
    glBindTexture(GL_TEXTURE_RECTANGLE, texture);
    return !CGLTexImageIOSurface2D(CGLGetCurrentContext(), GL_TEXTURE_RECTANGLE, color ? GL_RGBA8 : GL_R32F, width_, height_, color ? GL_BGRA : GL_RED,
                                   color ? GL_UNSIGNED_INT_8_8_8_8_REV : GL_FLOAT, static_cast<IOSurfaceRef>(surface_), 0);
}

}
