#!/usr/bin/env bash
# Build and install locally. This script prints package manager commands but
# never runs them, and supports an offline build from the bundled sources.
set -euo pipefail

show_packages() {
    local ID=unknown VERSION_ID=0
    if [[ -r /etc/os-release ]]; then
        # shellcheck disable=SC1091
        source /etc/os-release
    fi
    case "$ID" in
        ubuntu)
            local plugin=""
            if (( ${VERSION_ID%%.*} >= 26 )); then plugin=" qt6-svg-plugins"; fi
            echo "sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-svg-dev$plugin qt6-translations-l10n qt6-wayland libarchive13t64 doxygen doxygen-latex texlive-xetex texlive-lang-cyrillic graphviz poppler-utils python3 libreoffice-writer"
            ;;
        fedora)
            echo "sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel qt6-qtsvg-devel qt6-qttranslations libarchive doxygen doxygen-latex texlive-xetex texlive-changepage texlive-collection-langcyrillic graphviz poppler-utils python3 libreoffice-writer"
            ;;
        *)
            echo "См. docs/INSTALL.md. Нужны компилятор C++17, CMake, Ninja, Qt 6.4+ и модули для PDF."
            ;;
    esac
}

prefix="$HOME/.local"
while (($#)); do
    case "$1" in
        --deps) show_packages; exit 0 ;;
        --prefix)
            prefix=${2:?Укажите абсолютный путь после --prefix}
            shift 2
            ;;
        -h|--help)
            echo "SARH [--deps] [--prefix /путь]"
            echo "Без параметров собирает приложение в локальной папке и устанавливает в ~/.local."
            echo "--deps  вывести команду установки зависимостей без изменений системы"
            exit 0
            ;;
        *) echo "Неизвестный параметр $1" >&2; exit 2 ;;
    esac
done
if [[ "$prefix" != /* || "$prefix" =~ [[:cntrl:]] ]]; then
    echo "Укажите абсолютный путь без управляющих символов." >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
for command in cmake c++ ninja; do
    if ! command -v "$command" >/dev/null; then
        echo "Не найдена программа $command. Установите зависимости и повторите запуск." >&2
        show_packages >&2
        exit 1
    fi
done

build=$(mktemp -d)
trap 'rm -rf -- "$build"' EXIT
if ! cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF; then
    echo "Проверьте, установлены ли инструменты разработки." >&2
    show_packages >&2
    exit 1
fi
cmake --build "$build" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
cmake --install "$build" --prefix "$prefix"

# A fresh session may have no ~/.local/bin in PATH. Use a quoted Exec path
# with desktop-entry escaping so directories containing spaces work too.
desktop="$prefix/share/applications/sarh.desktop"
executable=$(printf '%s' "$prefix/bin/sarh" | sed 's/\\/\\\\\\\\/g; s/["$`]/\\\\&/g; s/%/%%/g')
while IFS= read -r line; do
    if [[ "$line" == Exec=* ]]; then
        printf 'Exec="%s"\n' "$executable"
    else
        printf '%s\n' "$line"
    fi
done < "$root/packaging/sarh.desktop" > "$desktop"
echo "SARH установлен. Запуск из меню приложений или командой"
printf '%q\n' "$prefix/bin/sarh"
