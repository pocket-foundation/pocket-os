# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libsmb2: SMB2/3 client library (C, LGPL-2.1+), for pocket-netfs
#
################################################################################

LIBSMB2_VERSION = 6.2
LIBSMB2_SOURCE = libsmb2-$(LIBSMB2_VERSION).tar.gz
LIBSMB2_SITE = https://github.com/sahlberg/libsmb2/archive/refs/tags
LIBSMB2_LICENSE = LGPL-2.1+
LIBSMB2_LICENSE_FILES = COPYING LICENCE-LGPL-2.1.txt
LIBSMB2_INSTALL_STAGING = YES
# No Kerberos / GSSAPI: NTLMSSP covers home NAS, Windows and macOS sharing.
LIBSMB2_CONF_OPTS = \
	-DENABLE_LIBKRB5=OFF \
	-DENABLE_GSSAPI=OFF \
	-DENABLE_EXAMPLES=OFF \
	-DBUILD_SHARED_LIBS=ON

$(eval $(cmake-package))
