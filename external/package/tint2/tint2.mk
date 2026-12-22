################################################################################
#
# tint2
#
################################################################################

TINT2_VERSION = 17.0.2
TINT2_SOURCE = tint2-$(TINT2_VERSION).tar.gz
TINT2_SITE = https://gitlab.com/o9000/tint2/-/archive/$(TINT2_VERSION)
TINT2_LICENSE = GPL-2.0
TINT2_LICENSE_FILES = COPYING
TINT2_DEPENDENCIES = \
	host-pkgconf \
	cairo \
	imlib2 \
	libglib2 \
	pango \
	xlib_libX11 \
	xlib_libXcomposite \
	xlib_libXdamage \
	xlib_libXext \
	xlib_libXinerama \
	xlib_libXrandr \
	xlib_libXrender

TINT2_CONF_OPTS = \
	-DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
	-DENABLE_TINT2CONF=OFF \
	-DENABLE_EXTRA_THEMES=OFF \
	-DENABLE_BACKTRACE=OFF

ifeq ($(BR2_PACKAGE_LIBRSVG),y)
TINT2_DEPENDENCIES += librsvg
TINT2_CONF_OPTS += -DENABLE_RSVG=ON
else
TINT2_CONF_OPTS += -DENABLE_RSVG=OFF
endif

ifeq ($(BR2_PACKAGE_STARTUP_NOTIFICATION),y)
TINT2_DEPENDENCIES += startup-notification
TINT2_CONF_OPTS += -DENABLE_SN=ON
else
TINT2_CONF_OPTS += -DENABLE_SN=OFF
endif

$(eval $(cmake-package))
