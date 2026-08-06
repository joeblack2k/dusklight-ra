#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
cd -- "$root"

staged=false
tree=false
artifacts=false

for option in "$@"; do
  case "$option" in
    --staged) staged=true ;;
    --tree) tree=true ;;
    --artifacts) artifacts=true ;;
    *)
      printf '%s\n' 'usage: check-no-secrets.sh --staged|--tree|--artifacts [...]' >&2
      exit 2
      ;;
  esac
done

if ! "$staged" && ! "$tree" && ! "$artifacts"; then
  printf '%s\n' 'usage: check-no-secrets.sh --staged|--tree|--artifacts [...]' >&2
  exit 2
fi

if ! git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  printf '%s\n' 'secret scan: blocked category: Git repository unavailable' >&2
  exit 2
fi

blocked=false
scratch=
shopt -s nocasematch

block() {
  printf '%s\n' "secret scan: blocked category: $1" >&2
  blocked=true
}

cleanup() {
  [[ -z "$scratch" ]] || rm -rf -- "$scratch"
}
trap cleanup EXIT

make_scratch() {
  [[ -n "$scratch" ]] && return 0
  scratch=$(mktemp -d "${TMPDIR:-/tmp}/dusk-secret-scan.XXXXXX" 2>/dev/null) ||
    { block 'private temporary storage unavailable'; return 1; }
}

is_media() {
  local path=$1
  [[ "$path" =~ \.(iso|gcm|rvz|wia|wbfs|ciso)$ || "$path" == *.nkit.iso ]]
}

is_private_name() {
  local path=$1
  [[ "$path" == docs/ra.md || "$path" == docs/ra.local.md ||
     "$path" == */docs/ra.md || "$path" == */docs/ra.local.md ||
     "$path" == docs/*.token* || "$path" == docs/*.secret* ||
     "$path" == */docs/*.token* || "$path" == */docs/*.secret* ||
     "$path" == */.secrets/* || "$path" == .secrets/* ||
     "$path" == */.state/private/* || "$path" == .state/private/* ||
     "$path" == */logs/private/* || "$path" == logs/private/* ||
     "$path" == */device-captures/private/* || "$path" == device-captures/private/* ||
     "$path" == .git || "$path" == .git/* ||
     "$path" == */.git || "$path" == */.git/* ||
     "$path" =~ \.(jks|keystore|p12|pem|key)$ ||
     "$path" == */key.properties || "$path" == key.properties ||
     "$path" == */keystore.properties || "$path" == keystore.properties ]]
}

has_secret_content() {
  LC_ALL=C awk '
    function placeholder(value, lower) {
      gsub(/^[[:space:]]+|[[:space:]]+$/, "", value)
      lower = tolower(value)
      return lower ~ /^<[^>]+>$/ ||
        lower ~ /^\[[^]]+\]$/ ||
        lower ~ /^\$[{(]?[a-z_][a-z0-9_]*[})]?$/ ||
        lower ~ /^(vul_hier_|replace_me|your_|example_|placeholder|changeme|todo)/ ||
        lower ~ /^(gebruikersnaam|wachtwoord|username|password|token|api_token)$/
    }
    function assignment_value(line, value) {
      value = line
      sub(/^[^:=]*[:=][[:space:]]*/, "", value)
      return value
    }
    {
      lower = tolower($0)
      if (lower ~ /^[[:space:]]*retroachievements[[:space:]]+user[[:space:]]*:/) {
        if (!placeholder(assignment_value($0))) found = 1
      }
      if (lower ~ /^[[:space:]]*(pass|password|token|api[_-]?token|ra[_-]?token|authorization)[[:space:]]*[=:]/) {
        if (!placeholder(assignment_value($0))) found = 1
      }
      if (lower ~ /(retroachievements|retroachievements\.org|rcheevos|ra request)/ &&
          $0 ~ /(^|[?&[:space:]])(t|token|api_token)=[A-Za-z0-9_-]{32,64}([&[:space:]]|$)/) found = 1
    }
    END { exit(found ? 0 : 1) }
  '
}

scan_path() {
  local path=$1
  if is_media "$path"; then
    block 'disc image filename'
  elif is_private_name "$path"; then
    block 'private credential or signing filename'
  fi
}

scan_file() {
  local path=$1
  scan_path "$path"
  is_media "$path" && return
  if [[ -L "$path" ]]; then
    block 'symlink file'
  elif [[ ! -f "$path" || ! -r "$path" ]]; then
    block 'unreadable file'
  elif has_secret_content < "$path"; then
    block 'credential or token content'
  fi
}

index_mode() {
  local path=$1
  local record
  local metadata
  if ! IFS= read -r -d '' record < <(git ls-files --stage -z -- "$path"); then
    return 1
  fi
  metadata=${record%%$'\t'*}
  [[ "$metadata" == *" "* ]] || return 1
  printf '%s\n' "${metadata%% *}"
}

scan_staged_file() {
  local path=$1
  local temporary
  local mode
  scan_path "$path"
  is_media "$path" && return
  mode=$(index_mode "$path") || { block 'unreadable staged entry'; return; }
  case "$mode" in
    100644|100755) ;;
    160000)
      block 'staged gitlink or submodule entry'
      return
      ;;
    *)
      block 'unsupported staged entry type'
      return
      ;;
  esac
  temporary=$(mktemp "${TMPDIR:-/tmp}/dusk-secret-scan.XXXXXX" 2>/dev/null) ||
    { block 'private temporary storage unavailable'; return; }
  if ! git show ":$path" > "$temporary" 2>/dev/null; then
    block 'unreadable staged content'
  elif has_secret_content < "$temporary"; then
    block 'credential or token content'
  fi
  rm -f -- "$temporary"
}

scan_tree_file() {
  local path=$1
  local mode
  mode=$(index_mode "$path") || { block 'unreadable tracked entry'; return; }
  case "$mode" in
    100644|100755) scan_file "$path" ;;
    160000) block 'tracked gitlink or submodule entry' ;;
    *) block 'unsupported tracked entry type' ;;
  esac
}

is_archive_traversal() {
  local entry=$1
  [[ -z "$entry" || "$entry" == /* || "$entry" == ../* || "$entry" == */../* || "$entry" == */.. ]]
}

scan_archive_entry() {
  local archive=$1
  local entry=$2
  local statuses

  is_archive_traversal "$entry" && { block 'archive traversal entry'; return; }
  scan_path "$entry"
  is_media "$entry" && return

  set +e
  unzip -p "$archive" "$entry" 2>/dev/null | has_secret_content
  statuses=("${PIPESTATUS[@]}")
  set -e
  if [[ ${statuses[0]} -ne 0 ]]; then
    block 'archive extraction failure'
  elif [[ ${statuses[1]} -eq 0 ]]; then
    block 'credential or token content'
  elif [[ ${statuses[1]} -ne 1 ]]; then
    block 'archive content scan failure'
  fi
}

scan_archive() {
  local path=$1
  local listing
  local entry

  scan_path "$path"
  is_media "$path" && return
  make_scratch || return
  listing=$(mktemp "$scratch/archive-list.XXXXXX" 2>/dev/null) ||
    { block 'private temporary storage unavailable'; return; }
  if ! unzip -tqq "$path" >/dev/null 2>&1; then
    block 'archive validation failure'
  elif ! unzip -Z1 "$path" > "$listing" 2>/dev/null; then
    block 'archive listing failure'
  else
    while IFS= read -r entry || [[ -n "$entry" ]]; do
      [[ "$entry" == */ ]] && continue
      scan_archive_entry "$path" "$entry"
    done < "$listing"
  fi
  rm -f -- "$listing"
}

scan_artifact_directory() {
  local directory=$1
  local listing
  local path

  [[ -e "$directory" || -L "$directory" ]] || return 0
  if [[ ! -d "$directory" || -L "$directory" ]]; then
    block 'artifact traversal failure'
    return
  fi
  make_scratch || return
  listing=$(mktemp "$scratch/artifact-list.XXXXXX" 2>/dev/null) ||
    { block 'private temporary storage unavailable'; return; }
  if ! find "$directory" \( -type f -o -type l \) -print0 > "$listing" 2>/dev/null; then
    block 'artifact traversal failure'
  else
    while IFS= read -r -d '' path; do
      case "$path" in
        *.apk|*.zip|*.dusk) scan_archive "$path" ;;
        *) scan_file "$path" ;;
      esac
    done < "$listing"
  fi
  rm -f -- "$listing"
}

if "$staged"; then
  while IFS= read -r -d '' path; do
    scan_staged_file "$path"
  done < <(git diff --cached --name-only --diff-filter=ACMRT -z)
fi

if "$tree"; then
  while IFS= read -r -d '' path; do
    scan_tree_file "$path"
  done < <(git ls-files -z)
fi

if "$artifacts"; then
  for directory in artifacts logs device-captures; do
    scan_artifact_directory "$directory"
  done
fi

if "$blocked"; then
  exit 1
fi

printf '%s\n' 'secret scan: passed'
