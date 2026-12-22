################################################################################
#
# scrot
#
################################################################################

SCROT_VERSION = 2.0.0
SCROT_SITE = https://github.com/resurrecting-open-source-projects/scrot/releases/download/$(SCROT_VERSION)
SCROT_LICENSE = MIT-feh
SCROT_LICENSE_FILES = COPYING
SCROT_DEPENDENCIES = \
	host-pkgconf \
	imlib2 \
	xlib_libX11 \
	xlib_libXcomposite \
	xlib_libXfixes \
	xlib_libXrandr

SCROT_CONF_OPTS = \
	--with-bash-completion-path=no \
	--with-zsh-completion-path=no

$(eval $(autotools-package))
