#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Export the committed source of a release from the private repo
# (tonywei92/pocket-os-dev) to the public repo (pocket-foundation/pocket-os) as one
# commit tagged v<VERSION>. See docs/release-process.md.
#
#   scripts/publish-release.sh            stage + commit + tag locally, no push
#   scripts/publish-release.sh --push     ...and push the commit and tag
#   scripts/publish-release.sh --no-tag [--push]   the source only, before the release is ready
#   ART_INDEX=1 scripts/publish-release.sh   also build the game art lists
#                                         (build/art-index/art-index-*.tsv.gz, needs
#                                         network; set GITHUB_TOKEN for all systems)
#
# Only committed files are exported (git archive HEAD), minus PUBLIC_EXCLUDE.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PUBLIC_URL="${PUBLIC_URL:-https://github.com/pocket-foundation/pocket-os.git}"
PUBLIC_DIR="${PUBLIC_DIR:-${ROOT_DIR}/build/public-repo}"
VERSION="$(tr -d '[:space:]' < "${ROOT_DIR}/VERSION")"
TAG="v${VERSION}"
PUSH=0; TAGGED=1
for a in "$@"; do case "$a" in --push) PUSH=1 ;; --no-tag) TAGGED=0 ;; *) sed -n '8,14p' "$0"; exit 1 ;; esac; done
ART_INDEX="${ART_INDEX:-0}"

# Never published: vendor blobs marked REDISTRIBUTE=NO in source form (the
# built image still carries them; NOTICE says where they come from), the
# working notes (home network, open decisions), and desktop build outputs.
PUBLIC_EXCLUDE=(
    device/brick-pro-vendor
    docs/handoff.md
    docs/backlog.md
    handover.md
    docs/portmaster-mock.html   # pictures of PortMaster and the art of its ports
    frontend/pocketos-ui
    daemons/pocket-inputd/pocket-inputd
    daemons/pocket-musicd/pocket-musicd
)

cd "${ROOT_DIR}"
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
    echo "[PocketOS] ERROR: uncommitted changes; commit them first (only committed files are published)." >&2
    exit 1
fi
SRC_COMMIT="$(git rev-parse --short HEAD)"

if [ ! -d "${PUBLIC_DIR}/.git" ]; then
    mkdir -p "$(dirname "${PUBLIC_DIR}")"
    git clone "${PUBLIC_URL}" "${PUBLIC_DIR}" 2>/dev/null || {
        git init -q -b main "${PUBLIC_DIR}"
        git -C "${PUBLIC_DIR}" remote add origin "${PUBLIC_URL}"
    }
fi
# The public commits carry no private mail address.
git -C "${PUBLIC_DIR}" config user.name "${PUBLIC_NAME:-tonywei92}"
git -C "${PUBLIC_DIR}" config user.email "${PUBLIC_MAIL:-20355806+tonywei92@users.noreply.github.com}"
if [ "${TAGGED}" = 1 ] && git -C "${PUBLIC_DIR}" rev-parse -q --verify "refs/tags/${TAG}" >/dev/null; then
    echo "[PocketOS] ERROR: ${TAG} already exists in the public repo; bump VERSION first." >&2
    exit 1
fi

# Start from what is public now: publish-update.sh commits stable/ there by itself.
if git -C "${PUBLIC_DIR}" fetch -q origin main 2>/dev/null; then git -C "${PUBLIC_DIR}" reset -q --hard origin/main; fi

# Replace the public tree with this release's tree (keep its .git and the update files in stable/).
find "${PUBLIC_DIR}" -mindepth 1 -maxdepth 1 ! -name .git ! -name stable -exec rm -rf {} +
git archive --format=tar HEAD | tar -xf - -C "${PUBLIC_DIR}"
for p in "${PUBLIC_EXCLUDE[@]}"; do rm -rf "${PUBLIC_DIR:?}/${p}"; done
# The front page is for people who want to use it; the developer README becomes BUILDING.md.
mv "${PUBLIC_DIR}/README.md" "${PUBLIC_DIR}/BUILDING.md"
cp -R "${PUBLIC_DIR}/docs/releases-repo/." "${PUBLIC_DIR}/"
rm -rf "${PUBLIC_DIR}/docs/releases-repo"

cd "${PUBLIC_DIR}"
git add -A
if git diff --cached --quiet; then
    echo "[PocketOS] Public tree unchanged; tagging only."
else
    git commit -q -m "PocketOS ${TAG}"
fi
[ "${TAGGED}" = 0 ] || git tag -a "${TAG}" -m "PocketOS ${TAG} (source ${SRC_COMMIT})"
echo "[PocketOS] Public repo staged at ${PUBLIC_DIR}: ${TAG} from private ${SRC_COMMIT}"

if [ "${PUSH}" -eq 1 ]; then
    git push origin HEAD:main
    [ "${TAGGED}" = 0 ] || git push origin "${TAG}"
    echo "[PocketOS] Pushed ${TAG} to ${PUBLIC_URL}"
else
    echo "[PocketOS] Not pushed. Review it, then: git -C ${PUBLIC_DIR} push origin HEAD:main && git -C ${PUBLIC_DIR} push origin ${TAG}"
fi
ART_NOTE=""
if [ "${ART_INDEX}" = "1" ]; then
    # Game art lists (docs/ux/scraper.md §6.5): devices download these instead of
    # calling the rate-limited GitHub API. Optional; old assets keep working.
    if python3 "${ROOT_DIR}/scripts/build-art-index.py" --out "${ROOT_DIR}/build/art-index"; then
        ART_NOTE="  build/art-index/art-index-*.tsv.gz (game art lists)"
    else
        echo "[PocketOS] WARNING: some art lists failed; upload the ones that were built or rerun later." >&2
        ART_NOTE="  build/art-index/art-index-*.tsv.gz (partial: rerun scripts/build-art-index.py)"
    fi
fi
cat <<EOF
[PocketOS] Then publish the build per device: scripts/publish-update.sh [--device=...] (docs/release-process.md),
add the SD image to that release, and the sources of others to pocket-os-sources (step 8).
${ART_NOTE}
EOF
