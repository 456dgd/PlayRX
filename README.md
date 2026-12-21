# Play RX

**简体中文** · [English](README.en.md)

[下载正式版](https://github.com/456dgd/PlayRX/releases/latest) · [更新记录](CHANGELOG.md) · [使用说明](使用说明.md) · [接线与排查](docs/HDZERO-ELRS-ZH.md) · [上游项目](https://github.com/scerstt/PlayRX)

Play RX 用 **RTL8812BU USB 无线网卡**在电脑上接收 5.8 GHz FPV 图传。每块网卡接收一路信号，可同时预览多路画面，也可将视频送到 OBS、FPV Trackside 或 Windows 虚拟摄像头。

**v0.9.3.48** 支持模拟图传和 HDZero，新增 USB-TTL 连接 ELRS 接收机、摇杆叠加、对频请求、输出限帧和中文诊断日志。

> **实验性功能**　本版已在 Windows 上用模拟信号验证 HDZero 解码、摇杆显示和限帧。实体网卡接收、USB-TTL 通信、无线对频和外部 OBS 客户端尚未实测。详见[验证记录](docs/VALIDATION-ZH.md)。

## 快速开始

**没有网卡也能试用。** 完整解压 Windows 便携版，双击 `HDZero-Demo.cmd`。使用安装版时，从开始菜单打开 **Play RX - HDZero Demo**。在“实时画面”中可以看到 R1 彩条和两只活动摇杆。切到 R2 模拟信号丢失，再切回 R1 观察恢复。演示使用 `http://127.0.0.1:18090/`，退出后不保存设置。

- **切换软件语言**　在 **设置 → 语言 → 显示语言** 选择“简体中文”或“English”。选择会保存在本机。也可以[自行修改翻译](docs/LOCALIZATION-ZH.md)。
- **检查更新**　点击左上角版本号，或进入 **设置 → 版本与更新**。本机主界面默认每天检查一次本仓库的正式版。可关闭自动检查、忽略单个版本或手动检查。模拟器和远程页面仅支持手动检查。下载与安装由你操作，尚无更新提示功能的旧版需手动升级一次。

## 安装

| 系统 | 安装方式 | 指南 |
| --- | --- | --- |
| Windows 10 / 11（64 位） | 下载 [Windows 便携包或安装包](https://github.com/456dgd/PlayRX/releases/latest) | [Windows](#windows) |
| macOS 13 及以上，Apple 芯片（M1 或更新） | 使用 Homebrew 和项目脚本编译 | [macOS 安装指南（英文）](docs/INSTALL-MAC.md) |
| Linux（Debian 12+、Ubuntu 22.04+、64 位 Raspberry Pi OS） | 通过脚本安装为系统服务，在浏览器中使用 | [Linux 安装指南（英文）](docs/INSTALL-LINUX.md) |

### Windows

1. 确认已安装 Microsoft Edge WebView2 运行时。Windows 11 和大多数 Windows 10 电脑已自带。
2. 在[发布页](https://github.com/456dgd/PlayRX/releases/latest)下载便携版 ZIP 或 `PlayRX-Setup-<版本>.exe`，用同页的 `SHA256SUMS.txt` 核对文件。安装包未签名。便携版请完整解压后运行 `PlayRX.exe`。
3. 接收真实图传时，使用 [Zadig](https://zadig.akeo.ie/) 的 **Options → List All Devices**，核对设备后仅为图传专用的 RTL8812BU 安装 **WinUSB**。**保留 USB-TTL 的串口驱动。** 切换到 WinUSB 的网卡需要重新安装原厂驱动才能恢复 Wi-Fi 功能。
4. 启动 Play RX，在 **视频源** 中为每个发射机添加一路，选择制式和频道，然后打开 **实时画面**。

设置、视频源和适配器名称保存在 `%APPDATA%\Play RX`，卸载时会保留。

## 接收图传与显示摇杆

- **HDZero**　在 **视频源 → 制式** 选择 **HDZero**，使用天线 A，手动选择与发射机一致的 Raceband 频道（R1～R8）。当前以 40 MS/s 采样，输出 960 × 720 画面。工具栏的 **HD** 只调整画质。
- **ELRS**　用 USB-TTL 连接输出非反相 CRSF 的接收机。在 **外置 OSD** 中选择槽位、串口和波特率（默认 `420000`），点击 **连接**，再开启 **显示摇杆**。可选择左手或右手油门，也可在没有视频时预览通道。
- **接收机对频**　仅适用于支持串口对频的 ELRS 3.4.0 及以上版本接收机。操作前请拆桨，确认双向串口接线和目标端口，再点击 **接收机对频**。“已发送”表示指令已写入串口，实际对频结果请通过接收机指示灯和通道响应确认。详见[接线、对频与故障排查](docs/HDZERO-ELRS-ZH.md)。

## 功能与输出

- **实时画面**　最多同时显示 8 路视频，点击画面可单独查看，按 F11 全屏。默认启用 Raceband，模拟图传还可启用 Fatshark、Boscam A/B/E 和 Lowband。视频源也可来自另一台运行 Play RX 的视频节点，Windows 另支持 USB 视频接收器和采集卡。
- **低延迟**　在 Windows 的实时画面中选择一路，点击 **低延迟**，独立窗口会逐行显示画面。双击或按 F11 全屏，可选择暂停其他视频源。
- **OBS**　在 OBS 页面复制浏览器源地址 `/pilot/N`（1440 × 1080，4:3），或用 `/pilot/N?osd=only` 仅显示透明摇杆。将 `N` 替换为槽位编号。也可使用原始 MJPEG `/feed/N.mjpg` 和快照。
- **视频输出**　可通过 RTMP 推流到 FPV Trackside。Windows 虚拟摄像头（如 `Play RX Pilot 1`）可供 Discord、Zoom 和 OBS 等软件使用。Play RX 只提供实时视频，不录制。
- **适配器与扫描**　查看和命名适配器、检查槽位分配、扫描发射信号。模拟图传支持梳状滤波、自适应梳状滤波、平滑扫描线、闪烁噪点修复、双天线分集接收和频率微调。
- **浏览器访问**　正常运行时打开 `http://localhost:8090/`。要从平板或其他电脑访问，请在设置中启用网络访问。Linux 默认开放网络访问。

| 功能 | Windows | macOS | Linux |
| --- | :---: | :---: | :---: |
| 实时画面、OBS 视频源、视频节点 | ✓ | ✓ | ✓（浏览器） |
| 低延迟窗口 | ✓ | — | — |
| FPV Trackside（RTMP） | ✓ | ✓（测试有限） | — |
| 虚拟摄像头 | ✓ | — | — |
| USB 视频接收器或采集卡输入 | ✓ | — | — |

## 硬件要求

- **网卡**　上游使用过 TP-Link Archer T4U v3（`2357:0115`）和 [Cudy AC1300](https://www.amazon.co.uk/dp/B084DNWSXK)（英国站，非推广链接）。也支持 Realtek 的设备 ID `0bda:b812`。请核对芯片和硬件版本。RTL8812AU（包括 T4U v1/v2）、Wi-Fi 6/7 和无线网卡蓝牙二合一设备不适用。
- **USB 3**　每块网卡需要一个 USB 3 端口，数据量约为 160 MB/s。建议每个 USB 3 控制器先接不超过两块网卡。若使用集线器，请确认实际连接保持在 USB 3 速率。降到 USB 2 可能导致黑屏。

## 限帧与卡顿排查

1. 点击实时画面左下角的 FPS 数字，或打开 **设置 → 画面 → 最高帧率（FPS）**。默认“不限制”，可设置 1～240 的整数。所有视频源共用一个上限，每路单独计数。可先试 30 FPS，减少画面转换、编码和显示负担。采样和解码仍会继续，过低的上限会增加显示延迟。
2. 在 **日志 → 视频帧率** 比较解码帧率、输出帧率和限帧略过数。遇到中断时打开 **详细调试日志**，复现问题后导出 UTF-8 日志。分享前检查其中的设备名称和本地路径。
3. 如果 `decode` 接近 100%，在 **设置 → 接收器** 打开 **多核心解码**。使用模拟图传时，还可尝试关闭 **分集接收** 和 **HD**。
4. 笔记本请接通电源并将 Windows 电源模式设为“最佳性能”。如果 Intel N100 等小主机刚开始流畅，约 30 秒后卡顿，请检查散热和 CPU 长时功耗限制（PL1）。Play RX 不会修改功耗设置。另见 [Linux 排查指南（英文）](docs/INSTALL-LINUX.md#the-picture-breaks-up-after-about-30-seconds-a-small-intel-pc)。

## 在 Windows 上编译

使用 [MSYS2](https://www.msys2.org/) 的 **UCRT64** 终端。若已解压发布页的完整源码包 `playrx-source-<版本>.tar.gz`，请先进入解压目录，跳过下面的 `git clone`、`cd PlayRX` 和 `prepare-dependencies.sh`。该包已包含子模块和补丁，GitHub 自动生成的源码压缩包不含子模块。

```bash
git clone https://github.com/456dgd/PlayRX.git
cd PlayRX
bash scripts/setup-msys2.sh
bash scripts/prepare-dependencies.sh
bash scripts/build-libusb.sh
cmake -S . -B build -G Ninja
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

- **构建产物**　`build/PlayRX.exe` 为主程序，`build/PlayRX_sim.exe` 为模拟器，`build/PlayLeagueCam.dll` 为虚拟摄像头组件。`build-libusb.sh` 提供适用于 Windows 40 MS/s 采样的 WinUSB RAW_IO 支持。
- **模拟输入**　运行 `build/HDZero-Demo.cmd` 体验 HDZero。若要模拟普通图传，在项目根目录执行 `mkdir -p rec && build/gen_testsignal.exe rec/sim_R1 --mhz 5658 --label R1`，再运行 `build/PlayRX_sim.exe`。模拟器会读取 `rec/sim_*.cs16` 及配套的 `.json` 文件。
- **打包**　使用 `bash scripts/package.sh` 生成 Windows 安装包，使用 `bash scripts/make-source.sh` 生成完整源码包，输出均在 `dist/`。需要可选的驱动安装组件时，先运行 `bash scripts/build-libwdi.sh`。详见 [Windows 编译指南](docs/BUILD-WINDOWS-ZH.md)。

<details>
<summary>可选：从 wifi-sdr 源码重新汇编网卡固件</summary>

默认使用 `fw/prebuilt-fw` 中预编译的 MIPS 程序。如需自行汇编，在 UCRT64 终端执行以下命令。

```bash
bash scripts/setup-msys2.sh --mipsel
cmake -S . -B build -G Ninja -DARX_ASSEMBLE_FW=ON \
  -DMIPS_AS=/opt/mipsel/bin/mipsel-linux-gnu-as \
  -DMIPS_LD=/opt/mipsel/bin/mipsel-linux-gnu-ld \
  -DMIPS_OBJCOPY=/opt/mipsel/bin/mipsel-linux-gnu-objcopy
cmake --build build
```

</details>

## 许可证与致谢

Play RX 遵循 [GNU 通用公共许可证第 2 版](LICENSE)，不提供担保。本项目使用 [kepyur 分支](https://github.com/456dgd/kepyur)及本地补丁。下表列出原项目和依赖。

| 组件 | 许可证 |
| --- | --- |
| [kepyur](https://github.com/gilankpam/kepyur)（无线接收与视频解码） | GPL-2.0 |
| [wifi-sdr](https://github.com/gilankpam/wifi-sdr)（读取网卡原始采样） | GPL-2.0-only |
| [devourer](https://github.com/OpenIPC/devourer)（用户态 Realtek USB 驱动） | GPL-2.0 |
| [libusb](https://libusb.info) | LGPL-2.1 |
| [libwdi](https://github.com/pbatard/libwdi)（可选的 Windows 驱动安装组件） | LGPL-3.0 |
| [webview](https://github.com/webview/webview)（Windows 的 WebView2 和 macOS 的 WKWebView） | MIT |
| [libjpeg-turbo](https://libjpeg-turbo.org)（macOS 和 Linux） | IJG / BSD-style |
| winpthreads（Windows 上的 MinGW-w64 运行库） | MIT-style |

devourer 以 C 数组形式包含 Realtek 的 RTL8822B 固件，编译后会嵌入 Play RX。该固件归 Realtek 所有，独立于 GPL，沿用 devourer 的分发方式。详见 [NOTICE.txt](NOTICE.txt)。

本项目与 Realtek、TP-Link、Cudy、Apple、OBS 和 FPV Trackside 均无隶属关系。

---

**简体中文** · [English](README.en.md) · [返回顶部](#play-rx)
