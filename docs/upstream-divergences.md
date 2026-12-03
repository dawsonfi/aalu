# AALU's divergences from upstream

AALU is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) and
merges `upstream/develop` periodically. Most of what AALU adds is new files — themes, the bookshelf,
the carousel, the device matrix. A merge cannot silently lose those: they either survive or conflict
visibly.

This file records the other kind: the places where AALU **changed upstream's own behaviour** in a
file both sides own. When upstream has not touched such a file, a merge takes AALU's version without
a conflict, and so takes a reverted version the same way. The `e7618062` merge (`upstream/develop`
through `d4bc4868`) is the example: it came in with zero conflicts and left every entry below in
place only because none of those eight upstream commits edited these files.

`test/test_aalu_divergences.py` asserts each entry that has a site to assert, so a revert turns CI
red instead of changing behaviour quietly. Adding or removing a divergence means updating this list
and the test in the same commit.

## The list

| # | Divergence | Sites | Upstream | AALU | Guard |
| --- | --- | --- | --- | --- | --- |
| 1 | OPDS is listed in the Wi-Fi menu, unconditionally | `src/activities/network/NetworkModeSelectionActivity.cpp`, `src/activities/home/HomeActivity.h` | `opdsOnHome = !pluginsEnabled && OPDS_STORE.hasServers()`; skips the Wi-Fi row while OPDS holds the home Plugins slot (`NetworkModeSelectionActivity.cpp:38,42`, PR #4216) | `MODE_ROWS` lists `NetworkMode::OPDS_BROWSER` with no condition; `slotItem()` returns `PLUGINS` only when plugins are enabled, otherwise `NONE` | `test_aalu_divergences.py` (source assertion) |
| 2 | The Library entry opens the AALU bookshelf | `src/activities/ActivityManager.cpp` (`goToLibrary`) | `LibraryListActivity` — the indexed title/author list | `BookshelfActivity` — the cover shelf with series stacks. `LibraryListActivity` stays compiled but unreferenced | `test_aalu_divergences.py` (source assertion) |
| 3 | Theme vocabulary, indices and default | `src/CrossPointSettings.h`, `src/SettingsList.h`, `src/CrossPointSettings.cpp` | `UI_THEME` is `CLASSIC`…`COVER_GRID` (0–4), default `LYRA`; the picker hides Cover Grid on boards without PSRAM | AALU's values are appended (`AALU = 5`, `AALU_CAROUSEL = 6`, default `AALU`); the picker always offers all seven, and `uiTheme` is clamped above the label table so the retired index 7 survives until `ThemeMigration` maps it | `test_aalu_divergences.py` (source assertion); `test/theme_migration/` covers the migration itself |
| 4 | OTA reads AALU's releases | `src/network/OtaUpdater.cpp` | `crosspoint-reader/crosspoint-reader` releases, asset `crosspoint-<tag>-<suffix>.bin` | `dawsonfi/aalu` releases, asset built by `ota_release::buildAssetName` (`aalu-<version>-<device>.bin`), comparison against `AALU_VERSION` | `test_aalu_divergences.py` (source assertion); `test/ota_release_asset/` covers the asset name |
| 5 | A description is a blurb, not a label | `lib/Epub/Epub/parsers/ContentOpfParser.cpp` | every metadata field, description included, is clamped to `MAX_METADATA_TEXT` (512 B) and read only from `<dc:description>` | description is clamped to `MAX_DESCRIPTION_TEXT` (4096 B, labels stay at 512) and also read from `<meta property="dcterms:description">` and `<meta name="calibre:description" content=…>` | `test/content_opf_parser/` (`KeepsADescriptionLongerThanTheMetadataCap`, `ClampsARunawayDescriptionAtItsOwnLimit`, the two carrier tests) |
| 6 | Home menus carry icons | `src/components/themes/BaseTheme.cpp` (`drawButtonMenu`) | draws the row's label only, and centres it in the tile | draws the row's `UIIcon` at 32 px and keeps the label clear of it, so Classic, Lyra and AALU show the same icon set as Cover Grid | `test_aalu_divergences.py` (source assertion); the local rects are covered by `test/aalu_flat_layout/` and `test/aalu_carousel_layout/` |
| 7 | The AALU wordmark sits in the home band | `src/components/themes/BaseTheme.cpp` (`drawHomeBrand`), `src/components/CoverGridHomeUi.cpp` (`drawHeaderBand`) | the home band is the clock/battery strip, centre free | the centre of the band carries the AALU wordmark, in upstream's Cover Grid home as well as in AALU's | `test_aalu_divergences.py` (source assertion) |
| 8 | The firmware reports itself as AALU | boot screen, Settings header, About, the updater's current version, the plugin `{firmware_version}`, `/api/status`, the HTTP user agent, the crash report | `CROSSPOINT_VERSION` (upstream's `[crosspoint] version = 2.1.0`) | `AALU_VERSION` (`[aalu] version`), the one number the firmware shows or reports; `CROSSPOINT_VERSION` survives only in the dev-build log line in `src/main.cpp` | `test_aalu_divergences.py` (source assertion) |

## Not guarded here

These diverge too, but a revert of one conflicts visibly rather than landing quietly, so a guard
would only add a false failure surface:

- `.github/workflows/release.yml` — AALU's version-bump-triggered nine-asset release replaces
  upstream's `release: published` job outright.
- `platformio.ini` — AALU's simulator profiles, per-device USB strings and `-DAALU_VERSION` share
  a file with upstream's env and flag set; every upstream edit lands next to ours.
- `README.md` and `USER_GUIDE.md` — AALU's own text.

## Working on a merge or re-port

1. Read this list before resolving anything, and re-read it after the merge is committed.
2. `python3 test/test_aalu_divergences.py` — it runs in CI under `ctest`, so a green `ctest` means
   no entry here moved.
3. If upstream has genuinely superseded an entry (its own unreachable-OPDS row, its own description
   reader), delete the entry, the guard and this row together, and say so in the commit message.
