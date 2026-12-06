# Project: wake-up
# MCU: ESP8266
# FQBN: esp8266:esp8266:generic

# 默认目标
.PHONY: all build upload clean help

# 项目名称和文件
ARDUINO_CLI ?= arduino-cli
FQBN ?= esp8266:esp8266:generic:eesz=1M64
BUILD_DIR ?= build
CONFIG ?= config.h

# 编译目标
all: build

# 编译项目
build:
	@echo "开始编译项目..."
	python3 scripts/build_firmware.py --cli "$(ARDUINO_CLI)" --config "$(CONFIG)" --output "$(BUILD_DIR)" --fqbn "$(FQBN)"


# 上传固件到ESP8266
upload: build
	@if [ -z "$(PORT)" ]; then \
		echo "请通过PORT参数指定串行端口，例如：make upload PORT=/dev/ttyUSB0"; \
		exit 1; \
	fi
	@echo "正在上传固件到 $(PORT)..."
	"$(ARDUINO_CLI)" upload -p "$(PORT)" --fqbn "$(FQBN)" --input-dir "$(BUILD_DIR)/firmware" "$(BUILD_DIR)/sketch/wake-up" && \
	echo "固件上传成功！" || \
	(echo "固件上传失败！"; exit 1)

# 清理编译产物
clean:
	@echo "清理编译产物..."
	rm -rf "$(BUILD_DIR)/objects" "$(BUILD_DIR)/sketch" "$(BUILD_DIR)/firmware"
	rm -f "$(BUILD_DIR)/compile.log"
	@echo "清理完成！"

# 显示帮助信息
help:
	@echo "可用的目标:"
	@echo "  all     - 编译项目 (默认目标)"
	@echo "  build   - 编译项目"
	@echo "  upload  - 编译并上传项目到ESP8266 (需要指定PORT参数)"
	@echo "  clean   - 清理编译产物"
	@echo "  help    - 显示此帮助信息"
	@echo ""
	@echo "使用示例:"
	@echo "  make              # 编译项目"
	@echo "  make build        # 编译项目"
	@echo "  make build CONFIG=config.example.h  # 使用示例配置隔离构建"
	@echo "  make upload PORT=/dev/ttyUSB0  # 编译并上传到指定端口"
	@echo "  make clean        # 清理编译产物"
	@echo "  make help         # 显示帮助信息"
