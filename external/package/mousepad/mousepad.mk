################################################################################
#
# mousepad
#
################################################################################

MOUSEPAD_VERSION_MAJOR = 0.5
MOUSEPAD_VERSION = $(MOUSEPAD_VERSION_MAJOR).10
MOUSEPAD_SOURCE = mousepad-$(MOUSEPAD_VERSION).tar.bz2
MOUSEPAD_SITE = https://archive.xfce.org/src/apps/mousepad/$(MOUSEPAD_VERSION_MAJOR)
MOUSEPAD_LICENSE = GPL-2.0+
MOUSEPAD_LICENSE_FILES = COPYING
MOUSEPAD_DEPENDENCIES = \
	host-intltool \
	host-pkgconf \
	gtksourceview4 \
	libglib2 \
	libgtk3 \
	$(TARGET_NLS_DEPENDENCIES)

MOUSEPAD_CONF_ENV = LIBS=$(TARGET_NLS_LIBS)
MOUSEPAD_CONF_OPTS = \
	--enable-gtksourceview4 \
	--enable-keyfile-settings \
	--disable-plugin-gspell \
	--disable-plugin-shortcuts \
	--disable-debug

$(eval $(autotools-package))
