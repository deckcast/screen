################################################################################
#
# deckcast-screen
#
################################################################################

# The package builds this repository, and not a release.
DECKCAST_SCREEN_SITE = $(BR2_EXTERNAL_DECKCAST_SCREEN_PATH)/..
DECKCAST_SCREEN_SITE_METHOD = local
DECKCAST_SCREEN_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --exclude /build --exclude /system --exclude /docs
DECKCAST_SCREEN_LICENSE = GPL-3.0-or-later
DECKCAST_SCREEN_LICENSE_FILES = LICENSE
DECKCAST_SCREEN_SUPPORTS_IN_SOURCE_BUILD = NO
DECKCAST_SCREEN_DEPENDENCIES = \
	ffmpeg freetype harfbuzz host-pkgconf json-for-modern-cpp libcurl libdrm openssl xxhash

# Core downloads the small libraries that Buildroot does not have, each with a fixed version.
DECKCAST_SCREEN_CONF_OPTS = \
	-DCMAKE_BUILD_TYPE=Release \
	-DBUILD_SHARED_LIBS=OFF \
	-DDC_FETCH_DEPS=ON \
	-DDC_UI_BACKEND=none \
	-DSCREEN_WITH_DISPLAY=ON \
	-DSCREEN_BUILD_TESTS=OFF \
	-DSCREEN_BUILD_BENCHMARKS=OFF

define DECKCAST_SCREEN_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(DECKCAST_SCREEN_BUILDDIR)/app/deckcast-screen $(TARGET_DIR)/usr/bin/deckcast-screen
endef

$(eval $(cmake-package))
