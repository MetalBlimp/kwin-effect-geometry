// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "effect/effect.h"
#include "geometry/HarmonicLUT.h"
#include <QFutureWatcher>
#include <array>
#include <optional>

#include <map>
#include <memory>

namespace KWin
{

class GLTexture;
class GLFramebuffer;
class GLShader;

class CrtEffect : public Effect
{
    Q_OBJECT

public:
    CrtEffect();
    ~CrtEffect() override;

    void reconfigure(ReconfigureFlags flags) override;
    void prePaintScreen(ScreenPrePaintData &data) override;
    bool paintScreen(const RenderTarget &renderTarget, const RenderViewport &viewport,
                     int mask, const Region &deviceRegion, LogicalOutput *screen) override;

    bool isActive() const override;
    bool blocksDirectScanout() const override;
    int requestedEffectChainPosition() const override { return 0; }

    static bool supported();

private:
    struct OutputState
    {
        std::unique_ptr<GLTexture> texture;
        std::unique_ptr<GLFramebuffer> framebuffer;
    };

    void slotScreenRemoved(LogicalOutput *screen);
    void requestNativeGeometry();
    void startNativeGeometry();

    std::map<LogicalOutput *, OutputState> m_states;
    QFutureWatcher<CrtGeometry::LUT> m_nativeWatcher;
    std::array<double, 13> m_nativeSettings{};
    std::array<double, 13> m_workerSettings{};
    bool m_nativeHasSettings = false;
    double m_nativeOutputAspect = 0.0;
    LogicalOutput *m_nativeOutput = nullptr;
    std::optional<CrtGeometry::LUT> m_pendingNativeLut;

    std::unique_ptr<GLTexture> m_harmonicLut;
    std::unique_ptr<GLShader> m_shader;
    bool m_valid = false;

    int m_locMvp = -1;
    int m_locResolution = -1;
    int m_locTexture = -1;
    int m_locHarmonicLut = -1;
    int m_locUseHarmonicLut = -1;
    int m_locRotationDegrees = -1;
    int m_locRotationCenter = -1;
    int m_locHorizontalPosition = -1;
    int m_locVerticalPosition = -1;
    int m_locHorizontalSize = -1;
    int m_locVerticalSize = -1;
    int m_locLeftExtent = -1;
    int m_locRightExtent = -1;
    int m_locTopExtent = -1;
    int m_locBottomExtent = -1;
    int m_locTopCurvature = -1;
    int m_locBottomCurvature = -1;
    int m_locLeftCurvature = -1;
    int m_locRightCurvature = -1;
    int m_locTopLeftRadius = -1;
    int m_locTopRightRadius = -1;
    int m_locBottomLeftRadius = -1;
    int m_locBottomRightRadius = -1;
};

}
