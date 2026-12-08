# Plain make build for CI / command-line use, without STM32CubeIDE.
# Mirrors the Debug configuration in .cproject. Output goes to build/.
#   make            build build/<project>.elf and print its size
#   make clean
# Needs arm-none-eabi-gcc (e.g. apt install gcc-arm-none-eabi).

TARGET := $(notdir $(CURDIR))
BUILD  := build
CROSS  ?= arm-none-eabi-
CC     := $(CROSS)gcc
SIZE   := $(CROSS)size

CPU    := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft
DEFS   := -DDEBUG -DUSE_HAL_DRIVER -DSTM32F103xB
INCS   := -ICore/Inc -ICore/Src \
          -IDrivers/STM32F1xx_HAL_Driver/Inc \
          -IDrivers/STM32F1xx_HAL_Driver/Inc/Legacy \
          -IDrivers/CMSIS/Device/ST/STM32F1xx/Include \
          -IDrivers/CMSIS/Include

CFLAGS  := $(CPU) -std=gnu11 -g3 -O0 $(DEFS) $(INCS) \
           -ffunction-sections -fdata-sections -MMD -MP
ASFLAGS := $(CPU) -g3 -x assembler-with-cpp -DDEBUG
LDFLAGS := $(CPU) -TSTM32F103C8TX_FLASH.ld --specs=nano.specs --specs=nosys.specs \
           -Wl,-Map=$(BUILD)/$(TARGET).map -Wl,--gc-sections -static \
           -Wl,--start-group -lc -lm -Wl,--end-group

# Warnings are errors for the application code. LoRa.h (third-party driver)
# has a harmless -Wcomment warning, which stays a warning.
APP_SRCS  := Core/Src/main.c Core/Src/link.c Core/Src/log.c
APP_FLAGS := -Wall -Wextra -Werror -Wno-error=comment

C_SRCS  := $(wildcard Core/Src/*.c) $(wildcard Drivers/STM32F1xx_HAL_Driver/Src/*.c)
S_SRCS  := $(wildcard Core/Startup/*.s)
OBJS    := $(addprefix $(BUILD)/,$(C_SRCS:.c=.o) $(S_SRCS:.s=.o))

all: $(BUILD)/$(TARGET).elf
	$(SIZE) $<

$(BUILD)/$(TARGET).elf: $(OBJS) STM32F103C8TX_FLASH.ld
	$(CC) $(OBJS) $(LDFLAGS) -o $@

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(if $(filter $<,$(APP_SRCS)),$(APP_FLAGS),-Wall) -c $< -o $@

$(BUILD)/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
-include $(OBJS:.o=.d)
