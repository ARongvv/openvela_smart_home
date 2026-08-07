# ESP32-S3-BOX-3 构建补丁脚本

## 为什么需要这些脚本

ESP32-S3-BOX-3 同时需要两套 mbedTLS：

- **ESP HAL mbedTLS**：Wi-Fi WPA 认证需要，编译在 `nuttx/arch/xtensa/src/chip/esp-hal-3rdparty/`
- **apps mbedTLS**：cAGENT HTTPS transport 需要，由 `CONFIG_CRYPTO_MBEDTLS=y` 启用，编译在 `apps/crypto/mbedtls/`

两套 mbedTLS 的结构体定义、配置宏、符号名不兼容，直接同时编译会报错。
这三个脚本通过编译器和预处理层面的修补让它们共存，不需要改 cAGENT 或 smart_home 源码。

## 脚本列表

| 脚本 | 修复内容 | 修复目标 |
|------|----------|----------|
| `fix_box3_mbedtls_header_priority.sh` | 1/3 头文件优先级 | `apps/crypto/mbedtls/Make.defs` |
| `fix_box3_mbedtls_disable_ccm.sh` | 2/3 禁用 CCM 密码算法 | ESP HAL `mbedtls_config.h` |
| `fix_box3_spinlock_initializer.sh` | 3/3 spinlock 初始化 | ESP HAL `clk_ctrl_os.c` |
| `make_box3_littlefs_data_image.sh` | 生成 LittleFS 数据镜像 | `/data/res` 和 `/data/smart_home` |

## LittleFS 数据镜像

`make_box3_littlefs_data_image.sh` 默认打包：

```text
/data/res/skills/*.md
/data/res/icons/*.png
/data/res/fonts/MiSans-Normal.ttf  # 优先使用 subset 字体
/data/smart_home/mcp_bridge.json
```

敏感的 `secrets.json` 默认不写入镜像。真机需要 MCP/Node 凭据时显式执行：

```bash
WITH_SECRETS=1 bash openvela_smarthome/scripts/make_box3_littlefs_data_image.sh
```

也可以从项目目录外指定密钥文件：

```bash
WITH_SECRETS=1 \
SECRETS_FILE=/path/to/secrets.json \
bash openvela_smarthome/scripts/make_box3_littlefs_data_image.sh
```

生成后烧录到 BOX-3 的数据分区：

```bash
esptool --chip esp32s3 --port /dev/ttyACM0 --baud 921600 \
  write-flash 0xE00000 out/box3_littlefs_data/data_lfs.bin
```

## 使用方法

**时机**：在 `distclean` 后的首次构建时，脚本需要在构建**并行运行**。
因为 `esp-hal-3rdparty` 的 git clone 和 patch 是构建过程中异步执行的，
Fix 2 和 Fix 3 会等待目标文件出现（最多 180 秒）。

```bash
# 终端 1：启动构建
cd openvela
source build/envsetup.sh
./build.sh vendor/espressif/boards/esp32s3/esp32s3-box-3/configs/smart_home/ -j8

# 终端 2：并行运行补丁
cd openvela
bash openvela_smarthome/scripts/fix_box3_mbedtls_header_priority.sh
bash openvela_smarthome/scripts/fix_box3_mbedtls_disable_ccm.sh &
bash openvela_smarthome/scripts/fix_box3_spinlock_initializer.sh &
```

也可以一次运行全部（Fix 1 不需要等待，Fix 2 和 3 后台等待）：

```bash
cd openvela
bash openvela_smarthome/scripts/fix_box3_mbedtls_header_priority.sh
bash openvela_smarthome/scripts/fix_box3_mbedtls_disable_ccm.sh &
bash openvela_smarthome/scripts/fix_box3_spinlock_initializer.sh &
```

## 各脚本详细说明

### Fix 1: `fix_box3_mbedtls_header_priority.sh`

**问题**：ESP HAL 编译时 `-I` 搜索路径中 apps mbedTLS 头文件优先级过高，
导致 ESP HAL 源文件用了 apps 侧的 `mbedtls_cipher_info_t`（字段不同）。

**修复**：把 `apps/crypto/mbedtls/Make.defs` 中的 `-I` 改成 `-isystem`。
`-isystem` 优先级低于 `-I`，ESP HAL 的 `-I` 路径会胜出，各用各的头文件。

**修改的文件**：`apps/crypto/mbedtls/Make.defs`（4 处 sed 替换）

**注意**：此脚本立即生效，不需要等待。

### Fix 2: `fix_box3_mbedtls_disable_ccm.sh`

**问题**：ESP-IDF 和 NuttX apps 的 `mbedtls_ccm_context` 结构体定义不同，
同时编译会导致 `cipher.c: 'mbedtls_cipher_info_t' has no member named 'base_idx'`。

**修复**：注释掉 ESP HAL mbedTLS 的 `#define MBEDTLS_CCM_C`，禁用 CCM 算法。
CCM 是 AES-CCM 认证加密，Wi-Fi WPA 不依赖它。

**修改的文件**：`nuttx/arch/xtensa/src/chip/esp-hal-3rdparty/components/mbedtls/mbedtls/include/mbedtls/mbedtls_config.h`

**等待机制**：轮询目标文件最多 180 秒。

### Fix 3: `fix_box3_spinlock_initializer.sh`

**问题**：ESP HAL 的 `clk_ctrl_os.c` 用 `#define LOCK_INITIALIZER_UNLOCKED 0`
初始化 `spinlock_t`，但 NuttX 的 `spinlock_t` 是 struct 类型，需要用
`SP_UNLOCKED` 宏（展开为 `{0}` 或 `{0, 0}`）。

**修复**：把 `0` 替换为 `SP_UNLOCKED`。

**修改的文件**：`nuttx/arch/xtensa/src/chip/esp-hal-3rdparty/components/esp_hw_support/clk_ctrl_os.c`

**等待机制**：轮询目标文件最多 180 秒。

## 与 ai_agent/fix_esp32s3.sh 的关系

本目录的脚本是 `packages/ai_agent/fix_esp32s3.sh` 的拆分版本，修复内容对应其 Fix 1-3。
`ai_agent/fix_esp32s3.sh` 额外包含 Fix 4（挂载 /data tmpfs），smart_home 不需要。

## 恢复

这些补丁是临时性的。`distclean` 后 ESP HAL 会重新 clone，补丁丢失，需要重新运行。
`apps/crypto/mbedtls/Make.defs` 的修改需要手动恢复或重新 sync apps 仓库。
