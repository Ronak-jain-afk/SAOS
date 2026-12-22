################################################################################
#
# dmenu
#
################################################################################

DMENU_VERSION = 5.4
DMENU_SITE = https://dl.suckless.org/tools
DMENU_LICENSE = MIT
DMENU_LICENSE_FILES = LICENSE
DMENU_DEPENDENCIES = \
	fontconfig \
	freetype \
	xlib_libX11 \
	xlib_libXft \
	xlib_libXinerama

DMENU_MAKE_OPTS = \
	CC="$(TARGET_CC)" \
	PREFIX=/usr \
	X11INC="$(STAGING_DIR)/usr/include" \
	X11LIB="$(STAGING_DIR)/usr/lib" \
	FREETYPEINC="$(STAGING_DIR)/usr/include/freetype2"

define DMENU_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) $(DMENU_MAKE_OPTS)
endef

define DMENU_INSTALL_TARGET_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) $(DMENU_MAKE_OPTS) \
		DESTDIR="$(TARGET_DIR)" install
endef

$(eval $(generic-package))
