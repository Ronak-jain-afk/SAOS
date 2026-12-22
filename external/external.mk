# Custom Buildroot external makefile rules for MYOS

include $(sort $(wildcard $(BR2_EXTERNAL_MYOS_PATH)/package/*/*.mk))
