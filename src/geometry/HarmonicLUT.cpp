#include "HarmonicLUT.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace CrtGeometry {

LUT generateLUT(const Grid &grid, int width, int height)
{
    LUT lut{
        width, height,
        std::vector<float>(
            static_cast<std::size_t>(width) * height * 4, 0.0f
        )
    };

    const int gw = grid.width;
    const int gh = grid.height;
    const double aspect = grid.aspect;
    constexpr double tolerance = 1e-10;

    auto vertex = [gw](int i, int j) {
        return j * gw + i;
    };

    auto triangle = [&](int ia, int ib, int ic) {
        const double ax = grid.x[ia];
        const double ay = grid.y[ia];
        const double bx = grid.x[ib];
        const double by = grid.y[ib];
        const double cx = grid.x[ic];
        const double cy = grid.y[ic];

        const double determinant =
            (by - cy) * (ax - cx) +
            (cx - bx) * (ay - cy);

        if (std::abs(determinant) < 1e-15)
            return;

        const double minX = std::min({ax, bx, cx});
        const double maxX = std::max({ax, bx, cx});
        const double minY = std::min({ay, by, cy});
        const double maxY = std::max({ay, by, cy});

        auto clampX = [width](int value) {
            return std::clamp(value, 0, width - 1);
        };
        auto clampY = [height](int value) {
            return std::clamp(value, 0, height - 1);
        };

        const int x0 = clampX(
            static_cast<int>(
                std::floor(minX / aspect * width - 0.5)
            ) - 1
        );
        const int x1 = clampX(
            static_cast<int>(
                std::ceil(maxX / aspect * width - 0.5)
            ) + 1
        );
        const int y0 = clampY(
            static_cast<int>(std::floor(minY * height - 0.5)) - 1
        );
        const int y1 = clampY(
            static_cast<int>(std::ceil(maxY * height - 0.5)) + 1
        );

        auto sourceU = [gw](int index) {
            return double(index % gw) / (gw - 1);
        };
        auto sourceV = [gw, gh](int index) {
            return double(index / gw) / (gh - 1);
        };

        for (int j = y0; j <= y1; ++j) {
            // CRT_LUT_TEXEL_CENTERS_V1
            // The shader and cursor reader sample a normalized GL texture.
            // Its texel centers are (i + 0.5) / size, not i / (size - 1).
            const double py = (double(j) + 0.5) / height;

            for (int i = x0; i <= x1; ++i) {
                const double px =
                    aspect * (double(i) + 0.5) / width;

                const double wa = (
                    (by - cy) * (px - cx) +
                    (cx - bx) * (py - cy)
                ) / determinant;

                const double wb = (
                    (cy - ay) * (px - cx) +
                    (ax - cx) * (py - cy)
                ) / determinant;

                const double wc = 1.0 - wa - wb;

                if (wa < -tolerance ||
                    wb < -tolerance ||
                    wc < -tolerance)
                    continue;

                const std::size_t offset =
                    (static_cast<std::size_t>(j) * width + i) * 4;

                // Keep the first containing triangle.
                if (lut.rgba[offset + 2] > 0.5f)
                    continue;

                lut.rgba[offset] = static_cast<float>(
                    wa * sourceU(ia) +
                    wb * sourceU(ib) +
                    wc * sourceU(ic)
                );

                lut.rgba[offset + 1] = static_cast<float>(
                    wa * sourceV(ia) +
                    wb * sourceV(ib) +
                    wc * sourceV(ic)
                );

                // B = valid inverse coordinates.
                // A = reserved for later use.
                lut.rgba[offset + 2] = 1.0f;
                lut.rgba[offset + 3] = 1.0f;
            }
        }
    };

    // Same diagonal orientation as the Python triangulation.
    for (int j = 0; j < gh - 1; ++j) {
        for (int i = 0; i < gw - 1; ++i) {
            const int a = vertex(i, j);
            const int b = vertex(i + 1, j);
            const int c = vertex(i, j + 1);
            const int d = vertex(i + 1, j + 1);

            triangle(a, b, d);
            triangle(a, d, c);
        }
    }

    return lut;
}

}
