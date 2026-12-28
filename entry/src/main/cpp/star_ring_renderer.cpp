#include "star_ring_renderer.h"

#include <chrono>
#include <cmath>
#include <hilog/log.h>
#include <vector>

#undef LOG_DOMAIN
#undef LOG_TAG
#define LOG_DOMAIN 0x0501
#define LOG_TAG "StarRingGL"

namespace {
constexpr float TWO_PI = 6.28318530717958647692f;
constexpr double FRAME_INTERVAL_MS = 16.6667; // 60fps 节流

// ===== 环粒子顶点着色器：星环轨道全解析 + 文字目标层 mix =====
const char* RING_VS = "#version 300 es\n"
"precision highp float;\n"
"layout(location=0) in vec4 aOrbit;\n"   // theta0, omega, rho, h
"layout(location=1) in vec4 aLook;\n"    // baseA, sizeCorePx, tier, colorIdx
"layout(location=2) in vec4 aJit;\n"     // jF1, jF2, jP1, jP2
"layout(location=3) in vec4 aTw;\n"      // twF, twP, burstD, seed
"layout(location=4) in vec4 aText;\n"    // nx, ny（相对 surface 宽高，中心0）, phase, 0
"uniform vec4 uP0;\n"                    // t, pe, gs, gAlpha
"uniform vec4 uP1;\n"                    // wVp, hVp, density, scale1080
"uniform vec4 uP2;\n"                    // Wd, cx, cy, jitAmp
"uniform vec4 uP3;\n"                    // cT, sT, sq, depthNorm
"uniform vec4 uP4;\n"                    // refillFade, ptMax, twinkleAmp, ejectOn
"uniform float uTLive;\n"                // 生命时间：暂停时仍推进（闪烁/文字浮动不停）
"uniform vec4 uEjectA[32];\n"            // idx, t0, dur, dist
"uniform vec4 uEjectB[32];\n"            // dirX, dirY, 0, 0
"uniform vec3 uSprite[6];\n"             // coreStop, midStop, glow
"uniform vec3 uColCore[7];\n"
"uniform vec3 uColInner[7];\n"
"uniform vec3 uColMid[7];\n"
"uniform vec3 uColEdge[7];\n"
"uniform vec4 uText;\n"                  // textCxVp, textCyVp, textMix, floatAmpVp
"uniform float uQR;\n"                    // 二维码态：冻结抖动/漂浮/闪烁，alpha 恒满
"out float vAlpha;\n"
"out vec2 vStops;\n"
"out vec3 vCA;\n"
"out vec3 vCB;\n"
"out vec3 vCC;\n"
"out vec3 vCD;\n"
"void main() {\n"
"    float t = uP0.x;\n"
"    int self = gl_VertexID;\n"
"    float aMul = 1.0;\n"
"    vec2 eo = vec2(0.0);\n"
"    if (uP4.w > 0.5) {\n"
"        for (int s = 0; s < 32; s++) {\n"
"            if (int(uEjectA[s].x) == self) {\n"
"                float et = t - uEjectA[s].y;\n"
"                if (et >= 0.0) {\n"
"                    float dur = uEjectA[s].z;\n"
"                    if (et < dur) {\n"
"                        float k = et / dur;\n"
"                        float dd = uEjectA[s].w * (1.0 - (1.0 - k) * (1.0 - k));\n"
"                        eo = uEjectB[s].xy * dd;\n"
"                        aMul = 1.0 - k;\n"
"                    } else {\n"
"                        float rf = (et - dur) / uP4.x;\n"
"                        aMul = rf >= 1.0 ? 1.0 : rf;\n"
"                    }\n"
"                }\n"
"                break;\n"
"            }\n"
"        }\n"
"    }\n"
"    float th = aOrbit.x + aOrbit.y * t;\n"
"    float cs = cos(th);\n"
"    float sn = sin(th);\n"
"    float rx = aOrbit.z * uP2.x;\n"
"    float hv = aOrbit.w * uP2.x;\n"
"    float bD = aTw.z * uP1.w;\n"
"    rx = bD + (rx - bD) * uP0.y;\n"
"    hv *= uP0.y;\n"
"    float jx = uQR > 0.5 ? 0.0 : (uP2.w * (sin(t * aJit.x + aJit.z) + 0.45 * sin(t * aJit.y + aJit.w)) * 0.69);\n"
"    float jy = uQR > 0.5 ? 0.0 : (uP2.w * (sin(t * aJit.x + aJit.z + 2.1) + 0.45 * sin(t * aJit.y + aJit.w + 4.4)) * 0.69);\n"
"    float dn = (hv * uP3.x - rx * sn * uP3.y) / uP3.w;\n"
"    // 文字层：每粒子错相位聚散（phase 小先动），smoothstep 缓动\n"
"    float tm = clamp(uText.z * 1.45 - aText.z * 0.45, 0.0, 1.0);\n"
"    tm = tm * tm * (3.0 - 2.0 * tm);\n"
"    // 文字目标位置：归一化坐标 × surface 尺寸 + 中心 + 微浮动（生命时间驱动）\n"
"    float fjx = uQR > 0.5 ? 0.0 : sin(uTLive * 2.3 + aText.z * 6.2831) * uText.w;\n"
"    float fjy = uQR > 0.5 ? 0.0 : cos(uTLive * 1.9 + aText.z * 6.2831) * uText.w;\n"
"    float txp = uText.x + aText.x * uP1.x + fjx;\n"
"    float typ = uText.y + aText.y * uP1.y + fjy;\n"
"    float a;\n"
"    if (uQR > 0.5) {\n"
"        a = 1.0;\n"                        // QR 态：强制满亮恒定（不闪、无粒子间差异）
"    } else {\n"
"        a = aLook.x * (1.0 - uP4.z * (0.5 - 0.5 * sin(uTLive * aTw.x + aTw.y)))\n"
"            * (1.0 + 0.4 * dn) * uP0.w * aMul;\n"
"        a = clamp(a, 0.0, 1.0);\n"
"        a *= mix(1.0, 0.88, tm);\n"
"    }\n"
"    float sx = uP2.y + rx * cs * uP0.z + jx + eo.x;\n"
"    float sy = uP2.z + (rx * sn * uP3.x + hv * uP3.y) * uP3.z * uP0.z + jy + eo.y;\n"
"    sx = mix(sx, txp, tm);\n"
"    sy = mix(sy, typ, tm);\n"
"    vec2 px = vec2(sx, sy) * uP1.z;\n"
"    float halfW = uP1.x * uP1.z * 0.5;\n"
"    float halfH = uP1.y * uP1.z * 0.5;\n"
"    gl_Position = vec4(px.x / halfW - 1.0, 1.0 - px.y / halfH, 0.0, 1.0);\n"
"    int tier = int(aLook.z);\n"
"    int ci = int(aLook.w);\n"
"    float dW = aLook.y * uSprite[tier].z * uP1.w;\n"
"    float sz = dW * (1.0 + 0.25 * dn);\n"
"    sz *= uQR > 0.5 ? 1.0 : mix(1.0, 0.72, tm);\n"
"    gl_PointSize = min(sz * uP1.z, uP4.y);\n"
"    vAlpha = a;\n"
"    vStops = uSprite[tier].xy;\n"
"    vCA = uColCore[ci];\n"
"    vCB = uColInner[ci];\n"
"    vCC = uColMid[ci];\n"
"    vCD = uColEdge[ci];\n"
"}\n";

// ===== 点精灵片元（环粒子/尘埃共用）：gl_PointCoord 径向四段渐变，加性混合 =====
const char* POINT_FS = "#version 300 es\n"
"precision mediump float;\n"
"in float vAlpha;\n"
"in vec2 vStops;\n"
"in vec3 vCA;\n"
"in vec3 vCB;\n"
"in vec3 vCC;\n"
"in vec3 vCD;\n"
"out vec4 fragColor;\n"
"void main() {\n"
"    vec2 pc = gl_PointCoord * 2.0 - 1.0;\n"
"    float d = length(pc);\n"
"    if (d >= 1.0) { discard; }\n"
"    float c0 = vStops.x;\n"
"    float m0 = vStops.y;\n"
"    vec3 col;\n"
"    float a;\n"
"    if (d <= c0) {\n"
"        col = mix(vCA, vCB, d / max(c0, 1e-4));\n"
"        a = 1.0;\n"
"    } else if (d <= m0) {\n"
"        float k = (d - c0) / max(m0 - c0, 1e-4);\n"
"        col = mix(vCB, vCC, k);\n"
"        a = mix(1.0, 0.38, k);\n"
"    } else {\n"
"        float k = (d - m0) / max(1.0 - m0, 1e-4);\n"
"        col = mix(vCC, vCD, k);\n"
"        a = 0.38 * (1.0 - k);\n"
"    }\n"
"    float total = a * vAlpha;\n"
"    fragColor = vec4(col * total, total);\n"
"}\n";

// ===== 尘埃顶点着色器：上浮/闪烁解析化 =====
const char* DUST_VS = "#version 300 es\n"
"precision highp float;\n"
"layout(location=0) in vec4 aD0;\n"  // x0, y0, sizePx, speedPxS
"layout(location=1) in vec4 aD1;\n"  // alpha, twF, twP, seed
"uniform vec4 uP0;\n"                // t, pe, gs, gAlpha
"uniform vec4 uP1;\n"                // wVp, hVp, density, scale1080
"uniform vec4 uP4;\n"                // refillFade, ptMax, twinkleAmp, ejectOn
"uniform float uTLive;\n"
"uniform vec3 uColC0;\n"
"uniform vec3 uColC1;\n"
"uniform vec3 uColC2;\n"
"uniform vec3 uColC3;\n"
"out float vAlpha;\n"
"out vec2 vStops;\n"
"out vec3 vCA;\n"
"out vec3 vCB;\n"
"out vec3 vCC;\n"
"out vec3 vCD;\n"
"void main() {\n"
"    float dy = fract(aD0.y - (aD0.w * uP1.w / uP1.y) * uTLive);\n"
"    float a = aD1.x * (0.55 + 0.45 * dy) * (1.0 - 0.45 * (0.5 - 0.5 * sin(uTLive * aD1.y + aD1.z))) * uP0.w;\n"
"    a = clamp(a, 0.0, 1.0);\n"
"    vec2 px = vec2(aD0.x * uP1.x, dy * uP1.y) * uP1.z;\n"
"    float halfW = uP1.x * uP1.z * 0.5;\n"
"    float halfH = uP1.y * uP1.z * 0.5;\n"
"    gl_Position = vec4(px.x / halfW - 1.0, 1.0 - px.y / halfH, 0.0, 1.0);\n"
"    float sz = aD0.z * 3.4 * uP1.w;\n"
"    gl_PointSize = min(sz * uP1.z, uP4.y);\n"
"    vAlpha = a;\n"
"    vStops = vec2(0.20, 0.42);\n"
"    vCA = uColC0;\n"
"    vCB = uColC1;\n"
"    vCC = uColC2;\n"
"    vCD = uColC3;\n"
"}\n";

// ===== 全屏 quad（vignette）=====
const char* QUAD_VS = "#version 300 es\n"
"precision highp float;\n"
"layout(location=0) in vec2 aPos;\n"
"out vec2 vUv;\n"
"void main() {\n"
"    vUv = aPos * 0.5 + 0.5;\n"
"    gl_Position = vec4(aPos, 0.0, 1.0);\n"
"}\n";

const char* VIG_FS = "#version 300 es\n"
"precision mediump float;\n"
"in vec2 vUv;\n"
"uniform vec2 uVig;\n"
"out vec4 fragColor;\n"
"void main() {\n"
"    float halfDiag = 0.70710678;\n"
"    float r = length(vUv - 0.5);\n"
"    float k = clamp((r - 0.30 * halfDiag) / (1.02 * halfDiag - 0.30 * halfDiag), 0.0, 1.0);\n"
"    float vs = uVig.x;\n"
"    float a = k < 0.55 ? (vs * 0.22 * (k / 0.55)) : mix(vs * 0.22, vs, (k - 0.55) / 0.45);\n"
"    a *= uVig.y;\n"
"    fragColor = vec4(vec3(2.0, 2.0, 10.0) / 255.0, a);\n"
"}\n";

GLuint compileShader(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = GL_FALSE;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[1024] = {0};
        GLsizei len = 0;
        glGetShaderInfoLog(sh, sizeof(log) - 1, &len, log);
        OH_LOG_ERROR(LOG_APP, "StarRingGL shader compile fail: %{public}s", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

GLuint linkProgram(const char* vs, const char* fs) {
    GLuint v = compileShader(GL_VERTEX_SHADER, vs);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
    if (v == 0 || f == 0) {
        if (v != 0) glDeleteShader(v);
        if (f != 0) glDeleteShader(f);
        return 0;
    }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, v);
    glAttachShader(prog, f);
    glLinkProgram(prog);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[1024] = {0};
        GLsizei len = 0;
        glGetProgramInfoLog(prog, sizeof(log) - 1, &len, log);
        OH_LOG_ERROR(LOG_APP, "StarRingGL program link fail: %{public}s", log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}
} // namespace

StarRingRenderer& StarRingRenderer::instance() {
    static StarRingRenderer inst;
    return inst;
}

StarRingRenderer::StarRingRenderer() {
    std::random_device rd;
    rng_.seed(rd());
}

StarRingRenderer::~StarRingRenderer() {
    onSurfaceDestroyed();
}

void StarRingRenderer::onSurfaceCreated(void* nativeWindow) {
    if (nativeWindow == nullptr) {
        OH_LOG_ERROR(LOG_APP, "StarRingGL onSurfaceCreated: null window");
        return;
    }
    if (threadRunning_.load()) {
        OH_LOG_WARN(LOG_APP, "StarRingGL surface recreate while running, restart");
        onSurfaceDestroyed();
    }
    nativeWindow_ = nativeWindow;
    surfaceValid_.store(true);
    firstFrameReady_.store(false);
    glReady_.store(false);
    startThread();
    OH_LOG_INFO(LOG_APP, "StarRingGL onSurfaceCreated");
}

void StarRingRenderer::onSurfaceCreatedWithSize(void* nativeWindow, int32_t wPx, int32_t hPx) {
    if (wPx > 0 && hPx > 0) {
        surfW_.store(wPx);
        surfH_.store(hPx);
        OH_LOG_WARN(LOG_APP, "StarRingGL surface created with size %{public}dx%{public}d", wPx, hPx);
    } else {
        OH_LOG_WARN(LOG_APP, "StarRingGL surface created, size not ready");
    }
    onSurfaceCreated(nativeWindow);
}

void StarRingRenderer::onSurfaceChanged(int32_t wPx, int32_t hPx) {
    if (wPx <= 0 || hPx <= 0) {
        OH_LOG_WARN(LOG_APP, "StarRingGL onSurfaceChanged invalid %{public}dx%{public}d", wPx, hPx);
        return;
    }
    surfW_.store(wPx);
    surfH_.store(hPx);
    OH_LOG_WARN(LOG_APP, "StarRingGL onSurfaceChanged %{public}dx%{public}d", wPx, hPx);
}

void StarRingRenderer::onSurfaceDestroyed() {
    surfaceValid_.store(false);
    if (threadRunning_.load()) {
        threadRunning_.store(false);
        if (thread_.joinable()) {
            thread_.join();
        }
    }
    nativeWindow_ = nullptr;
    surfW_.store(0);
    surfH_.store(0);
    OH_LOG_WARN(LOG_APP, "StarRingGL onSurfaceDestroyed");
}

void StarRingRenderer::pause() {
    paused_.store(true);
    OH_LOG_WARN(LOG_APP, "StarRingGL pause");
}

void StarRingRenderer::resume() {
    paused_.store(false);
    OH_LOG_WARN(LOG_APP, "StarRingGL resume");
}

void StarRingRenderer::setDensity(float vpToPx) {
    if (vpToPx > 0.1f && vpToPx < 10.0f) {
        density_.store(vpToPx);
    }
}

void StarRingRenderer::setCenter(float cxRatio, float cyRatio, float baseWidthVp) {
    // 比例夹取 (0,1)，基准宽夹取 (0,4096]；baseWidthVp<=0 表示恢复独立全屏模式
    if (cxRatio > 0.0f && cxRatio < 1.0f) {
        cxRatio_.store(cxRatio);
    }
    if (cyRatio > 0.0f && cyRatio < 1.0f) {
        cyRatio_.store(cyRatio);
    }
    if (baseWidthVp >= 0.0f && baseWidthVp <= 4096.0f) {
        baseWVp_.store(baseWidthVp);
    }
    OH_LOG_INFO(LOG_APP, "StarRingGL setCenter cx=%{public}.3f cy=%{public}.3f baseW=%{public}.1f",
                cxRatio, cyRatio, baseWidthVp);
}

void StarRingRenderer::setSpeedMul(float v) {
    if (v >= 0.0f && v <= 4.0f) {
        speedMul_.store(v);
    }
}

void StarRingRenderer::setParticleMul(float v) {
    if (v >= 0.1f && v <= 4.0f) {
        particleMul_.store(v);
    }
}

void StarRingRenderer::setBrightness(float v) {
    if (v >= 0.05f && v <= 3.0f) {
        brightness_.store(v);
    }
}

void StarRingRenderer::setTwinkleAmp(float v) {
    if (v >= 0.0f && v <= 2.0f) {
        twinkleAmp_.store(v);
    }
}

int32_t StarRingRenderer::calcDrawCount(float wd) const {
    // 面积律：环面积 ∝ wd²，粒子数同比 → 大小窗口密度感一致；
    // 再乘密集度滑杆，clamp 到池范围
    const float k = wd / DENSITY_BASE_WD;
    float n = (float)RING_BASE * k * k * particleMul_.load();
    if (n < 256.0f) {
        n = 256.0f;
    }
    if (n > (float)RING_MAX) {
        n = (float)RING_MAX;
    }
    return (int32_t)(n + 0.5f);
}

void StarRingRenderer::buildTextTargets() {
    // 通用文字目标分配：napi 线程（setTextPoints）与渲染线程（数量变化重分配）共用。
    // 读缓存点集 + 当前窗口参数，按当前应绘制粒子数 n 均匀抽样重建 targets。
    const float dens = density_.load();
    const int32_t swPx = surfW_.load();
    const int32_t shPx = surfH_.load();
    float wVpNow = (float)swPx / dens;
    float hVpNow = (float)shPx / dens;
    if (wVpNow <= 1.0f || hVpNow <= 1.0f) {
        wVpNow = 720.0f; // surface 未就绪时的兜底（渲染线程就绪后按此归一化显示）
        hVpNow = 1280.0f;
    }
    const float wdNow = fminf(wVpNow, hVpNow * 1080.0f / 1920.0f);
    const int32_t n = calcDrawCount(wdNow);
    // 显示尺寸（vp）：高按比例，超宽压宽，保文字宽高比
    const float boxAspect = textAspectCache_;
    float dispH = hVpNow * TEXT_H_RATIO;
    float dispW = dispH * boxAspect;
    const float maxW = wVpNow * TEXT_MAX_W_RATIO;
    if (dispW > maxW) {
        dispW = maxW;
        dispH = dispW / boxAspect;
    }
    std::lock_guard<std::mutex> lk(textMtx_);
    const int32_t count = textCountCache_;
    const float* points = textPtsCache_.empty() ? nullptr : textPtsCache_.data();
    if (points == nullptr || count <= 0) {
        return;
    }
    // 每粒子分配目标：等距抽样覆盖均匀，phase 保留（防重聚闪跳）
    std::vector<float> targets((size_t)n * 4);
    for (int32_t i = 0; i < n; i++) {
        int32_t ci = (int32_t)((int64_t)i * count / (int64_t)n);
        if (ci >= count) {
            ci = count - 1;
        }
        const float px = points[(size_t)ci * 2];
        const float py = points[(size_t)ci * 2 + 1];
        // 归一化：中心 0，乘回 surface 尺寸即 vp（VS: uText.xy + aText.xy * uP1.xy）
        targets[(size_t)i * 4 + 0] = px * dispW / wVpNow;
        targets[(size_t)i * 4 + 1] = py * dispH / hVpNow;
        targets[(size_t)i * 4 + 2] = phaseBackup_[i];
        targets[(size_t)i * 4 + 3] = 0.0f;
    }
    textTargets_ = std::move(targets);
    textPending_ = true;
    textAllocN_ = n;
}

void StarRingRenderer::setTextPoints(const float* points, int32_t count, float boxAspect, bool qrMode) {
    if (points == nullptr || count <= 0 || boxAspect < 0.01f || boxAspect > 100.0f) {
        OH_LOG_WARN(LOG_APP, "StarRingGL setTextPoints: invalid args count=%{public}d aspect=%{public}.3f",
                    count, boxAspect);
        clearText();
        return;
    }
    // 缓存点集：窗口/粒子数变化时渲染线程可据此重分配目标
    {
        std::lock_guard<std::mutex> lk(textMtx_);
        textPtsCache_.assign(points, points + (size_t)count * 2);
        textCountCache_ = count;
        textAspectCache_ = boxAspect;
    }
    qrMode_.store(qrMode);
    buildTextTargets();
    textMixTarget_.store(1.0f);
    textActive_.store(true);
    OH_LOG_WARN(LOG_APP, "StarRingGL setTextPoints pts=%{public}d aspect=%{public}.3f qr=%{public}d",
                count, boxAspect, qrMode ? 1 : 0);
}

void StarRingRenderer::clearText() {
    textMixTarget_.store(0.0f);
    textActive_.store(false);
    qrMode_.store(false);
    OH_LOG_WARN(LOG_APP, "StarRingGL clearText (scatter to ring)");
}

void StarRingRenderer::startThread() {
    for (int s = 0; s < MAX_EJECT_SLOTS; s++) {
        slots_[s].idx = -1;
    }
    nextEjectAt_ = (double)ENTRANCE_DUR_S + 0.8;
    threadRunning_.store(true);
    paused_.store(false);
    thread_ = std::thread(&StarRingRenderer::renderLoop, this);
}

float StarRingRenderer::rand01() {
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    return dist(rng_);
}

float StarRingRenderer::smoothstep(float k) const {
    float x = k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
    return x * x * (3.0f - 2.0f * x);
}

float StarRingRenderer::radialBright(float rho) const {
    if (rho <= HOLE_RATIO) {
        return 0.0f;
    }
    float riseEnd = PEAK_RATIO - 0.03f;
    if (rho < riseEnd) {
        return smoothstep((rho - HOLE_RATIO) / (riseEnd - HOLE_RATIO));
    }
    float fallStart = PEAK_RATIO + 0.03f;
    if (rho <= fallStart) {
        return 1.0f;
    }
    float k = (rho - fallStart) / (RHO_MAX - fallStart);
    if (k > 1.0f) {
        k = 1.0f;
    }
    return 1.0f - 0.78f * smoothstep(k);
}

const float* StarRingRenderer::zoneWeightsOf(float rho) const {
    if (rho < 0.27f) return ZONE_W_INNER;
    if (rho < 0.38f) return ZONE_W_MID;
    if (rho < 0.44f) return ZONE_W_OUTER;
    return ZONE_W_FAR;
}

int StarRingRenderer::pickIndex(const float* weights, int n, float r) {
    float acc = 0.0f;
    for (int i = 0; i < n; i++) {
        acc += weights[i];
        if (r < acc) {
            return i;
        }
    }
    return n - 1;
}

void StarRingRenderer::hexToRgb(float* out, uint32_t hex) const {
    out[0] = (float)((hex >> 16) & 0xFF) / 255.0f;
    out[1] = (float)((hex >> 8) & 0xFF) / 255.0f;
    out[2] = (float)(hex & 0xFF) / 255.0f;
}

void StarRingRenderer::buildParticles() {
    ringR_ = (RHO_MIN + RHO_MAX) / 2.0f;
    tubeR_ = (RHO_MAX - RHO_MIN) / 2.0f;
    baseOmega_ = TWO_PI / ROTATION_PERIOD_S;
    float tilt = TILT_DEG * 3.14159265f / 180.0f;
    cT_ = cosf(tilt);
    sT_ = sinf(tilt);
    sq_ = SQUASH_Y;
    breathPhase_ = rand01() * TWO_PI;

    // 环粒子：16 floats/粒子（池=RING_MAX，实际绘制 drawN 动态）
    std::vector<float> ring(RING_MAX * 16);
    for (int32_t i = 0; i < RING_MAX; i++) {
        float* p = ring.data() + (size_t)i * 16;
        float r1 = rand01();
        float c;
        if (r1 < 0.42f) {
            c = -1.0f + rand01() * 0.65f;
        } else if (r1 < 0.75f) {
            c = -0.35f + rand01() * 0.70f;
        } else if (r1 < 0.93f) {
            c = 0.35f + rand01() * 0.40f;
        } else {
            c = 0.75f + rand01() * 0.25f;
        }
        float rho = ringR_ + tubeR_ * c;
        float hf = tubeR_ * sqrtf(fmaxf(0.0f, 1.0f - c * c));
        if (rand01() < 0.5f) {
            hf = -hf;
        }
        if (c > 0.75f) {
            hf *= 1.7f;
        }
        float omega = baseOmega_ * (1.0f + (DIFF_MAX - 1.0f) * (RHO_MAX - rho) / (RHO_MAX - RHO_MIN));
        float baseA = (0.55f + 0.45f * rand01()) * radialBright(rho);
        int tier = pickIndex(SPRITE_WEIGHT, TIER_COUNT, rand01());
        float sizeCore = SPRITE_CORE_PX[tier] * (0.9f + 0.2f * rand01());
        int colorIdx;
        if (rand01() < ACCENT_FRAC) {
            colorIdx = 4 + pickIndex(ACCENT_W, 3, rand01());
        } else {
            colorIdx = pickIndex(zoneWeightsOf(rho), 4, rand01());
        }
        p[0] = rand01() * TWO_PI;                  // theta0
        p[1] = omega;
        p[2] = rho;
        p[3] = hf;
        orbitBackup_[(size_t)i * 4 + 0] = p[0];
        orbitBackup_[(size_t)i * 4 + 1] = omega;
        orbitBackup_[(size_t)i * 4 + 2] = rho;
        orbitBackup_[(size_t)i * 4 + 3] = hf;
        p[4] = baseA;
        p[5] = sizeCore;
        p[6] = (float)tier;
        p[7] = (float)colorIdx;
        p[8] = 5.0f + 7.0f * rand01();             // jF1
        p[9] = 11.0f + 11.0f * rand01();           // jF2
        p[10] = rand01() * TWO_PI;                 // jP1
        p[11] = rand01() * TWO_PI;                 // jP2
        p[12] = 0.5f + 2.0f * rand01();            // twF
        p[13] = rand01() * TWO_PI;                 // twP
        p[14] = BURST_MIN_PX + rand01() * (BURST_MAX_PX - BURST_MIN_PX); // burstD
        p[15] = rand01();                          // seed
    }

    // 文字层相位备份（CPU 侧持久，setTextPoints 重采样时保持相位防闪跳）
    for (int32_t i = 0; i < RING_MAX; i++) {
        phaseBackup_[i] = rand01();
    }
    // 文字 VBO 初值：目标=文字中心，phase 如上（textMix=0 时不可见）
    std::vector<float> textInit(RING_MAX * 4, 0.0f);
    for (int32_t i = 0; i < RING_MAX; i++) {
        textInit[(size_t)i * 4 + 2] = phaseBackup_[i];
    }

    // 尘埃：8 floats
    std::vector<float> dust(DUST_COUNT * 8);
    for (int32_t i = 0; i < DUST_COUNT; i++) {
        float* p = dust.data() + (size_t)i * 8;
        p[0] = rand01();
        p[1] = 1.0f - powf(rand01(), 1.4f);
        p[2] = 1.0f + rand01() * 2.0f;
        p[3] = 2.0f + rand01() * 4.0f;
        p[4] = 0.18f + 0.32f * rand01();
        p[5] = 0.3f + 0.9f * rand01();
        p[6] = rand01() * TWO_PI;
        p[7] = rand01();
    }

    // 上传
    glBindBuffer(GL_ARRAY_BUFFER, ringVbo_);
    glBufferData(GL_ARRAY_BUFFER, ring.size() * sizeof(float), ring.data(), GL_STATIC_DRAW);
    glBindVertexArray(ringVao_);
    glBindBuffer(GL_ARRAY_BUFFER, ringVbo_);
    GLsizei stride = 16 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, stride, (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, (void*)(4 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void*)(8 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (void*)(12 * sizeof(float)));
    glBindBuffer(GL_ARRAY_BUFFER, textVbo_);
    glBufferData(GL_ARRAY_BUFFER, textInit.size() * sizeof(float), textInit.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    glBindBuffer(GL_ARRAY_BUFFER, dustVbo_);
    glBufferData(GL_ARRAY_BUFFER, dust.size() * sizeof(float), dust.data(), GL_STATIC_DRAW);
    glBindVertexArray(dustVao_);
    glBindBuffer(GL_ARRAY_BUFFER, dustVbo_);
    GLsizei dstride = 8 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, dstride, (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, dstride, (void*)(4 * sizeof(float)));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}

bool StarRingRenderer::initGL() {
    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display_ == EGL_NO_DISPLAY) {
        OH_LOG_ERROR(LOG_APP, "StarRingGL eglGetDisplay fail");
        return false;
    }
    if (!eglInitialize(display_, nullptr, nullptr)) {
        OH_LOG_ERROR(LOG_APP, "StarRingGL eglInitialize fail: %{public}x", eglGetError());
        return false;
    }
    EGLint cfgAttribs[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_NONE
    };
    EGLConfig config = nullptr;
    EGLint numConfigs = 0;
    if (!eglChooseConfig(display_, cfgAttribs, &config, 1, &numConfigs) || numConfigs < 1) {
        OH_LOG_ERROR(LOG_APP, "StarRingGL eglChooseConfig fail: %{public}x", eglGetError());
        return false;
    }
    EGLint ctxAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, ctxAttribs);
    if (context_ == EGL_NO_CONTEXT) {
        OH_LOG_ERROR(LOG_APP, "StarRingGL eglCreateContext fail: %{public}x", eglGetError());
        return false;
    }
    surface_ = eglCreateWindowSurface(display_, config, (EGLNativeWindowType)nativeWindow_, nullptr);
    if (surface_ == EGL_NO_SURFACE) {
        OH_LOG_ERROR(LOG_APP, "StarRingGL eglCreateWindowSurface fail: %{public}x", eglGetError());
        return false;
    }
    if (!eglMakeCurrent(display_, surface_, surface_, context_)) {
        OH_LOG_ERROR(LOG_APP, "StarRingGL eglMakeCurrent fail: %{public}x", eglGetError());
        return false;
    }
    eglSwapInterval(display_, 1);

    GLfloat ptRange[2] = {1.0f, 256.0f};
    glGetFloatv(GL_ALIASED_POINT_SIZE_RANGE, ptRange);
    ptMax_ = ptRange[1];
    OH_LOG_INFO(LOG_APP, "StarRingGL point size range %{public}.1f-%{public}.1f", ptRange[0], ptRange[1]);

    ringProgram_ = linkProgram(RING_VS, POINT_FS);
    dustProgram_ = linkProgram(DUST_VS, POINT_FS);
    vigProgram_ = linkProgram(QUAD_VS, VIG_FS);
    if (ringProgram_ == 0 || dustProgram_ == 0 || vigProgram_ == 0) {
        return false;
    }
    ringUniforms_[0] = glGetUniformLocation(ringProgram_, "uP0");
    ringUniforms_[1] = glGetUniformLocation(ringProgram_, "uP1");
    ringUniforms_[2] = glGetUniformLocation(ringProgram_, "uP2");
    ringUniforms_[3] = glGetUniformLocation(ringProgram_, "uP3");
    ringUniforms_[4] = glGetUniformLocation(ringProgram_, "uP4");
    ringUniforms_[5] = glGetUniformLocation(ringProgram_, "uEjectA");
    ringUniforms_[6] = glGetUniformLocation(ringProgram_, "uEjectB");
    ringUniforms_[7] = glGetUniformLocation(ringProgram_, "uSprite");
    ringUniforms_[8] = glGetUniformLocation(ringProgram_, "uColCore");
    ringUniforms_[9] = glGetUniformLocation(ringProgram_, "uTLive");
    ringUniforms_[10] = glGetUniformLocation(ringProgram_, "uText");
    qrUniform_ = glGetUniformLocation(ringProgram_, "uQR");
    GLint locInner = glGetUniformLocation(ringProgram_, "uColInner");
    GLint locMid = glGetUniformLocation(ringProgram_, "uColMid");
    GLint locEdge = glGetUniformLocation(ringProgram_, "uColEdge");
    dustUniforms_[0] = glGetUniformLocation(dustProgram_, "uP0");
    dustUniforms_[1] = glGetUniformLocation(dustProgram_, "uP1");
    dustUniforms_[2] = glGetUniformLocation(dustProgram_, "uP4");
    dustUniforms_[3] = glGetUniformLocation(dustProgram_, "uColC0");
    dustUniforms_[4] = glGetUniformLocation(dustProgram_, "uColC1");
    GLint locD2 = glGetUniformLocation(dustProgram_, "uColC2");
    GLint locD3 = glGetUniformLocation(dustProgram_, "uColC3");
    dustUniforms_[5] = glGetUniformLocation(dustProgram_, "uTLive");
    vigUniforms_[0] = glGetUniformLocation(vigProgram_, "uVig");

    glGenBuffers(1, &ringVbo_);
    glGenVertexArrays(1, &ringVao_);
    glGenBuffers(1, &textVbo_);
    glGenBuffers(1, &dustVbo_);
    glGenVertexArrays(1, &dustVao_);
    glGenBuffers(1, &quadVbo_);
    glGenVertexArrays(1, &quadVao_);

    buildParticles();

    float sprites[TIER_COUNT][3];
    for (int t = 0; t < TIER_COUNT; t++) {
        sprites[t][0] = SPRITE_STOPS[t][0];
        sprites[t][1] = SPRITE_STOPS[t][1];
        sprites[t][2] = SPRITE_STOPS[t][2];
    }
    float colCore[COLOR_COUNT][3];
    float colInner[COLOR_COUNT][3];
    float colMid[COLOR_COUNT][3];
    float colEdge[COLOR_COUNT][3];
    for (int ci = 0; ci < COLOR_COUNT; ci++) {
        hexToRgb(colCore[ci], COLOR_HEX[ci][0]);
        hexToRgb(colInner[ci], COLOR_HEX[ci][1]);
        hexToRgb(colMid[ci], COLOR_HEX[ci][2]);
        hexToRgb(colEdge[ci], COLOR_HEX[ci][3]);
    }
    glUseProgram(ringProgram_);
    glUniform3fv(ringUniforms_[7], TIER_COUNT, &sprites[0][0]);
    glUniform3fv(ringUniforms_[8], COLOR_COUNT, &colCore[0][0]);
    glUniform3fv(locInner, COLOR_COUNT, &colInner[0][0]);
    glUniform3fv(locMid, COLOR_COUNT, &colMid[0][0]);
    glUniform3fv(locEdge, COLOR_COUNT, &colEdge[0][0]);

    glUseProgram(dustProgram_);
    float d0[3], d1[3], d2[3], d3[3];
    hexToRgb(d0, COLOR_HEX[1][0]);
    hexToRgb(d1, COLOR_HEX[1][1]);
    hexToRgb(d2, COLOR_HEX[1][2]);
    hexToRgb(d3, COLOR_HEX[1][3]);
    glUniform3fv(dustUniforms_[3], 1, d0);
    glUniform3fv(dustUniforms_[4], 1, d1);
    glUniform3fv(locD2, 1, d2);
    glUniform3fv(locD3, 1, d3);

    float quad[] = {-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f};
    glBindVertexArray(quadVao_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    glDisable(GL_DEPTH_TEST);
    glClearColor(BG_R, BG_G, BG_B, 1.0f);
    return true;
}

void StarRingRenderer::destroyGL() {
    if (display_ == EGL_NO_DISPLAY) {
        return;
    }
    eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (ringVao_) { glDeleteVertexArrays(1, &ringVao_); ringVao_ = 0; }
    if (ringVbo_) { glDeleteBuffers(1, &ringVbo_); ringVbo_ = 0; }
    if (textVbo_) { glDeleteBuffers(1, &textVbo_); textVbo_ = 0; }
    if (dustVao_) { glDeleteVertexArrays(1, &dustVao_); dustVao_ = 0; }
    if (dustVbo_) { glDeleteBuffers(1, &dustVbo_); dustVbo_ = 0; }
    if (quadVao_) { glDeleteVertexArrays(1, &quadVao_); quadVao_ = 0; }
    if (quadVbo_) { glDeleteBuffers(1, &quadVbo_); quadVbo_ = 0; }
    if (ringProgram_) { glDeleteProgram(ringProgram_); ringProgram_ = 0; }
    if (dustProgram_) { glDeleteProgram(dustProgram_); dustProgram_ = 0; }
    if (vigProgram_) { glDeleteProgram(vigProgram_); vigProgram_ = 0; }
    if (surface_ != EGL_NO_SURFACE) { eglDestroySurface(display_, surface_); surface_ = EGL_NO_SURFACE; }
    if (context_ != EGL_NO_CONTEXT) { eglDestroyContext(display_, context_); context_ = EGL_NO_CONTEXT; }
    display_ = EGL_NO_DISPLAY;
}

bool StarRingRenderer::particleBusy(int32_t idx) const {
    for (int s = 0; s < MAX_EJECT_SLOTS; s++) {
        if (slots_[s].idx == idx) {
            return true;
        }
    }
    return false;
}

void StarRingRenderer::spawnEjects(double t, int32_t drawN) {
    if (drawN < 1) {
        return;
    }
    int32_t n = EJECT_COUNT_MIN + (int32_t)(rand01() * (float)(EJECT_COUNT_MAX - EJECT_COUNT_MIN + 1));
    int32_t tries = 0;
    int32_t spawned = 0;
    const int32_t maxTries = n * 8;
    while (spawned < n && tries < maxTries) {
        tries++;
        int32_t i = (int32_t)(rand01() * (float)drawN);
        if (i >= drawN || particleBusy(i)) {
            continue;
        }
        int slot = -1;
        for (int s = 0; s < MAX_EJECT_SLOTS; s++) {
            if (slots_[s].idx < 0) {
                slot = s;
                break;
            }
        }
        if (slot < 0) {
            break;
        }
        float theta0 = orbitBackup_[(size_t)i * 4 + 0];
        float omega = orbitBackup_[(size_t)i * 4 + 1];
        float rho = orbitBackup_[(size_t)i * 4 + 2];
        float hv = orbitBackup_[(size_t)i * 4 + 3];
        float th = theta0 + omega * (float)t;
        float rx = rho * wd_;
        float hvv = hv * wd_;
        float dx = rx * cosf(th);
        float dy = (rx * sinf(th) * cT_ + hvv * sT_) * sq_;
        float len = sqrtf(dx * dx + dy * dy);
        if (len < 1e-6f) {
            dx = 0.0f;
            dy = -1.0f;
        } else {
            dx /= len;
            dy /= len;
        }
        slots_[slot].idx = i;
        slots_[slot].t0 = (float)t;
        slots_[slot].dur = EJECT_DUR_MIN_S + rand01() * (EJECT_DUR_MAX_S - EJECT_DUR_MIN_S);
        slots_[slot].dist = EJECT_DIST_PX * scale1080_ * (0.7f + 0.6f * rand01());
        slots_[slot].dirX = dx;
        slots_[slot].dirY = dy;
        spawned++;
    }
}

void StarRingRenderer::renderLoop() {
    bool glOk = false;
    for (int attempt = 0; attempt < 3 && !glOk && threadRunning_.load(); attempt++) {
        if (attempt > 0) {
            OH_LOG_WARN(LOG_APP, "StarRingGL initGL retry attempt %{public}d", attempt);
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        glOk = initGL();
        if (!glOk) {
            destroyGL();
        }
    }
    if (!glOk) {
        OH_LOG_ERROR(LOG_APP, "StarRingGL initGL fail after retries, thread exit");
        glReady_.store(false);
        threadRunning_.store(false);
        return;
    }
    glReady_.store(true);
    OH_LOG_WARN(LOG_APP, "StarRingGL render thread started");

    double t = 0.0;
    double tLive = 0.0;
    float breathSmooth = 1.0f;
    float textMix = 0.0f;
    float drawNf = (float)RING_BASE; // 绘制粒子数平滑值，起始=基准密度
    auto lastTime = std::chrono::steady_clock::now();
    int32_t lastW = 0;
    int32_t lastH = 0;

    while (threadRunning_.load()) {
        auto frameStart = std::chrono::steady_clock::now();

        if (!surfaceValid_.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            lastTime = frameStart;
            continue;
        }

        int32_t wPx = surfW_.load();
        int32_t hPx = surfH_.load();
        if (wPx <= 0 || hPx <= 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            lastTime = frameStart;
            continue;
        }

        auto now = std::chrono::steady_clock::now();
        double dtMs = std::chrono::duration<double, std::milli>(now - lastTime).count();
        lastTime = now;
        if (dtMs < 0.0) {
            dtMs = 0.0;
        }
        if (dtMs > 50.0) {
            dtMs = 50.0;
        }
        tLive += dtMs / 1000.0;
        if (!paused_.load()) {
            // 转速滑杆：CPU 侧积分缩放，改速率时刻相位连续不跳变
            t += dtMs / 1000.0 * (double)speedMul_.load();
        }

        float density = density_.load();
        wVp_ = (float)wPx / density;
        hVp_ = (float)hPx / density;
        // 应用内嵌模式：环基准宽由 ArkTS 指定；否则全屏面积律（比例锚定环宽
        // 基准而非窗口宽：横屏 wVp 大会把点径/抖动/喷射整体放大，而环宽反而
        // 以高为限变小，加性混合下面亮度暴涨数倍呈光线发散；竖屏手机
        // wd_=wVp_ 与原公式 wVp/1080 完全等价）
        const float baseW = baseWVp_.load();
        if (baseW > 0.0f) {
            scale1080_ = baseW / 1080.0f;
            wd_ = baseW;
        } else {
            wd_ = fminf(wVp_, hVp_ * 1080.0f / 1920.0f);
            scale1080_ = wd_ / 1080.0f;
        }
        cxVp_ = wVp_ * cxRatio_.load();
        cyVp_ = hVp_ * cyRatio_.load();
        jitAmpVp_ = JITTER_AMP_PX * scale1080_;
        depthNorm_ = RHO_MAX * wd_;

        // 动态粒子数：面积律自适应窗口 × 密集度滑杆，平滑趋近防跳变
        const int32_t drawTargetN = calcDrawCount(wd_);
        drawNf += (float)(drawTargetN - drawNf) * fminf(1.0f, (float)(dtMs / 1000.0) * 6.0f);
        const int32_t drawN = (int32_t)(drawNf + 0.5f);
        bool textAllocChanged = false;
        {
            std::lock_guard<std::mutex> lk(textMtx_);
            textAllocChanged = textAllocN_ > 0 && textAllocN_ != drawN;
        }

        if (wPx != lastW || hPx != lastH) {
            glViewport(0, 0, wPx, hPx);
            lastW = wPx;
            lastH = hPx;
        }

        // 文字目标上传（渲染线程 GL 独占）
        bool uploadText = false;
        {
            std::lock_guard<std::mutex> lk(textMtx_);
            if (textPending_) {
                textUploadBuf_ = textTargets_;
                textPending_ = false;
                uploadText = true;
            }
        }
        if (uploadText) {
            glBindBuffer(GL_ARRAY_BUFFER, textVbo_);
            glBufferSubData(GL_ARRAY_BUFFER, 0, textUploadBuf_.size() * sizeof(float), textUploadBuf_.data());
            glBindBuffer(GL_ARRAY_BUFFER, 0);
        }
        // 文字态粒子数变化（滑杆/窗口缩放）：按新 drawN 从缓存点集重抽样，
        // 本次传完再重建，下帧生效（buildTextTargets 置 textPending_ 走上传路径）
        if (textActive_ && textAllocChanged) {
            textAllocChanged = false;
            buildTextTargets();
        }
        // textMix 平滑趋近目标（聚/散过渡）
        const float tmTarget = textMixTarget_.load();
        textMix += (tmTarget - textMix) * fminf(1.0f, (float)(dtMs / 1000.0) * TEXT_MIX_RATE);
        if (fabsf(tmTarget - textMix) < 0.0005f) {
            textMix = tmTarget;
        }

        // 入场/呼吸
        float pd = (float)(t / (double)ENTRANCE_DUR_S);
        if (pd > 1.0f) {
            pd = 1.0f;
        }
        float pe = 1.0f - (1.0f - pd) * (1.0f - pd) * (1.0f - pd);
        float gAlpha = pe;
        float breathTarget = 1.0f;
        if (!paused_.load()) {
            breathTarget = 1.0f + BREATH_AMP * sinf((float)tLive * TWO_PI / BREATH_PERIOD_S + breathPhase_);
        }
        breathSmooth += (breathTarget - breathSmooth) * fminf(1.0f, (float)(dtMs / 1000.0) * 4.0f);
        float gs = (0.6f + 0.4f * pe) * breathSmooth;

        // 喷射调度（星环态才调度；文字态停）
        bool ejectOn = false;
        int activeSlots = 0;
        if (pd >= 1.0f && tmTarget < 0.5f) {
            if (t >= nextEjectAt_) {
                spawnEjects(t, drawN);
                nextEjectAt_ = t + (double)(EJECT_INTERVAL_S * (0.75 + 0.5 * (double)rand01()));
            }
            for (int s = 0; s < MAX_EJECT_SLOTS; s++) {
                EjectSlot& sl = slots_[s];
                if (sl.idx < 0) {
                    continue;
                }
                if ((float)t - sl.t0 > sl.dur + REFILL_FADE_S) {
                    sl.idx = -1;
                    continue;
                }
                activeSlots++;
            }
            ejectOn = activeSlots > 0;
            if (ejectOn) {
                for (int s = 0; s < MAX_EJECT_SLOTS; s++) {
                    const EjectSlot& sl = slots_[s];
                    ejectUploadA_[s][0] = (float)sl.idx;
                    ejectUploadA_[s][1] = sl.t0;
                    ejectUploadA_[s][2] = sl.dur;
                    ejectUploadA_[s][3] = sl.dist;
                    ejectUploadB_[s][0] = sl.dirX;
                    ejectUploadB_[s][1] = sl.dirY;
                    ejectUploadB_[s][2] = 0.0f;
                    ejectUploadB_[s][3] = 0.0f;
                }
            }
        }

        // 亮度滑杆：乘进全局 alpha（入场/呼吸之上），星环/尘埃统一生效
        const float gAlphaB = gAlpha * brightness_.load();
        const float twinkleAmp = TWINKLE_AMP * twinkleAmp_.load();

        // ===== 绘制 =====
        glClear(GL_COLOR_BUFFER_BIT);
        const bool qr = qrMode_.load();

        // 尘埃（加性；二维码态停绘——防光点落入黑模块破坏码形）
        if (!qr) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE);
            glUseProgram(dustProgram_);
            glUniform4f(dustUniforms_[0], (float)t, pe, gs, gAlphaB);
            glUniform1f(dustUniforms_[5], (float)tLive);
            glUniform4f(dustUniforms_[1], wVp_, hVp_, density, scale1080_);
            glUniform4f(dustUniforms_[2], REFILL_FADE_S, ptMax_, twinkleAmp, 0.0f);
            glBindVertexArray(dustVao_);
            glDrawArrays(GL_POINTS, 0, DUST_COUNT);
        }

        // 环粒子（加性）
        glUseProgram(ringProgram_);
        glUniform4f(ringUniforms_[0], (float)t, pe, gs, gAlphaB);
        glUniform1f(ringUniforms_[9], (float)tLive);
        glUniform4f(ringUniforms_[1], wVp_, hVp_, density, scale1080_);
        glUniform4f(ringUniforms_[2], wd_, cxVp_, cyVp_, jitAmpVp_);
        glUniform4f(ringUniforms_[3], cT_, sT_, sq_, depthNorm_);
        glUniform4f(ringUniforms_[4], REFILL_FADE_S, ptMax_, twinkleAmp, ejectOn ? 1.0f : 0.0f);
        glUniform1f(qrUniform_, qr ? 1.0f : 0.0f);
        glUniform4f(ringUniforms_[10], wVp_ * TEXT_CX_RATIO, hVp_ * TEXT_CY_RATIO, textMix,
                    TEXT_FLOAT_AMP_VP * scale1080_);
        if (ejectOn) {
            glUniform4fv(ringUniforms_[5], MAX_EJECT_SLOTS, &ejectUploadA_[0][0]);
            glUniform4fv(ringUniforms_[6], MAX_EJECT_SLOTS, &ejectUploadB_[0][0]);
        } else {
            glUniform4f(ringUniforms_[5], -1.0f, 0.0f, 0.0f, 0.0f);
        }
        glBindVertexArray(ringVao_);
        glDrawArrays(GL_POINTS, 0, drawN);

        // vignette（普通 alpha 混合）：仅独立全屏模式绘制（内嵌方盒四角会露边）
        if (baseW <= 0.0f) {
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glUseProgram(vigProgram_);
            glUniform2f(vigUniforms_[0], VIGNETTE_STRENGTH, gAlpha);
            glBindVertexArray(quadVao_);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        glBindVertexArray(0);

        eglSwapBuffers(display_, surface_);
        firstFrameReady_.store(true);
        if (!firstFrameLogged_) {
            firstFrameLogged_ = true;
            OH_LOG_WARN(LOG_APP, "StarRingGL first frame drawn %{public}dx%{public}d tm=%{public}.2f",
                        wPx, hPx, textMix);
        }

        // 60fps 节流
        double frameCostMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - frameStart).count();
        double sleepMs = FRAME_INTERVAL_MS - frameCostMs;
        if (sleepMs > 1.0) {
            std::this_thread::sleep_for(std::chrono::microseconds((int64_t)(sleepMs * 1000.0)));
        }
    }

    destroyGL();
    glReady_.store(false);
    OH_LOG_INFO(LOG_APP, "StarRingGL render thread exit");
}
