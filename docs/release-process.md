# Release Process (private dev repo → public release repo)

- **Private:** `tonywei92/pocket-os-dev` (this repo's `origin`): full history, branches, work in progress, vendor blobs.
- **Public:** `pocket-foundation/pocket-os` (one repo since 2026-12-26, `pocket-os-releases` was renamed to it): one commit per release, tagged `vX.Y.Z`. Its front page is `docs/releases-repo/` (user guide, pictures, `install.sh`); this README is `BUILDING.md` there.
- **Releases, same repo:** the packages (GitHub releases `vX.Y.Z`) and one signed file per device, `stable/<device>.json`. Handhelds check only that file (`docs/ota-architecture.md` §3.2).

## Steps

1. Bump `VERSION` and `os/board/common/rootfs-overlay/etc/pocketos/version` together (`build-update.sh` stops when they differ), commit everything in the private repo, and build: `./scripts/build-image.sh`.
2. Collect third-party sources and licences (Linux, U-Boot, BusyBox, cores, ...): run `make legal-info` in the Buildroot output inside the builder container. A missing archive in `build/dl` stops it: fetch it from `https://sources.buildroot.net/<package>/` and compare with the package's `.hash`. It writes `output/legal-info/`; tar it as `pocketos-<version>-legal-info.tar`.
3. `./scripts/publish-release.sh`: exports the committed tree (`git archive HEAD`) to `build/public-repo`, minus `device/brick-pro-vendor/` and desktop binaries, then commits and tags `vX.Y.Z`. Review it, then rerun with `--push` (or push by hand as the script prints).
4. Optional, for game art: `ART_INDEX=1 ./scripts/publish-release.sh` (or `scripts/build-art-index.py` alone; set `GITHUB_TOKEN` to list every system, about 4 API requests each) writes `build/art-index/art-index-<repo>.tsv.gz`. Upload them with the release: devices fetch `releases/latest/download/art-index-<repo>.tsv.gz` instead of the rate-limited GitHub API (`docs/ux/scraper.md` §6.5). The arcade name list is committed (`scripts/build-arcade-names.py` refreshes it from libretro-database, CC BY-SA 4.0).
5. Write `docs/release-notes/<version>.txt` (one line per "what's new" entry).
6. Install the finished package on a real handheld and look at it: `scripts/release-check.sh --package=<file>` asks and keeps the answers (`docs/release-checks/`). Without them `--push` refuses. When the owner decides to publish without them: `--unchecked="<who decided, what was seen>"`, only on their own words; it is kept as not checked.
7. `scripts/publish-update.sh [--device=<device>]`: makes and shows the signed release file, publishes nothing. With `--push` it uploads the package to `pocket-os-releases`, downloads it again to compare, and only then switches that device to it. Run it once per device that gets this version.
8. Add the SD image to the same GitHub release by hand. **Sources of others (user decision 2026-12-27: not beside the image):** `scripts/make-sources-archive.sh` packs what `make legal-info` collected; it goes to a release of the same version in `pocket-foundation/pocket-os-sources`. `python3 scripts/make-sources-list.py <legal-info> <version> > docs/releases-repo/SOURCES.md` writes the public list. The five projects we patch are forks in `pocket-foundation` (ppsspp, flycast, FBNeo, FFmpeg, SDL): add a branch `pocketos-<version>` at the upstream version, one commit per patch, when a patch changed. The patch files in `os/` stay what the build uses. The image goes up as `pocketos-<device>-<version>.img.gz` with a `SHA256SUMS` file: `install.sh` reads both, every computer can unpack `.gz`, and Etcher and Raspberry Pi Imager read it as it is (GitHub takes files up to 2 GB, the plain image is 2.4 GB). Test the installer: `scripts/test-install.sh`.

**Only one device:** bump `VERSION`, build and publish for that device only. **Bad release:** `scripts/publish-update.sh --device=<device> --package=<the older package> --push`; then fix it under a new version number (a published package is never replaced; the one exception was 1.0.0 on 2026-12-27, before anyone was told about it).

**Console icons:** they ship in public releases (user decision 2026-12-26, told that PlayStation, PSP, Dreamcast, Neo Geo and MAME show the brand's own logo). **Before the first public release:** the keys in `os/secrets/` need an offline copy.

## Rules

- **Source for every build you give out.** `pocket-inputd` (GPL-3.0), Linux, U-Boot, BusyBox and the GPL cores must come with their source, and FBNeo requires changes to be public. A supporter test build counts: give its supporters the source (step 3 output and legal-info) when they get the build, and publish it when the build becomes a free release.
- **Vendor kernel and U-Boot (decision 2026-12-06):** PocketOS ships TrimUI's unmodified `kernel.bin`, U-Boot (`boot_package.fex`) and `tui_emmc.ko`, the same position as Knulli and MustardOS. TrimUI has published no source for them; Knulli's own Brick page says so. `NOTICE` states this; copy that paragraph into each release's notes. If TrimUI ever releases the source, add it to the release bundle.
- **Vendor blobs** (`device/brick-pro-vendor/`, `REDISTRIBUTE=NO` in source form) stay private; the image carries the built files and `NOTICE` records where they come from.
- Donations and supporter builds follow README → *Support PocketOS* (see `docs/libretro-cores.md#licences`).
