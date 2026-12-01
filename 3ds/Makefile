ifeq ($(strip $(DEVKITARM)),)
$(error DEVKITARM is not set)
endif
include $(DEVKITARM)/3ds_rules
TARGET := city_demake
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CXXFLAGS := -O2 -Wall -std=gnu++17 $(ARCH) -I$(DEVKITPRO)/libctru/include
LDFLAGS := -specs=3dsx.specs $(ARCH) -L$(DEVKITPRO)/libctru/lib
all: $(TARGET).3dsx
$(TARGET).elf: source/main.cpp
	$(CXX) $(CXXFLAGS) $< $(LDFLAGS) -lctru -lm -o $@
$(TARGET).3dsx: $(TARGET).elf
	3dsxtool $< $@
