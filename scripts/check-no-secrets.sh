#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
cd -- "$root"

staged=false
tree=false
artifacts=false
generated=false

for option in "$@"; do
  case "$option" in
    --staged) staged=true ;;
    --tree) tree=true ;;
    --artifacts) artifacts=true ;;
    --generated) generated=true ;;
    *)
      printf '%s\n' 'usage: check-no-secrets.sh --staged|--tree|--artifacts|--generated [...]' >&2
      exit 2
      ;;
  esac
done

if ! "$staged" && ! "$tree" && ! "$artifacts" && ! "$generated"; then
  printf '%s\n' 'usage: check-no-secrets.sh --staged|--tree|--artifacts|--generated [...]' >&2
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

is_local_evidence_path() {
  local path=$1
  [[ "$path" == logs/private/* || "$path" == device-captures/private/* ]]
}

is_private_name() {
  local path=$1
  [[ "$path" == docs/ra.md || "$path" == docs/ra.local.md ||
     "$path" == */docs/ra.md || "$path" == */docs/ra.local.md ||
     "$path" == docs/*.token* || "$path" == docs/*.secret* ||
     "$path" == */docs/*.token* || "$path" == */docs/*.secret* ||
     "$path" == */.secrets/* || "$path" == .secrets/* ||
     "$path" == */.state/private/* || "$path" == .state/private/* ||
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
  ' 2>/dev/null
}

scan_content() {
  local path=$1
  local result
  if has_secret_content < "$path"; then
    block 'credential or token content'
  else
    result=$?
    [[ "$result" -eq 1 ]] || block 'content scan failure'
  fi
}

scan_path() {
  local path=$1 allow_local_evidence=${2:-false}
  if is_media "$path"; then
    block 'disc image filename'
  elif is_private_name "$path" ||
       { ! "$allow_local_evidence" && is_local_evidence_path "$path"; }; then
    block 'private credential or signing filename'
  fi
}

scan_file() {
  local path=$1 allow_local_evidence=${2:-false}
  scan_path "$path" "$allow_local_evidence"
  is_media "$path" && return
  if [[ -L "$path" ]]; then
    block 'symlink file'
  elif [[ ! -f "$path" || ! -r "$path" ]]; then
    block 'unreadable file'
  else
    scan_content "$path"
  fi
}

read_index_mode() {
  local path=$1
  local listing
  local record
  local metadata
  make_scratch || return 1
  listing=$(mktemp "$scratch/git-index.XXXXXX" 2>/dev/null) || return 1
  if ! git ls-files --stage -z -- "$path" > "$listing" 2>/dev/null ||
    ! IFS= read -r -d '' record < "$listing"; then
    rm -f -- "$listing"
    return 1
  fi
  rm -f -- "$listing"
  metadata=${record%%$'\t'*}
  [[ "$metadata" == *" "* ]] || return 1
  index_mode=${metadata%% *}
}

scan_staged_file() {
  local path=$1
  local temporary
  scan_path "$path"
  is_media "$path" && return
  read_index_mode "$path" || { block 'unreadable staged entry'; return; }
  case "$index_mode" in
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
  make_scratch || return
  temporary=$(mktemp "$scratch/staged-content.XXXXXX" 2>/dev/null) ||
    { block 'private temporary storage unavailable'; return; }
  if ! git show ":$path" > "$temporary" 2>/dev/null; then
    block 'unreadable staged content'
  else
    scan_content "$temporary"
  fi
  rm -f -- "$temporary"
}

scan_tree_file() {
  local path=$1
  read_index_mode "$path" || { block 'unreadable tracked entry'; return; }
  case "$index_mode" in
    100644|100755) scan_file "$path" ;;
    160000) block 'tracked gitlink or submodule entry' ;;
    *) block 'unsupported tracked entry type' ;;
  esac
}

archive_members() {
  python3 - "$1" <<'PY'
import os
import re
import stat
import sys
import zipfile

MAX_UNCOMPRESSED = 64 * 1024 * 1024

def unsafe(name):
    if not name or name.startswith("/"):
        return True
    if re.match(r"^[A-Za-z]:", name):
        return True
    body = name.rstrip("/")
    if not body:
        return True
    return any(part in ("", ".", "..") for part in body.split("/"))

try:
    with zipfile.ZipFile(sys.argv[1]) as archive:
        entries = archive.infolist()
        total = 0
        records = []
        for index, info in enumerate(entries):
            raw_name = info.orig_filename
            if not raw_name or "\0" in raw_name:
                raise ValueError
            name = raw_name.replace("\\", "/")
            if unsafe(name) or info.flag_bits & 1:
                raise ValueError
            total += info.file_size
            if total > MAX_UNCOMPRESSED:
                raise ValueError
            mode = stat.S_IFMT(info.external_attr >> 16)
            kind = b"D" if info.is_dir() else b"F" if mode in (0, stat.S_IFREG) else b"X"
            encoded_name = os.fsencode(name)
            if b"\0" in encoded_name:
                raise ValueError
            records.append((index, encoded_name, kind))
        output = sys.stdout.buffer
        for index, name, kind in records:
            output.write(str(index).encode("ascii") + b"\0" + name + b"\0" + kind + b"\0")
except (OSError, ValueError, zipfile.BadZipFile, zipfile.LargeZipFile):
    sys.exit(1)
PY
}

archive_member_content() {
  python3 - "$1" "$2" <<'PY'
import shutil
import sys
import zipfile

try:
    index = int(sys.argv[2])
    with zipfile.ZipFile(sys.argv[1]) as archive:
        info = archive.infolist()[index]
        if info.is_dir() or info.flag_bits & 1:
            raise ValueError
        with archive.open(info) as member:
            shutil.copyfileobj(member, sys.stdout.buffer, 64 * 1024)
except (IndexError, OSError, RuntimeError, ValueError, zipfile.BadZipFile, zipfile.LargeZipFile):
    sys.exit(1)
PY
}

scan_archive_entry() {
  local archive=$1
  local index=$2
  local entry=$3
  local kind=$4
  local statuses

  scan_path "$entry"
  [[ "$kind" == D ]] && return
  [[ "$kind" == F ]] || { block 'unsupported archive entry type'; return; }
  is_media "$entry" && return

  set +e
  archive_member_content "$archive" "$index" 2>/dev/null | has_secret_content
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
  local path=$1 allow_local_evidence=${2:-false}
  local listing
  local index
  local entry
  local kind

  scan_path "$path" "$allow_local_evidence"
  is_media "$path" && return
  make_scratch || return
  listing=$(mktemp "$scratch/archive-list.XXXXXX" 2>/dev/null) ||
    { block 'private temporary storage unavailable'; return; }
  if ! archive_members "$path" > "$listing" 2>/dev/null; then
    block 'archive listing failure'
  else
    while true; do
      IFS= read -r -d '' index || {
        [[ -z "$index" ]] && break
        block 'archive listing failure'
        break
      }
      IFS= read -r -d '' entry &&
        IFS= read -r -d '' kind || {
          block 'archive listing failure'
          break
        }
      [[ "$index" =~ ^[0-9]+$ ]] && [[ "$kind" =~ ^[DFX]$ ]] || {
        block 'archive listing failure'
        break
      }
      scan_archive_entry "$path" "$index" "$entry" "$kind"
    done < "$listing"
  fi
  rm -f -- "$listing"
}

scan_artifact_directory() {
  local directory=$1
  local listing
  local path
  local allow_local_evidence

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
      allow_local_evidence=false
      is_local_evidence_path "$path" && allow_local_evidence=true
      [[ -L "$path" ]] && { scan_file "$path" "$allow_local_evidence"; continue; }
      case "$path" in
        *.apk|*.zip|*.dusk) scan_archive "$path" "$allow_local_evidence" ;;
        *) scan_file "$path" "$allow_local_evidence" ;;
      esac
    done < "$listing"
  fi
  rm -f -- "$listing"
}

scan_staged() {
  local listing
  local path

  make_scratch || return
  listing=$(mktemp "$scratch/git-staged.XXXXXX" 2>/dev/null) ||
    { block 'private temporary storage unavailable'; return; }
  if ! git diff --cached --name-only --diff-filter=ACMRT -z > "$listing" 2>/dev/null; then
    block 'staged Git enumeration failure'
  else
    while IFS= read -r -d '' path; do
      scan_staged_file "$path"
    done < "$listing"
  fi
  rm -f -- "$listing"
}

scan_tree() {
  local listing
  local path

  make_scratch || return
  listing=$(mktemp "$scratch/git-tree.XXXXXX" 2>/dev/null) ||
    { block 'private temporary storage unavailable'; return; }
  if ! git ls-files -z > "$listing" 2>/dev/null; then
    block 'tracked Git enumeration failure'
  else
    while IFS= read -r -d '' path; do
      scan_tree_file "$path"
    done < "$listing"
  fi
  rm -f -- "$listing"
}

if "$staged"; then
  scan_staged
fi

if "$tree"; then
  scan_tree
fi

if "$artifacts"; then
  for directory in artifacts generated logs device-captures; do
    scan_artifact_directory "$directory"
  done
fi

if "$generated"; then
  scan_artifact_directory generated
fi

if "$blocked"; then
  exit 1
fi

printf '%s\n' 'secret scan: passed'
