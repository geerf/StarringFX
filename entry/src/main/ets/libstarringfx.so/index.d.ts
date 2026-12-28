/**
 * StarringFX — GPU 星环粒子渲染器 NAPI 接口
 * 库文件：libstarringfx.so（XComponent libraryname: 'starringfx'）
 */

/**
 * 注册 XComponent surface 生命周期回调。
 * 在 XComponent.onLoad(ctx) 中调用：registerStarRingContext(ctx)。
 * 注册后 surface 创建/尺寸变化/销毁会自动驱动渲染器（无需手动调用 surface 相关接口）。
 */
export const registerStarRingContext: (ctx: object) => boolean;
/**
 * 设置屏幕密度（vp → px），影响粒子尺寸/抖动幅度等观感。
 * 传 display.getDefaultDisplaySync().densityPixels。
 */
export const setStarRingDensity: (densityPixels: number) => void;
/**
 * 应用内嵌模式：设置环心在 surface 内的宽/高比例 + 环基准宽（vp）。
 * 环半径 = boxSide / 2 - 90（vp，尘埃边距）。
 * baseWidthVp > 0：内嵌模式（推荐 baseWidthVp = min(winW, winH * 1080 / 1920)，
 *   对应 XComponent 盒宽 = min(2 * (0.47 * baseWidthVp + 90), max(winW, winH))）；
 * baseWidthVp = 0：恢复独立全屏模式（默认环心比例 0.52 / 0.44，含 vignette）。
 */
export const setStarRingCenter: (cxRatio: number, cyRatio: number, baseWidthVp: number) => void;
/**
 * 主动推送 surface 视口尺寸（px）。部分 PC 端 OnSurfaceChanged 不回调，
 * 窗口拉伸后由 ArkTS 侧计算组件尺寸（vp × densityPixels）推送；手机端可不调（回调自动同步，调了也幂等）。
 */
export const notifyStarRingSurfaceSize: (wPx: number, hPx: number) => void;
/** 暂停渲染（渲染线程休眠，surface 保留） */
export const starRingPause: () => void;
/** 恢复渲染 */
export const starRingResume: () => void;
/**
 * 发送聚形目标点集让星环粒子聚拢成文字/二维码。
 * points：每点 2 float（px, py，相对包围盒中心归一化 ∈ [-0.5, 0.5]）；
 * count：点数；boxAspect：包围盒宽高比。
 * qrMode：可选，true=二维码态——粒子聚成亮背板（黑模块负空间），shader 冻结
 * 抖动/漂浮/闪烁、alpha 恒满、停绘尘埃，保证码区稳定可扫。
 * 传空点集或调 clearStarRingPoints 自动散开回星环。
 */
export const sendStarRingPoints: (points: Float32Array, count: number, boxAspect: number,
  qrMode?: boolean) => void;
/** 散开聚形（文字/二维码）回星环。 */
export const clearStarRingPoints: () => void;
/** 转速倍率（0~3，1=默认）。轨道时间 CPU 侧积分缩放，调整时相位连续。 */
export const setStarRingSpeed: (speedMul: number) => void;
/** 粒子密集度倍率（0.25~3，1=默认）。面积律基准密度 × 倍率，平滑过渡防跳变。 */
export const setStarRingParticleDensity: (densityMul: number) => void;
/** 亮度倍率（0.2~2.5，1=默认）。乘进全局 alpha，星环/文字/尘埃统一生效。 */
export const setStarRingBrightness: (brightness: number) => void;
/** 闪烁幅度倍率（0~2，1=默认）。0=关闭闪烁。 */
export const setStarRingTwinkle: (twinkleMul: number) => void;
