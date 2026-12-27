# 糯糯桌宠 (NuonuoPet)

以银点蓝眼英短小白猫**糯糯**为原型的漫画风跨平台（**Windows & macOS**）超轻量桌面宠物。  
核心状态机与物理引擎采用纯便携 C++17，两端均为 100% 原生轻量桌面前端：
- **Windows**：Win32 分层透明窗口 + GDI+ + DirectWrite/Direct2D 彩色 Emoji，静态链接零第三方 DLL 依赖（待机 **0% CPU**、内存 **~14 MB**）。
- **macOS**：原生 Objective-C++（Cocoa / CoreGraphics / CoreText + Apple Color Emoji + 顶部菜单栏图标），支持 Apple Silicon (M 系列) 与 Intel，Retina 高分屏原生渲染（待机 **~0% CPU**）。

## 快速开始

### Windows（下载直接运行，无需配置环境）
1. 点击仓库右上角 `Code` → `Download ZIP`（或 `git clone https://github.com/Yooooogurt/nuonuo.git`）并解压到任意目录（支持中文路径）。
2. 确保 `NuonuoPet.exe` 与同目录下的 `assets/`、`quotes.txt` 在一起。
3. **直接双击 `NuonuoPet.exe` 即可运行**（支持 Windows 10/11、高分屏 DPI 自适应与多显示器拖拽；个人偏好保存在同目录 `config.ini`）。

### macOS（支持 M1/M2/M3/M4 与 Intel，macOS 11+）
- **方式 A（推荐，直接下载打包好的通用版 `.app`）**：
  - 打开仓库顶部的 **Actions** → 最新一次 `Build Windows & macOS` 构建 → 下载 `NuonuoPet-macOS-Universal.zip` 解压后运行 `NuonuoPet.app`（首次打开如提示“无法验证开发者”，右键 `NuonuoPet.app` → 打开 即可）。
- **方式 B（本机 10 秒原生编译，仅需系统自带 Xcode 命令行工具）**：
  ```bash
  git clone https://github.com/Yooooogurt/nuonuo.git
  cd nuonuo
  chmod +x build_mac.sh
  ./build_mac.sh
  open NuonuoPet.app
  ```
  > 如需编译同时支持 Apple Silicon + Intel 的 Universal 通用包，可运行 `./build_mac.sh --universal`。

## 糯糯招牌动作与互动玩法

1. **霍曼 Real 自动喂食器出粮 & 全趴埋头猛吃**：
   - 桌面角落常驻一台漫画风 **霍曼 Real 自动喂食器**（纯白机身 + 半透明可视粮桶 + 德化白瓷碗；支持水平拖动摆放、**直接左键点击喂食器立即手动出粮**，也会像真实喂食器一样每隔一段时间自动定时出粮）。
   - **最高优先级飞奔干饭**：只要喂食器出粮（绿灯亮起 + 猫粮哗啦啦落进白瓷碗），糯糯不管正在睡觉、跑酷还是玩皮筋，都会**第一时间中断当前动作、音速冲刺**到喂食器前！
   - **标志性埋头猛吃姿势**：整个身子完全趴到地上、头埋进白瓷猫粮碗里（头的高度比屁股还低）库哧库哧猛炫，碗里的猫粮会随着进食肉眼可见地变少直到光盘。
2. **空洞骑士式“爬墙跳” + 全身微趴长距离“急刹漂移”**：
   - 跑酷时会先向屏幕左/右边缘全速冲刺 → 跳起贴墙 → 后腿蹬墙爆发反向斜跳（带漫画撞墙冲击线）→ 落地反向疾驰。
   - 急停时全身压低微趴贴地，顺着惯性向前长距离漂移滑行并带出刹车烟尘。
3. **叼橡皮筋丢接 & 独自低伏捕猎**：
   - **互动丢接**：糯糯会嘴里叼着黑色橡皮筋走来放在你脚边等你扔；用鼠标**按住皮筋向任意方向甩出**（真实抛物线 + 撞墙反弹 + 落地弹跳）或**单击皮筋一键抛飞**后，糯糯会极速追猎、全身低趴用前爪按住皮筋在嘴里啃咬拉扯几下，再叼回来放你脚边继续下一回合。
   - **独自玩捕猎**：如果你忙着没空扔皮筋，糯糯会把皮筋留在原地，自己溜到屏幕另一侧压低底盘、微微晃屁股伺机而动，随后暴起冲刺飞扑按住皮筋啃咬。
4. **有逻辑的猫咪行为剧本**：
   - **讨食撒娇**：先走两步靠近 → 停下来举爪喵你要吃的；点它安抚会触发满足大饼脸，不理它就直接躺倒翻肚皮打滚撒娇，再不理就委屈弯腰大叔坐或躺平睡觉。
   - **巡街沉思 / 犯困打盹**：巡逻慢眨眼盯你 → 弯腰大叔坐；或慢走找位置 → 眯眼打瞌睡 → 0% CPU 深度睡眠。
5. **彩色 Emoji 抽象话气泡**：
   - 内置 180+ 条孙笑川 / 丽丽 / 峰哥风格抽象语录（按动作分标签 + 全局 32 条防重复队列 + 高熵随机），Windows（DirectWrite）与 macOS（Apple Color Emoji）均原生支持彩色 Emoji（如 `🍺`、`🔥`、`🐱` 等）。
   - 编辑 `quotes.txt` 后，右键猫身或托盘/菜单栏点 **「🔄 重载语录」** 即刻生效。

## 控制与右键菜单

- **左键点击猫身**：rua 成大饼脸（连续猛点会触发翻肚皮乱咬反击）；讨食时点击可安抚投喂。
- **左键拖动猫身**：拎着后颈皮把糯糯拖到桌面或副屏任意位置。
- **左键双击猫身**：立刻触发跑酷（爬墙跳 + 长距离漂移）。
- **右键猫身 / 右键 Windows 托盘图标 / 点击 macOS 顶部菜单栏图标**：
  - 快捷触发：`💬 来一句抽象话` / `🥣 霍曼Real喂食器出粮！` / `➰ 扔一根皮筋逗糯糯` / `🎯 看糯糯独自伏击捕猎皮筋` / `🍖 触发讨食撒娇剧情` / `⚡ 触发跑酷（爬墙跳+漂移）` / `🧘 大叔坐沉思` / `💤 瘫倒睡大觉`
  - 跑动模式：`▬ 贴任务栏 / 程序坞(Dock)左右跑`（默认）/ `🖥️ 全屏幕自由瞎跑` / `📍 留在原地` / `🔥 一直跑酷（持续爬墙跳）`
  - 常用设置：显示/隐藏霍曼Real喂食器、静音气泡、始终置顶、调整大小（小巧/标准/大只）、编辑/重载 `quotes.txt`、开机自动启动。

## 从源码编译

- **Windows**（MinGW-w64 `g++` + `windres`，C++17）：
  ```powershell
  powershell -ExecutionPolicy Bypass -File .\build.ps1
  ```
- **macOS**（Apple Clang / Xcode Command Line Tools，C++17）：
  ```bash
  ./build_mac.sh
  ```

## 目录结构

```text
.
├── NuonuoPet.exe            # 预编译好的 Windows 独立可执行程序（零外部 DLL 依赖）
├── assets/                  # 37 张透明漫画帧素材 + Windows .ico / macOS 图标
├── quotes.txt               # 可自由编辑的 UTF-8 抽象话语录库
├── src/
│   ├── pet_state.h          # 跨平台纯 C++17 猫咪行为剧本、物理与动画引擎
│   ├── quotes.h             # 跨平台语录解析与全局防重复随机引擎
│   ├── main.cpp             # Windows 原生 Win32 + GDI+ + DirectWrite/Direct2D 前端
│   └── main_mac.mm          # macOS 原生 Cocoa + CoreGraphics + CoreText 前端
├── tests/                   # 状态机、漂移物理、皮筋捕猎与语录去重单元测试
├── scripts/                 # 素材抠图与 2D 骨骼动画生成脚本
├── build.ps1                # Windows 一键测试与静态编译脚本
├── build_mac.sh             # macOS 一键测试与 .app 打包脚本
└── .github/workflows/       # GitHub Actions 自动构建 Windows + macOS 通用包
```
