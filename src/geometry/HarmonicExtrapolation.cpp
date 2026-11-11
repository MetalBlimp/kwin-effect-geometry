#include "HarmonicLUT.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace CrtGeometry {

bool extrapolateCoordinates(LUT &lut)
{
    const int w = lut.width;
    const int h = lut.height;
    const int count = w * h;

    auto index = [w](int x, int y) {
        return y * w + x;
    };

    std::vector<unsigned char> filled(count);

    for (int k = 0; k < count; ++k)
        filled[k] = lut.rgba[4*k + 2] > 0.5f;

    const std::array<std::array<int, 2>, 4> directions{{
        {{-1, 0}}, {{1, 0}}, {{0, -1}}, {{0, 1}}
    }};

    // Gradient extrapolation from the previous iteration.
    for (int iteration = 0; iteration < 32; ++iteration) {
        auto next = lut.rgba;
        auto nextFilled = filled;
        int added = 0;

        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const int k = index(x, y);
                if (filled[k])
                    continue;

                double sumU = 0.0;
                double sumV = 0.0;
                int weight = 0;

                for (const auto &dir : directions) {
                    const int nx = x + dir[0];
                    const int ny = y + dir[1];
                    const int fx = x + 2*dir[0];
                    const int fy = y + 2*dir[1];

                    if (fx < 0 || fx >= w ||
                        fy < 0 || fy >= h ||
                        nx < 0 || nx >= w ||
                        ny < 0 || ny >= h)
                        continue;

                    const int near = index(nx, ny);
                    const int far = index(fx, fy);

                    if (!filled[near] || !filled[far])
                        continue;

                    sumU += 2.0 * lut.rgba[4*near]
                          - lut.rgba[4*far];

                    sumV += 2.0 * lut.rgba[4*near + 1]
                          - lut.rgba[4*far + 1];

                    ++weight;
                }

                if (weight > 0) {
                    next[4*k] = float(sumU / weight);
                    next[4*k + 1] = float(sumV / weight);
                    nextFilled[k] = true;
                    ++added;
                }
            }
        }

        lut.rgba.swap(next);
        filled.swap(nextFilled);

        if (added == 0)
            break;
    }

    // Fill any remaining gaps by interpolation along
    // rows first, then columns.
    auto fillLine = [&](const std::vector<int> &line) {
        std::vector<int> known;

        for (int k : line)
            if (filled[k])
                known.push_back(k);

        if (known.empty())
            return;

        for (std::size_t p = 0; p < line.size(); ++p) {
            const int k = line[p];
            if (filled[k])
                continue;

            // Find nearest initialized positions in
            // the current row or column, by line order.
            int before = -1;
            int after = -1;

            for (std::size_t q = p; q > 0; --q) {
                if (filled[line[q-1]]) {
                    before = int(q-1);
                    break;
                }
            }

            for (std::size_t q = p+1; q < line.size(); ++q) {
                if (filled[line[q]]) {
                    after = int(q);
                    break;
                }
            }

            if (before < 0)
                before = after;
            if (after < 0)
                after = before;

            if (before < 0)
                continue;

            const int a = line[before];
            const int b = line[after];

            const double t = before == after
                ? 0.0
                : double(int(p)-before)/(after-before);

            for (int c = 0; c < 2; ++c) {
                lut.rgba[4*k+c] = float(
                    (1.0-t)*lut.rgba[4*a+c] +
                    t*lut.rgba[4*b+c]
                );
            }
        }

        for (int k : line)
            filled[k] = true;
    };

    for (int y = 0; y < h; ++y) {
        std::vector<int> line;
        for (int x = 0; x < w; ++x)
            line.push_back(index(x, y));
        fillLine(line);
    }

    for (int x = 0; x < w; ++x) {
        std::vector<int> line;
        for (int y = 0; y < h; ++y)
            line.push_back(index(x, y));
        fillLine(line);
    }

    for (int k = 0; k < count; ++k) {
        if (!filled[k] ||
            !std::isfinite(lut.rgba[4*k]) ||
            !std::isfinite(lut.rgba[4*k+1]))
        {
            std::fprintf(stderr,
                "CRT: Harmonic LUT extrapolation failed at texel %d\n",
                k);
            return false;
        }
    }

    for (int k = 0; k < count; ++k)
        lut.rgba[4*k + 3] = 1.0f;

    return true;

    // Channel B is intentionally untouched.
}

}
