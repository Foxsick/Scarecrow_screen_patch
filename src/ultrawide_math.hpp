#pragma once
namespace Ultrawide {
inline double renderWidthFor(double width, double height, unsigned targetWidth, unsigned targetHeight) {
    if (!targetHeight || !targetWidth || !(width > 0 && width <= 16384 && height > 0 && height <= 16384)) return 0;
    const double aspect = width / height;
    const double target = static_cast<double>(targetWidth) / targetHeight;
    if (aspect < 1.7 || aspect > 1.85 || target <= 1.85 || target > 3.0) return 0;
    const double result = static_cast<unsigned>(height * target + 0.5);
    return result <= 16384 ? result : 0;
}
inline double widthFor(double width, double height, unsigned targetWidth, unsigned targetHeight) {
    if (!targetHeight || !targetWidth || !(width > 0 && width <= 4096 && height > 0 && height <= 2160)) return 0;
    return renderWidthFor(width, height, targetWidth, targetHeight);
}
}
