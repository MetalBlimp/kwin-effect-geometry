#include "HarmonicSDF.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace CrtGeometry {

namespace {

struct Point {
    double x, y;
};

}

void addSignedDistance(const Grid &grid, LUT &lut)
{
    const int gw = grid.width;
    const int gh = grid.height;
    const int w = lut.width;
    const int h = lut.height;

    const double aspect = grid.aspect;

    auto vertex = [&](int i, int j) -> Point {
        int k = j * gw + i;
        return {grid.x[k], grid.y[k]};
    };

    std::vector<Point> boundary;
    boundary.reserve(2 * (gw + gh) - 4);

    // Same perimeter order as the Python implementation.
    for (int i = 0; i < gw; ++i)
        boundary.push_back(vertex(i, 0));

    for (int j = 1; j < gh; ++j)
        boundary.push_back(vertex(gw - 1, j));

    for (int i = gw - 2; i >= 0; --i)
        boundary.push_back(vertex(i, gh - 1));

    for (int j = gh - 2; j >= 1; --j)
        boundary.push_back(vertex(0, j));

    for (int j = 0; j < h; ++j) {
        // CRT_LUT_TEXEL_CENTERS_V1
        // Use the same texel-center positions as the inverse coordinates.
        const double py = (double(j) + 0.5) / h;

        for (int i = 0; i < w; ++i) {
            const double px =
                aspect * (double(i) + 0.5) / w;

            const std::size_t offset =
                (std::size_t(j) * w + i) * 4;

            const bool inside = lut.rgba[offset + 2] > 0.5f;

            double minimum =
                std::numeric_limits<double>::infinity();

            for (std::size_t k = 0; k < boundary.size(); ++k) {
                const Point a = boundary[k];
                const Point b =
                    boundary[(k + 1) % boundary.size()];

                const double dx = b.x - a.x;
                const double dy = b.y - a.y;

                const double length2 = dx*dx + dy*dy;

                if (length2 < 1e-20)
                    continue;

                const double t = std::clamp(
                    ((px-a.x)*dx + (py-a.y)*dy) / length2,
                    0.0, 1.0
                );

                const double ex = px - (a.x + t*dx);
                const double ey = py - (a.y + t*dy);

                minimum = std::min(
                    minimum, ex*ex + ey*ey
                );
            }

            const float distance =
                static_cast<float>(std::sqrt(minimum));

            lut.rgba[offset + 2] =
                inside ? distance : -distance;
        }
    }
}

}
