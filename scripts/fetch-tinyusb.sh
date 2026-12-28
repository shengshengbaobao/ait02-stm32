#!/usr/bin/env bash
# 准备 AIT02 固件的构建依赖：
#   1. 下载 TinyUSB 0.18.0 源码到 ./tinyusb/
#   2. 把仓库自带的 CMSIS_5 Core 头文件放到 tinyusb/lib/CMSIS_5/
#   3. 给 tinyusb 打上 FSDEV COUNT 修复补丁
#
# 用法：在仓库根目录执行  bash scripts/fetch-tinyusb.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

TINYUSB_TAG="0.18.0"
CACHE="$ROOT/.cache"
mkdir -p "$CACHE"

if [ ! -d tinyusb/src ]; then
  echo "==> 下载 TinyUSB ${TINYUSB_TAG}"
  curl -fsSL --retry 3 "https://codeload.github.com/hathach/tinyusb/tar.gz/refs/tags/${TINYUSB_TAG}" \
    -o "$CACHE/tinyusb.tar.gz"
  mkdir -p tinyusb
  # 只解出构建所需的部分（跳过 docs/examples，避免 Windows 下符号链接报错）
  tar -xzf "$CACHE/tinyusb.tar.gz" -C tinyusb --strip-components=1 \
    --exclude='*/docs/*' --wildcards --no-wildcards-match-slash '*/src' '*/hw' '*/lib' '*/LICENSE' '*/version.yml' '*/examples/build_system'
fi

# STM32F1 用到的两个 TinyUSB 子模块（tarball 不含子模块，按固定 commit 拉取）
ST_CMSIS_COMMIT="c8e9a4a4f16b6d2cb2a2083cbe5161025280fb22"   # STMicroelectronics/cmsis_device_f1
ST_HAL_COMMIT="18074e3e5ecad0b380a5cf5a9131fe4b5ed1b2b7"     # STMicroelectronics/stm32f1xx_hal_driver
if [ ! -d tinyusb/hw/mcu/st/cmsis_device_f1/Source ]; then
  echo "==> 下载 ST cmsis_device_f1"
  curl -fsSL --retry 3 "https://codeload.github.com/STMicroelectronics/cmsis_device_f1/tar.gz/${ST_CMSIS_COMMIT}" \
    -o "$CACHE/cmsis_device_f1.tar.gz"
  mkdir -p tinyusb/hw/mcu/st/cmsis_device_f1
  tar -xzf "$CACHE/cmsis_device_f1.tar.gz" -C tinyusb/hw/mcu/st/cmsis_device_f1 --strip-components=1
fi
if [ ! -d tinyusb/hw/mcu/st/stm32f1xx_hal_driver/Src ]; then
  echo "==> 下载 ST stm32f1xx_hal_driver"
  curl -fsSL --retry 3 "https://codeload.github.com/STMicroelectronics/stm32f1xx_hal_driver/tar.gz/${ST_HAL_COMMIT}" \
    -o "$CACHE/stm32f1xx_hal_driver.tar.gz"
  mkdir -p tinyusb/hw/mcu/st/stm32f1xx_hal_driver
  tar -xzf "$CACHE/stm32f1xx_hal_driver.tar.gz" -C tinyusb/hw/mcu/st/stm32f1xx_hal_driver --strip-components=1
fi

if [ ! -d tinyusb/lib/CMSIS_5/CMSIS/Core/Include ]; then
  echo "==> 安装 CMSIS_5 Core 头文件（third_party/CMSIS_5）"
  mkdir -p tinyusb/lib/CMSIS_5/CMSIS/Core
  cp -r third_party/CMSIS_5/CMSIS/Core/Include tinyusb/lib/CMSIS_5/CMSIS/Core/
  cp third_party/CMSIS_5/LICENSE.txt tinyusb/lib/CMSIS_5/
fi

# 修复：btable_set_count() 必须整字写入半字，否则 PMA 里残留的高位会让
# STM32F1 FSDEV 按错误长度发包（主机 babble 并复位端口）。幂等。
if grep -q "stale data" tinyusb/src/portable/st/stm32_fsdev/fsdev_type.h 2>/dev/null; then
  echo "==> fsdev_type.h 补丁已应用，跳过"
else
  echo "==> 应用 patches/tinyusb-0.18.0-fsdev-btable-count.patch"
  patch -p1 --forward --batch < "$ROOT/patches/tinyusb-0.18.0-fsdev-btable-count.patch"
fi

echo "==> 依赖就绪：$ROOT/tinyusb"
