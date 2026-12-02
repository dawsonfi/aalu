#!/bin/sh
# Simulator device profile table and picker.
#
# The profile names are the values accepted by `make sim DEVICE=<name>`; each
# maps to the PlatformIO env that builds it. The env's SIMULATOR_DEVICE_* /
# SIMULATOR_DISPLAY_* pair comes straight from the simulator package's
# sample-platformio-macos.ini, which is the authoritative mapping.
#
# Every entry here must have a matching FREEINK_DEVICE_* in our platformio.ini:
# a profile the firmware has no device for cannot build.
#
#   sim_profiles.sh list [--all]  name<TAB>description, one per device; --all also
#                                 lists the controller and capability variants
#   sim_profiles.sh env [NAME]    PlatformIO env for NAME (default profile if empty)
#   sim_profiles.sh default       name of the profile used when DEVICE is empty
#   sim_profiles.sh menu          interactive picker on stdout; refuses when
#                                 there is no terminal to ask on
#   sim_profiles.sh resolve [NAME]  profile to build: NAME if given, else a pick
#                                 when interactive, else the default
#
# SIM_TTY=1 states that the invoking shell had a terminal on both its stdin and
# its stdout. The Makefile sets it because a recipe's command substitution
# hands this script a pipe on stdout, where `[ -t 1 ]` is always false; a caller
# that runs the script directly gets the real test instead.

set -eu

DEFAULT_PROFILE=x4

profiles() {
  cat <<'EOF'
x4	Xteink X4 - 800x480 SSD1677, buttons (default)
x4_uc8179	Xteink X4 - 800x480 UC8179, buttons
x4_uc8279	Xteink X4 - 800x480 UC8279, buttons
x3	Xteink X3 - 792x528 UC8253, buttons
x3_uc8279	Xteink X3 - 792x528 UC8279d, buttons
x4_pro	Xteink X4 Pro - 800x480 SSD1677, GT911 touch, Home key, frontlight
x4_pro_uc8179	Xteink X4 Pro - 800x480 UC8179, GT911 touch, Home key, frontlight
x4_pro_uc8279	Xteink X4 Pro - 800x480 UC8279, GT911 touch (pending physical validation)
x4_classic	Xteink X4 Classic - 800x480 SSD1677, buttons only, RTC, tilt
x4_classic_uc8179	Xteink X4 Classic - 800x480 UC8179, buttons only, RTC, tilt
x4_classic_uc8279	Xteink X4 Classic - 800x480 UC8279, buttons only, RTC, tilt
sticky	Seeed Sticky - 800x480 SSD1677, GT911 touch, no Home key, frontlight
papermono	M5Stack PaperMono - 800x480 SSD1677, FT6336U touch, one frontlight channel
metalio_eink4	Metalio E-Ink 4 - 800x480 SSD1677, CST816S touch, cover Home key, no frontlight
eego_a4	EEGO Reader A4 - 768x552 UC8279C, GSLX680 touch, I2C frontlight
eego_a4_no_frontlight	EEGO Reader A4 - 768x552 UC8279C, GSLX680 touch, lightless
picco	BOOX Picco - 800x480 SSD1677/SSD2677, TMA525C touch, slide switch, frontlight
EOF
}

env_for() {
  case "$1" in
    x4) echo simulator ;;
    x4_uc8179 | x4_uc8279 | x3 | x3_uc8279 | x4_pro | x4_pro_uc8179 | x4_pro_uc8279) echo "simulator_$1" ;;
    x4_classic | x4_classic_uc8179 | x4_classic_uc8279 | sticky | papermono) echo "simulator_$1" ;;
    metalio_eink4 | eego_a4 | eego_a4_no_frontlight | picco) echo "simulator_$1" ;;
    *) return 1 ;;
  esac
}

unsupported_reason() {
  case "$1" in
    metalio_eink4_plus)
      echo "the framework has no FREEINK_DEVICE_METALIO_EINK4_PLUS, so there is nothing to build"
      ;;
    onepage)
      echo "the simulator package ships no OnePage profile"
      ;;
    *) return 1 ;;
  esac
}

die_unknown() {
  echo "unknown simulator profile: $1" >&2
  if reason=$(unsupported_reason "$1"); then
    echo "  $reason" >&2
  fi
  echo "profile must be one of:" >&2
  list >&2
  exit 2
}

list() {
  if [ "${1:-}" = "--all" ]; then
    profiles | cut -f1,2
    return
  fi
  profiles | awk -F'\t' '$1 !~ /_uc[0-9]+$/ && $1 !~ /_no_frontlight$/ { print $1 "\t" $2 }'
}

interactive() {
  if [ -n "${SIM_TTY:-}" ]; then
    [ "$SIM_TTY" = 1 ]
  else
    [ -t 0 ] && [ -t 1 ]
  fi
}

resolve() {
  name=${1:-}
  if [ -n "$name" ]; then
    env_for "$name" >/dev/null || die_unknown "$name"
    printf '%s\n' "$name"
    return 0
  fi
  if [ "${SIM_NO_PROMPT:-}" = 1 ] || ! interactive; then
    printf '%s\n' "$DEFAULT_PROFILE"
    return 0
  fi
  menu
}

menu() {
  if ! interactive; then
    echo "sim_profiles.sh: no terminal for the profile picker" >&2
    echo "  run it at a terminal, or name a profile: make sim DEVICE=<name> (make sim-list)" >&2
    exit 2
  fi

  if command -v fzf >/dev/null 2>&1; then
    choice=$(list | fzf --prompt='simulator device> ' --height=50% --reverse)
    [ -n "$choice" ] || exit 1
    printf '%s\n' "$choice" | cut -f1
    return
  fi

  n=1
  while IFS="$(printf '\t')" read -r name description; do
    printf '%2d) %-24s %s\n' "$n" "$name" "$description" >&2
    n=$((n + 1))
  done <<EOF
$(list)
EOF
  printf 'device> ' >&2
  read -r answer || exit 1
  case "$answer" in
    '' | *[!0-9]*) die_unknown "$answer" ;;
  esac
  name=$(list | sed -n "${answer}p" | cut -f1)
  [ -n "$name" ] || die_unknown "$answer"
  printf '%s\n' "$name"
}

command=${1:-list}
case "$command" in
  list) list "${2:-}" ;;
  default) echo "$DEFAULT_PROFILE" ;;
  env)
    name=${2:-$DEFAULT_PROFILE}
    [ -n "$name" ] || name=$DEFAULT_PROFILE
    env_for "$name" || die_unknown "$name"
    ;;
  menu) menu ;;
  resolve) resolve "${2:-}" ;;
  *) die_unknown "$command" ;;
esac
