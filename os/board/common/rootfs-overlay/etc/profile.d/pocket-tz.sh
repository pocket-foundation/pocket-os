# SPDX-License-Identifier: AGPL-3.0-only
# PocketOS time zone for login shells (docs/date-time.md): the UI writes the
# POSIX TZ string picked in settings -> date & time.
[ -r /mnt/SD1/.pocketos/TZ ] && TZ=$(cat /mnt/SD1/.pocketos/TZ) && export TZ
