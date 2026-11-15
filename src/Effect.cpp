// SPDX-License-Identifier: GPL-3.0-or-later
#include "Effect.h"
#include <QSaveFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include "geometry/HarmonicSDF.h"
#include "Config.h"

#include "core/rendertarget.h"
#include "core/renderviewport.h"
#include "effect/effecthandler.h"
#include "opengl/glframebuffer.h"
#include "opengl/glshader.h"
#include "opengl/glshadermanager.h"
#include "opengl/gltexture.h"
#include "opengl/glvertexbuffer.h"

#include <QtConcurrent>
#include <QMatrix4x4>
#include <QVector2D>
#include <span>
#include <QFile>
#include <QDebug>
#include <epoxy/gl.h>

namespace KWin
{

static const QByteArray s_vertSource = QByteArrayLiteral(R"(
#version 140
uniform mat4 modelViewProjectionMatrix;
in vec2 position;
in vec2 texcoord;
out vec2 texcoord0;
void main()
{
    gl_Position = modelViewProjectionMatrix * vec4(position, 0.0, 1.0);
    texcoord0 = texcoord;
}
)");

static const QByteArray s_fragSource = QByteArrayLiteral(R"(
#version 140
uniform sampler2D sampler;
uniform sampler2D harmonicLut;
uniform int useHarmonicLut;
uniform int useHarmonicSdf;
uniform int passthrough;
uniform vec2  resolution;
uniform float brightness;
uniform float contrast;
uniform float gammaAdj;
uniform int   maskType;
uniform float maskStrength;
uniform float maskSize;
uniform int   colorScheme;
uniform float scanlineStrength;
uniform float scanlineSize;
uniform float scanlineBeam;
uniform float glow;
uniform float glowRadius;
uniform float saturation;
uniform float rotationDegrees;
uniform vec2 rotationCenter;
uniform float horizontalPosition;
uniform float verticalPosition;
uniform float horizontalSize;
uniform float verticalSize;
uniform float topCurvature;
uniform float bottomCurvature;
uniform float leftCurvature;
uniform float rightCurvature;
uniform float topLeftRadius;
uniform float topRightRadius;
uniform float bottomLeftRadius;
uniform float bottomRightRadius;
uniform float vignette;

in  vec2 texcoord0;
out vec4 fragColor;

const float TAU  = 6.28318530718;
const vec3  LUMA = vec3(0.2126, 0.7152, 0.0722);

vec3 toLinear(vec3 c)
{
    c = max(c, vec3(0.0));
    bvec3 lo = lessThanEqual(c, vec3(0.04045));
    vec3 a = c / 12.92;
    vec3 b = pow((c + 0.055) / 1.055, vec3(2.4));
    return mix(b, a, vec3(lo));
}
vec3 toSRGB(vec3 c)
{
    c = max(c, vec3(0.0));
    bvec3 lo = lessThanEqual(c, vec3(0.0031308));
    vec3 a = c * 12.92;
    vec3 b = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(b, a, vec3(lo));
}
vec3 sampleLin(vec2 uv)
{
    return toLinear(texture(sampler, clamp(uv, vec2(0.0), vec2(1.0))).rgb);
}
vec3 stripeRGB(float phase)
{
    vec3 g = 0.5 + 0.5 * cos((phase - vec3(0.0, 1.0/3.0, 2.0/3.0)) * TAU);
    g *= 3.0 / max(g.r + g.g + g.b, 1e-3);
    return g;
}
vec3 maskApertureGrille(vec2 px, float pitch)
{
    return stripeRGB(fract(px.x / max(pitch, 1.0)));
}
vec3 maskShadow(vec2 px, float pitch)
{
    float p    = max(pitch, 1.0);
    float row  = floor(px.y / p);
    float stag = mod(row, 2.0) * 0.5;
    vec3  rgb  = stripeRGB(fract(px.x / p + stag));
    float vy   = 0.5 + 0.5 * cos(fract(px.y / p) * TAU);
    vy = pow(vy, 0.5);
    vy = mix(0.5, 1.0, vy);
    vy *= 1.0 / 0.75;
    return rgb * vy;
}
vec3 maskSlot(vec2 px, float pitch)
{
    float p     = max(pitch, 1.0);
    float slotH = p * 2.0;
    float row   = floor(px.y / slotH);
    float stag  = mod(row, 2.0) * 0.5;
    vec3  rgb   = stripeRGB(fract(px.x / p + stag));
    float vy    = 0.5 + 0.5 * cos(fract(px.y / slotH) * TAU);
    vy = mix(0.6, 1.0, vy);
    vy *= 1.0 / 0.8;
    return rgb * vy;
}
vec3 selectMask(vec2 px, int type, float pitch)
{
    if (type == 1) return maskShadow(px, pitch);
    if (type == 2) return maskSlot(px, pitch);
    return maskApertureGrille(px, pitch);
}
float scanlineWeight(vec2 px, float period, float beam, float strength)
{
    float per   = max(period, 1.0);
    float phase = fract(px.y / per) - 0.5;
    float d     = phase * per;
    float sigma = max(beam, 0.05) * per * 0.25;
    float w     = exp(-(d * d) / (2.0 * sigma * sigma));
    float avg   = clamp(sigma * 2.50662827 / per, 0.05, 1.0);
    float wn    = min(w / avg, 2.5);
    return mix(1.0, wn, strength);
}
float cornerCoverage(vec2 uv)
{
    float aspect = resolution.x / max(resolution.y, 1.0);
    vec2 pos = (uv - 0.5) * vec2(aspect, 1.0);

    // Approximately one physical output pixel of edge smoothing.
    float feather = max(0.65 * length(fwidth(pos)), 0.00001);
    float coverage = 1.0;
    float r;
    vec2 c;

    r = min(topLeftRadius, min(0.25, aspect * 0.5));
    c = vec2(-aspect * 0.5 + r, -0.5 + r);
    if (r > 0.0 && pos.x < c.x && pos.y < c.y)
        coverage = min(coverage,
            1.0 - smoothstep(-feather, feather, distance(pos, c) - r));

    r = min(topRightRadius, min(0.25, aspect * 0.5));
    c = vec2(aspect * 0.5 - r, -0.5 + r);
    if (r > 0.0 && pos.x > c.x && pos.y < c.y)
        coverage = min(coverage,
            1.0 - smoothstep(-feather, feather, distance(pos, c) - r));

    r = min(bottomLeftRadius, min(0.25, aspect * 0.5));
    c = vec2(-aspect * 0.5 + r, 0.5 - r);
    if (r > 0.0 && pos.x < c.x && pos.y > c.y)
        coverage = min(coverage,
            1.0 - smoothstep(-feather, feather, distance(pos, c) - r));

    r = min(bottomRightRadius, min(0.25, aspect * 0.5));
    c = vec2(aspect * 0.5 - r, 0.5 - r);
    if (r > 0.0 && pos.x > c.x && pos.y > c.y)
        coverage = min(coverage,
            1.0 - smoothstep(-feather, feather, distance(pos, c) - r));

    return coverage;
}

vec2 remapRoundedCorner(vec2 pos, vec2 center, float radius)
{
    if (radius <= 0.0)
        return pos;

    // Inverse Fernandez-Guasti squircle mapping.
    // Map a circular aperture quadrant back into its square source region.
    vec2 d = (pos - center) / radius;
    float dLength = length(d);
    if (dLength > 1.0)
        d /= dLength;

    float x = clamp(d.x, -1.0, 1.0);
    float y = clamp(d.y, -1.0, 1.0);
    const float K = 2.82842712475;

    float a = 2.0 + x * x - y * y;
    float b = 2.0 - x * x + y * y;

    vec2 square;
    square.x = 0.5 * (
        sqrt(max(a + K * x, 0.0)) -
        sqrt(max(a - K * x, 0.0))
    );
    square.y = 0.5 * (
        sqrt(max(b + K * y, 0.0)) -
        sqrt(max(b - K * y, 0.0))
    );

    // Fourth-power correction for smooth transitions into straight edges.
    // This preserves the circular boundary while making the first
    // derivatives approach the identity at the corner-region joins.
    float r2 = x * x + y * y;

    float wx = max(0.0, 1.0 - r2)
             / max(1.0 - y * y, 1e-10);
    float wy = max(0.0, 1.0 - r2)
             / max(1.0 - x * x, 1e-10);

    float gx = inversesqrt(max(1.0 - 0.5 * y * y, 1e-10));
    float gy = inversesqrt(max(1.0 - 0.5 * x * x, 1e-10));

    square.x += x * (1.0 - gx) * pow(wx, 4.0);
    square.y += y * (1.0 - gy) * pow(wy, 4.0);

    return center + square * radius;
}

vec3 applyScheme(vec3 lin, int scheme)
{
    if (scheme == 0) return lin;
    float y = dot(lin, LUMA);
    vec3 tint;
    if      (scheme == 1) tint = vec3(0.20, 1.00, 0.30);
    else if (scheme == 2) tint = vec3(1.00, 0.65, 0.10);
    else                  tint = vec3(1.00, 1.00, 1.00);
    return y * toLinear(tint);
}

void main(void)
{
    if (passthrough != 0) {
        fragColor = texture(sampler, texcoord0);
        return;
    }

    // Geometry uses screen coordinates: Y=0 at the top.
    // The framebuffer texture uses Y=1 at the top.
    vec2 screenUV = vec2(texcoord0.x, 1.0 - texcoord0.y);

    // Inverse rotation: positive degrees rotate the visible image clockwise.
    // Correct for output aspect ratio so circles remain circular.
    float angle = radians(rotationDegrees);
    float cs = cos(angle);
    float sn = sin(angle);
    float aspectRotation = resolution.x / max(resolution.y, 1.0);

    vec2 delta = (screenUV - rotationCenter)
               * vec2(aspectRotation, 1.0);

    vec2 inverseDelta = vec2(
        cs * delta.x + sn * delta.y,
       -sn * delta.x + cs * delta.y
    );

    screenUV = rotationCenter
             + inverseDelta / vec2(aspectRotation, 1.0);

    // Move and scale the complete CRT image, including its aperture.
    // Positive X moves right; positive Y moves down.
    // Size 1.0 and position 0.0 are exact identity transforms.
    vec2 geometryUV =
        (screenUV - vec2(0.5) -
         vec2(horizontalPosition, verticalPosition)) /
        vec2(horizontalSize, verticalSize) + vec2(0.5);

    vec2 uv;
    float apertureCoverage;

    if (useHarmonicLut != 0) {
        // The LUT is stored with its first row at the top.
        // OpenGL interprets the first uploaded row as the bottom.
        // The first uploaded LUT row contains top-origin data,
        // which OpenGL places at texture coordinate Y=0.
        vec2 lookupUV = geometryUV;

        // Fixed experimental radii: TL, TR, BL, BR.
        float aspect = resolution.x / max(resolution.y, 1.0);
        vec2 pos = (geometryUV - 0.5) * vec2(aspect, 1.0);
        vec2 halfSize = vec2(aspect * 0.5, 0.5);

        float radius =
            pos.x < 0.0
                ? (pos.y < 0.0 ? 0.20 : 0.08)
                : (pos.y < 0.0 ? 0.12 : 0.04);

        // Signed distance to the rounded rectangle.
        vec2 q = abs(pos) - (halfSize - vec2(radius));
        float distanceToEdge =
            length(max(q, vec2(0.0))) +
            min(max(q.x, q.y), 0.0) - radius;

        vec4 harmonicSample = texture(harmonicLut, lookupUV);

        if (useHarmonicSdf != 0) {
            // B contains signed physical-coordinate distance.
            // Positive distances are inside the curved aperture.
            float signedDistance = harmonicSample.b;
            float feather = max(
                fwidth(signedDistance),
                1.0 / max(resolution.y, 1.0)
            );

            apertureCoverage = smoothstep(
                -feather, feather, signedDistance
            );
        } else {
            // Original harmonic rounded-rectangle aperture.
            float feather = max(
                fwidth(distanceToEdge), 0.00001
            );

            apertureCoverage = 1.0 - smoothstep(
                -feather, feather, distanceToEdge
            );
        }

        // Position/size can move coordinates outside the LUT.
        if (any(lessThan(geometryUV, vec2(0.0))) ||
            any(greaterThan(geometryUV, vec2(1.0)))) {
            apertureCoverage = 0.0;
        }

        if (apertureCoverage <= 0.0) {
            fragColor = vec4(vec3(0.44), 1.0);
            return;
        }

        uv = harmonicSample.rg;

        // The LUT returns top-origin source coordinates.
        // The shared framebuffer conversion flips Y later.

        // Diagnostic: highlight out-of-range LUT coordinates.
    } else {
        // Original power-4 geometry.
        uv = geometryUV;
        vec2 p = uv * 2.0 - 1.0;

    // Define the four curved boundaries in output coordinates.
    // Positive curvature moves the middle of an edge inward.
    float topEdge = -1.0 + topCurvature * (1.0 - p.x * p.x);
    float bottomEdge = 1.0 - bottomCurvature * (1.0 - p.x * p.x);
    float leftEdge = -1.0 + leftCurvature * (1.0 - p.y * p.y);
    float rightEdge = 1.0 - rightCurvature * (1.0 - p.y * p.y);

    // Signed distance approximation to the four curved edges.
    // Positive values are inside the aperture.
    float edgeDistance = min(
        min(p.y - topEdge, bottomEdge - p.y),
        min(p.x - leftEdge, rightEdge - p.x)
    );

    // Antialias the curved-edge boundary.
    float edgeFeather = max(fwidth(edgeDistance), 0.00001);
    float edgeCoverage = smoothstep(
        -edgeFeather, edgeFeather, edgeDistance
    );

    // Skip fragments completely outside the aperture.
    if (edgeCoverage <= 0.0) {
        fragColor = vec4(0.44, 0.44, 0.44, 1.0);
        return;
    }

    // Fit the complete source rectangle between the curved boundaries.
    // This preserves the source edges rather than sampling beyond them.
    vec2 warped;
    warped.x = 2.0 * (p.x - leftEdge)
             / max(rightEdge - leftEdge, 0.001) - 1.0;
    warped.y = 2.0 * (p.y - topEdge)
             / max(bottomEdge - topEdge, 0.001) - 1.0;

    // Evaluate the rounded aperture in the same coordinates
    // used by the corner texture remapping.
    // Both edge curvature and corner rounding now contribute
    // to the final aperture coverage.
    float cornerAlpha = cornerCoverage(warped * 0.5 + 0.5);
    apertureCoverage = min(edgeCoverage, cornerAlpha);

    if (apertureCoverage <= 0.0) {
        fragColor = vec4(0.44, 0.44, 0.44, 1.0);
        return;
    }

    // Convert to aspect-correct coordinates for corner remapping.
    float aspect = resolution.x / max(resolution.y, 1.0);
    vec2 pos = warped * 0.5 * vec2(aspect, 1.0);

    // Map each rounded aperture corner to the full square source corner.
    float r = min(topLeftRadius, min(0.25, aspect * 0.5));
    vec2 c = vec2(-aspect * 0.5 + r, -0.5 + r);
    if (r > 0.0 && pos.x < c.x && pos.y < c.y)
        pos = remapRoundedCorner(pos, c, r);

    r = min(topRightRadius, min(0.25, aspect * 0.5));
    c = vec2(aspect * 0.5 - r, -0.5 + r);
    if (r > 0.0 && pos.x > c.x && pos.y < c.y)
        pos = remapRoundedCorner(pos, c, r);

    r = min(bottomLeftRadius, min(0.25, aspect * 0.5));
    c = vec2(-aspect * 0.5 + r, 0.5 - r);
    if (r > 0.0 && pos.x < c.x && pos.y > c.y)
        pos = remapRoundedCorner(pos, c, r);

    r = min(bottomRightRadius, min(0.25, aspect * 0.5));
    c = vec2(aspect * 0.5 - r, 0.5 - r);
    if (r > 0.0 && pos.x > c.x && pos.y > c.y)
        pos = remapRoundedCorner(pos, c, r);

    // Convert back to normalized screen coordinates.
    uv = pos / vec2(aspect, 1.0) + 0.5;

    // Fade at the source texture boundaries instead of introducing
    // a second hard cutoff inside the antialiased aperture.
    float sourceDistance = min(
        min(uv.x, 1.0 - uv.x),
        min(uv.y, 1.0 - uv.y)
    );
    float sourceFeather = max(fwidth(sourceDistance), 0.00001);
    float sourceCoverage = smoothstep(
        -sourceFeather, sourceFeather, sourceDistance
    );
    apertureCoverage = min(apertureCoverage, sourceCoverage);

    // Clamp sampling at the antialiased aperture boundary.
    uv = clamp(uv, vec2(0.0), vec2(1.0));

    }

    // Shared sampling and CRT processing for both geometry modes.
    uv = clamp(uv, vec2(0.0), vec2(1.0));

    // Convert screen coordinates back to framebuffer texture coordinates.
    uv.y = 1.0 - uv.y;

    vec2 px = uv * resolution;
    vec3 lin = toLinear(texture(sampler, uv).rgb);

    if (glow > 0.0) {
        vec2 r = glowRadius / max(resolution, vec2(1.0));
        vec3 acc = sampleLin(uv) * 0.25;
        acc += (sampleLin(uv + vec2( r.x, 0.0))
              + sampleLin(uv + vec2(-r.x, 0.0))
              + sampleLin(uv + vec2( 0.0, r.y))
              + sampleLin(uv + vec2( 0.0,-r.y))) * 0.125;
        acc += (sampleLin(uv + vec2( r.x, r.y))
              + sampleLin(uv + vec2(-r.x, r.y))
              + sampleLin(uv + vec2( r.x,-r.y))
              + sampleLin(uv + vec2(-r.x,-r.y))) * 0.0625;
        lin += max(acc - 0.5, vec3(0.0)) * glow;
    }

    if (colorScheme == 0) {
        float y = dot(lin, LUMA);
        lin = max(mix(vec3(y), lin, saturation), vec3(0.0));
    }
    lin = applyScheme(lin, colorScheme);

    if (maskStrength > 0.0) {
        vec3 m = selectMask(px, maskType, maskSize);
        lin *= mix(vec3(1.0), m, maskStrength);
    }
    if (scanlineStrength > 0.0) {
        lin *= scanlineWeight(px, scanlineSize, scanlineBeam, scanlineStrength);
    }

    lin = max((lin - 0.5) * contrast + 0.5, vec3(0.0));
    lin *= brightness;

    if (vignette > 0.0) {
        float vg = (uv.x * (1.0 - uv.x)) * (uv.y * (1.0 - uv.y));
        lin *= clamp(pow(vg * 16.0, vignette), 0.0, 1.0);
    }

    lin = pow(max(lin, vec3(0.0)), vec3(1.0 / max(gammaAdj, 0.05)));
    vec3 finalColor = clamp(toSRGB(lin), vec3(0.0), vec3(1.0));
    fragColor = vec4(
        mix(vec3(0.44), finalColor, smoothstep(0.25, 0.75, apertureCoverage)),
        1.0
    );
}
)");

CrtEffect::CrtEffect()
{
    CrtTrinitron::Config::self()->config()->reparseConfiguration();
    CrtTrinitron::Config::self()->load();

    m_shader = ShaderManager::instance()->generateCustomShader(
        ShaderTrait::MapTexture, s_vertSource, s_fragSource);

    m_valid = m_shader != nullptr;
    if (m_valid) {
        m_locMvp = m_shader->uniformLocation("modelViewProjectionMatrix");
        if (m_locMvp < 0) {
            m_valid = false;
        }
    }
    if (m_valid) {
        m_locResolution       = m_shader->uniformLocation("resolution");
        m_locTexture          = m_shader->uniformLocation("sampler");
        m_locHarmonicLut      = m_shader->uniformLocation("harmonicLut");
        m_locUseHarmonicLut   = m_shader->uniformLocation("useHarmonicLut");
        m_locUseHarmonicSdf   = m_shader->uniformLocation("useHarmonicSdf");
        m_locPassthrough     = m_shader->uniformLocation("passthrough");
        m_locBrightness       = m_shader->uniformLocation("brightness");
        m_locContrast         = m_shader->uniformLocation("contrast");
        m_locGamma            = m_shader->uniformLocation("gammaAdj");
        m_locMaskType         = m_shader->uniformLocation("maskType");
        m_locMaskStrength     = m_shader->uniformLocation("maskStrength");
        m_locMaskSize         = m_shader->uniformLocation("maskSize");
        m_locColorScheme      = m_shader->uniformLocation("colorScheme");
        m_locScanlineStrength = m_shader->uniformLocation("scanlineStrength");
        m_locScanlineSize     = m_shader->uniformLocation("scanlineSize");
        m_locScanlineBeam     = m_shader->uniformLocation("scanlineBeam");
        m_locGlow             = m_shader->uniformLocation("glow");
        m_locGlowRadius       = m_shader->uniformLocation("glowRadius");
        m_locSaturation       = m_shader->uniformLocation("saturation");
        m_locRotationDegrees = m_shader->uniformLocation("rotationDegrees");
        m_locRotationCenter = m_shader->uniformLocation("rotationCenter");
        m_locHorizontalPosition = m_shader->uniformLocation("horizontalPosition");
        m_locVerticalPosition = m_shader->uniformLocation("verticalPosition");
        m_locHorizontalSize = m_shader->uniformLocation("horizontalSize");
        m_locVerticalSize = m_shader->uniformLocation("verticalSize");
        m_locTopCurvature     = m_shader->uniformLocation("topCurvature");
        m_locBottomCurvature  = m_shader->uniformLocation("bottomCurvature");
        m_locLeftCurvature    = m_shader->uniformLocation("leftCurvature");
        m_locRightCurvature   = m_shader->uniformLocation("rightCurvature");
        m_locTopLeftRadius    = m_shader->uniformLocation("topLeftRadius");
        m_locTopRightRadius   = m_shader->uniformLocation("topRightRadius");
        m_locBottomLeftRadius = m_shader->uniformLocation("bottomLeftRadius");
        m_locBottomRightRadius = m_shader->uniformLocation("bottomRightRadius");
        m_locVignette         = m_shader->uniformLocation("vignette");
    }

    connect(effects, &EffectsHandler::screenRemoved, this, &CrtEffect::slotScreenRemoved);

    connect(&m_nativeWatcher,
            &QFutureWatcher<CrtGeometry::LUT>::finished,
            this,
            [this]() {
        if (m_nativeHasSettings &&
            m_workerSettings == m_nativeSettings) {
            auto lut = m_nativeWatcher.result();

            if (!lut.rgba.empty()) {
                qInfo() << "CRT native harmonic LUT ready:"
                        << lut.width << "x" << lut.height;

                m_pendingNativeLut = std::move(lut);
                effects->addRepaintFull();
            } else {
                qWarning() << "CRT native harmonic generation failed";
            }
        } else {
            qInfo() << "CRT discarded obsolete harmonic LUT";
        }

        if (m_nativeHasSettings &&
            m_workerSettings != m_nativeSettings)
            startNativeGeometry();
    });

    requestNativeGeometry();
}

CrtEffect::~CrtEffect()
{
    // Ensure the CPU worker has finished before destroying its watcher.
    // The worker never accesses this effect or OpenGL directly.
    m_nativeWatcher.waitForFinished();

    if (effects) {
        effects->makeOpenGLContextCurrent();
    }
    m_states.clear();
    m_shader.reset();
}

bool CrtEffect::supported()
{
    return effects->isOpenGLCompositing();
}

bool CrtEffect::isActive() const
{
    if (qEnvironmentVariableIntValue("CRT_TEST_INACTIVE") == 1)
        return false;

    return m_valid;
}


bool CrtEffect::blocksDirectScanout() const
{
    // Diagnostic only: permit scanout when CRT drawing is bypassed.
    if (qEnvironmentVariableIntValue("CRT_TEST_DIRECT") == 1)
        return qEnvironmentVariableIntValue("CRT_TEST_ALLOW_SCANOUT") != 1;

    return true;
}

// Native geometry is enabled for normal desktop use.
static bool crtOptionEnabled(const char *name)
{
    return !qEnvironmentVariableIsSet(name) ||
        qEnvironmentVariableIntValue(name) == 1;
}

void CrtEffect::requestNativeGeometry()
{
    if (!crtOptionEnabled("CRT_HARMONIC_NATIVE") ||
        m_nativeOutputAspect <= 0.0)
        return;

    using C = CrtTrinitron::Config;

    const std::array<double, 13> settings{
        C::topLeftRadius(),
        C::topRightRadius(),
        C::bottomLeftRadius(),
        C::bottomRightRadius(),
        C::topCurvature(),
        C::bottomCurvature(),
        C::leftCurvature(),
        C::rightCurvature(),
        m_nativeOutputAspect,
        C::horizontalSkewPercent(),
        C::verticalSkewPercent(),
        C::horizontalTrapezoidPercent(),
        C::verticalTrapezoidPercent()
    };

    if (m_nativeHasSettings && settings == m_nativeSettings)
        return;

    m_nativeSettings = settings;
    m_nativeHasSettings = true;
    m_pendingNativeLut.reset();

    if (!m_nativeWatcher.isRunning())
        startNativeGeometry();
}

void CrtEffect::startNativeGeometry()
{
    m_workerSettings = m_nativeSettings;
    const auto values = m_workerSettings;

    qInfo() << "CRT native harmonic generation started"
            << "aspect" << values[8];

    m_nativeWatcher.setFuture(QtConcurrent::run([values]() {
        QElapsedTimer solverTimer;
        solverTimer.start();

        CrtGeometry::Settings settings;

        settings.topLeft = values[0];
        settings.topRight = values[1];
        settings.bottomLeft = values[2];
        settings.bottomRight = values[3];
        settings.top = values[4];
        settings.bottom = values[5];
        settings.left = values[6];
        settings.right = values[7];
        settings.aspect = values[8];
        settings.horizontalSkewPercent = values[9];
        settings.verticalSkewPercent = values[10];
        settings.horizontalTrapezoidPercent = values[11];
        settings.verticalTrapezoidPercent = values[12];

        auto grid = CrtGeometry::solve(settings);

        if (grid.width < 2 || grid.height < 2 ||
            grid.x.empty() || grid.y.empty()) {
            qWarning() << "CRT invalid geometry; retaining previous LUT";
            return CrtGeometry::LUT{};
        }

        const qint64 afterSolveNs = solverTimer.nsecsElapsed();
        auto lut = CrtGeometry::generateLUT(grid);
        const qint64 afterLutNs = solverTimer.nsecsElapsed();

        if (!CrtGeometry::extrapolateCoordinates(lut))
            return CrtGeometry::LUT{};
        const qint64 afterExtrapNs = solverTimer.nsecsElapsed();

        CrtGeometry::addSignedDistance(grid, lut);
        const qint64 afterSdfNs = solverTimer.nsecsElapsed();

        if (qEnvironmentVariableIntValue(
                "CRT_HARMONIC_STAGE_TIMING") == 1) {
            constexpr double nsToMs = 1.0 / 1000000.0;

            qInfo() << "CRT_STAGE_TIMING"
                    << "solve_ms" << afterSolveNs * nsToMs
                    << "lut_ms" << (afterLutNs - afterSolveNs) * nsToMs
                    << "extrap_ms" << (afterExtrapNs - afterLutNs) * nsToMs
                    << "sdf_ms" << (afterSdfNs - afterExtrapNs) * nsToMs
                    << "total_ms" << afterSdfNs * nsToMs;
        }
        qInfo() << "CRT harmonic worker elapsed ms:"
                << solverTimer.elapsed();
        return lut;
    }));
}

void CrtEffect::reconfigure(ReconfigureFlags)
{
    CrtTrinitron::Config::self()->config()->reparseConfiguration();
    CrtTrinitron::Config::self()->load();
    requestNativeGeometry();
    effects->addRepaintFull();
}

void CrtEffect::slotScreenRemoved(LogicalOutput *screen)
{
    if (effects) {
        effects->makeOpenGLContextCurrent();
    }

    if (m_nativeOutput == screen) {
        m_nativeOutput = nullptr;
        m_nativeOutputAspect = 0.0;
        m_nativeHasSettings = false;
        m_pendingNativeLut.reset();
        m_harmonicLut.reset();
    }

    m_states.erase(screen);
}

void CrtEffect::prePaintScreen(ScreenPrePaintData &data)
{
    const QString targetOutput = qEnvironmentVariable(
        "CRT_EFFECT_OUTPUT", QStringLiteral("DP-2"));

    const bool targetMatches =
        data.screen &&
        (targetOutput == QStringLiteral("*") ||
         data.screen->name() == targetOutput);

    if (targetMatches && m_valid &&
        qEnvironmentVariableIntValue("CRT_TEST_DIRECT") != 1) {

        if (qEnvironmentVariableIntValue("CRT_TEST_FULL_REPAINT") == 1) {
            data.mask &= ~PAINT_SCREEN_REGION;
        }

        // CRT geometry changes the relationship between
        // source damage and destination damage.
        if (qEnvironmentVariableIntValue("CRT_TEST_NO_TRANSFORMED") != 1) {
            data.mask |= PAINT_SCREEN_TRANSFORMED;
        }
    }

    effects->prePaintScreen(data);
}

void CrtEffect::paintScreen(const RenderTarget &renderTarget, const RenderViewport &viewport,
                            int mask, const Region &deviceRegion, LogicalOutput *screen)
{
    const QString targetOutput = qEnvironmentVariable("CRT_EFFECT_OUTPUT", QStringLiteral("DP-2"));
    if (targetOutput != QStringLiteral("*") && screen->name() != targetOutput) {
        effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
        return;
    }

    if (!m_valid || !renderTarget.texture()) {
        effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
        return;
    }

    // Diagnostic: keep the CRT effect loaded, but bypass its
    // intermediate framebuffer and fullscreen compositing pass.
    if (qEnvironmentVariableIntValue("CRT_TEST_DIRECT") == 1) {
        effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
        return;
    }

    OutputState &st = m_states[screen];
    const QSize nativeSize = viewport.deviceSize();
    const GLenum fmt = renderTarget.texture()->internalFormat();

    if (nativeSize.isEmpty()) {
        effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
        return;
    }

    // CRT_DYNAMIC_OUTPUT_ASPECT_V1
    if (crtOptionEnabled("CRT_HARMONIC_NATIVE")) {
        if (m_nativeOutput && m_nativeOutput != screen) {
            effects->paintScreen(renderTarget, viewport, mask,
                                 deviceRegion, screen);
            return;
        }

        m_nativeOutput = screen;

        const double aspect =
            double(nativeSize.width()) / nativeSize.height();

        if (std::abs(aspect - m_nativeOutputAspect) > 1e-9) {
            m_nativeOutputAspect = aspect;
            m_harmonicLut.reset();

            qInfo() << "CRT native output aspect:"
                    << screen->name()
                    << nativeSize
                    << aspect;

            requestNativeGeometry();
        }
    }


    // Experimental harmonic LUT: upload once, only when explicitly requested.
    // The existing power-4 shader remains active at this stage.
    if (!m_harmonicLutAttempted &&
        qEnvironmentVariableIsSet("CRT_HARMONIC_LUT")) {

        m_harmonicLutAttempted = true;
        const QString path = qEnvironmentVariable("CRT_HARMONIC_LUT");
        QFile file(path);

        constexpr int lutWidth = 480;
        constexpr int lutHeight = 270;
        constexpr qsizetype expectedBytes =
            lutWidth * lutHeight * 4 * sizeof(float);

        if (!file.open(QIODevice::ReadOnly)) {
            qWarning() << "CRT harmonic LUT: cannot open" << path;
        } else {
            const QByteArray bytes = file.readAll();

            if (bytes.size() != expectedBytes) {
                qWarning() << "CRT harmonic LUT: invalid size"
                           << bytes.size();
            } else {
                m_harmonicLut = GLTexture::allocate(
                    GL_RGBA32F, QSize(lutWidth, lutHeight));

                if (!m_harmonicLut) {
                    qWarning() << "CRT harmonic LUT: allocation failed";
                } else {
                    GLint previousActive = GL_TEXTURE0;
                    glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActive);

                    glActiveTexture(GL_TEXTURE1);
                    GLint previousBinding = 0;
                    glGetIntegerv(GL_TEXTURE_BINDING_2D,
                                  &previousBinding);

                    m_harmonicLut->bind();
                    m_harmonicLut->setFilter(GL_LINEAR);
                    m_harmonicLut->setWrapMode(GL_CLAMP_TO_EDGE);

                    glTexSubImage2D(
                        GL_TEXTURE_2D, 0,
                        0, 0, lutWidth, lutHeight,
                        GL_RGBA, GL_FLOAT, bytes.constData());

                    const GLenum uploadError = glGetError();

                    glBindTexture(GL_TEXTURE_2D, previousBinding);
                    glActiveTexture(previousActive);

                    if (uploadError != GL_NO_ERROR) {
                        qWarning() << "CRT harmonic LUT: OpenGL error"
                                   << Qt::hex << uploadError;
                        m_harmonicLut.reset();
                    } else {
                        qInfo() << "CRT harmonic LUT uploaded:"
                                << lutWidth << "x" << lutHeight;
                    }
                }
            }
        }
    }

    // Upload a completed native LUT on the rendering thread.
    // Keep the previous texture unless the replacement succeeds.
    if (crtOptionEnabled("CRT_HARMONIC_NATIVE") &&
        m_pendingNativeLut) {

        auto &lut = *m_pendingNativeLut;

        const auto expected =
            static_cast<std::size_t>(lut.width) * lut.height * 4;

        if (lut.width != 480 || lut.height != 270 ||
            lut.rgba.size() != expected) {

            qWarning() << "CRT native harmonic LUT: invalid dimensions";
        } else {
            auto replacement = GLTexture::allocate(
                GL_RGBA32F, QSize(lut.width, lut.height));

            if (!replacement) {
                qWarning() << "CRT native harmonic LUT: allocation failed";
            } else {
                GLint previousActive = GL_TEXTURE0;
                glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActive);

                glActiveTexture(GL_TEXTURE1);

                GLint previousBinding = 0;
                glGetIntegerv(GL_TEXTURE_BINDING_2D,
                              &previousBinding);

                replacement->bind();
                replacement->setFilter(GL_LINEAR);
                replacement->setWrapMode(GL_CLAMP_TO_EDGE);

                glTexSubImage2D(
                    GL_TEXTURE_2D, 0,
                    0, 0, lut.width, lut.height,
                    GL_RGBA, GL_FLOAT, lut.rgba.data());

                const GLenum error = glGetError();

                glBindTexture(GL_TEXTURE_2D, previousBinding);
                glActiveTexture(previousActive);

                if (error != GL_NO_ERROR) {
                    qWarning() << "CRT native harmonic LUT: upload failed"
                               << Qt::hex << error;
                } else {
                    m_harmonicLut = std::move(replacement);

                    qInfo() << "CRT native harmonic LUT uploaded:"
                            << lut.width << "x" << lut.height;

                    // Experimental native LUT export.
                    // No cursor reader is enabled by this patch.
                    // The active GPU texture is still managed separately.
                    const QString exportPath =
                        qEnvironmentVariable("CRT_HARMONIC_EXPORT_LUT");

                    if (!exportPath.isEmpty()) {
                        constexpr std::size_t expectedValues =
                            480u * 270u * 4u;

                        if (!QFileInfo(exportPath).isAbsolute()) {
                            qWarning() << "CRT LUT export requires absolute path";
                        } else if (lut.width != 480 ||
                                   lut.height != 270 ||
                                   lut.rgba.size() != expectedValues) {
                            qWarning() << "CRT LUT export: invalid dimensions";
                        } else {
                            QSaveFile output(exportPath);

                            if (!output.open(QIODevice::WriteOnly)) {
                                qWarning() << "CRT LUT export: cannot open"
                                           << exportPath
                                           << output.errorString();
                            } else {
                                const qint64 byteCount =
                                    static_cast<qint64>(lut.rgba.size())
                                    * sizeof(float);

                                const qint64 written = output.write(
                                    reinterpret_cast<const char *>(
                                        lut.rgba.data()
                                    ),
                                    byteCount
                                );

                                if (written != byteCount) {
                                    output.cancelWriting();
                                    qWarning() << "CRT LUT export: write failed";
                                } else if (!output.commit()) {
                                    qWarning() << "CRT LUT export: commit failed";
                                } else {
                                    qInfo()
                                        << "CRT native harmonic LUT exported:"
                                        << exportPath
                                        << byteCount << "bytes";
                                }
                            }
                        }
                    }
                }
            }
        }

        m_pendingNativeLut.reset();
    }

    if (!st.texture || st.texture->size() != nativeSize
        || st.texture->internalFormat() != fmt) {
        st.framebuffer.reset();
        st.texture = GLTexture::allocate(fmt, nativeSize);
        if (!st.texture) {
            m_states.erase(screen);
            effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
            return;
        }
        st.texture->setFilter(GL_LINEAR);
        st.texture->setWrapMode(GL_CLAMP_TO_EDGE);
        st.framebuffer = std::make_unique<GLFramebuffer>(st.texture.get());
        if (!st.framebuffer || !st.framebuffer->valid()) {
            m_states.erase(screen);
            effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
            return;
        }
    }

    RenderTarget fboTarget(st.framebuffer.get(), renderTarget.colorDescription());
    RenderViewport fboViewport(viewport.renderRect(), viewport.scale(), fboTarget, QPoint());
    // CRT diagnostic: measure CPU time spent rendering the scene.
    const bool crtDiagTiming =
        qEnvironmentVariableIntValue("CRT_DIAG_TIMING") == 1;

    QElapsedTimer crtCpuTimer;
    if (crtDiagTiming) {
        crtCpuTimer.start();
    }

    GLFramebuffer::pushFramebuffer(st.framebuffer.get());
    effects->paintScreen(fboTarget, fboViewport, mask, deviceRegion, screen);
    GLFramebuffer::popFramebuffer();

    const qint64 crtPaintNs =
        crtDiagTiming ? crtCpuTimer.nsecsElapsed() : 0;

    const Rect dev = viewport.scaledRenderRect();
    const float x0 = dev.left();
    const float y0 = dev.top();
    const float x1 = dev.right();
    const float y1 = dev.bottom();
    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setAttribLayout(std::span(GLVertexBuffer::GLVertex2DLayout), sizeof(GLVertex2D));
    const auto opt = vbo->map<GLVertex2D>(6);
    if (!opt) {
        effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
        return;
    }
    const auto vmap = *opt;
    vmap[0] = GLVertex2D{ .position = QVector2D(x0, y0), .texcoord = QVector2D(0.0f, 1.0f) };
    vmap[1] = GLVertex2D{ .position = QVector2D(x1, y1), .texcoord = QVector2D(1.0f, 0.0f) };
    vmap[2] = GLVertex2D{ .position = QVector2D(x0, y1), .texcoord = QVector2D(0.0f, 0.0f) };
    vmap[3] = GLVertex2D{ .position = QVector2D(x0, y0), .texcoord = QVector2D(0.0f, 1.0f) };
    vmap[4] = GLVertex2D{ .position = QVector2D(x1, y0), .texcoord = QVector2D(1.0f, 1.0f) };
    vmap[5] = GLVertex2D{ .position = QVector2D(x1, y1), .texcoord = QVector2D(1.0f, 0.0f) };
    vbo->unmap();

    ShaderManager *sm = ShaderManager::instance();
    sm->pushShader(m_shader.get());

    using C = CrtTrinitron::Config;
    m_shader->setUniform(m_locMvp, viewport.projectionMatrix());
    m_shader->setUniform(m_locResolution, QVector2D(nativeSize.width(), nativeSize.height()));
    const bool harmonicEnabled =
        m_harmonicLut &&
        crtOptionEnabled("CRT_HARMONIC_GEOMETRY");

    m_shader->setUniform(m_locTexture, 0);
    m_shader->setUniform(m_locHarmonicLut, 1);
    m_shader->setUniform(
        m_locUseHarmonicSdf,
        harmonicEnabled &&
        crtOptionEnabled("CRT_HARMONIC_SDF")
            ? 1 : 0
    );
    m_shader->setUniform(
        m_locUseHarmonicLut, harmonicEnabled ? 1 : 0
    );
    m_shader->setUniform(
        m_locPassthrough,
        qEnvironmentVariableIntValue("CRT_TEST_PASSTHROUGH") == 1 ? 1 : 0);
    m_shader->setUniform(m_locBrightness, static_cast<float>(C::brightness()));
    m_shader->setUniform(m_locContrast, static_cast<float>(C::contrast()));
    m_shader->setUniform(m_locGamma, static_cast<float>(C::gamma()));
    m_shader->setUniform(m_locMaskType, static_cast<int>(C::maskType()));
    m_shader->setUniform(m_locMaskStrength, static_cast<float>(C::maskStrength()));
    m_shader->setUniform(m_locMaskSize, static_cast<float>(C::maskSize()));
    m_shader->setUniform(m_locColorScheme, static_cast<int>(C::colorScheme()));
    m_shader->setUniform(m_locScanlineStrength, static_cast<float>(C::scanlineStrength()));
    m_shader->setUniform(m_locScanlineSize, static_cast<float>(C::scanlineSize()));
    m_shader->setUniform(m_locScanlineBeam, static_cast<float>(C::scanlineBeam()));
    m_shader->setUniform(m_locGlow, static_cast<float>(C::glow()));
    m_shader->setUniform(m_locGlowRadius, static_cast<float>(C::glowRadius()));
    m_shader->setUniform(m_locSaturation, static_cast<float>(C::saturation()));
    const float rotation = qBound(
        -15.0f,
        (qEnvironmentVariableIsSet("CRT_ROTATION_DEG")
            ? qEnvironmentVariable("CRT_ROTATION_DEG").toFloat()
            : static_cast<float>(C::rotationDegrees())),
        15.0f
    );

    const float centerX = qBound(
        0.0f,
        (qEnvironmentVariableIsSet("CRT_ROTATION_CENTER_X")
            ? qEnvironmentVariable("CRT_ROTATION_CENTER_X").toFloat()
            : static_cast<float>(C::rotationCenterX())),
        1.0f
    );

    const float centerY = qBound(
        0.0f,
        (qEnvironmentVariableIsSet("CRT_ROTATION_CENTER_Y")
            ? qEnvironmentVariable("CRT_ROTATION_CENTER_Y").toFloat()
            : static_cast<float>(C::rotationCenterY())),
        1.0f
    );

    m_shader->setUniform(m_locRotationDegrees, rotation);
    m_shader->setUniform(m_locRotationCenter, QVector2D(centerX, centerY));

    // Insets shrink individual edges of the existing placed image.
    // Defaults preserve the previous geometry exactly.
    const float baseSizeX = static_cast<float>(C::horizontalSize());
    const float baseSizeY = static_cast<float>(C::verticalSize());
    const float basePosX = static_cast<float>(C::horizontalPosition());
    const float basePosY = static_cast<float>(C::verticalPosition());

    const bool useInsets = C::imageInsetsEnabled();
    const float insetL = useInsets
        ? static_cast<float>(C::insetLeftPercent()) / 100.0f : 0.0f;
    const float insetR = useInsets
        ? static_cast<float>(C::insetRightPercent()) / 100.0f : 0.0f;
    const float insetT = useInsets
        ? static_cast<float>(C::insetTopPercent()) / 100.0f : 0.0f;
    const float insetB = useInsets
        ? static_cast<float>(C::insetBottomPercent()) / 100.0f : 0.0f;

    const float effectiveSizeX = baseSizeX * (1.0f - insetL - insetR);
    const float effectiveSizeY = baseSizeY * (1.0f - insetT - insetB);
    const float effectivePosX =
        basePosX + 0.5f * baseSizeX * (insetL - insetR);
    const float effectivePosY =
        basePosY + 0.5f * baseSizeY * (insetT - insetB);

    m_shader->setUniform(m_locHorizontalPosition, effectivePosX);
    m_shader->setUniform(m_locVerticalPosition, effectivePosY);
    m_shader->setUniform(m_locHorizontalSize, effectiveSizeX);
    m_shader->setUniform(m_locVerticalSize, effectiveSizeY);
    m_shader->setUniform(m_locTopCurvature, static_cast<float>(C::topCurvature()));
    m_shader->setUniform(m_locBottomCurvature, static_cast<float>(C::bottomCurvature()));
    m_shader->setUniform(m_locLeftCurvature, static_cast<float>(C::leftCurvature()));
    m_shader->setUniform(m_locRightCurvature, static_cast<float>(C::rightCurvature()));
    m_shader->setUniform(m_locTopLeftRadius, static_cast<float>(C::topLeftRadius()));
    m_shader->setUniform(m_locTopRightRadius, static_cast<float>(C::topRightRadius()));
    m_shader->setUniform(m_locBottomLeftRadius, static_cast<float>(C::bottomLeftRadius()));
    m_shader->setUniform(m_locBottomRightRadius, static_cast<float>(C::bottomRightRadius()));
    m_shader->setUniform(m_locVignette, static_cast<float>(C::vignette()));

    const GLboolean blendWasEnabled = glIsEnabled(GL_BLEND);
    if (blendWasEnabled) {
        glDisable(GL_BLEND);
    }
    GLint previousActiveTexture = GL_TEXTURE0;
    GLint previousLutBinding = 0;

    if (harmonicEnabled) {
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActiveTexture);
        glActiveTexture(GL_TEXTURE1);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousLutBinding);
        m_harmonicLut->bind();
    }

    glActiveTexture(GL_TEXTURE0);
    st.texture->bind();
    vbo->bindArrays();
    vbo->draw(GL_TRIANGLES, 0, 6);
    vbo->unbindArrays();
    st.texture->unbind();

    if (crtDiagTiming) {
        const qint64 crtPostNs =
            crtCpuTimer.nsecsElapsed() - crtPaintNs;

        static unsigned samples = 0;
        static qint64 totalPaint = 0;
        static qint64 totalPost = 0;
        static qint64 maxPaint = 0;
        static qint64 maxPost = 0;

        ++samples;
        totalPaint += crtPaintNs;
        totalPost += crtPostNs;

        if (crtPaintNs > maxPaint) maxPaint = crtPaintNs;
        if (crtPostNs > maxPost) maxPost = crtPostNs;

        static unsigned nextReport = 1;
        if (samples >= nextReport) {
            qInfo(
                "CRT_TIMING paint_avg=%.3fms paint_max=%.3fms "
                "post_avg=%.3fms post_max=%.3fms",
                double(totalPaint) / samples / 1e6,
                double(maxPaint) / 1e6,
                double(totalPost) / samples / 1e6,
                double(maxPost) / 1e6
            );

            nextReport = 30;
            samples = 0;
            totalPaint = 0;
            totalPost = 0;
            maxPaint = 0;
            maxPost = 0;
        }
    }

    if (harmonicEnabled) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, previousLutBinding);
        glActiveTexture(previousActiveTexture);
    }

    if (blendWasEnabled) {
        glEnable(GL_BLEND);
    }
    sm->popShader();

}

} // namespace KWin
