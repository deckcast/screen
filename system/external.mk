# The packages of the image that Buildroot does not have.
include $(sort $(wildcard $(BR2_EXTERNAL_DECKCAST_SCREEN_PATH)/package/*/*.mk))
