# Установка SARH 3.0.0 в Linux

В [выпуске v3.0.0](https://github.com/majjrr/sarh/releases/tag/v3.0.0) выберите **один файл**. Если команда `uname -m` выводит `x86_64`, подойдёт готовый пакет для вашей системы. На другой архитектуре используйте `.run` при наличии совместимых Qt и инструментов сборки.

| Система | Установщик | Куда установится SARH |
| --- | --- | --- |
| Ubuntu 24.04 или 26.04 | [sarh_3.0.0_amd64.deb](https://github.com/majjrr/sarh/releases/download/v3.0.0/sarh_3.0.0_amd64.deb) | `/usr/bin/sarh` |
| Fedora 44 | [sarh-3.0.0-1.x86_64.rpm](https://github.com/majjrr/sarh/releases/download/v3.0.0/sarh-3.0.0-1.x86_64.rpm) | `/usr/bin/sarh` |
| Ubuntu или Fedora, сборка из исходников | [sarh-3.0.0-linux.run](https://github.com/majjrr/sarh/releases/download/v3.0.0/sarh-3.0.0-linux.run) | `~/.local/bin/sarh` |

Пакетный менеджер установит вместе с приложением LibreOffice Writer, Python 3, Doxygen и инструменты для PDF. При первой установке TeX Live может занять много места. Перед подтверждением проверьте объём загрузки и свободное место на диске.

## Установка готового пакета

Откройте терминал в папке с установщиком. Если скачали файл `.sha256`, положите его рядом с установщиком и проверьте загрузку. Например, для Ubuntu выполните `sha256sum -c sarh_3.0.0_amd64.deb.sha256`. Если контрольная сумма не совпала, скачайте файл заново.

![Команды установки пакета для каждой системы и проверка Doxygen, XeLaTeX и MakeIndex](install-terminal.gif)

[Открыть команды на одном рисунке без анимации](install-terminal.png)

**Ubuntu 24.04 и 26.04**

```bash
sudo apt update
sudo apt install ./sarh_3.0.0_amd64.deb
```

**Fedora 44**

```bash
sudo dnf install ./sarh-3.0.0-1.x86_64.rpm
```

Префикс `./` указывает пакетному менеджеру на скачанный файл в текущей папке. Для обновления закройте SARH и установите новый пакет той же командой, подставив его имя.

## Первый запуск и проверка PDF

1. Найдите **SARH** в меню приложений или выполните `sarh`. В меню со знаком вопроса выберите **О программе** и проверьте номер версии.
2. Нажмите **Система** внизу окна. При нехватке компонента SARH покажет команду для вашей системы. Скопируйте её в терминал, установите пакет и повторите проверку.
3. Выберите **Открыть → Открыть пример C++**. Пример содержит класс `Average` и три страницы Markdown. Нажмите `F7`, чтобы проверить страницы.
4. Нажмите **Собрать PDF** и выберите новое имя файла в домашней папке. В готовом документе найдите главу «Расчёт среднего», пример кода и описание класса.

Ту же сборку из установленного пакета можно проверить без запуска окна. Выберите свободное имя для PDF. При успешной сборке SARH заменяет существующий файл без запроса.

```bash
sarh --version
sarh --check
sarh --build "$HOME/sarh-example.pdf" /usr/share/sarh/examples/calculator
```

Для проверки экспорта Writer выполните

```bash
sarh --check --writer
sarh --writer --no-api --build "$HOME/SARH-report.pdf" /usr/share/sarh/examples/calculator
```

В домашней папке появятся PDF и редактируемый ODT. Если вы собрали SARH вручную, установите недостающие зависимости Writer командой `sudo apt install libreoffice-writer python3` в Ubuntu или `sudo dnf install libreoffice-writer python3` в Fedora.

Команда `sarh --check` проверяет стандартный набор с предметным указателем. Если вы меняли параметры графов или указателя, вкладка **Система** учитывает настройки открытого проекта.

В **Настройках приложения** (`Ctrl+,`) на вкладке **Вид** выберите тему и шрифт, на вкладке **Поведение** настройте заставку и анимацию. Для разового запуска без заставки выполните `sarh --no-splash`. Подробности есть в [руководстве пользователя](USER.md).

## Установка в домашний каталог

Файл `.run` содержит исходники, шрифты, справку и пример. Для сборки нужны компилятор C++17, CMake 3.20 или новее, Ninja и файлы разработки Qt 6.4 или новее. Посмотрите список пакетов для вашей системы.

```bash
bash sarh-3.0.0-linux.run --deps
```

Команда выведет строку для APT или DNF. Если чего-то не хватает, выполните предложенную команду. **Сам установщик запускайте от своего пользователя**.

```bash
bash sarh-3.0.0-linux.run
"$HOME/.local/bin/sarh" --check
"$HOME/.local/bin/sarh"
```

Установщик проверяет контрольную сумму вложенного архива, собирает приложение во временной папке и удаляет временные файлы. При стандартном префиксе `~/.local` программа появится в меню приложений. Пример для консольной сборки находится в `~/.local/share/sarh/examples/calculator`.

Свой каталог можно указать командой `bash sarh-3.0.0-linux.run --prefix "$HOME/Programs/SARH"`. Тогда запускайте `"$HOME/Programs/SARH/bin/sarh"`. Если вы распаковали архив репозитория, в папке с `CMakeLists.txt` выполните `bash packaging/install.sh --deps`, затем `bash packaging/install.sh`.

Если в системе осталась и пакетная, и локальная версия, команда `type -a sarh` покажет программы из `PATH` в порядке поиска. При сомнениях запускайте нужный файл по полному пути.

## Если не хватает компонентов

После установки всех зависимостей редактор, проверка страниц, сборка и просмотр PDF работают без сети. Для полностью автономной установки заранее подготовьте локальный репозиторий зависимостей для той же версии системы и архитектуры. В `.run` нет компилятора, Qt и LibreOffice и дистрибутива TeX Live.

| Что не работает | Что проверить |
| --- | --- |
| Отчёт Writer | Нужны LibreOffice Writer и Python 3 |
| Сборка PDF через Doxygen | Нужны `doxygen`, `xelatex`, `kpsewhich` и модули TeX Live. Команда `kpsewhich russianb.ldf` должна вывести путь к файлу поддержки русского языка |
| Предметный указатель | Нужен `makeindex`. Указатель можно выключить в **Проект → PDF** |
| Графы связей | Нужен `dot` из Graphviz, если графы включены в **Проект → Код** |
| Просмотр готового PDF | Пакет `poppler-utils` предоставляет `pdfinfo` и `pdftoppm`. Без них PDF можно открыть в другом просмотрщике |
| Импорт ZIP | Для чтения архивов требуется библиотека libarchive |

Полный набор инструментов для **Ubuntu** можно установить одной командой.

```bash
sudo apt install doxygen doxygen-latex texlive-xetex texlive-lang-cyrillic graphviz poppler-utils libreoffice-writer python3 libarchive13t64
```

Если на Ubuntu 26.04 после сборки из исходников отсутствуют изображения SVG, установите `sudo apt install qt6-svg-plugins`. В Ubuntu 24.04 эти модули входят в `libqt6svg6`.

Для **Fedora** используются [модули вёрстки Doxygen](https://packages.fedoraproject.org/pkgs/doxygen/doxygen-latex/fedora-44.html), [XeTeX](https://packages.fedoraproject.org/pkgs/texlive-base/texlive-xetex/), [changepage](https://packages.fedoraproject.org/pkgs/texlive-collection-latexextra/texlive-changepage/) и [поддержка кириллицы](https://packages.fedoraproject.org/pkgs/texlive-collection-langcyrillic/texlive-collection-langcyrillic/).

```bash
sudo dnf install doxygen doxygen-latex texlive-xetex texlive-changepage texlive-collection-langcyrillic graphviz poppler-utils libreoffice-writer python3 libarchive
```

SARH вызывает Doxygen напрямую. [Doxywizard для Ubuntu](https://packages.ubuntu.com/noble/doxygen-gui) и [Doxywizard для Fedora](https://packages.fedoraproject.org/pkgs/doxygen/doxygen-doxywizard/) пригодятся для редактирования Doxyfile вне SARH. Фильтр Doxyqml расширяет разбор файлов QML. Оба дополнения необязательны.

| Дополнение | Ubuntu | Fedora |
| --- | --- | --- |
| Doxywizard | `sudo apt install doxygen-gui` | `sudo dnf install doxygen-doxywizard` |
| Doxyqml | `sudo apt install doxyqml` | `sudo dnf install python3-doxyqml` |

Если после установки программы по-прежнему не видны, перезапустите SARH и повторите проверку. При самостоятельной установке TeX Live проверьте путь командой `command -v xelatex`. У рабочего стола и терминала могут быть разные значения `PATH`.

## Шрифты и расположение файлов

Source Serif 4, Source Sans 3 и Source Code Pro уже входят в установщик. В [руководстве по шрифтам](FONTS.md) описано, как изменить размер текста и кода в PDF и установить шрифты для других программ.

| Что найти | Путь при установке пакета |
| --- | --- |
| Программа | `/usr/bin/sarh` |
| Шрифты и лицензии | `/usr/share/sarh/assets/fonts/` |
| Справка и пример | `/usr/share/sarh/docs/` и `/usr/share/sarh/examples/` |
| Настройки пользователя | `~/.config/sarh/settings.ini` или `$XDG_CONFIG_HOME/sarh/settings.ini` |

Для `.run` замените префикс `/usr` на `~/.local` или на путь из `--prefix`. Путь настроек сохраняется. Открыть папку можно через **Настройки приложения → Поведение → Показать папку**. Перед ручным изменением INI закройте SARH и сделайте резервную копию файла.

## Удаление

Пакет Ubuntu удаляется командой `sudo apt remove sarh`, пакет Fedora командой `sudo dnf remove sarh`.

После локальной установки удалите `~/.local/bin/sarh`, `~/.local/share/applications/sarh.desktop` и `~/.local/share/icons/hicolor/scalable/apps/sarh.svg`. При нестандартном префиксе замените в этих путях `~/.local`.

**Сохраните каталог `~/.local/share/sarh/`.** В нём могут находиться ваши шаблоны в `templates/` и материалы из ZIP в `imports/`. Сохранённые проекты могут ссылаться на иллюстрации из этих папок. Если задана переменная `XDG_DATA_HOME`, пользовательские данные находятся в `$XDG_DATA_HOME/sarh/`.

В `share/sarh/` каталога установки можно удалить папки `assets/`, `docs/` и `examples/`, а также файлы `LICENSE`, `README.md`, `DESIGN.md` и `CONTRIBUTING.md`. Сначала скопируйте свои изменения, если редактировали примеры. Удалять настройки и установленные для других программ шрифты не требуется.

---

Автор и главный разработчик SARH — Белопольский Степан Сергеевич. Telegram [@madgek](https://t.me/madgek)
