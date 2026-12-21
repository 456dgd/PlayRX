#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
KEPYUR="$ROOT/third_party/kepyur"
WIFI="$KEPYUR/third_party/wifi-sdr"
WIFI_COMMIT=9433c1fcd2052e2ec57e22eac63f133aed3b8262

init_submodule() {
  local parent=$1 relative=$2
  if [ ! -e "$parent/$relative/.git" ]; then
    git -C "$parent" submodule update --init "$relative"
  fi
}

apply_series() {
  local repo=$1
  shift
  local patches=("$@") pending=() scratch patch file checkout_eol identical=true
  scratch=$(mktemp -d /tmp/playrx-deps.XXXXXXXX)
  checkout_eol=$(git -C "$repo" config --get core.autocrlf || printf false)
  if git -C "$repo" ls-files --eol | grep 'w/crlf' >/dev/null; then checkout_eol=true; fi
  # The Windows forks of libusb and devourer already contain their sole
  # patch in HEAD. Never apply the same hunks a second time.
  if (( ${#patches[@]} == 1 )) && git -C "$repo" -c core.autocrlf="$checkout_eol" apply -R --check --quiet "${patches[0]}" 2>/dev/null; then
    rmdir "$scratch"
    printf 'Patch already applied: %s\n' "$repo"
    return
  fi
  git clone --quiet --shared --no-checkout "$repo" "$scratch"
  git -C "$scratch" -c core.autocrlf="$checkout_eol" checkout --quiet --detach HEAD
  for patch in "${patches[@]}"; do
    # Upgrade a previous Play RX checkout in place, including an otherwise
    # patched tree with the whole HDZero patch missing. Compare every affected
    # file against the previous revision before modifying the working copy.
    if [[ $repo == "$KEPYUR" ]]; then
      case "${patch##*/}" in
        kepyur-0010-*) if [[ ! -d "$repo/native/dsp/hdz" ]] && ! grep -q hdz_dsp "$repo/native/CMakeLists.txt"; then
          pending+=("$patch"); continue
        fi ;;
        kepyur-0012-*) if ! grep -qs 'void sync_gap' "$repo/native/dsp/hdz/frontend.h"; then
          pending+=("$patch"); continue
        fi ;;
      esac
    fi
    if ! git -C "$scratch" -c core.autocrlf="$checkout_eol" apply --whitespace=nowarn "$patch"; then
      printf 'Cannot prepare reference files for %s; temporary files kept at %s\n' "$repo" "$scratch" >&2
      return 1
    fi
  done
  while IFS=$'\t' read -r _ _ file; do
    if [[ ! -e "$scratch/$file" && ! -e "$repo/$file" ]]; then continue; fi
    if ! cmp -s "$scratch/$file" "$repo/$file"; then identical=false; fi
  done < <(git -C "$repo" apply --numstat "${patches[@]}")
  case "$scratch" in /tmp/playrx-deps.*) rm -rf -- "$scratch" ;; *) return 1 ;; esac
  if "$identical"; then
    if (( ${#pending[@]} )); then
      for patch in "${pending[@]}"; do
        git -C "$repo" -c core.autocrlf="$checkout_eol" apply --whitespace=nowarn "$patch"
      done
      printf 'Restored local HDZero support: %s\n' "$repo"
      return
    fi
    printf 'Patches already applied: %s\n' "$repo"
    return
  fi
  if [ -n "$(git -C "$repo" status --porcelain --ignore-submodules)" ]; then
    printf 'Patch state differs from a clean or fully patched checkout: %s\nYour files were kept. Review local changes before applying patches manually.\n' "$repo" >&2
    return 1
  fi
  for patch in "${patches[@]}"; do git -C "$repo" -c core.autocrlf="$checkout_eol" apply --whitespace=nowarn "$patch"; done
}

init_submodule "$ROOT" third_party/kepyur
init_submodule "$KEPYUR" third_party/libusb
init_submodule "$KEPYUR" third_party/wifi-sdr
if [ "$(git -C "$WIFI" rev-parse HEAD)" != "$WIFI_COMMIT" ]; then
  if [ -n "$(git -C "$WIFI" status --porcelain --untracked-files=no --ignore-submodules)" ]; then
    printf 'wifi-sdr has local changes; cannot switch its revision safely. Your files were kept.\n' >&2
    exit 1
  fi
  git -C "$WIFI" fetch --no-recurse-submodules origin "$WIFI_COMMIT"
  git -C "$WIFI" checkout --detach "$WIFI_COMMIT"
fi
init_submodule "$WIFI" external/devourer
apply_series "$KEPYUR" "$ROOT"/patches/kepyur-*.patch
apply_series "$WIFI" "$ROOT"/patches/wifi-sdr-*.patch
apply_series "$WIFI/external/devourer" "$ROOT/patches/devourer-0001-windows-usb.patch"
apply_series "$KEPYUR/third_party/libusb" "$ROOT/patches/libusb-0001-winusb-raw-io.patch"
printf 'Play RX dependencies are ready.\n'
