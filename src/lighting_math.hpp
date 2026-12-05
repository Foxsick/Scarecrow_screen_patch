#pragma once
namespace Ultrawide {
struct MaskSize { unsigned width, height; };
inline bool expandedAuraMask(float viewWidth, float viewHeight, double surfaceWidth, double surfaceHeight,
                             unsigned targetWidth, unsigned targetHeight, MaskSize& result) {
    if (!targetHeight || !(viewWidth > 0 && viewWidth <= 960 && viewHeight > 0 && viewHeight <= 360) ||
        !(surfaceWidth > 0 && surfaceWidth <= 16384 && surfaceHeight > 0 && surfaceHeight <= 16384)) return false;
    const double target = static_cast<double>(targetWidth) / targetHeight;
    const double aspect = viewWidth / viewHeight;
    if (target <= 1.85 || target > 3.0 || aspect < target - 0.01 || aspect > target + 0.01) return false;
    // aura_reinit adds exactly 150 to BOTH camera dimensions (verified in this EXE).
    const double paddedWidth = static_cast<double>(viewWidth) + 150;
    const double paddedHeight = static_cast<double>(viewHeight) + 150;
    unsigned width = static_cast<unsigned>(paddedWidth), height = static_cast<unsigned>(paddedHeight);
    if (width < paddedWidth) ++width;
    if (height < paddedHeight) ++height;
    if (surfaceWidth >= width && surfaceHeight >= height) return false;
    result.width = surfaceWidth > width ? static_cast<unsigned>(surfaceWidth) : width;
    result.height = surfaceHeight > height ? static_cast<unsigned>(surfaceHeight) : height;
    return true;
}
}
