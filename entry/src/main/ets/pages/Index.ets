import nativeCap from 'libstarringfx.so';
import display from '@ohos.display';
import image from '@ohos.multimedia.image';
import { generateBarcode, scanCore } from '@kit.ScanKit';

// StarringFX 演示页：全屏 GPU 星环 + 粒子文字/二维码（输入文字聚字、输入网址聚二维码、观感滑杆实时调节）
// 滑杆行内联展开（不走 @Builder：字面量复杂表达式不建状态依赖会冻结读数）
@Entry
@Component
struct Index {
  @State inputText: string = 'StarringFX';
  @State qrText: string = 'https://developer.huawei.com';
  @State inTextMode: boolean = false;
  @State speedMul: number = 1.0;
  @State densityMul: number = 1.0;
  @State brightnessMul: number = 1.0;
  @State twinkle: number = 1.0;
  @State panelExpanded: boolean = true;
  private densityPx: number = 1;
  private windowWidthVp: number = 0;
  private windowHeightVp: number = 0;
  private demoTimerId: number = -1;

  // 离屏 Canvas 栅格化文字 → 像素采样 → 目标点集传 native 聚字
  // 官方链路（FAQ faqs-arkgraphics-2d-32）：OffscreenCanvas + getPixelMap + readPixelsToBuffer
  // （getImageData 在 OffscreenCanvas 上返回全零数据，不可用；
  //   ArrayBuffer 整包跨 napi 实测到 native 全零，故在 ArkTS 侧采样成
  //   Float32Array 点集走 typedarray 路径传输）
  private async formText(text: string): Promise<void> {
    const trimmed: string = text.trim();
    if (trimmed.length === 0) {
      this.scatter();
      return;
    }
    try {
      const probe: OffscreenCanvas = new OffscreenCanvas(8, 8);
      const pctx: OffscreenCanvasRenderingContext2D = probe.getContext('2d');
      // 长文本自适应字号：初量宽度，超 2016px 按比例缩字号（下限 24）
      let fontSize: number = 128;
      pctx.font = `bold ${fontSize}px sans-serif`;
      let tw: number = Math.ceil(pctx.measureText(trimmed).width);
      if (tw + 32 > 2016) {
        fontSize = Math.max(24, Math.floor(fontSize * 2016 / (tw + 32)));
        pctx.font = `bold ${fontSize}px sans-serif`;
        tw = Math.ceil(pctx.measureText(trimmed).width);
      }
      const w: number = Math.min(2048, Math.max(64, tw + 32));
      const h: number = Math.ceil(fontSize * 1.4);
      const oc: OffscreenCanvas = new OffscreenCanvas(w, h);
      const ctx: OffscreenCanvasRenderingContext2D = oc.getContext('2d');
      ctx.clearRect(0, 0, w, h);
      ctx.font = `bold ${fontSize}px sans-serif`;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillStyle = '#FFFFFFFF';
      ctx.fillText(trimmed, w / 2, h / 2);
      const pm: image.PixelMap = await ctx.getPixelMap(0, 0, w, h);
      const buffer: ArrayBuffer = new ArrayBuffer(pm.getPixelBytesNumber());
      await pm.readPixelsToBuffer(buffer);
      const bytes: Uint8Array = new Uint8Array(buffer);
      // OffscreenCanvas 按屏幕密度产出物理分辨率位图（577x341 实测），
      // 行字节数 stride ≠ w*4：按物理尺寸全图采样，勿用逻辑 w/h 当窗
      const stride: number = pm.getBytesNumberPerRow();
      const physW: number = Math.max(1, Math.floor(stride / 4));
      const physH: number = Math.max(1, Math.floor(buffer.byteLength / stride));
      // 1) 包围盒（alpha>32 视为文字实心点）
      let minX: number = physW;
      let minY: number = physH;
      let maxX: number = -1;
      let maxY: number = -1;
      for (let y: number = 0; y < physH; y++) {
        const rowOff: number = y * stride;
        for (let x: number = 0; x < physW; x++) {
          if (bytes[rowOff + x * 4 + 3] > 32) {
            if (x < minX) { minX = x; }
            if (x > maxX) { maxX = x; }
            if (y < minY) { minY = y; }
            if (y > maxY) { maxY = y; }
          }
        }
      }
      if (maxX < 0) {
        console.error(`[StarringFX] formText: bitmap empty phys=${physW}x${physH}`);
        return;
      }
      const bw: number = maxX - minX + 1;
      const bh: number = maxY - minY + 1;
      // 2) 收集实心点 → 中心归一化 Float32Array（px,py ∈ [-0.5,0.5]）
      const xs: number[] = [];
      const ys: number[] = [];
      for (let y: number = 0; y < physH; y++) {
        const rowOff: number = y * stride;
        for (let x: number = 0; x < physW; x++) {
          if (bytes[rowOff + x * 4 + 3] > 32) {
            xs.push(x);
            ys.push(y);
          }
        }
      }
      const n: number = xs.length;
      const points: Float32Array = new Float32Array(n * 2);
      for (let i: number = 0; i < n; i++) {
        points[i * 2] = (xs[i] - minX) / bw - 0.5;
        points[i * 2 + 1] = (ys[i] - minY) / bh - 0.5;
      }
      nativeCap.sendStarRingPoints(points, n, bw / bh, false);
      this.inTextMode = true;
      console.info(`[StarringFX] formText "${trimmed}" ${w}x${h} fs=${fontSize} pts=${n} bbox=${bw}x${bh}`);
    } catch (err) {
      console.error(`[StarringFX] formText failed: ${err}`);
    }
  }

  // ScanKit 生成二维码位图 → 亮区（白底）采样 → 整图归一化点集传 native 聚成码
  // 极性关键：粒子聚到二维码的白色区域形成亮背板，黑模块位置留空露出暗背景，
  // 扫描器看到 亮粒子=白 / 暗洞=黑模块 = 标准极性码可扫（暗底亮粒子反色码多数扫码器不认）；
  // 不裁包围盒：保留定位标/静区结构；aspect=1 正方形
  private async formQr(text: string): Promise<void> {
    const trimmed: string = text.trim();
    if (trimmed.length === 0) {
      return;
    }
    if (trimmed.length > 512) {
      console.error(`[StarringFX] formQr: content too long (${trimmed.length} > 512)`);
      return;
    }
    try {
      const pm: image.PixelMap = await generateBarcode.createBarcode(trimmed, {
        scanType: scanCore.ScanType.QR_CODE,
        height: 512,
        width: 512,
        margin: 2
      });
      const buffer: ArrayBuffer = new ArrayBuffer(pm.getPixelBytesNumber());
      await pm.readPixelsToBuffer(buffer);
      const bytes: Uint8Array = new Uint8Array(buffer);
      const stride: number = pm.getBytesNumberPerRow();
      const info: image.ImageInfo = await pm.getImageInfo();
      const pxW: number = info.size.width;
      // 像素格式：RGB_565=2B/px，其余（RGBA_8888/BGRA_8888）=4B/px
      const bpp: number = info.pixelFormat === image.PixelMapFormat.RGB_565 ? 2 : 4;
      const physH: number = Math.max(1, Math.floor(buffer.byteLength / stride));
      const xs: number[] = [];
      const ys: number[] = [];
      for (let y: number = 0; y < physH; y++) {
        const rowOff: number = y * stride;
        for (let x: number = 0; x < pxW; x++) {
          let lum: number = 0;
          if (bpp === 2) {
            const v: number = bytes[rowOff + x * 2] | (bytes[rowOff + x * 2 + 1] << 8);
            const r: number = ((v >> 11) & 0x1F) << 3;
            const g: number = ((v >> 5) & 0x3F) << 2;
            const b: number = (v & 0x1F) << 3;
            lum = (r + g + b) / 3;
          } else {
            const off: number = rowOff + x * 4;
            lum = (bytes[off] + bytes[off + 1] + bytes[off + 2]) / 3;
          }
          // 采亮区（白底）：粒子=背板，黑模块=负空间洞
          if (lum >= 128) {
            xs.push(x);
            ys.push(y);
          }
        }
      }
      pm.release();
      const n: number = xs.length;
      if (n === 0) {
        console.error(`[StarringFX] formQr: no light modules`);
        return;
      }
      // 整图归一化（中心 0 ∈ [-0.5,0.5]，静区居中留白）
      const points: Float32Array = new Float32Array(n * 2);
      for (let i: number = 0; i < n; i++) {
        points[i * 2] = (xs[i] + 0.5) / pxW - 0.5;
        points[i * 2 + 1] = (ys[i] + 0.5) / physH - 0.5;
      }
      nativeCap.sendStarRingPoints(points, n, 1.0, true);
      this.inTextMode = true;
      console.info(`[StarringFX] formQr "${trimmed}" ${pxW}x${physH} bpp=${bpp} pts=${n}`);
    } catch (err) {
      console.error(`[StarringFX] formQr failed: ${err}`);
    }
  }

  // 散开文字回星环
  private scatter(): void {
    try {
      nativeCap.clearStarRingPoints();
      this.inTextMode = false;
    } catch (err) {
      console.error(`[StarringFX] scatter failed: ${err}`);
    }
  }

  // 实际绘制粒子数（与 native calcDrawCount 同款面积律公式，仅供滑块读数展示）
  private calcParticleCount(): number {
    const wVp: number = this.windowWidthVp > 0 ? this.windowWidthVp : 720;
    const hVp: number = this.windowHeightVp > 0 ? this.windowHeightVp : 1280;
    const wd: number = Math.min(wVp, hVp * 1080 / 1920);
    let n: number = 3840 * Math.pow(wd / 392, 2) * this.densityMul;
    n = Math.max(256, Math.min(12288, n));
    return Math.round(n);
  }

  aboutToDisappear(): void {
    if (this.demoTimerId >= 0) {
      clearTimeout(this.demoTimerId);
      this.demoTimerId = -1;
    }
  }

  build() {
    Stack({ alignContent: Alignment.Bottom }) {
      XComponent({
        id: 'starringfx_demo',
        type: XComponentType.SURFACE,
        libraryname: 'starringfx'
      })
        .onLoad((ctx?: object) => {
          if (ctx) {
            try {
              nativeCap.registerStarRingContext(ctx);
            } catch (err) {
              console.error(`[StarringFX] registerStarRingContext failed: ${err}`);
            }
          }
          try {
            this.densityPx = display.getDefaultDisplaySync().densityPixels;
            nativeCap.setStarRingDensity(this.densityPx);
          } catch (err) {
            console.error(`[StarringFX] setStarRingDensity failed: ${err}`);
          }
          // 开场演示：星环成型 2.5s 后自动聚成 StarringFX
          this.demoTimerId = setTimeout((): void => {
            this.demoTimerId = -1;
            this.formText(this.inputText);
          }, 2500);
        })
        .width('100%')
        .height('100%')

      if (this.panelExpanded) {
        Column({ space: 10 }) {
          TextInput({ text: this.inputText, placeholder: '输入文字（支持中文）' })
          .fontSize(16)
          .maxLength(24)
          .backgroundColor('#33FFFFFF')
          .fontColor('#FFFFFF')
          .placeholderColor('#66FFFFFF')
          .caretColor('#FFFFFFFF')
          .borderRadius(20)
          .height(44)
          .onChange((v: string) => {
            this.inputText = v;
          })
          .onSubmit(() => {
            this.formText(this.inputText);
          })
        Row({ space: 12 }) {
          Button(this.inTextMode ? '重新聚字' : '聚字')
            .fontSize(15)
            .width(140)
            .onClick((): void => {
              this.formText(this.inputText);
            })
          Button('散开回环')
            .fontSize(15)
            .width(140)
            .enabled(this.inTextMode)
            .onClick((): void => {
              this.scatter();
            })
        }
        TextInput({ text: this.qrText, placeholder: '输入网址或文字，聚成二维码' })
          .fontSize(16)
          .maxLength(512)
          .backgroundColor('#33FFFFFF')
          .fontColor('#FFFFFF')
          .placeholderColor('#66FFFFFF')
          .caretColor('#FFFFFFFF')
          .borderRadius(20)
          .height(44)
          .onChange((v: string) => {
            this.qrText = v;
          })
          .onSubmit(() => {
            this.formQr(this.qrText);
          })
        Row({ space: 12 }) {
          Button('聚二维码')
            .fontSize(15)
            .width(140)
            .onClick((): void => {
              this.formQr(this.qrText);
            })
        }
        .width('100%')
        .justifyContent(FlexAlign.Center)
        // 观感滑杆（实时调 native；右侧为实际读数：秒/圈、粒子数、百分比）
        // 内联展开不走 @Builder：@State 直接绑定保证拖动后读数实时刷新
        Column({ space: 4 }) {
          Row({ space: 8 }) {
            Text('转速')
              .fontSize(12)
              .fontColor('#CCFFFFFF')
              .width(56)
            Slider({ value: this.speedMul, min: 0, max: 3, step: 0.05 })
              .layoutWeight(1)
              .selectedColor('#80FFFFFF')
              .trackColor('#26FFFFFF')
              .blockColor('#E6FFFFFF')
              .height(28)
              .onChange((v: number) => {
                this.speedMul = v;
                nativeCap.setStarRingSpeed(v);
              })
            Text(this.speedMul < 0.01 ? '停转' : `${(20.0 / this.speedMul).toFixed(1)}s`)
              .fontSize(12)
              .fontColor('#99FFFFFF')
              .width(60)
              .textAlign(TextAlign.RIGHT)
          }
          Row({ space: 8 }) {
            Text('密集度')
              .fontSize(12)
              .fontColor('#CCFFFFFF')
              .width(56)
            Slider({ value: this.densityMul, min: 0.25, max: 3, step: 0.05 })
              .layoutWeight(1)
              .selectedColor('#80FFFFFF')
              .trackColor('#26FFFFFF')
              .blockColor('#E6FFFFFF')
              .height(28)
              .onChange((v: number) => {
                this.densityMul = v;
                nativeCap.setStarRingParticleDensity(v);
              })
            Text(`${this.calcParticleCount()}粒`)
              .fontSize(12)
              .fontColor('#99FFFFFF')
              .width(60)
              .textAlign(TextAlign.RIGHT)
          }
          Row({ space: 8 }) {
            Text('亮度')
              .fontSize(12)
              .fontColor('#CCFFFFFF')
              .width(56)
            Slider({ value: this.brightnessMul, min: 0.2, max: 2.5, step: 0.05 })
              .layoutWeight(1)
              .selectedColor('#80FFFFFF')
              .trackColor('#26FFFFFF')
              .blockColor('#E6FFFFFF')
              .height(28)
              .onChange((v: number) => {
                this.brightnessMul = v;
                nativeCap.setStarRingBrightness(v);
              })
            Text(`${Math.round(this.brightnessMul * 100)}%`)
              .fontSize(12)
              .fontColor('#99FFFFFF')
              .width(60)
              .textAlign(TextAlign.RIGHT)
          }
          Row({ space: 8 }) {
            Text('闪烁')
              .fontSize(12)
              .fontColor('#CCFFFFFF')
              .width(56)
            Slider({ value: this.twinkle, min: 0, max: 2, step: 0.05 })
              .layoutWeight(1)
              .selectedColor('#80FFFFFF')
              .trackColor('#26FFFFFF')
              .blockColor('#E6FFFFFF')
              .height(28)
              .onChange((v: number) => {
                this.twinkle = v;
                nativeCap.setStarRingTwinkle(v);
              })
            Text(`${Math.round(this.twinkle * 100)}%`)
              .fontSize(12)
              .fontColor('#99FFFFFF')
              .width(60)
              .textAlign(TextAlign.RIGHT)
          }
        }
          .width('100%')
          .padding({ left: 14, right: 10, top: 6, bottom: 6 })
          .borderRadius(18)
          .backgroundColor('#26000000')
          // 收起面板：露出完整二维码供扫描
          Button('收起面板')
            .fontSize(13)
            .fontColor('#B3FFFFFF')
            .backgroundColor('#33000000')
            .height(32)
            .padding({ left: 16, right: 16 })
            .borderRadius(16)
            .onClick((): void => {
              this.panelExpanded = false;
            })
        }
        .margin({ bottom: 28, left: 24, right: 24 })
        .transition(TransitionEffect.OPACITY.animation({ duration: 250 }))
      } else {
        // 折叠态：核心操作常驻（聚字/散开/聚二维码），底部一行不挡二维码扫描
        Row({ space: 8 }) {
          Button('聚字')
            .fontSize(12)
            .fontColor('#E6FFFFFF')
            .backgroundColor('#40000000')
            .height(34)
            .padding({ left: 12, right: 12 })
            .borderRadius(17)
            .onClick((): void => {
              this.formText(this.inputText);
            })
          Button('散开回环')
            .fontSize(12)
            .fontColor('#E6FFFFFF')
            .backgroundColor('#40000000')
            .height(34)
            .padding({ left: 12, right: 12 })
            .borderRadius(17)
            .enabled(this.inTextMode)
            .onClick((): void => {
              this.scatter();
            })
          Button('聚二维码')
            .fontSize(12)
            .fontColor('#E6FFFFFF')
            .backgroundColor('#40000000')
            .height(34)
            .padding({ left: 12, right: 12 })
            .borderRadius(17)
            .onClick((): void => {
              this.formQr(this.qrText);
            })
          Button('展开')
            .fontSize(12)
            .fontColor('#B3FFFFFF')
            .backgroundColor('#33000000')
            .height(34)
            .padding({ left: 12, right: 12 })
            .borderRadius(17)
            .onClick((): void => {
              this.panelExpanded = true;
            })
        }
        .margin({ bottom: 28 })
        .transition(TransitionEffect.OPACITY.animation({ duration: 250 }))
      }
    }
    .width('100%')
    .height('100%')
    .backgroundColor('#FF050507')
    .onAreaChange((_: Area, area: Area) => {
      const w: number = Number(`${area.width}`.replace('vp', '').replace('px', ''));
      const h: number = Number(`${area.height}`.replace('vp', '').replace('px', ''));
      const sizeChanged: boolean = w !== this.windowWidthVp || h !== this.windowHeightVp;
      this.windowWidthVp = w;
      this.windowHeightVp = h;
      // 部分端 OnSurfaceChanged 不回调，窗口拉伸时主动推送视口尺寸
      if (sizeChanged) {
        try {
          nativeCap.notifyStarRingSurfaceSize(
            this.windowWidthVp * this.densityPx, this.windowHeightVp * this.densityPx);
        } catch (err) {
          console.error(`[StarringFX] onAreaChange refresh failed: ${err}`);
        }
      }
    })
  }
}
