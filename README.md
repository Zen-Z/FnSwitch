<div align="center">
  <img src="resources/icon/icon.jpg" alt="FnSwitch Icon" width="128" height="128" style="border-radius: 20px;">
  <h1>FnSwitch</h1>
  <p><strong>专为 Nintendo Switch 打造的飞牛私有云（fnOS Trim Media）第三方开源影视客户端</strong></p>
  <p>
    <a href="https://github.com/devkitPro"><img src="https://img.shields.io/badge/Platform-Nintendo%20Switch-e4000f?style=flat&logo=Nintendo%20Switch" alt="Platform"></a>
    <a href="https://devkitpro.org/"><img src="https://img.shields.io/badge/Toolchain-devkitPro%20devkitA64-blue" alt="Toolchain"></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/License-GPL--3.0-blue" alt="License"></a>
    <a href="https://www.fnnas.com/"><img src="https://img.shields.io/badge/fnOS-Trim%20Media-orange" alt="fnOS"></a>
  </p>
</div>

---

**FnSwitch** 是一款运行在 **Nintendo Switch (Atmosphère)** 上的原生自制影视客户端，基于跨平台硬件加速 GUI 框架 [borealis](https://github.com/dragonflylee/borealis) 与 [libmpv](https://mpv.io/) 引擎构建。UI 交互与部分设计思路参考了优秀的 Switch 开源客户端 [wiliwili](https://github.com/xfangfang/wiliwili) 与 [switchfin](https://github.com/dragonflylee/switchfin)，针对手柄遥控与掌机触控做了深度适配。

> [!NOTE]
> 本项目为社区第三方开源客户端，仅供个人 NAS 观影与技术学习交流，与飞牛官方无隶属关系。

---

## 📸 应用截图

| 推荐首页海报墙与继续观看 | 媒体库分类与多库概览 |
| :---: | :---: |
| ![推荐首页海报墙与继续观看](./images/home.jpg) | ![媒体库分类与多库概览](./images/library.jpg) |
| 影视分类与多维筛选 | 剧集详情与选集（《亮剑》） |
| ![影视分类与多维筛选](./images/movie_list.jpg) | ![剧集详情与选集](./images/detail.jpg) |
| 多季剧集详情（《瑞克和莫蒂》） | 季度快捷切换选择 |
| ![多季剧集详情](./images/series.jpg) | ![季度快捷切换选择](./images/episode.jpg) |
| 视频播放与 OSD 控制栏 | 播放清晰度与原画/转码切换 |
| ![视频播放与 OSD 控制栏](./images/player.jpg) | ![播放清晰度切换](./images/player_quality.jpg) |
| 播放中快速呼出选集 | 播放设置与字幕微调抽屉 |
| ![播放中选集列表](./images/player_episodes.jpg) | ![播放设置与字幕微调抽屉](./images/player_settings.jpg) |
| TV 虚拟键盘与拼音首字母搜索 | |
| ![拼音首字母搜索](./images/search.jpg) | |

---

## ✨ 核心特性

* **飞牛影视协议原生适配**
  * 完整实现飞牛影视 `/v/api/v1/` 接口与 **`Authx` 动态安全签名**。
  * 支持 **局域网直连 / 公网域名 / HTTPS / FN ID（FN Connect 中继）** 解析与网络策略选择。
  * 内置轻量本地 HTTP → HTTPS 反向代理（`LocalHttpProxy`），解决 Switch 端 `libmpv` 未启用 TLS 协议时的 HTTPS 串流问题。
* **便捷登录与多端管理**
  * 支持 **飞牛 App 扫码登录**、账号密码登录、访问码（`x-access-code`）以及多服务器、已保存账号快捷切换。
* **大屏海报墙与多维检索**
  * 首页集成「继续观看」「我的收藏」「IPTV 直播」与各媒体库横向流，支持长按/菜单标为已看或移除记录。
  * 媒体库支持按 **类型、地区、年代、分辨率、观看状态** 多维筛选与排序；支持 TV 虚拟键盘 + 系统输入法全类型搜索（含演员参演作品展开）。
  * **Switch 显存保护**：海报与背景自动拼接缩放参数（如 `?w=300`），避免 Nanovg 纹理显存溢出崩溃。
* **Tegra X1 硬解与完整播放控制**
  * 基于 `libmpv` 调用 Tegra X1 **NVDEC 硬件解码**，流畅播放 1080P/4K H.264、HEVC 等主流封装。
  * 支持 **原画直连** 与 **NAS 按需转码（HLS）** 清晰度切换、网盘直连/NAS 代理切换、直播换台、失败自动回退。
  * 支持秒级播放进度双向同步、自动连播下一集倒计时、默认/单集跳过片头片尾及云端偏好同步。
  * **字幕与音轨**：支持内嵌音轨/字幕切换、在线搜索下载字幕、浏览 NAS 目录挂载或删除外挂字幕，并内置基于 NanoVG 的轻量级 SRT/VTT 文本字幕渲染器。

---

## 🎮 控制器按键映射

| 动作 | Joy-Con / Pro 手柄 | 键盘 (桌面端调试) | 说明 |
| :--- | :--- | :--- | :--- |
| **播放 / 暂停** | `A` | `Space` | 切换播放与暂停状态 |
| **退出 / 返回** | `B` | `Esc` | 退出播放并自动同步进度 |
| **显示 / 隐藏 OSD** | `Y` | `O` | 呼出或隐藏播放控制栏 |
| **选集 / 菜单** | `X` | `F4` | 打开剧集列表或播放菜单 |
| **快进 / 快退** | `R` / `L` | `]` / `[` | 步进快进 / 快退 |
| **音量调节** | 右摇杆上下 / `ZL` `ZR` | `0` / `9` | 调节输出音量 |
| **清晰度切换** | 按下右摇杆 (`R3`) | `F2` | 切换原画 / 转码分辨率 |
| **倍速播放** | 按下左摇杆 (`L3`) | `F3` | 循环切换播放倍速 |
| **媒体信息面板** | `+` | `F1` | 查看实时音视频解码与帧率信息 |

---

## 🗺️ 开发计划与路线图 (Roadmap / TODO)

- [x] **基础功能与播放适配**
  - [x] 飞牛影视 `/v/api/v1/` REST API 与 `Authx` 动态安全签名
  - [x] 账号密码登录与飞牛手机 App 扫码快捷登录
  - [x] 首页「继续观看」「我的收藏」「媒体库流」横向海报墙
  - [x] 媒体库多维标签筛选（分类/地区/年份/清晰度/观看进度）与搜索
  - [x] Tegra X1 NVDEC 硬件加速解码与 Direct Play 原始直链播放
  - [x] 播放进度秒级双向同步、跳过片头片尾与连续播放
  - [x] 内嵌音轨/字幕选择与在线字幕搜索下载、NAS 外挂字幕挂载/删除
  - [x] 本地轻量 HTTP ➔ HTTPS 反向代理（解决 Switch 端 mpv TLS 播放限制）
  - [x] 掌机显存防 OOM 保护（海报自动请求缩略尺寸）
- [ ] **网络连通与连接状态升级 (TODO)**
  - [ ] **实现和飞牛官方相同功能的 P2P 穿透直连**（结合 STUN/TURN/ICE 穿透协议，摆脱中继带宽瓶颈）
  - [ ] **局域网设备自动发现**（基于 mDNS / SSDP / 局域网广播自动探测飞牛 NAS 设备）
  - [ ] **界面显示 FN Connect 状态（中继，公网，P2P）**（在状态栏或服务器面板中实时标识当前通信模式与链路质量）

---

## 📦 安装与部署

1. 前往 [Releases](../../releases) 下载最新的 `FnSwitch.nro`（或自行按下方指南编译）。
2. **方式一：SD 卡安装（推荐）**
   * 将 `FnSwitch.nro` 拷贝至 Switch MicroSD 卡：
     ```text
     sdmc:/switch/FnSwitch/FnSwitch.nro
     ```
   * 请在 **非 Applet 模式**（按住 `R` 键启动任意游戏进入完整内存模式，或使用独立前导应用）下打开 Homebrew Menu，选中 **FnSwitch** 按 `A` 启动，以获得完整视频解码内存。
3. **方式二：局域网无线推送 (`nxlink`)**
   * 在 Switch 的 Homebrew Menu 按 `Y` 启用 NetLoader，在电脑端执行：
     ```bash
     nxlink -a <SWITCH_IP> ./FnSwitch.nro
     ```

> 配置文件默认保存在 `sdmc:/switch/FnSwitch/config.json`。

---

## 🛠️ 源码编译指南 (Build from Source)

### 0. 获取源码（含子模块）

本项目使用 `borealis` 与 `lunasvg` 作为 Git 子模块，克隆时请务必加上 `--recursive`：

```bash
git clone --recursive https://github.com/FnSwitch/FnSwitch.git
cd FnSwitch
```

如果此前已普通克隆，可补拉子模块：

```bash
git submodule update --init --recursive
```

---

### 1. 编译 Nintendo Switch 版 (`FnSwitch.nro`)

#### 方式 A：使用 devkitPro 官方 Docker 镜像（推荐，零环境污染）

适合 Windows / macOS / 任意 Linux 发行版，无需在宿主机折腾交叉编译工具链：

```bash
docker run --rm -v "$(pwd):/src" -w /src devkitpro/devkita64:latest bash -c "
  dkp-pacman -Syu --noconfirm &&
  dkp-pacman -S --noconfirm \
    switch-dev switch-glfw switch-libwebp switch-curl \
    switch-libmpv switch-libjpeg-turbo switch-cmake libnx devkita64-gcc &&
  source /etc/profile.d/devkit-env.sh &&
  cmake -B build-switch -DPLATFORM_SWITCH=ON \
    -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake \
    -DCMAKE_BUILD_TYPE=Release &&
  cmake --build build-switch --target FnSwitch.nro -j\$(nproc)
"
```

编译完成后，产物位于 `build-switch/FnSwitch.nro`。

#### 方式 B：Linux 原生 devkitPro 编译

如果你已在 Linux（如 Ubuntu / Arch）上按照 [devkitPro 官方文档](https://devkitpro.org/wiki/Getting_Started) 配置好了 `dkp-pacman` 源：

1. 安装依赖包：
   ```bash
   sudo dkp-pacman -S --noconfirm \
       switch-dev \
       switch-glfw \
       switch-libwebp \
       switch-curl \
       switch-libmpv \
       switch-libjpeg-turbo \
       switch-cmake \
       libnx \
       devkita64-gcc
   ```
2. 载入环境变量并编译：
   ```bash
   source /etc/profile.d/devkit-env.sh
   cmake -B build \
       -DPLATFORM_SWITCH=ON \
       -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake \
       -DCMAKE_BUILD_TYPE=Release
   cmake --build build --target FnSwitch.nro -j$(nproc)
   ```
   产物位于 `build/FnSwitch.nro`。

---

### 2. 编译桌面调试版 (PC / macOS / Linux)

得益于 `borealis` 的跨平台能力，你也可以在桌面端直接编译运行进行 UI 与接口调试（需预先安装 `CMake`、`libmpv`、`libcurl`、`glfw` / `SDL2`、`OpenGL` 开发库）：

* **Linux (Ubuntu/Debian 示例)**：
  ```bash
  sudo apt install -y build-essential cmake pkg-config libmpv-dev libcurl4-openssl-dev libglfw3-dev libwebp-dev
  cmake -B build-desktop -DPLATFORM_DESKTOP=ON -DCMAKE_BUILD_TYPE=Release
  cmake --build build-desktop -j$(nproc)
  ./build-desktop/FnSwitch
  ```
* **macOS (Homebrew 示例)**：
  ```bash
  brew install cmake pkg-config mpv curl glfw webp
  cmake -B build-desktop -DPLATFORM_DESKTOP=ON -DCMAKE_BUILD_TYPE=Release
  cmake --build build-desktop -j$(sysctl -n hw.ncpu)
  ```
* **Windows (MSYS2 / MinGW64 或 MSVC + vcpkg)**：
  安装 `mpv`、`curl`、`glfw3`、`libwebp` 依赖后，使用 `-DPLATFORM_DESKTOP=ON` 配置 CMake 编译即可。

---

## 🏗️ 项目结构

```text
FnSwitch/
├── app/
│   ├── include/
│   │   ├── api/fnos/        # 飞牛 REST API 客户端、Authx 签名、数据模型与本地 HTTPS 代理
│   │   ├── view/            # 详情页、播放器视图、NanoVG 字幕渲染器、卡片网格
│   │   ├── tab/             # 首页、媒体库、搜索、设置、服务器管理与扫码登录
│   │   └── utils/           # 配置持久化、图片异步缓存、线程与对话框工具
│   └── src/                 # 各模块具体实现
├── library/
│   ├── borealis/            # 硬件加速 GUI 框架 (Git Submodule)
│   └── lunasvg/             # SVG 矢量图标渲染库 (Git Submodule)
├── resources/               # RomFS 内置资源 (XML 布局、图标、多语言 i18n、字体)
└── CMakeLists.txt           # 跨平台构建与 Switch NACP/NRO 打包配置
```

---

## 💖 鸣谢 (Acknowledgments)

FnSwitch 的诞生与开发离不开众多优秀开源项目与社区开发者的启发与技术基石，特别致谢以下项目：

* **[wiliwili](https://github.com/xfangfang/wiliwili)** (by [@xfangfang](https://github.com/xfangfang))  
  Nintendo Switch 上最优秀的 B 站第三方客户端之一。FnSwitch 的 UI/UX 体验、交互设计灵感、图标创意与项目开源发布规范深受其启发。
* **[switchfin](https://github.com/dragonflylee/switchfin)** (by [@dragonflylee](https://github.com/dragonflylee))  
  专为 Nintendo Switch 打造的 Jellyfin 客户端。FnSwitch 的底层 C++ 架构设计、libmpv 硬件加速集成与播放器核心逻辑奠基于该项目。
* **[borealis](https://github.com/dragonflylee/borealis)** (by [@natinusala](https://github.com/natinusala) & [@dragonflylee](https://github.com/dragonflylee))  
  为 Nintendo Switch 提供极致流畅手柄交互与硬件加速渲染的跨平台 GUI 框架。
* **[fnos_tv_danmu](https://github.com/rgcaafe/fnos_tv_danmu)** (by [@rgcaafe](https://github.com/rgcaafe))  
  为飞牛私有云（fnOS）影视接口协议分析与鉴权逆向提供了宝贵的参考与启发。
* **[devkitPro](https://devkitpro.org/) & [libnx](https://github.com/switchbrew/libnx)**  
  为 Nintendo Switch 自制软件生态奠定基础的卓越交叉编译工具链与运行库。
* **[mpv](https://mpv.io/)**  
  强大、灵活且高效的跨平台开源多媒体播放内核。

---

## 📜 开源协议 (License)

本项目基于 **GPL-3.0** 协议开源，完整协议内容请参阅 [LICENSE](LICENSE)。
