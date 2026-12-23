# Шрифты

SARH поставляется со статическими шрифтами OpenType от Adobe. Файлы OTF взяты без изменений из папки `OTF` каждого выпуска. На них распространяется [SIL Open Font License 1.1](https://openfontlicense.org/open-font-license-official-text/).

| Семейство и выпуск | Начертания | Лицензия |
| --- | --- | --- |
| [Source Serif 4, 4.005R](https://github.com/adobe-fonts/source-serif/releases/tag/4.005R) | Regular, Italic, Bold, Bold Italic | [Adobe](LICENSE-SourceSerif4.md) |
| [Source Sans 3, 3.052R](https://github.com/adobe-fonts/source-sans/releases/tag/3.052R) | Regular, Italic, Semibold, Bold, Bold Italic | [Adobe](LICENSE-SourceSans3.md) |
| [Source Code Pro, 2.042R](https://github.com/adobe-fonts/source-code-pro/releases/tag/2.042R-u/1.062R-i/1.026R-vf) | Regular, Medium, Bold | [Adobe](LICENSE-SourceCodePro.md) |

Текст отчёта набирается шрифтом Source Serif 4, надписи без засечек используют Source Sans 3, а фрагменты кода по умолчанию используют Source Code Pro Medium. У курсивных начертаний Source Code Pro в этом выпуске нет русских букв. Для них XeLaTeX наклоняет прямое начертание. Так кириллица остаётся читаемой даже в курсивных комментариях.

## Установка для других программ

SARH загружает шрифты из своего комплекта. Если они нужны в других редакторах, откройте терминал в этой папке и выполните команды для своей учётной записи в Ubuntu или Fedora.

```bash
mkdir -p ~/.local/share/fonts/sarh
cp ./*.otf ~/.local/share/fonts/sarh/
fc-cache -f ~/.local/share/fonts/sarh
```

Перезапустите редактор. При ручной загрузке по ссылкам выше выберите архив выпуска со статическими OTF и скопируйте нужные файлы из него в ту же папку. Для проверки комплекта в исходном каталоге выполните `sha256sum -c SHA256SUMS`.
