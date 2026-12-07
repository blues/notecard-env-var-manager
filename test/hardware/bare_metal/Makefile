# Builds the bare-metal Swan test firmware with the STM32L4 HAL, CMSIS and GCC
# that the Arduino STM32 core installs.
#
#   make NOTE_C_DIR=<path to a note-c checkout> [BUILD_DIR=...]

NOTE_C_DIR ?= $(error Set NOTE_C_DIR to a note-c checkout)
BUILD_DIR  ?= build

ifeq ($(shell uname -s),Darwin)
ARDUINO_DATA ?= $(HOME)/Library/Arduino15
else
ARDUINO_DATA ?= $(HOME)/.arduino15
endif

ST    := $(ARDUINO_DATA)/packages/STMicroelectronics
CORE  := $(lastword $(sort $(wildcard $(ST)/hardware/stm32/*)))
GCC   := $(lastword $(sort $(wildcard $(ST)/tools/xpack-arm-none-eabi-gcc/*)))/bin/arm-none-eabi-
CMSIS := $(lastword $(sort $(wildcard $(ST)/tools/CMSIS/*)))/CMSIS/Core/Include
HAL   := $(CORE)/system/Drivers/STM32L4xx_HAL_Driver
DEV   := $(CORE)/system/Drivers/CMSIS/Device/ST/STM32L4xx
LDS   := $(wildcard $(CORE)/variants/STM32L4xx/*/ldscript.ld)
LDS   := $(firstword $(foreach f,$(LDS),$(if $(wildcard $(dir $(f))variant_SWAN_R5.h),$(f))))
REPO  := ../../..

HAL_SRCS := hal hal_cortex hal_dma hal_dma_ex hal_gpio hal_i2c hal_i2c_ex \
	hal_pwr hal_pwr_ex hal_rcc hal_rcc_ex hal_uart hal_uart_ex
SRCS := main.c ../common/nevm_hw_test.c $(REPO)/src/NotecardEnvVarManager.c \
	$(wildcard $(NOTE_C_DIR)/n_*.c) $(DEV)/Source/Templates/system_stm32l4xx.c \
	$(DEV)/Source/Templates/gcc/startup_stm32l4r5xx.s \
	$(patsubst %,$(HAL)/Src/stm32l4xx_%.c,$(HAL_SRCS))
HDRS := ../common/nevm_hw_test.h $(REPO)/src/NotecardEnvVarManager.h \
	$(wildcard $(NOTE_C_DIR)/*.h)

ARCH    := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
CFLAGS  := $(ARCH) -Os -g -std=gnu11 -ffunction-sections -fdata-sections \
	-Wall -DSTM32L4R5xx -I$(BUILD_DIR) -I$(HAL)/Inc -I$(DEV)/Include \
	-I$(CMSIS) -I$(NOTE_C_DIR)/.. -I$(REPO)/src -I../common
LDFLAGS := $(ARCH) --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections \
	-Wl,--defsym=LD_FLASH_OFFSET=0 -Wl,--defsym=LD_MAX_SIZE=2097152 \
	-Wl,--defsym=LD_MAX_DATA_SIZE=655360 -T"$(LDS)"

$(BUILD_DIR)/nevm_hw_test.hex: $(BUILD_DIR)/nevm_hw_test.elf
	$(GCC)objcopy -O ihex $< $@
	$(GCC)size $<

$(BUILD_DIR)/nevm_hw_test.elf: $(SRCS) $(HDRS) $(BUILD_DIR)/stm32l4xx_hal_conf.h
	$(GCC)gcc $(CFLAGS) $(LDFLAGS) $(SRCS) -o $@

$(BUILD_DIR)/stm32l4xx_hal_conf.h: $(HAL)/Inc/stm32l4xx_hal_conf_template.h
	mkdir -p $(BUILD_DIR)
	cp "$<" $@

clean:
	rm -f $(BUILD_DIR)/nevm_hw_test.* $(BUILD_DIR)/stm32l4xx_hal_conf.h

.PHONY: clean
