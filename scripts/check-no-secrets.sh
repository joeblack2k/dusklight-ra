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
shopt -s nocasematch

block() {
  printf '%s\n' "secret scan: blocked category: $1" >&2
  blocked=true
}

is_media() {
  local path=$1
  [[ "$path" =~ \.(iso|gcm|rvz|wia|wbfs|ciso)$ || "$path" == *.nkit.iso ]]
}

is_private_name() {
  local path=$1
  [[ "$path" == docs/ra.md || "$path" == docs/ra.local.md ||
     "$path" == */.secrets/* || "$path" == .secrets/* ||
     "$path" == */.state/private/* || "$path" == .state/private/* ||
     "$path" == */logs/private/* || "$path" == logs/private/* ||
     "$path" == */device-captures/private/* || "$path" == device-captures/private/* ||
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
  if [[ ! -r "$path" ]]; then
    block 'unreadable file'
  elif has_secret_content < "$path"; then
    block 'credential or token content'
  fi
}

scan_staged_file() {
  local path=$1
  local temporary
  scan_path "$path"
  is_media "$path" && return
  temporary=$(mktemp "${TMPDIR:-/tmp}/dusk-secret-scan.XXXXXX")
  trap 'rm -f -- "$temporary"' RETURN
  if ! git show ":$path" > "$temporary" 2>/dev/null; then
    block 'unreadable staged content'
  elif has_secret_content < "$temporary"; then
    block 'credential or token content'
  fi
  rm -f -- "$temporary"
  trap - RETURN
}

scan_archive() {
  local path=$1
  scan_path "$path"
  is_media "$path" && return
  if ! unzip -l "$path" 2>/dev/null | LC_ALL=C grep -Eiq '(^|[[:space:]/])(ra\.md|[^[:space:]/]+\.(jks|keystore|p12|pem|key)|key\.properties|keystore\.properties)([[:space:]]|$)'; then
    if [[ ${PIPESTATUS[0]} -ne 0 ]]; then
      block 'unreadable archive artifact'
      return
    fi
  else
    block 'private archive entry'
  fi
  if strings "$path" 2>/dev/null | has_secret_content; then
    block 'credential or token content'
  fi
}

if "$staged"; then
  while IFS= read -r -d '' path; do
    scan_staged_file "$path"
  done < <(git diff --cached --name-only --diff-filter=ACMR -z)
fi

if "$tree"; then
  while IFS= read -r -d '' path; do
    scan_file "$path"
  done < <(git ls-files -z)
fi

if "$artifacts"; then
  for directory in artifacts logs device-captures; do
    [[ -d "$directory" ]] || continue
    while IFS= read -r -d '' path; do
      case "$path" in
        *.apk|*.zip|*.dusk) scan_archive "$path" ;;
        *) scan_file "$path" ;;
      esac
    done < <(find "$directory" -type f -print0)
  done
fi

if "$blocked"; then
  exit 1
fi

printf '%s\n' 'secret scan: passed'
