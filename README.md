# HyperFile
专为Youdao词典笔设备设计的文件管理App.

支持局域网 Web 端文件上传与下载、本地文件管理和应用管理。网页的“应用管理”可启动已安装应用、按应用清单权限卸载，以及上传并安装 AMR；设备端的“应用”板块提供 HyperMail 快捷启动（App ID `8026111800000003`）和已安装应用管理，每个应用均可快速打开其 MiniApp 包目录。卸载入口仅对清单明确支持卸载的应用开放。应用列表从 `/userdisk/miniapp/data/mini_app/pkg/packages.json` 读取，安装、启动和卸载均通过 `miniapp_cli` 执行。

- 图片文件可在独立查看页等比适配与缩放；任意文件均可打开有大小上限的文本/十六进制预览，JSON/XML 支持结构树，常见代码格式提供语法着色。TXT 的分页阅读器和书架入口保持独立。

(C)2026, CoraTech Workspace


## X5 视频播放（开发分支）

视频播放使用独立的 Falcon 原生 JSAPI 插件，而不是依赖网页 `<video>`：
- 原生 C 播放器调用设备自带的 `/usr/bin/ffmpeg` 软解码，并将画面写入 `/dev/fb0`；音频经 `/usr/bin/aplay` 输出。
- 播放器实现基于 [56dz/PenBili-CVI](https://github.com/56dz/PenBili-CVI) 的 X5 原生播放器，遵循 GPL-3.0；HyperFile 本身也采用 GPL-3.0。
- 当前目标设备为 X5（ARMv7 hard-float、glibc 2.23、800×254 逻辑屏幕）。不应将该 framebuffer 后端直接用于 X6/X7/Rockchip。
- 播放页面预留左侧 348px 控制区，右侧 452×254 作为画面区域；默认 24fps。当前入口面向本地视频文件，支持格式取决于设备 FFmpeg 的 demuxer/decoder 构建。

构建顺序：

```bash
npm run build:native:video
npm run build
```

生成的 `libs/libjsapi_player.so` 会随 AMR 打包。设备需确认 `/usr/bin/ffmpeg`、`/usr/bin/aplay` 可执行，且 `/dev/fb0` 为可写 32bpp framebuffer。尚未在 X5 实机完成本分支的编译和播放验证；不要把成功打包等同于实机播放成功。

