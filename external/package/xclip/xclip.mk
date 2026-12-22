################################################################################
#
# xclip
#
################################################################################

XCLIP_VERSION = 0.13
XCLIP_SITE = $(call github,astrand,xclip,$(XCLIP_VERSION))
XCLIP_LICENSE = GPL-2.0+
XCLIP_LICENSE_FILES = COPYING
XCLIP_AUTORECONF = YES
XCLIP_DEPENDENCIES = \
	xlib_libX11 \
	xlib_libXmu \
	xlib_libXt

XCLIP_CONF_OPTS = \
	--with-x \
	--x-includes="$(STAGING_DIR)/usr/include" \
	--x-libraries="$(STAGING_DIR)/usr/lib"

$(eval $(autotools-package))
