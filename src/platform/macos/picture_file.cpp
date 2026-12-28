#include "../picture_file.h"
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

namespace platform {
namespace {

constexpr size_t kLargest = 16384;

struct Layout {
    size_t bytes = 1, channels = 0, step = 0;
    bool isReversed = false, alphaFirst = false, hasAlpha = false;
};

bool ReadLayout(CGImageRef image, Layout &layout) {
    const size_t bits = CGImageGetBitsPerComponent(image);
    const CGImageAlphaInfo alpha = CGImageGetAlphaInfo(image);
    const CGBitmapInfo order = CGImageGetBitmapInfo(image) & kCGBitmapByteOrderMask;
    if ((bits != 8 && bits != 16) || CGImageGetBitsPerPixel(image) % bits || (CGImageGetBitmapInfo(image) & kCGBitmapFloatComponents)) return false;
    layout.bytes = bits / 8;
    layout.channels = CGImageGetBitsPerPixel(image) / bits;
    layout.step = layout.channels * layout.bytes;
    layout.isReversed = bits == 8 ? order == kCGBitmapByteOrder32Little : order == kCGBitmapByteOrder16Little;
    layout.alphaFirst = alpha == kCGImageAlphaFirst || alpha == kCGImageAlphaPremultipliedFirst || alpha == kCGImageAlphaNoneSkipFirst;
    layout.hasAlpha = alpha == kCGImageAlphaFirst || alpha == kCGImageAlphaLast || alpha == kCGImageAlphaPremultipliedFirst || alpha == kCGImageAlphaPremultipliedLast;
    return layout.channels >= 1 && layout.channels <= 4;
}

uint8_t Channel(const uint8_t *pixel, const Layout &layout, size_t channel) {
    if (layout.bytes == 2) return pixel[channel * 2 + (layout.isReversed ? 1 : 0)];
    return pixel[layout.isReversed ? layout.channels - 1 - channel : channel];
}

void ReadPixel(const uint8_t *pixel, const Layout &layout, const std::vector<uint8_t> &table, uint8_t *into) {
    const size_t first = layout.alphaFirst ? 1 : 0;
    if (!table.empty()) {
        const size_t entry = pixel[0] * 3u;
        for (size_t c = 0; c < 3; c++) into[c] = entry + c < table.size() ? table[entry + c] : 0;
    } else {
        for (size_t c = 0; c < 3; c++) into[c] = Channel(pixel, layout, layout.channels >= 3 ? first + c : first);
    }
    into[3] = layout.hasAlpha ? Channel(pixel, layout, layout.alphaFirst ? 0 : layout.channels - 1) : 255;
}

std::vector<uint8_t> TableOf(CGImageRef image) {
    CGColorSpaceRef space = CGImageGetColorSpace(image);
    if (!space || CGColorSpaceGetModel(space) != kCGColorSpaceModelIndexed) return {};
    CGColorSpaceRef base = CGColorSpaceGetBaseColorSpace(space);
    if (!base || CGColorSpaceGetNumberOfComponents(base) != 3) return {};
    std::vector<uint8_t> table(CGColorSpaceGetColorTableCount(space) * 3);
    CGColorSpaceGetColorTable(space, table.data());
    return table;
}

bool Convert(CGImageRef image, PictureFile &picture) {
    const size_t width = CGImageGetWidth(image), height = CGImageGetHeight(image), row = CGImageGetBytesPerRow(image);
    Layout layout;
    if (!width || !height || width > kLargest || height > kLargest || !ReadLayout(image, layout)) return false;
    CFDataRef data = CGDataProviderCopyData(CGImageGetDataProvider(image));
    if (!data) return false;
    const bool isWhole = size_t(CFDataGetLength(data)) >= row * (height - 1) + width * layout.step;
    if (isWhole) {
        const std::vector<uint8_t> table = TableOf(image);
        const uint8_t *bytes = CFDataGetBytePtr(data);
        picture = {int(width), int(height), std::vector<uint8_t>(width * height * 4)};
        for (size_t y = 0; y < height; y++)
            for (size_t x = 0; x < width; x++) ReadPixel(bytes + y * row + x * layout.step, layout, table, &picture.rgba[(y * width + x) * 4]);
    }
    CFRelease(data);
    return isWhole;
}

}

bool Read(const std::string &path, PictureFile &picture) {
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, reinterpret_cast<const UInt8 *>(path.data()), CFIndex(path.size()), false);
    if (!url) return false;
    CGImageSourceRef source = CGImageSourceCreateWithURL(url, nullptr);
    CFRelease(url);
    CGImageRef image = source ? CGImageSourceCreateImageAtIndex(source, 0, nullptr) : nullptr;
    if (source) CFRelease(source);
    const bool read = image && Convert(image, picture);
    if (image) CGImageRelease(image);
    return read;
}

}
