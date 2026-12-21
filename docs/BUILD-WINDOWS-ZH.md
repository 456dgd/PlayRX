# Windows 本地编译

项目使用 MSYS2 **UCRT64** 工具链。不要使用 Windows PATH 中面向 STM32 的 CMake 或 Ninja，也不要使用 MSYS、MINGW64 工具链混合编译。

## 一次性准备

在 PowerShell 安装 MSYS2（本机安装路径为 `C:\msys64`）：

~~~powershell
winget install --id MSYS2.MSYS2 --exact --silent --accept-package-agreements --accept-source-agreements
~~~

打开 **MSYS2 UCRT64**，进入项目目录后运行：

若通过 Git 获取源码，请先运行 `git clone https://github.com/456dgd/PlayRX.git` 并进入 `PlayRX` 目录。使用发布页的完整 `playrx-source-<版本>.tar.gz` 时已包含依赖和补丁，请跳过 `prepare-dependencies.sh`。GitHub 自动生成的 Source code 压缩包不包含子模块。

~~~bash
pacman -Syu
# 如果提示关闭终端，重新打开 UCRT64 后再执行一次 pacman -Syu。
bash scripts/setup-msys2.sh
pacman -S --needed autoconf automake libtool
bash scripts/prepare-dependencies.sh
bash scripts/build-libusb.sh
~~~

`prepare-dependencies.sh` 固定 wifi-sdr 到完整版本号 `9433c1fcd2052e2ec57e22eac63f133aed3b8262`，按顺序应用所有补丁（包含 HDZero 和宽屏补丁）。再次运行会检查已应用的补丁并跳过；遇到无法识别的局部修改时保留文件并停止，不会重置源码或语言文件。`build-libusb.sh` 输出支持 40 MS/s 的 RAW_IO libusb 到 `C:\msys64\opt\arx-libusb`。适配器固件使用仓库内的预编译文件，无需另装 MIPS 工具链。

## 日常构建

在项目目录的 PowerShell 运行：

~~~powershell
.\scripts\build-windows.ps1
# 只编译无硬件模拟器，限制并行任务：
.\scripts\build-windows.ps1 -Target PlayRX_sim -Jobs 4
~~~

也可直接在 UCRT64 终端运行：

~~~bash
cmake -S . -B build -G Ninja
cmake --build build --parallel 4
~~~

输出包括 `build/PlayRX.exe`、`build/PlayRX_sim.exe`、`build/PlayLeagueCam.dll` 和 `build/gen_testsignal.exe`。运行时需要 Microsoft Edge WebView2 Runtime（通常随 Windows 11 提供）。程序会读取项目中的 `web` 目录，修改网页和语言 JSON 文件后无需重新编译 C++。

应用图标源文件为 `web/icon.svg`，`web/icon.ico` 包含 16–256 px 多尺寸 Windows 图标，`web/icon.png` 为 512 px 预览。修改 SVG 后，安装 `tools` 下的 Node 依赖，运行 `node tools/build-icon.cjs` 重新生成图标，再编译打包。Windows 程序、主窗口、低延迟窗口和安装器使用同一图标，浏览器标签页直接使用 SVG。

## 生成安装包

在 UCRT64 终端运行：

~~~bash
bash scripts/package.sh
~~~

输出到 `dist/PlayRX-Setup-<版本号>.exe`。打包包含完整 `web/locales` 语言资源。未构建可选的 libwdi 时，安装包不含自动配置适配器驱动；生成安装包本身不会安装驱动或注册摄像头。

在 PowerShell 运行 `.\scripts\package-portable.ps1` 可同时生成安装包和包含中文翻译说明的便携 ZIP。解压后运行 `PlayRX.exe`，无需安装应用；程序设置仍保存在 `%APPDATA%\Play RX`。

## 无硬件运行

直接双击 `build/HDZero-Demo.cmd`。命令行启动及解码、串口自动测试可使用以下命令。

~~~powershell
& C:\msys64\ucrt64\bin\ctest.exe --test-dir build --output-on-failure
.\build\PlayRX_sim.exe --hdzero-demo --port 18090
~~~

本地 `kepyur-0010-hdzero.patch` 包含 HDZero 解码器，`kepyur-0012-hdz-gap.patch` 补充数据中断处理。缺失时请在 UCRT64 项目根目录重新运行 `bash scripts/prepare-dependencies.sh` 并重新编译。详见 [HDZero 和 ELRS 使用说明](HDZERO-ELRS-ZH.md)。

普通模拟器可按以下方式启动。

~~~powershell
.\build\PlayRX_sim.exe
~~~

模拟器可以验证界面、设置和网络 API。若需生成模拟视频输入，可在 UCRT64 终端执行：

~~~bash
mkdir -p rec
build/gen_testsignal.exe rec/sim_R1 --mhz 5658 --label R1
~~~

随后重启模拟器。真实 USB 适配器接收、驱动替换、虚拟摄像头注册和外部推流需要对应硬件或软件环境才能验证。
