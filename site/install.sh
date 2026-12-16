#!/usr/bin/env bash

main() (
  set -euo pipefail

  if [[ $(uname -s) != Darwin ]]; then
    printf 'The Syrene installer requires macOS.\n' >&2
    exit 1
  fi

  temp_dir=$(mktemp -d)
  trap 'rm -rf "$temp_dir"' EXIT
  trap 'exit 130' INT
  trap 'exit 143' TERM

  printf 'Downloading Syrene for macOS…\n'
  curl -fL 'https://github.com/xandertaylorx/syrene/releases/latest/download/Syrene-macOS.zip' -o "$temp_dir/Syrene-macOS.zip"
  ditto -x -k "$temp_dir/Syrene-macOS.zip" "$temp_dir/unpacked"

  component= vst3= app=
  find "$temp_dir/unpacked" -type d \( -name __MACOSX -prune -o \
    \( -name Syrene.component -o -name Syrene.vst3 -o -name Syrene.app \) -prune -print0 \) > "$temp_dir/bundles"
  while IFS= read -r -d '' bundle; do
    case ${bundle##*/} in
      Syrene.component) component=$bundle ;;
      Syrene.vst3) vst3=$bundle ;;
      Syrene.app) app=$bundle ;;
    esac
  done < "$temp_dir/bundles"

  if [[ -z $component || -z $vst3 || -z $app ]]; then
    printf 'Installation stopped. The release zip must contain Syrene.component, Syrene.vst3 and Syrene.app.\n' >&2
    exit 1
  fi

  system_plugins=/Library/Audio/Plug-Ins
  if [[ -d $system_plugins ]]; then
    while IFS= read -r -d '' bundle; do
      printf 'Warning: A system-wide Syrene copy is still installed at %s\n' "$bundle" >&2
    done < <(find "$system_plugins" \( -iname Syrene.component -o -iname Syrene.vst3 -o -iname Syrene.app \) -prune -print0)
  fi

  plugins="$HOME/Library/Audio/Plug-Ins"
  mkdir -p "$plugins/Components" "$plugins/VST3" "$HOME/Applications"
  sources=("$component" "$vst3" "$app")
  destinations=("$plugins/Components/Syrene.component" "$plugins/VST3/Syrene.vst3" "$HOME/Applications/Syrene.app")
  failed=0
  for i in "${!sources[@]}"; do
    destination=${destinations[i]}
    rm -rf "$destination"
    ditto "${sources[i]}" "$destination"
    if ! xattr -cr "$destination"; then
      printf 'Could not clear extended attributes on %s\n' "$destination" >&2
      failed=1
    fi
    if ! codesign --verify --deep --strict "$destination"; then
      printf 'Code signature verification failed for %s\n' "$destination" >&2
      failed=1
    fi
  done

  if (( failed )); then
    printf 'Syrene was copied, but installation finished with errors.\n' >&2
  else
    printf 'Syrene installed successfully.\n'
  fi
  printf 'Restart your DAW and rescan its plugins.\n'
  exit "$failed"
)

# Keep the call in a complete shell group so a truncated stream cannot start it.
{ main "$@"; }
