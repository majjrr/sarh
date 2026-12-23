#!/usr/bin/env bash
# Package the project itself, including fonts, for offline local compilation.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
out=${1:-"$root/dist"}
mkdir -p "$out"
out=$(cd "$out" && pwd)
cd "$root"
version=$(sed -nE 's/^project\(sarh VERSION ([0-9.]+) .*/\1/p' CMakeLists.txt)
file="$out/sarh-${version:?Нет версии в CMakeLists.txt}-linux.run"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
manuals=(README.md DESIGN.md)
if [[ -f CONTRIBUTING.md ]]; then manuals+=(CONTRIBUTING.md); fi
tar --sort=name --owner=0 --group=0 --mtime='@0' -czf "$work/src.tgz" \
    CMakeLists.txt LICENSE "${manuals[@]}" packaging src assets docs examples tests
checksum=$(sha256sum "$work/src.tgz" | cut -d' ' -f1)
{
cat <<'STUB'
#!/usr/bin/env bash
set -euo pipefail
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
line=$(awk '/^__SARH_PAYLOAD__$/ {print NR+1; exit}' "$0")
tail -n +"$line" -- "$0" > "$work/src.tgz"
STUB
printf "expected='%s'\n" "$checksum"
cat <<'STUB'
if [[ $(sha256sum "$work/src.tgz" | cut -d' ' -f1) != "$expected" ]]; then
    echo "Установщик повреждён. Загрузите файл заново." >&2
    exit 1
fi
tar -xzf "$work/src.tgz" -C "$work"
bash "$work/packaging/install.sh" "$@"
exit 0
__SARH_PAYLOAD__
STUB
cat "$work/src.tgz"
} > "$file"
chmod +x "$file"
cd "$out"
sha256sum "${file##*/}" > "$file.sha256"
printf '%s\n' "$file"
