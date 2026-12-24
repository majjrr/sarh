#include "layouttools.h"
#include "buildlayout.h"
#include "storage.h"
#include "style.h"

void applyPreset(PdfOptions &p, bool course)
{
    p.office = p.customLayout = p.cover = p.headers = true;
    p.coverStyle = course ? "project" : "lab";
    p.report = course ? "КУРСОВОЙ ПРОЕКТ" : PdfOptions().report;
    p.toc = course;
    p.beforeToc = course ? 2 : 0;
    p.chapterBreaks = course;
    p.leftMm = course ? 30 : 20;
    p.rightMm = course ? 15 : 20;
    p.topMm = p.bottomMm = 20;
    p.linePercent = course ? 150 : 110;
    p.indentMm = 12.5;
    p.bodySize = course ? 14 : 13;
    p.codeSize = 12;
    p.serif = "Source Serif 4";
    p.mono = course ? "Source Code Pro" : "Source Code Pro Medium";
    p.officeTemplate.clear();
    p.officeStyles.clear();
}

QPushButton *gearButton(const QString &title, const QString &name)
{
    auto *gear = button("gear", title, "Редактировать шаблон и скопировать его текст");
    gear->setObjectName(name);
    gear->setProperty("role", "outline");
    auto *spin = new QVariantAnimation(gear);
    spin->setDuration(530);
    spin->setStartValue(0.);
    spin->setEndValue(180.);
    spin->setEasingCurve(QEasingCurve::OutCubic);
    QObject::connect(spin, &QVariantAnimation::valueChanged, gear, [gear](const QVariant &angle) {
        QPixmap frame(40, 40);
        frame.fill(Qt::transparent);
        QPainter p(&frame);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.translate(20, 20);
        p.rotate(angle.toDouble());
        icon("gear", ink.accent).paint(&p, -18, -18, 36, 36);
        p.end();
        gear->setIcon(QIcon(frame));
    });
    QObject::connect(gear, &QPushButton::clicked, gear, [spin] {
        Preferences prefs;
        prefs.read();
        if (prefs.motion)
            spin->start();
    });
    return gear;
}

namespace
{
const QString writerCover = R"({{ministry}}
{{institution}}

{{department}}
{{discipline}}

# {{report}} № {{number}}

# {{title}}

Выполнил студент | {{author}}
Группа | {{group}}
Специальность | {{specialty}}
Вариант | {{variant}}
Дата | {{workDate}}
Проверил | {{reviewer}}

{{city}}, {{year}} г.)";

const QStringList styleKeys{"body", "h1", "h2", "h3", "title", "caption", "code", "table", "cover"};
QJsonObject styleObject(const QString &s)
{
    return QJsonDocument::fromJson(s.toUtf8()).object();
}
bool validStyles(const QJsonObject &obj)
{
    for (auto i = obj.constBegin(); i != obj.constEnd(); ++i)
        if ((!styleKeys.contains(i.key()) && i.key() != "coverLines") || !i.value().isString())
            return false;
    return true;
}
QPlainTextEdit *source(const QString &text)
{
    auto *editor = new QPlainTextEdit(text);
    editor->setFont(QFont("Source Code Pro", 11));
    editor->document()->setDocumentMargin(14);
    editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    editor->setStyleSheet("QPlainTextEdit {border:1px solid " + ink.line + ";background:" + ink.surface +
                          ";}");
    return editor;
}

const QStringList privateFields{"title", "number",   "version",  "year",    "author", "course",
                                "group", "reviewer", "workDate", "variant", "logo",   "officeTemplate"};
} // namespace
void editTemplates(QWidget *parent, PdfOptions &p, int index)
{
    QDialog d(parent);
    d.setObjectName("advancedTemplates");
    d.setWindowTitle("Редактор шаблонов · SARH");
    d.resize(QSize(840, 650).boundedTo(d.screen()->availableSize() - QSize(40, 85)));
    auto *layout = new QVBoxLayout(&d);
    auto *tabs = new QTabWidget;
    auto styles = styleObject(p.officeStyles);
    auto cover = styles.take("coverLines").toString();
    for (const auto &key : styleKeys)
        if (!styles.contains(key))
            styles[key] = "";
    QJsonObject base;
    for (const auto &key : styleKeys)
        base[key] = "";
    const QStringList defaults{writerCover, QString::fromUtf8(QJsonDocument(base).toJson()),
                               BuildLayout::defaultCover(p), BuildLayout::defaultPreamble(p)};
    const QStringList names{"Титул Writer", "Стили Writer", "Титул .tex", "Преамбула .tex"};
    const QStringList values{cover, QString::fromUtf8(QJsonDocument(styles).toJson()), p.coverTex,
                             p.preambleTex};
    const QStringList notes{
        "Начните крупную строку с #. Знак | разделяет подпись и значение. Доступны также {{course}} и "
        "{{specialty}}. Исходный титул SARH используется, пока вы не изменили образец.",
        "Задайте имена стилей абзаца из вашего OTT или ODT. Пустое значение включает автоматический выбор. "
        "body — текст, h1…h3 — заголовки, caption — подписи, code — код.",
        "Титул документации Doxygen. Сохраняйте фигурные скобки вокруг полей. Для логотипа используйте "
        "{{logo}}. Используйте только проверенный код TeX.",
        "Преамбула XeLaTeX задаёт вёрстку документации Doxygen. Служебные метки связывают код с полями "
        "настроек. Скопируйте образец перед правкой."};
    for (int i = 0; i < names.size(); ++i)
        tabs->addTab(source(values[i].isEmpty() ? defaults[i] : values[i]), names[i]);
    auto *help = label(notes[index], "muted");
    help->setWordWrap(true);
    help->setMinimumHeight(52);
    layout->addWidget(tabs, 1);
    layout->addWidget(help);
    auto *bar = new QHBoxLayout;
    auto *copy = button("copy", "Копировать", "Скопировать текст текущего шаблона");
    auto *reset = button("tools", "Исходный", "Вернуть встроенный шаблон этой вкладки");
    auto *cancel = button("", "Отмена", "Закрыть без изменений");
    auto *apply = button("check", "Применить", "Применить к проекту", true);
    apply->setObjectName("applyTemplates");
    bar->addWidget(copy);
    bar->addWidget(reset);
    bar->addStretch();
    bar->addWidget(cancel);
    bar->addWidget(apply);
    layout->addLayout(bar);
    auto at = [&](int n) { return static_cast<QPlainTextEdit *>(tabs->widget(n)); };
    QObject::connect(tabs, &QTabWidget::currentChanged, &d, [&](int n) { help->setText(notes[n]); });
    QObject::connect(copy, &QPushButton::clicked, &d, [&] {
        QApplication::clipboard()->setText(at(tabs->currentIndex())->toPlainText());
        QToolTip::showText(copy->mapToGlobal(QPoint(0, 0)), "Шаблон скопирован", copy);
    });
    QObject::connect(reset, &QPushButton::clicked, &d, [&] {
        auto n = tabs->currentIndex();
        at(n)->selectAll();
        at(n)->insertPlainText(defaults[n]);
    });
    QObject::connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
    QObject::connect(apply, &QPushButton::clicked, &d, [&] {
        QJsonParseError err;
        auto raw = QJsonDocument::fromJson(at(1)->toPlainText().toUtf8(), &err);
        if (!raw.isObject() || !validStyles(raw.object()) || raw.object().contains("coverLines")) {
            tabs->setCurrentIndex(1);
            help->setText(err.error ? "Ошибка JSON. " + err.errorString()
                                    : "Проверьте названия ключей и строковые значения стилей.");
            return;
        }
        auto obj = raw.object();
        for (auto key : styleKeys)
            if (obj.value(key).toString().isEmpty())
                obj.remove(key);
        auto custom = [&](int n) {
            const auto s = at(n)->toPlainText();
            return s == defaults[n] || s.trimmed().isEmpty() ? QString() : s;
        };
        if (!custom(0).isEmpty())
            obj["coverLines"] = custom(0);
        p.officeStyles =
            obj.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        p.coverTex = custom(2);
        p.preambleTex = custom(3);
        d.accept();
    });
    tabs->setCurrentIndex(index);
    d.exec();
}

void exportStyle(QWidget *parent, const PdfOptions &p)
{
    auto path = QFileDialog::getSaveFileName(parent, "Профиль оформления без данных студента", "style.json",
                                             "Профиль SARH (*.json)");
    if (path.isEmpty())
        return;
    if (!path.endsWith(".json", Qt::CaseInsensitive)) {
        QMessageBox::information(parent, "Профиль", "Укажите имя с расширением .json.");
        return;
    }
    auto obj = pdfJson(p);
    for (const auto &key : privateFields)
        obj.remove(key);
    obj["officeStyles"] = styleObject(p.officeStyles);
    const auto data = QJsonDocument(QJsonObject{{"format", "sarh/style/1"}, {"options", obj}}).toJson();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        QMessageBox::warning(parent, "Запись профиля", file.errorString());
}
bool importStyle(QWidget *parent, PdfOptions &p)
{
    auto path = QFileDialog::getOpenFileName(parent, "Импорт оформления", {}, "Профиль SARH (*.json)");
    if (path.isEmpty())
        return false;
    QFile file(path);
    auto fail = [&] {
        QMessageBox::warning(parent, "Профиль оформления",
                             "Нужен корректный профиль SARH в формате JSON до 1 МБ.");
        return false;
    };
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024)
        return fail();
    auto root = QJsonDocument::fromJson(file.readAll()).object();
    auto obj = root["options"].toObject();
    if (root["format"] != "sarh/style/1" || obj.isEmpty() || !obj.value("officeStyles").isObject() ||
        !validStyles(obj.value("officeStyles").toObject()))
        return fail();
    obj["officeStyles"] =
        QString::fromUtf8(QJsonDocument(obj["officeStyles"].toObject()).toJson(QJsonDocument::Compact));
    auto dest = pdfJson(p);
    for (auto i = obj.constBegin(); i != obj.constEnd(); ++i) {
        if (privateFields.contains(i.key()))
            continue;
        if (!dest.contains(i.key()) || dest[i.key()].type() != i.value().type())
            return fail();
        dest.insert(i.key(), i.value());
    }
    p = readPdf(dest);
    return true;
}

QString cmakeExample(int mode, bool automatic)
{
    QString target = "add_custom_target(sarh_docs" + QString(automatic ? " ALL" : "") + "\n";
    if (mode == 2)
        return QString(
                   "find_package(Doxygen REQUIRED)\nset(DOXYGEN_GENERATE_HTML YES)\n"
                   "set(DOXYGEN_GENERATE_LATEX NO)\nset(DOXYGEN_SOURCE_BROWSER YES)\n"
                   "set(DOXYGEN_EXTRACT_ALL YES)\nset(DOXYGEN_EXCLUDE_PATTERNS \"*/build*/*\" \"*/.git/*\")\n"
                   "doxygen_add_docs(sarh_docs \"${CMAKE_CURRENT_SOURCE_DIR}\"%1)\n")
            .arg(automatic ? " ALL" : "");
    const auto input = mode == 0 ? "--api-only \"${CMAKE_CURRENT_SOURCE_DIR}\""
                                 : "\"${CMAKE_CURRENT_SOURCE_DIR}/report.sarh\"";
    return "find_program(SARH_BIN NAMES sarh REQUIRED)\n" + target +
           "    COMMAND \"${SARH_BIN}\" --build \"${CMAKE_CURRENT_BINARY_DIR}/documentation.pdf\"\n"
           "            " +
           input + "\n    VERBATIM\n)\n";
}

void cmakeDialog(QWidget *parent)
{
    QDialog d(parent);
    d.setWindowTitle("Документация при сборке CMake");
    d.setObjectName("cmakeDialog");
    d.resize(QSize(760, 490).boundedTo(d.screen()->availableSize() - QSize(40, 85)));
    auto *layout = new QVBoxLayout(&d);
    auto *mode = new QComboBox;
    mode->addItems({"PDF кода и README.md", "По проекту report.sarh", "HTML через Doxygen без SARH"});
    auto *automatic = new QCheckBox("При каждой сборке проекта (ALL)");
    automatic->setChecked(true);
    auto *text = source("");
    text->setReadOnly(true);
    auto *tip = label("", "muted");
    tip->setWordWrap(true);
    auto *copy = button("copy", "Копировать CMake", "Скопировать фрагмент в буфер обмена", true);
    auto *close = button("", "Закрыть", "Вернуться к проекту");
    layout->addWidget(mode);
    layout->addWidget(automatic);
    layout->addWidget(text, 1);
    layout->addWidget(tip);
    auto *row = new QHBoxLayout;
    row->addStretch();
    row->addWidget(close);
    row->addWidget(copy);
    layout->addLayout(row);
    auto update = [&] {
        text->setPlainText(cmakeExample(mode->currentIndex(), automatic->isChecked()));
        tip->setText(
            "Вставьте в CMakeLists.txt после project(). " +
            QString(mode->currentIndex() == 1 ? "Сохраните report.sarh рядом с CMakeLists.txt. " : "") +
            (mode->currentIndex() == 2
                 ? "Откройте html/index.html в каталоге сборки."
                 : "Установите sarh в PATH. Результат — documentation.pdf в каталоге сборки.") +
            "\nДля отдельного запуска выполните cmake --build build --target sarh_docs");
        copy->setText("Копировать CMake");
    };
    QObject::connect(mode, &QComboBox::currentIndexChanged, &d, update);
    QObject::connect(automatic, &QCheckBox::toggled, &d, update);
    QObject::connect(copy, &QPushButton::clicked, &d, [&] {
        QApplication::clipboard()->setText(text->toPlainText());
        copy->setText("Скопировано");
    });
    QObject::connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    update();
    d.exec();
}

bool writePage(QWidget *parent, const Page &page, const PdfOptions &options, QString &output)
{
    QDialog d(parent);
    d.setObjectName("textMode");
    d.setWindowTitle("Визуальный редактор · " + page.title);
    d.resize(QSize(830, 680).boundedTo(d.screen()->availableSize() - QSize(40, 90)));
    auto *layout = new QVBoxLayout(&d);
    auto *tools = new QHBoxLayout;
    layout->addLayout(tools);
    auto *editor = new QTextEdit;
    editor->setObjectName("formattedText");
    editor->setAcceptRichText(false);
    editor->setFont(QFont(options.serif, options.bodySize));
    editor->setStyleSheet("QTextEdit{border:1px solid " + ink.line + ";background:" + ink.surface + ";}");
    editor->document()->setDocumentMargin(30);
    auto *kind = new QComboBox;
    kind->addItems({"Обычный текст", "Заголовок 1", "Заголовок 2", "Заголовок 3"});
    tools->addWidget(kind);
    // Keep the first heading and its Doxygen ID byte-for-byte, outside Qt's Markdown round trip.
    auto heading = QRegularExpression(R"(^\s*(?:#\s+|[@\\](?:mainpage|page)\s+)[^\n]*\n?)")
                       .match(page.markdown)
                       .captured(0);
    auto body = page.markdown.mid(heading.size());
    if (!heading.isEmpty())
        heading = heading.trimmed() + "\n\n";
    editor->document()->setBaseUrl(page.baseDir.isEmpty() ? QUrl() : QUrl::fromLocalFile(page.baseDir + "/"));
    editor->document()->setMarkdown(body,
                                    QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) |
                                        QTextDocument::MarkdownNoHTML);
    editor->document()->setModified(false);
    auto tool = [&](QString key, QString hint, const std::function<void()> &operation) {
        auto *b = button(key, "", hint);
        tools->addWidget(b);
        QObject::connect(b, &QPushButton::clicked, &d, [&, operation] {
            operation();
            editor->setFocus();
        });
    };
    QObject::connect(kind, &QComboBox::activated, &d, [&](int n) {
        auto c = editor->textCursor();
        auto f = c.blockFormat();
        f.setHeadingLevel(n);
        c.setBlockFormat(f);
        c.select(QTextCursor::BlockUnderCursor);
        QTextCharFormat style;
        style.setFontWeight(n ? QFont::Bold : QFont::Normal);
        style.setFontPointSize(options.bodySize + (n ? (4 - n) * 2 : 0));
        c.mergeCharFormat(style);
        editor->setFocus();
    });
    QObject::connect(editor, &QTextEdit::cursorPositionChanged, &d, [&] {
        kind->setCurrentIndex(qBound(0, editor->textCursor().blockFormat().headingLevel(), 3));
    });
    tool("bold", "Полужирный",
         [&] { editor->setFontWeight(editor->fontWeight() >= QFont::Bold ? QFont::Normal : QFont::Bold); });
    tool("italic", "Курсив", [&] { editor->setFontItalic(!editor->fontItalic()); });
    tool("list", "Маркированный список", [&] { editor->textCursor().createList(QTextListFormat::ListDisc); });
    tool("table", "Таблица из трёх строк и двух столбцов", [&] {
        QTextTableFormat f;
        f.setHeaderRowCount(1);
        f.setCellPadding(5);
        f.setWidth(QTextLength(QTextLength::PercentageLength, 100));
        editor->textCursor().insertTable(3, 2, f);
    });
    tools->addStretch();
    auto *inspect = button("code", "Разметка", "Показать результат преобразования в Markdown");
    inspect->setCheckable(true);
    tools->addWidget(inspect);
    auto *title = label(page.title, "heading");
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    layout->addWidget(title);
    auto *formatted = source("");
    formatted->setReadOnly(true);
    formatted->hide();
    layout->addWidget(editor, 1);
    layout->addWidget(formatted, 1);
    auto *hint =
        label("Заголовок страницы меняется по F2. Сложные конструкции Markdown и Doxygen могут измениться. "
              "Кнопка «Разметка» покажет результат, Ctrl+Z в основном редакторе отменит правку.",
              "muted");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto *row = new QHBoxLayout;
    auto *cancel = button("", "Отмена", "Оставить исходный текст");
    auto *apply = button("check", "Вставить в страницу", "Сохранить текст с базовым форматированием", true);
    apply->setObjectName("applyText");
    row->addStretch();
    row->addWidget(cancel);
    row->addWidget(apply);
    layout->addLayout(row);
    auto markdown = [&] {
        return editor->document()->isModified() ? heading + editor->toMarkdown() : page.markdown;
    };
    QObject::connect(inspect, &QPushButton::toggled, &d, [&](bool on) {
        if (on)
            formatted->setPlainText(markdown());
        formatted->setVisible(on);
        editor->setVisible(!on);
        for (int i = 0; i < tools->count() - 1; ++i)
            if (auto *w = tools->itemAt(i)->widget())
                w->setEnabled(!on);
    });
    QObject::connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
    QObject::connect(apply, &QPushButton::clicked, &d, &QDialog::accept);
    if (!d.exec() || !editor->document()->isModified())
        return false;
    output = markdown();
    return true;
}
