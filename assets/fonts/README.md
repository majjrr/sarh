# Шрифты в комплекте SARH

[SARH 2.0.0](https://github.com/majjrr/sarh/releases/tag/v2.0.0) включает 12 статических файлов OpenType от Adobe. Программа загружает их при запуске. Для сборки отчётов с настройками по умолчанию достаточно установить само приложение.

![Русские буквы и пример отчёта со шрифтами Source Serif 4, Source Sans 3 и Source Code Pro](../../docs/fonts-preview.png)

[Как подобрать гарнитуру, изменить кегль и настроить редактор](../../docs/FONTS.md)

## Источники и лицензии

Файлы взяты без изменений из папки `OTF` каждого выпуска. На все три семейства распространяется [SIL Open Font License 1.1](https://openfontlicense.org/open-font-license-official-text/). Тексты лицензий поставляются вместе со шрифтами.

| Семейство и выпуск Adobe | Начертания в SARH | Текст лицензии |
| --- | --- | --- |
| [Source Serif 4, 4.005R](https://github.com/adobe-fonts/source-serif/releases/tag/4.005R) | Regular, Italic, Bold, Bold Italic | [Source Serif 4](LICENSE-SourceSerif4.md) |
| [Source Sans 3, 3.052R](https://github.com/adobe-fonts/source-sans/releases/tag/3.052R) | Regular, Italic, Semibold, Bold, Bold Italic | [Source Sans 3](LICENSE-SourceSans3.md) |
| [Source Code Pro, 2.042R](https://github.com/adobe-fonts/source-code-pro/releases/tag/2.042R-u/1.062R-i/1.026R-vf) | Regular, Medium, Bold | [Source Code Pro](LICENSE-SourceCodePro.md) |

По умолчанию SARH набирает основной текст шрифтом Source Serif 4, подписи без засечек шрифтом Source Sans 3, а листинги шрифтом Source Code Pro Medium. У курсивных начертаний Source Code Pro в этом выпуске нет русских букв. Для кириллических комментариев XeLaTeX наклоняет прямое начертание.

## Проверка и установка для других программ

В SARH откройте **Проект → PDF → Установить шрифты**. Можно также скопировать файлы вручную. Откройте терминал в этой папке (`assets/fonts`) и сначала проверьте контрольные суммы.

```bash
sha256sum -c SHA256SUMS
```

Если проверка прошла успешно, установите шрифты для своей учётной записи в Ubuntu или Fedora.

```bash
target="${XDG_DATA_HOME:-$HOME/.local/share}/fonts/sarh"
mkdir -p "$target"
cp --update=none -- ./*.otf ./LICENSE-*.md "$target/"
fc-cache -f "$target"
```

Перезапустите редактор, в котором хотите использовать гарнитуры. Команда `cp --update=none` сохраняет существующие файлы. Если вы скачиваете шрифты напрямую с GitHub, выберите по ссылке в таблице архив со статическими OTF и возьмите соответствующие начертания. При передаче комплекта сохраняйте оригинальные лицензии Adobe.

---

Автор и главный разработчик SARH — Белопольский Степан Сергеевич. Telegram [@madgek](https://t.me/madgek)
