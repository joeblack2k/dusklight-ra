#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
temporary=$(mktemp -d "${TMPDIR:-/tmp}/dusk-ra-build-test.XXXXXX")
trap 'rm -rf -- "$temporary"' EXIT

expect_preflight_failure() {
  local name=$1
  if "$temporary/scripts/build-ra-catalog.sh" >"$temporary/$name.out" 2>"$temporary/$name.err"; then
    printf '%s\n' 'ra-catalog build test: expected preflight failure' >&2
    exit 1
  fi
  if rg -q 'CMake|Ninja' "$temporary/$name.out" "$temporary/$name.err"; then
    printf '%s\n' 'ra-catalog build test: preflight reached configure' >&2
    exit 1
  fi
}

mkdir -p "$temporary/scripts" "$temporary/third_party"
cp "$root/scripts/build-ra-catalog.sh" "$temporary/scripts/"
chmod +x "$temporary/scripts/build-ra-catalog.sh"

git clone -q --shared --no-checkout "$root/third_party/rcheevos" "$temporary/third_party/rcheevos"
git -C "$temporary/third_party/rcheevos" checkout -q --detach HEAD~1
expect_preflight_failure wrong-head

rm -rf "$temporary/third_party/rcheevos"
git clone -q --shared --no-checkout "$root/third_party/rcheevos" "$temporary/third_party/rcheevos"
git -C "$temporary/third_party/rcheevos" checkout -q --detach 2ad0b8672f68a48148620164510b963039e49eb1
printf '%s\n' 'synthetic' > "$temporary/third_party/rcheevos/untracked-probe"
expect_preflight_failure dirty

rm -f "$temporary/third_party/rcheevos/untracked-probe"
mkdir -p "$temporary/bin"
real_git=$(command -v git)
cat > "$temporary/bin/git" <<EOF
#!/usr/bin/env bash
for argument in "\$@"; do
  if [[ "\$argument" == status ]]; then
    exit 42
  fi
done
exec "$real_git" "\$@"
EOF
chmod +x "$temporary/bin/git"
PATH="$temporary/bin:$PATH" expect_preflight_failure broken-status

printf '%s\n' 'ra-catalog build preflight tests: passed'
