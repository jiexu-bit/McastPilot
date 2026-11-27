# Third-party notices / 第三方组件说明

McastPilot 的项目源代码采用 **GPL-3.0**（见 `LICENSE`）。仓库中另含或运行时依赖以下第三方组件，它们各自的许可证继续适用于对应组件。

## Build-time / vendored

| Component | Version | License | Source |
|---|---|---|---|
| cpp-httplib (`third_party/httplib.h`) | 0.66.0 | MIT | https://github.com/yhirose/cpp-httplib |
| nlohmann/json (`third_party/nlohmann/json.hpp`) | 3.12.0 | MIT | https://github.com/nlohmann/json |
| Qt 6 | 6.12 | LGPL-3.0 / GPL-3.0 / commercial | https://www.qt.io/licensing |
| FFmpeg | 9.0.2 | GPL-3.0 (this build uses `--enable-gpl` and x264/x265) | https://ffmpeg.org/releases/ffmpeg-9.0.2.tar.xz |
| x264 / x265 | as bundled with the toolchain | GPL-2.0 / GPL-2.0 | https://code.videolan.org/videolan/x264 / https://bitbucket.org/multicoreware/x265_git |

## Distribution note

The current Windows `build\bin` bundle includes dynamically linked FFmpeg DLLs built with GPL components. If you distribute that binary bundle, comply with the GPL for those components, including making the corresponding source available and preserving notices. The project's GPL-3.0 license applies to McastPilot's own source code; third-party components keep their own licenses.

If a permissively licensed binary distribution is required, rebuild FFmpeg without `--enable-gpl`/GPL codecs and use an LGPL-compatible encoder configuration. Qt is dynamically linked; keep its LGPL notices and allow replacement/relinking.

## Inspiration / 参考

The low-latency capture and streaming design was informed by ideas from [Sunshine](https://github.com/LizardByte/Sunshine), which is licensed under **GPL-3.0**. No Sunshine source code is copied into this repository. If Sunshine code is ever copied or adapted, the combined work must retain GPL-3.0 licensing, corresponding source and notices.

This file is informational, not legal advice.
