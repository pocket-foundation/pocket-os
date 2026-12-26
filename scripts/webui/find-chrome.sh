# SPDX-License-Identifier: AGPL-3.0-only
# Sourced by the tests that need a browser: sets CHROME to a Chrome or Chromium, "" when there is none.
if [ -z "${CHROME:-}" ] || [ ! -x "$CHROME" ]; then
  CHROME=""
  for c in "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" "/Applications/Chromium.app/Contents/MacOS/Chromium" google-chrome google-chrome-stable chromium chromium-browser; do
    if p="$(command -v "$c" 2>/dev/null)"; then CHROME="$p"; break; fi
  done
fi
