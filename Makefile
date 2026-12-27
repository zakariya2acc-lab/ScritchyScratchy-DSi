
# Scritchy Scratchy DSi
# Nintendo DS build configuration

TARGET  := ScritchyScratchy
BUILD   := build
SOURCES := source
INCLUDES := include

CFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
OFILES := $(CFILES:.c=.o)

export DEVKITPRO ?= /opt/devkitpro
export DEVKITARM ?= $(DEVKITPRO)/devkitARM

ARCH := -mthumb -mthumb-interwork

CFLAGS := -g -Wall -O2 \
          -mcpu=arm946e-s \
          -mtune=arm946e-s \
          $(ARCH) \
          -I$(INCLUDES) \
          -I$(DEVKITPRO)/libnds/include

LDFLAGS := -specs=ds_arm9.specs -g $(ARCH)

LIBS := -lnds9

include $(DEVKITARM)/ds_rules
