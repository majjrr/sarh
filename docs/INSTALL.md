# Установка SARH в Linux

В [выпусках SARH](https://github.com/majjrr/sarh/releases) выберите один установщик. Для готового пакета нужен компьютер x86-64. Проверьте архитектуру командой `uname -m`. Для другой архитектуры используйте сборку из исходников.

| Система | Файл | Как он работает |
| --- | --- | --- |
| Ubuntu 24.04 или 26.04 | `sarh_1.0.0_amd64.deb` | APT устанавливает программу и инструменты для PDF |
| Fedora 44 | `sarh-1.0.0-1.x86_64.rpm` | DNF устанавливает программу и инструменты для PDF |
| Ubuntu или Fedora с Qt 6.4 и новее | `sarh-1.0.0-linux.run` | Собирает программу для вашей системы в домашнем каталоге |

## Готовый пакет

Откройте терминал в папке с установщиком. Если скачали контрольную сумму, положите файл с расширением `.sha256` рядом с пакетом и выполните, например, `sha256sum -c sarh_1.0.0_amd64.deb.sha256`. Для другой версии замените номер в командах на номер загруженного выпуска.

**В Ubuntu** выполните

```bash
sudo apt update
sudo apt install ./sarh_1.0.0_amd64.deb
```

**В Fedora** выполните

```bash
sudo dnf install ./sarh-1.0.0-1.x86_64.rpm
```

Запустите **SARH** через меню приложений или командой `sarh`. Строка **Система** внизу окна открывает проверку компонентов. В терминале доступна та же проверка через `sarh --check`. Чтобы обновить программу, установите новый пакет той же командой.

В первый раз менеджер пакетов может загрузить большой набор модулей TeX Live. Перед подтверждением проверьте размер загрузки и свободное место. После установки редактор, проверка модулей, сборка и просмотр PDF работают без сети. Если компьютер полностью автономный, заранее подготовьте локальный репозиторий зависимостей для той же версии системы и архитектуры.

## Установка в домашний каталог

Файл `.run` содержит исходники, шрифты, справку и пример. Потребуются компилятор C++17, CMake 3.20 или новее, Ninja и файлы разработки Qt 6.4 или новее. Первая команда покажет, что установить для вашей системы. Выполните предложенную команду, если каких-то пакетов ещё нет.

```bash
bash sarh-1.0.0-linux.run --deps
bash sarh-1.0.0-linux.run
"$HOME/.local/bin/sarh"
```

Сам установщик запускайте от своего пользователя. Он распаковывает исходники во временную папку, проверяет их контрольную сумму, собирает приложение и удаляет временные файлы. Передать другой каталог можно через `--prefix "$HOME/Programs/SARH"`. Тогда запускайте `"$HOME/Programs/SARH/bin/sarh"`. Значок в меню рабочего стола доступен при стандартной установке в `~/.local`.

Если у вас архив репозитория, распакуйте его и в папке с `CMakeLists.txt` выполните `bash packaging/install.sh --deps`, затем `bash packaging/install.sh`.

## Что установить для PDF

После установки готового пакета этот шаг обычно не нужен. Если диагностика показывает ошибку, проверьте, доступны ли `doxygen`, `xelatex` и `kpsewhich` в окружении, из которого запущена программа. Для предметного указателя нужен `makeindex`, для графов нужен `dot` из Graphviz. Команды `pdfinfo` и `pdftoppm` из Poppler отвечают за просмотр готового документа. Библиотека libarchive открывает архивы со страницами.

Для Ubuntu полный набор устанавливается так

```bash
sudo apt install doxygen doxygen-latex texlive-xetex texlive-lang-cyrillic graphviz poppler-utils libarchive13t64
```

Для сборки из исходников на Ubuntu 26.04 установите также `sudo apt install qt6-svg-plugins`, если не отображаются значки SVG. На Ubuntu 24.04 эти модули входят в `libqt6svg6`.

Для Fedora установите [пакет вёрстки Doxygen](https://packages.fedoraproject.org/pkgs/doxygen/doxygen-latex/fedora-44.html), [XeTeX](https://packages.fedoraproject.org/pkgs/texlive-base/texlive-xetex/), [changepage](https://packages.fedoraproject.org/pkgs/texlive-collection-latexextra/texlive-changepage/) и [поддержку кириллицы](https://packages.fedoraproject.org/pkgs/texlive-collection-langcyrillic/texlive-collection-langcyrillic/)

```bash
sudo dnf install doxygen doxygen-latex texlive-xetex texlive-changepage texlive-collection-langcyrillic graphviz poppler-utils libarchive
```

SARH вызывает Doxygen напрямую. [Doxywizard для Ubuntu](https://packages.ubuntu.com/noble/doxygen-gui) и [Doxywizard для Fedora](https://packages.fedoraproject.org/pkgs/doxygen/doxygen-doxywizard/) пригодятся для самостоятельного редактирования Doxyfile вне SARH. Фильтр Doxyqml расширяет разбор файлов QML. Эти программы устанавливаются по желанию.

| Дополнение | Ubuntu | Fedora |
| --- | --- | --- |
| Doxywizard | `sudo apt install doxygen-gui` | `sudo dnf install doxygen-doxywizard` |
| Doxyqml | `sudo apt install doxyqml` | `sudo dnf install python3-doxyqml` |

Чтобы проверить поддержку русского языка, выполните `kpsewhich russianb.ldf`. В ответ должен появиться путь к этому файлу. Если после установки программы по-прежнему не видны, перезапустите SARH и повторите проверку. При самостоятельной установке TeX Live проверьте путь командой `command -v xelatex`. Среда рабочего стола может использовать другой `PATH`, чем терминал.

## Шрифты и расположение файлов

Source Serif 4, Source Sans 3 и Source Code Pro уже входят в установщик. SARH загружает шрифты из своей папки. В [инструкции по шрифтам](../assets/fonts/README.md) есть ссылки на оригинальные выпуски и команды для установки в других программах.

| Что найти | Путь при установке пакета |
| --- | --- |
| Программа | `/usr/bin/sarh` |
| Шрифты и лицензии | `/usr/share/sarh/assets/fonts/` |
| Справка и пример | `/usr/share/sarh/docs/` и `/usr/share/sarh/examples/` |
| Настройки пользователя | `~/.config/sarh/settings.ini` или `$XDG_CONFIG_HOME/sarh/settings.ini` |

Для установки через `.run` замените префикс `/usr` на `~/.local` или на каталог из параметра `--prefix`. Путь настроек сохраняется. Чтобы изменить настройки вручную, сначала закройте SARH и сделайте резервную копию файла.

## Удаление

Пакет Ubuntu удаляется командой `sudo apt remove sarh`, пакет Fedora командой `sudo dnf remove sarh`.

После локальной установки удалите `~/.local/bin/sarh`, `~/.local/share/applications/sarh.desktop` и `~/.local/share/icons/hicolor/scalable/apps/sarh.svg`. Если при установке вы указали другой префикс, замените в этих путях `~/.local`.

**Сохраните каталог `~/.local/share/sarh/`.** В нём могут находиться ваши шаблоны в `templates/` и материалы из ZIP в `imports/`. Сохранённые проекты могут ссылаться на иллюстрации из этих папок. Если задана переменная `XDG_DATA_HOME`, пользовательские данные находятся в `$XDG_DATA_HOME/sarh/`.

Для очистки оставшихся файлов программы откройте `share/sarh/` в каталоге установки. Там можно удалить папки `assets/`, `docs/` и `examples/`, а также файлы `LICENSE`, `README.md`, `DESIGN.md` и `CONTRIBUTING.md`. Сначала скопируйте свои изменения, если редактировали примеры. Удалять файл настроек и установленные для других программ шрифты не требуется.
