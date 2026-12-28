#ifndef STAR_RING_RENDERER_H
#define STAR_RING_RENDERER_H

#include <cstdint>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <random>
#include <thread>
#include <vector>
#include <EGL/egl.h>
#include <GLES3/gl3.h>

// StarringFX 渲染器：星环 GPU 粒子系统 + 粒子文字/二维码层（内嵌模式支持）。
// 星环态：轨道/抖动/闪烁/呼吸/入场/喷射全部顶点着色器解析计算。
// 文字态：ArkTS 离屏 Canvas 栅格化文字 → RGBA 位图 → CPU 采样目标点 →
// 独立 textVbo（渲染线程上传），VS 内 mix(轨道位置, 文字位置, 每粒子错相
// textMix) 聚散；保留闪烁/微浮动，粒子缩幅防过曝。

class StarRingRenderer {
public:
    static StarRingRenderer& instance();

    // XComponent surface 生命周期（native 回调线程调用）
    void onSurfaceCreated(void* nativeWindow);
    void onSurfaceCreatedWithSize(void* nativeWindow, int32_t wPx, int32_t hPx);
    void onSurfaceChanged(int32_t wPx, int32_t hPx);
    void onSurfaceDestroyed();

    // ArkTS 调用（NAPI）
    void pause();
    void resume();
    void setDensity(float vpToPx);
    // 应用内嵌模式：cxRatio/cyRatio=环心在 surface 内的宽高比例；
    // baseWidthVp>0 时以该宽度为环基准宽（wd_）并跳过 vignette（方盒四角会露边），
    // baseWidthVp=0 恢复独立全屏模式（CENTER_X/Y_RATIO + 自动 wd_ + vignette）
    void setCenter(float cxRatio, float cyRatio, float baseWidthVp);
    // 运行时观感调节（滑杆直连，原子存取渲染线程读取）
    void setSpeedMul(float v);        // 转速系数（0=停转，1=基准）
    void setParticleMul(float v);     // 粒子密集度系数（叠加窗口面积自适应）
    void setBrightness(float v);      // 粒子亮度系数（星环+文字+尘埃全局）
    void setTwinkleAmp(float v);      // 闪烁幅度（0=不闪，基准 0.80）
    // 文字目标点集（ArkTS 侧已栅格化采样并中心归一化）：任意线程调用，
    // points 每点 2 float（px,py ∈ [-0.5,0.5] 相对文字包围盒），count 点数，
    // boxAspect 包围盒宽高比；渲染线程分配粒子目标并聚拢
    // qrMode=true：二维码态——粒子聚成亮背板（黑模块负空间），shader 冻结
    // 抖动/漂浮/闪烁、alpha 恒满、尘埃停绘，保证码区稳定可扫
    void setTextPoints(const float* points, int32_t count, float boxAspect, bool qrMode);
    // 立即散开回星环
    void clearText();

    bool isFirstFrameReady() const { return firstFrameReady_.load(); }

private:
    StarRingRenderer();
    ~StarRingRenderer();
    StarRingRenderer(const StarRingRenderer&) = delete;
    StarRingRenderer& operator=(const StarRingRenderer&) = delete;

    void startThread();
    void renderLoop();
    bool initGL();
    void destroyGL();
    void buildParticles();
    void spawnEjects(double t, int32_t drawN);
    bool particleBusy(int32_t idx) const;
    float rand01();
    int pickIndex(const float* weights, int n, float r);
    float smoothstep(float k) const;
    float radialBright(float rho) const;
    const float* zoneWeightsOf(float rho) const;
    void hexToRgb(float* out, uint32_t hex) const;
    // 按窗口环宽算当前绘制粒子数（面积律自适应 × 密集度滑杆，clamp 池上限）
    int32_t calcDrawCount(float wd) const;
    // 从缓存点集重建前 n 个粒子文字目标（setTextPoints/数量变化共用；textMtx_ 内）
    void buildTextTargets();

    // ---- 配置（与星环观感参数一致）----
    // 粒子池：小窗/手机按面积律取子集绘制，大窗最多满池
    static constexpr int32_t RING_MAX = 12288;
    static constexpr int32_t RING_BASE = 3840;
    static constexpr float DENSITY_BASE_WD = 392.0f; // 密度基准环宽（vp，认可态实测）
    static constexpr int32_t DUST_COUNT = 192;
    static constexpr int32_t MAX_EJECT_SLOTS = 32;
    static constexpr int32_t COLOR_COUNT = 7;
    static constexpr int32_t TIER_COUNT = 6;
    static constexpr float CENTER_X_RATIO = 0.52f;
    static constexpr float CENTER_Y_RATIO = 0.44f;
    static constexpr float HOLE_RATIO = 0.17f;
    static constexpr float PEAK_RATIO = 0.33f;
    static constexpr float RHO_MIN = 0.20f;
    static constexpr float RHO_MAX = 0.47f;
    static constexpr float TILT_DEG = 6.0f;
    static constexpr float SQUASH_Y = 0.96f;
    static constexpr float ROTATION_PERIOD_S = 20.0f;
    static constexpr float DIFF_MAX = 2.2f;
    static constexpr float JITTER_AMP_PX = 5.0f;
    static constexpr float BREATH_AMP = 0.02f;
    static constexpr float BREATH_PERIOD_S = 5.0f;
    static constexpr float ENTRANCE_DUR_S = 0.6f;
    static constexpr float BURST_MIN_PX = 10.0f;
    static constexpr float BURST_MAX_PX = 30.0f;
    static constexpr float EJECT_INTERVAL_S = 2.5f;
    static constexpr int32_t EJECT_COUNT_MIN = 3;
    static constexpr int32_t EJECT_COUNT_MAX = 8;
    static constexpr float EJECT_DIST_PX = 110.0f;
    static constexpr float EJECT_DUR_MIN_S = 0.8f;
    static constexpr float EJECT_DUR_MAX_S = 1.5f;
    static constexpr float REFILL_FADE_S = 0.35f;
    static constexpr float TWINKLE_AMP = 0.80f;
    static constexpr float ACCENT_FRAC = 0.015f;
    static constexpr float VIGNETTE_STRENGTH = 0.55f;
    static constexpr float BG_R = 5.0f / 255.0f;
    static constexpr float BG_G = 5.0f / 255.0f;
    static constexpr float BG_B = 7.0f / 255.0f;

    // ---- 文字层参数 ----
    static constexpr float TEXT_H_RATIO = 0.26f;      // 文字目标高 = surface 高比例
    static constexpr float TEXT_MAX_W_RATIO = 0.84f;  // 文字最大宽 = surface 宽比例
    static constexpr float TEXT_CX_RATIO = 0.5f;      // 文字中心（surface 比例）
    static constexpr float TEXT_CY_RATIO = 0.44f;
    static constexpr float TEXT_PHASE_SPREAD = 0.45f; // 每粒子聚散相位差（0=同步，1=最大错落）
    static constexpr float TEXT_MIX_RATE = 2.4f;      // textMix 趋近速率（1/s）
    static constexpr float TEXT_ALPHA_MUL = 1.0f;     // 文字态亮度系数（用户实测偏暗，全亮）
    static constexpr float TEXT_SIZE_MUL = 0.82f;     // 文字态粒子尺寸系数（微降防笔画糊连）
    static constexpr float TEXT_FLOAT_AMP_VP = 1.3f;  // 文字态微浮动幅度（vp）

    static constexpr float SPRITE_STOPS[TIER_COUNT][3] = {
        {0.20f, 0.42f, 3.4f},
        {0.20f, 0.42f, 3.2f},
        {0.22f, 0.44f, 3.0f},
        {0.18f, 0.40f, 2.8f},
        {0.15f, 0.38f, 2.6f},
        {0.10f, 0.34f, 2.4f},
    };
    static constexpr float SPRITE_CORE_PX[TIER_COUNT] = {3.0f, 4.5f, 6.0f, 8.0f, 11.0f, 16.0f};
    static constexpr float SPRITE_WEIGHT[TIER_COUNT] = {0.30f, 0.28f, 0.22f, 0.10f, 0.05f, 0.05f};
    static constexpr uint32_t COLOR_HEX[COLOR_COUNT][4] = {
        {0xFFFFFF, 0xEDEDF4, 0xC4C4E2, 0x9C9CC8},
        {0xFFFFFF, 0xE6E6F0, 0xB4B4DC, 0x8C8CC0},
        {0xFFFFFF, 0xE0E0EE, 0xA4A4D6, 0x7C7CB4},
        {0xEDEDF4, 0xD6D6E8, 0x9494CC, 0x6C6CA8},
        {0x9D9DFF, 0x4D4DFF, 0x4D4DFF, 0x4D4DFF},
        {0xABEEEE, 0x66E0E0, 0x66E0E0, 0x66E0E0},
        {0xEAF2A8, 0xD9E860, 0xD9E860, 0xD9E860},
    };
    static constexpr float ZONE_W_INNER[4] = {0.45f, 0.35f, 0.15f, 0.05f};
    static constexpr float ZONE_W_MID[4] = {0.30f, 0.40f, 0.22f, 0.08f};
    static constexpr float ZONE_W_OUTER[4] = {0.15f, 0.35f, 0.32f, 0.18f};
    static constexpr float ZONE_W_FAR[4] = {0.05f, 0.20f, 0.40f, 0.35f};
    static constexpr float ACCENT_W[3] = {0.60f, 0.27f, 0.13f};

    // ---- 运行时状态 ----
    std::thread thread_;
    std::atomic<bool> threadRunning_{false};
    std::atomic<bool> paused_{false};
    std::atomic<bool> surfaceValid_{false};
    std::atomic<bool> glReady_{false};
    std::atomic<bool> firstFrameReady_{false};
    std::mutex mtx_;                 // 保护 slots_/喷射调度参数
    std::condition_variable pauseCv_;
    std::mutex textMtx_;             // 保护文字目标缓冲与待上传标志

    void* nativeWindow_ = nullptr;
    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLContext context_ = EGL_NO_CONTEXT;
    EGLSurface surface_ = EGL_NO_SURFACE;

    std::atomic<int32_t> surfW_{0};
    std::atomic<int32_t> surfH_{0};
    std::atomic<float> density_{1.0f};
    // 应用内嵌模式参数（ArkTS 线程 setCenter 写入，渲染线程每帧读取）
    std::atomic<float> cxRatio_{CENTER_X_RATIO};
    std::atomic<float> cyRatio_{CENTER_Y_RATIO};
    std::atomic<float> baseWVp_{0.0f};

    // GL 资源（渲染线程独占）
    GLuint ringProgram_ = 0;
    GLuint dustProgram_ = 0;
    GLuint vigProgram_ = 0;
    GLuint ringVao_ = 0;
    GLuint ringVbo_ = 0;
    GLuint textVbo_ = 0;             // 粒子文字目标（4 floats：nx, ny, phase, 0）
    GLuint dustVao_ = 0;
    GLuint dustVbo_ = 0;
    GLuint quadVao_ = 0;
    GLuint quadVbo_ = 0;
    GLint ringUniforms_[11] = {0};
    GLint dustUniforms_[6] = {0};
    GLint vigUniforms_[2] = {0};
    float ptMax_ = 256.0f;

    // 文字层（textMtx_ 保护 pending/缓存部分）
    std::vector<float> textTargets_;          // 归一化目标（相对 surface 尺寸，中心 0）
    std::vector<float> textUploadBuf_;        // 渲染线程上传缓冲
    bool textPending_ = false;                // 有新目标待上传
    std::atomic<float> textMixTarget_{0.0f};  // 0=星环 1=文字
    std::atomic<bool> textActive_{false};     // 当前是否有有效文字目标
    float phaseBackup_[RING_MAX] = {};        // 粒子聚散相位（CPU 侧持久，重采样保持防闪跳）
    // 文字点集缓存（setTextPoints 存入；窗口/数量变化时渲染线程重分配用）
    std::vector<float> textPtsCache_;
    int32_t textCountCache_ = 0;
    float textAspectCache_ = 1.0f;
    int32_t textAllocN_ = 0;                  // 当前已分配目标的粒子数（textMtx_ 内）
    std::atomic<bool> qrMode_{false};         // 二维码态：稳定渲染（不闪不抖、满亮、无尘埃）
    GLint qrUniform_ = -1;                    // ring program uQR

    // 运行时观感调节（NAPI 写，渲染线程读）
    std::atomic<float> speedMul_{1.0f};
    std::atomic<float> particleMul_{1.0f};
    std::atomic<float> brightness_{1.0f};
    std::atomic<float> twinkleAmp_{TWINKLE_AMP};

    // 派生几何（vp 基准，渲染线程内计算）
    float wVp_ = 0.0f;
    float hVp_ = 0.0f;
    float scale1080_ = 0.0f;
    float wd_ = 0.0f;
    float cxVp_ = 0.0f;
    float cyVp_ = 0.0f;
    float jitAmpVp_ = 0.0f;
    float cT_ = 1.0f;
    float sT_ = 0.0f;
    float sq_ = 1.0f;
    float depthNorm_ = 1.0f;
    float breathPhase_ = 0.0f;

    // 喷射槽（渲染线程独占）
    struct EjectSlot {
        int32_t idx;
        float t0;
        float dur;
        float dist;
        float dirX;
        float dirY;
    };
    EjectSlot slots_[MAX_EJECT_SLOTS] = {};
    float ejectUploadA_[MAX_EJECT_SLOTS][4] = {};
    float ejectUploadB_[MAX_EJECT_SLOTS][4] = {};
    double nextEjectAt_ = 0.0;
    float orbitBackup_[RING_MAX * 4] = {};

    float ringR_ = 0.0f;
    float tubeR_ = 0.0f;
    float baseOmega_ = 0.0f;

    std::mt19937 rng_{12345};
    bool firstFrameLogged_ = false;
};

#endif
