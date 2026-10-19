# STM32 VSCode 开发环境搭建笔记

**芯片**：STM32F103C8T6（Cortex-M3 · 中容量）
**适用范围**：本仓库所有 STM32F103 系列工程
**构建**：标准外设库工程（原为 Keil MDK 工程）→ 迁移到 **VSCode + GCC**

---

## 0. 一条流水线（整体流程）

```
你的 C 代码
    │
    ▼  ① 编译器 gcc（ARM 工具链）
build/<工程名>.elf   ← 编译产物（机器码 + 调试信息）
    │
    ▼  ② 烧录工具 OpenOCD  +  硬件 ST-Link 下载器
STM32 内部 Flash（0x08000000）
    │
    ▼  ③ 调试（可选）OpenOCD 起 GDB 服务 → Cortex-Debug 断点单步
```

> 一句话：**编译器把代码变成 .elf，OpenOCD+ST-Link 把 .elf 烧进芯片 Flash。**

---

## 1. 安装 ARM 工具链（编译器）

**作用**：把 C 代码编译成 Cortex-M3 芯片能执行的机器码。

- 版本：**ARM GNU Toolchain 13.3**（`arm-none-eabi-gcc`）
- 位置：`~/arm-gnu-toolchain/arm-gnu-toolchain-13.3.rel1-darwin-x86_64-arm-none-eabi/bin/`
- 安装方式：从 ARM 官网下载**官方预编译版**（macOS x86_64，约 132MB）解压即可，无需编译

**为什么不用 `brew install arm-none-eabi-gcc`？**
> 你的 macOS 13 Intel 没有该包预编译版本，brew 会**从源码编译整个 GCC**，耗时 1~2 小时甚至更久。改用官方预编译包最快最稳。

**验证安装：**
```bash
~/arm-gnu-toolchain/arm-gnu-toolchain-13.3.rel1-darwin-x86_64-arm-none-eabi/bin/arm-none-eabi-gcc --version
```

---

## 2. 终端编译（make 跑通）

### 2.1 为什么不能直接用 Keil 编译？
原工程是 Keil 工程（`.uvprojx`），用 armcc 编译器。VSCode 用 GCC，两者**汇编语法不兼容**，所以要改动两处。

### 2.2 改动一：修复 `Start/core_cm3.c`（GCC 才有的坑）

- **现象**：编译报错
  ```
  Error: registers may not be the same -- `strexb r0,r0,[r1]'
  ```
- **原因**：老版 CMSIS 的 GCC 分支里，`__STREXB/__STREXH/__STREXW` 内联汇编输出约束写的是 `"=r"`，缺少 **early-clobber** 标志，编译器把输出和输入分到同一个寄存器 r0，而 `strexb` 指令要求两者不同，新版 GCC 汇编器直接拒绝。
- **修复**：把 `"=r" (result)` 改成 `"=&r" (result)`（共 3 处）。
- **附带处理**：该文件带 macOS **不可变标志（uchg）**，即使文件属主也写不了，需先解除：
  ```bash
  chflags nouchg Start/core_cm3.c
  ```

### 2.3 改动二：新增 `Start/startup_stm32f10x_md_gnu.s`（GNU 启动文件）

- **现象**：原 `startup_stm32f10x_md.s` 大量报错（`endp`、`__microlib`、`align`、`__use_two_region_memory`……）
- **原因**：那是 **Keil/armcc 汇编语法**，GNU 汇编器（as）不认识。
- **解决**：新建一个 **GNU 语法**的启动文件 `startup_stm32f10x_md_gnu.s`，并在 Makefile 中改指向它；原 Keil 文件保留未动。

**启动文件干了什么**（每次上电复位执行）：
1. 设置栈顶指针 `_estack`
2. 把 `.data` 段从 Flash 拷贝到 RAM
3. 把 `.bss` 段清零
4. 调用 `SystemInit`（配置时钟）
5. 调用 `main()`
6. 提供**中断向量表**（复位后芯片从这里跳转）

### 2.4 新增：`Makefile` + `stm32f103c8t6_flash.ld`

- **Makefile**：定义编译命令、源文件、链接选项、烧录目标
- **链接脚本**：告诉链接器芯片内存布局
  ```
  FLASH (rx) : 0x08000000, 长度 64K   ← 程序放这里
  RAM   (xrw): 0x20000000, 长度 20K   ← 变量放这里
  ```

**关键编译选项**（宏必须和 Keil 工程一致）：
```
-mcpu=cortex-m3 -mthumb
-DUSE_STDPERIPH_DRIVER -DSTM32F10X_MD
```

### 2.5 编译与验证

```bash
make        # 编译
make clean  # 清理
```

**编译结果示例**（各工程 text/data/bss 大小不同）：
```
text   data    bss   dec   hex
1268     8   2080  3356  d1c   build/<工程名>.elf
```
**验证产物正确**：
- 入口地址在 Flash 内（`0x08000xxx`）
- 向量表首项 = RAM 顶端栈顶地址 + Reset_Handler 入口地址

---

## 3. 把编译流程写进 VSCode

每个工程下 `.vscode/` 里的文件：

| 文件 | 作用 |
|------|------|
| `tasks.json` | 定义构建任务：`Cmd+Shift+B` 一键编译（make） |
| `launch.json` | 调试配置：ST-Link + OpenOCD，F5 启动断点调试 |
| `c_cpp_properties.json` | IntelliSense 智能提示：include 路径 + 宏定义 |
| `settings.json` | 扩展相关设置（OpenOCD 路径等） |
| `extensions.json` | 推荐扩展：**Cortex-Debug**、**C/C++** |

**VSCode 里操作：**
- `Cmd+Shift+B` → 编译（调起 make，产出 .elf）
- 已安装扩展：Cortex-Debug 1.12.1、C/C++ 1.34.4

---

## 4. 得到 .elf 文件

- 产物路径：`build/<工程名>.elf`
- 同目录还有：`<工程名>.hex`（Intel HEX）、`<工程名>.bin`（纯二进制）
- **.elf 是"带调试信息 + 符号"的完整可执行文件**，烧录和调试都用它

---

## 5. 后续：OpenOCD 把 .elf 烧进 Flash

**原理**：OpenOCD（软件，电脑上）驱动 ST-Link（硬件下载器），通过 SWD 四线把 `.elf` 写进芯片 Flash。

**当前状态**：✅ 已安装并通过自检
- OpenOCD 0.12.0、st-flash v1.9.0（`brew install openocd stlink`，用清华镜像加速）
- 已验证 OpenOCD 能正确加载 ST-Link 接口配置 + STM32F1 目标配置

**硬件就绪后烧录步骤**：
1. 硬件：ST-Link USB 接电脑，SWD 四线接板子
2. 烧录：`make flash`（Makefile 已内置 openocd 烧录命令）
3. 调试：VSCode 按 F5 → 选择 "STM32 Debug (ST-Link)"

---

## 6. 备忘

- **macOS 不可变锁（uchg）**：`Start/`、`Library/` 里的厂商文件大多带锁，`chflags nouchg <文件>` 可解除；重新加锁 `chflags uchg <文件>`
- **国内下载工具链**：ARM 官网直连慢，华为云镜像路径不对时用官网 + `curl -C -` 续传
- **core_cm3.c 的 `=&r` 修复**：换成新工程时每个工程都要同样处理一次
- **新建工程迁移清单**：拷贝 Makefile、ld 脚本、`.vscode/` 配置到新工程根目录，调整 Makefile 里的源文件列表和目标名即可
