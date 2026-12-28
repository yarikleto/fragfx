#pragma once
#include <string>

namespace platform {

class SecondOpenGl {
public:
    SecondOpenGl();
    ~SecondOpenGl();
    SecondOpenGl(const SecondOpenGl &) = delete;
    static bool IsThere();

private:
    void *before_;
};

class SharedPicture {
public:
    enum Kind { Color, Number };
    SharedPicture(int width, int height, Kind kind);
    ~SharedPicture();
    SharedPicture(const SharedPicture &) = delete;
    bool IsReady() const { return surface_; }
    bool Bind(unsigned texture) const;

private:
    int width_, height_;
    Kind kind_;
    void *surface_ = nullptr;
};

}
