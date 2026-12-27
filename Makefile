
# Scritchy Scratchy DSi

TARGET := ScritchyScratchy
BUILD := build

SOURCES := source
INCLUDES := include
DATA := assets

ARCH := -mthumb -mthumb-interwork

CFLAGS := -g -Wall -O2 \
          -mcpu=arm946e-s \
          -mtune=arm946e-s \
          $(ARCH)

CXXFLAGS := $(CFLAGS)

ASFLAGS := -g $(ARCH)

LDFLAGS := -specs=ds_arm9.specs -g $(ARCH)

LIBS := -lnds9

include $(DEVKITPRO)/devkitARM/ds_rules
