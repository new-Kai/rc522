# 指定 sysroot 路径
SYSROOT := /home/chenykk/Rockchip/RK3576_SDK/buildroot/output/latest/host/aarch64-buildroot-linux-gnu/sysroot

# 交叉编译器前缀
CROSS_COMPILE := /home/chenykk/Rockchip/RK3576_SDK/prebuilts/gcc/linux-x86/aarch64/gcc-arm-10.3-2021.07-x86_64-aarch64-none-linux-gnu/bin/aarch64-none-linux-gnu-
ARCH := arm64
KERNELDIR := /home/chenykk/Rockchip/RK3576_SDK/kernel
CURRENT := $(shell pwd)

# 输出模块对象
MODULES := rc522
obj-m := $(MODULES).o
rc522-y := core.o rc522_dev.o spi.o

# 编译选项自动注入 sysroot
MAKEFLAGS += \
    CROSS_COMPILE=$(CROSS_COMPILE) \
    ARCH=$(ARCH) \
    KCFLAGS="--sysroot=$(SYSROOT)" \
    HOSTCC="gcc --sysroot=$(SYSROOT)"

.PHONY: all build clean

all: build

build:
	$(MAKE) -C $(KERNELDIR) \
		M=$(CURRENT) \
		modules \
		$(MAKEFLAGS)
	@echo "Build completed successfully."
	adb push $(MODULES).ko /workspace

clean:
	$(MAKE) -C $(KERNELDIR) \
		M=$(CURRENT) \
		clean
