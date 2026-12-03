"""Assert AALU's deliberate divergences from upstream are still in place.

Every place where AALU *changed* upstream's own behaviour (rather than adding files
upstream does not have) is listed in docs/upstream-divergences.md. A merge or re-port that
reverts one of them conflicts with nothing when upstream has not touched the file, so the
revert lands silently. This test is what makes it loud.

Run: python3 test/test_aalu_divergences.py
"""

from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]


def source(relative_path):
    return (ROOT / relative_path).read_text()


def skip_literal(text, index, quote):
    index += 1
    while text[index] != quote:
        index += 2 if text[index] == "\\" else 1
    return index + 1


def is_char_literal(text, index):
    # An apostrophe in prose ("screen's lifetime") has no closing quote on its line; a
    # C++ char literal ('{') always does.
    closing = text.find("'", index + 1)
    line_end = text.find("\n", index)
    return closing != -1 and (line_end == -1 or closing < line_end)


def block(text, signature):
    """The brace-balanced body that follows the first occurrence of `signature`.

    Comments and literals are skipped so that prose braces and apostrophes cannot
    unbalance the count.
    """
    start = text.index(signature)
    index = text.index("{", start)
    depth = 0
    while index < len(text):
        char = text[index]
        if text[index:index + 2] == "//":
            index = text.index("\n", index)
            continue
        if text[index:index + 2] == "/*":
            index = text.index("*/", index) + 2
            continue
        if char == '"':
            index = skip_literal(text, index, '"')
            continue
        if char == "'" and is_char_literal(text, index):
            index = skip_literal(text, index, "'")
            continue
        if char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return text[start:index + 1]
        index += 1
    raise AssertionError(f"unbalanced braces after {signature!r}")


def require(claim, text, *needles):
    for needle in needles:
        assert needle in text, f"{claim}: missing {needle!r} (see docs/upstream-divergences.md)"


def forbid(claim, text, *needles):
    for needle in needles:
        assert needle not in text, f"{claim}: {needle!r} is back (see docs/upstream-divergences.md)"


def check_opds_row_is_listed_in_the_wi_fi_menu_unconditionally():
    claim = "OPDS: the Wi-Fi menu lists the row unconditionally"
    network = source("src/activities/network/NetworkModeSelectionActivity.cpp")
    rows = block(network, "constexpr ModeRow MODE_ROWS[] = {")
    require(claim, rows, "NetworkMode::OPDS_BROWSER")
    constructor = block(network, "NetworkModeSelectionActivity::NetworkModeSelectionActivity(")
    forbid(claim, constructor, "NetworkMode::OPDS_BROWSER", "continue", "hasServers")

    home = source("src/activities/home/HomeActivity.h")
    slot = block(home, "HomeMenuItem slotItem() const")
    require(claim, slot, "HomeMenuItem::PLUGINS", "HomeMenuItem::NONE")
    forbid(claim, slot, "OPDS_BROWSER")

    # Both names are the removed upstream-side rule: either one returning means the row moved
    # back to the home Plugins slot.
    for path in ("src/activities/network/NetworkModeSelectionActivity.cpp",
                 "src/activities/home/HomeActivity.h",
                 "src/activities/home/HomeActivity.cpp"):
        forbid(claim, source(path), "opdsOnHome", "hasOpdsServers")


def check_library_entry_opens_the_aalu_bookshelf():
    claim = "Library entry opens the AALU bookshelf"
    manager = source("src/activities/ActivityManager.cpp")
    entry = block(manager, "void ActivityManager::goToLibrary()")
    require(claim, entry, "makeUniqueNoThrow<BookshelfActivity>")
    # The comment above the call names upstream's activity as the unreferenced fallback.
    forbid(claim, entry, "makeUniqueNoThrow<LibraryListActivity>")


def check_theme_vocabulary_and_default():
    claim = "UI themes keep upstream's indices, append AALU's, and default to AALU"
    settings = source("src/CrossPointSettings.h")
    themes = block(settings, "enum UI_THEME {")
    require(claim, themes, "CLASSIC = 0", "LYRA = 1", "LYRA_3_COVERS = 2", "ROUNDEDRAFF = 3", "COVER_GRID = 4",
            "AALU = 5", "AALU_CAROUSEL = 6")
    require(claim, settings, "uint8_t uiTheme = AALU;")

    settings_list = source("src/SettingsList.h")
    values = block(settings_list, "inline std::vector<StrId> homeThemeValues()")
    require(claim, values, "StrId::STR_THEME_COVER_GRID", "StrId::STR_THEME_AALU", "StrId::STR_THEME_AALU_CAROUSEL")
    forbid(claim, values, "supportsCoverGrid")


def check_the_updater_tracks_aalu_releases():
    claim = "the OTA updater reads AALU releases and AALU asset names"
    updater = source("src/network/OtaUpdater.cpp")
    require(claim, updater, "https://api.github.com/repos/dawsonfi/aalu/releases/latest",
            "ota_release::buildAssetName", "AALU_VERSION")
    forbid(claim, updater, "crosspoint-reader/crosspoint-reader", "crosspoint-%s%s.bin")


def check_menus_draw_icons_and_the_home_wordmark():
    claim = "home menus draw row icons and the AALU wordmark"
    base_theme = block(source("src/components/themes/BaseTheme.cpp"), "void BaseTheme::drawButtonMenu(")
    require(claim, base_theme, "rowIcon", "drawIcon")
    cover_grid = block(source("src/components/CoverGridHomeUi.cpp"), "void CoverGridHomeUi::drawHeaderBand()")
    require(claim, cover_grid, "drawHomeBrand")


def check_the_firmware_reports_itself_as_aalu():
    claim = "the version AALU shows and reports is AALU's"
    for path in ("src/activities/boot_sleep/BootActivity.cpp",
                 "src/activities/settings/AboutActivity.cpp",
                 "src/activities/settings/SettingsListActivity.cpp",
                 "src/activities/settings/OtaUpdateActivity.cpp",
                 "src/activities/plugins/PluginCatalogActivity.cpp",
                 "src/network/CrossPointWebServer.cpp",
                 "src/network/OtaUpdater.cpp",
                 "src/network/HttpDownloader.cpp",
                 "lib/hal/HalSystem.cpp"):
        require(f"{claim} in {path}", source(path), "AALU_VERSION")


CHECKS = [
    check_opds_row_is_listed_in_the_wi_fi_menu_unconditionally,
    check_library_entry_opens_the_aalu_bookshelf,
    check_theme_vocabulary_and_default,
    check_the_updater_tracks_aalu_releases,
    check_menus_draw_icons_and_the_home_wordmark,
    check_the_firmware_reports_itself_as_aalu,
]


def main():
    for check in CHECKS:
        check()
    print(f"{len(CHECKS)} divergence guards passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
