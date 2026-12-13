# McastPilot 项目状态 / Project Status

> 更新时间：2026-11-21
> 当前版本：`0.4.0-m4`
> 许可证：GPL-3.0（见 [LICENSE](LICENSE)）
> 设计与交接：[DESIGN.md](DESIGN.md)、[HANDOVER.md](HANDOVER.md)

## 当前构建

- 入口：`build\bin\McastPilot.exe`（Qt GUI，自动启动本机 mcastd）
- 服务端：`build\bin\mcastd.exe`
- 命令行：`build\bin\mcastctl.exe`
- 网页资源：`build\bin\web\`
- 构建产物不进入 Git；换机器需要复制整个便携目录或重新构建。

## 已完成

### 核心推流

- M1：网卡枚举、UDP 组播/单播、MPEG-TS CBR、CLI
- M2：`mcastd`、REST/WebSocket、Web 控制台、任务持久化、接收监测
- M3：Qt 桌面客户端、自动连接/自动启动本机服务
- M4：多目的地、TS 录制、H.264/AAC 转码
- 屏幕捕获：优先 DXGI `ddagrab`，失败回退 gdigrab；帧率/区域/鼠标可配
- 采集卡/摄像头：Windows DirectShow，视频+音频，设备枚举
- CPU/GPU 编码：libx264 / NVENC / QSV / AMF，auto 自动回退
- VBR/质量值、输出缩放、视频码率上限 200 Mbps
- 屏幕/采集卡强制 CFR，录制 PTS 均匀
- AMF 周期关键帧修复；后加入的 VLC 可恢复画面
- 低码率发送令牌桶修复（1 Mbps 也能正常发包）
- 屏幕/采集默认 GOP 1 秒（首帧更快、丢包恢复更快）
- VBR 不再 CBR 补空包：按采集节奏发送，静态桌面空口占用大幅下降
- CBR 编码器启用 VBV/HRD 上限（x264 nal-hrd / QSV / AMF enforce_hrd），防止复杂画面超码率导致环形缓冲丢包
- 转码时间轴按墙钟校正：编码掉帧时 CBR 仍发满，接收端不再周期性断粮

### 网页与桌面端

- 可选认证、自定义短 token
- 任务新建/编辑/启停/删除/复制（`#2/#3`）
- 码率表单使用 Mbps
- 本机 IPv4 显示
- VLC 本机按钮；B 端“B 命令”复制 CMD 启动命令
- CBR/VBR 互斥、copy/transcode 动态字段
- CBR/GOP/DSCP/码率等参数悬停提示
- Qt 表单按输入类型隐藏无关字段，分区并支持滚动
- 托盘运行、关闭到托盘、最小化保留任务栏
- 应用图标、`McastPilot.exe` 入口

### 交付与许可证

- 中英文 README
- GPL-3.0 `LICENSE`
- [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)
- 课程作业材料保留本地，不发布到 GitHub（`.gitignore`）

## 待处理

### 当前体验问题

- B 电脑屏幕播放仍会卡顿/花屏：已加入 DXGI、CFR、VBR、缩放、1 秒 GOP、真 VBR、VBV 和墙钟校正，待 B 端复测；若仍有花屏，优先排查推流机 Wi‑Fi 组播丢包（组播无重传），改用有线或单播
- 4K/100 Mbps + Wi‑Fi 容易丢包；建议 720p/1080p、VBR 22–26、CBR 0，优先有线/5GHz
- 本地录制卡顿：已改 CFR，需复测实际播放
- 视频码率编辑/tooltip 显示：需在新 `McastPilot.exe` 上复测
- GUI 与 Web 的中英文切换：未做
- IP 地址库/网卡矩阵自动配置：未做（需要管理员权限、冲突检测和回滚）

### M4 收尾

- 录制切片/自动清理/保留策略
- 多目的地独立网卡
- 专业 PCIe 采集卡实测（目前用 USB 摄像头 C170 + 麦克风验证）

### M5 与跨平台

- 输出协议扩展：RTMP/SRT/RTSP/HLS（先抽象 `OutputSink`）
- FEC / 自适应码率 / SRT，改善 Wi‑Fi 丢包
- Linux、macOS 移植与各自构建
- 真正的单文件 EXE/安装包（当前是便携文件夹 + 单 GUI 入口）

### 验收

- B 电脑跨机收流已实测
- B 电脑浏览器远程新建/启停 + GUI 完整流程仍建议补一次验收

## 下一步建议

1. B 端复测 DXGI + CFR + 720p + VBR + CBR 0
2. 若仍卡：FEC / SRT / 自适应码率
3. 录制切片/自动清理
4. 中英文切换
5. IP 地址库/网卡矩阵
6. M5 协议扩展
7. 单文件封装与跨平台
