#include "dialogs.h"
#include "diagnostics.h"
#include "storage.h"
#include <QtConcurrent>

PdfOptions defaultPdf()
{
    QSettings s(configPath(), QSettings::IniFormat);
    s.beginGroup("pdf");
    auto obj = pdfJson(PdfOptions{});
    for (const auto &key : s.childKeys()) {
        auto value = s.value(key);
        if (obj.value(key).isBool())
            obj[key] = value.toBool();
        else if (obj.value(key).isDouble())
            obj[key] = value.toInt();
        else if (obj.value(key).isString())
            obj[key] = value.toString();
    }
    return readPdf(obj);
}

namespace
{
void installFonts(QWidget *parent)
{
    QDir from(dataPath("assets/fonts"));
    QString target = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/fonts/sarh";
    if (!QDir().mkpath(target)) {
        QMessageBox::warning(parent, "Шрифты", "Не удалось создать " + target);
        return;
    }
    QStringList failed;
    int count = 0;
    for (const QString &font : from.entryList({"*.otf", "LICENSE-*"})) {
        QString dest = QDir(target).filePath(font);
        if (QFile::exists(dest))
            continue;
        if (!QFile::copy(from.filePath(font), dest))
            failed << font;
        else if (font.endsWith(".otf"))
            ++count;
    }
    if (!failed.isEmpty()) {
        QMessageBox::warning(parent, "Не удалось скопировать", failed.join('\n'));
        return;
    }
    QProcess::startDetached("fc-cache", {"-f", target});
    QMessageBox::information(
        parent, "Шрифты",
        QString("Добавлено файлов шрифтов — %1.\nСуществующие файлы сохранены.\n%2\n\nПерезапустите другие "
                "редакторы, чтобы увидеть новые шрифты.")
            .arg(count)
            .arg(target));
}
QWidget *systemTab(PdfOptions &options)
{
    auto *tab = new QWidget;
    auto *layout = new QVBoxLayout(tab);
    auto *top = new QHBoxLayout;
    top->addWidget(label(systemName(), "heading"));
    top->addStretch();
    auto *check = button("tools", "Проверить", "Повторить проверку программ и модулей");
    top->addWidget(check);
    layout->addLayout(top);
    auto *result = new QTextBrowser;
    result->setOpenLinks(false);
    layout->addWidget(result);
    auto *copy = button("copy", "Скопировать команду", "Установка недостающих обязательных пакетов");
    layout->addWidget(copy);
    auto *watch = new QFutureWatcher<QList<Dependency>>(tab);
    QObject::connect(watch, &QFutureWatcherBase::finished, tab, [=] {
        check->setEnabled(true);
        auto items = watch->result();
        auto command = installCommand(items);
        QString html;
        for (auto &item : items) {
            QString state = item.available  ? "Установлено"
                            : item.required ? "Нужно установить"
                                            : "По желанию";
            QString color = item.available ? ink.accent : item.required ? ink.error : ink.muted;
            html += "<p><b>" + item.name.toHtmlEscaped() + "</b> &nbsp; <span style='color:" + color + "'>" +
                    state + "</span><br>" + item.detail.toHtmlEscaped();
            if (!item.available)
                html += "<br><code>" + installCommand(item).toHtmlEscaped() + "</code>";
            html += "</p>";
        }
        html += "<p>Для сборки SARH вызывает Doxygen напрямую. Графический Doxywizard можно установить "
                "отдельно.</p>";
        if (!command.isEmpty())
            html += "<b>Все обязательные пакеты</b><p><code>" + command.toHtmlEscaped() + "</code></p>";
        result->setHtml(html);
        copy->setVisible(!command.isEmpty());
        copy->setProperty("command", command);
    });
    QObject::connect(check, &QPushButton::clicked, tab, [=, &options] {
        check->setEnabled(false);
        copy->hide();
        result->setPlainText("Идёт проверка…");
        watch->setFuture(QtConcurrent::run(checkDependencies, options.graphs, options.index));
    });
    QObject::connect(copy, &QPushButton::clicked, tab,
                     [=] { QApplication::clipboard()->setText(copy->property("command").toString()); });
    check->click();
    return tab;
}
} // namespace

void manual(QWidget *parent, const QString &file)
{
    QDialog d(parent);
    d.setWindowTitle("Руководство SARH");
    d.resize(800, 680);
    auto *layout = new QVBoxLayout(&d);
    auto *nav = new QHBoxLayout;
    auto *text = new QTextBrowser;
    text->setOpenLinks(false);
    auto open = [=](const QString &path) {
        QFile f(dataPath(path));
        if (!f.open(QIODevice::ReadOnly)) {
            text->setPlainText(f.errorString() + "\n" + f.fileName());
            return;
        }
        text->document()->setBaseUrl(QUrl::fromLocalFile(QFileInfo(f).absolutePath() + "/"));
        text->setMarkdown(QString::fromUtf8(f.readAll()));
        text->moveCursor(QTextCursor::Start);
    };
    QObject::connect(text, &QTextBrowser::anchorClicked, &d, [=](const QUrl &url) {
        if (url.scheme() == "https")
            QDesktopServices::openUrl(url);
        else if (url.isLocalFile() && url.path().endsWith(".md") &&
                 QFileInfo(url.toLocalFile())
                     .canonicalFilePath()
                     .startsWith(QDir(dataPath(".")).canonicalPath() + "/"))
            open(QDir(dataPath(".")).relativeFilePath(url.toLocalFile()));
        else if (!url.fragment().isEmpty())
            text->scrollToAnchor(url.fragment());
    });
    for (auto pair : QList<QPair<QString, QString>>{{"Работа в SARH", "docs/USER.md"},
                                                    {"Установка", "docs/INSTALL.md"},
                                                    {"Шрифты", "assets/fonts/README.md"},
                                                    {"Разработка", "docs/DEVELOPER.md"}}) {
        auto *b = button("", pair.first, pair.first);
        nav->addWidget(b);
        QObject::connect(b, &QPushButton::clicked, &d, [=] { open(pair.second); });
    }
    nav->addStretch();
    layout->addLayout(nav);
    layout->addWidget(text);
    auto *close = button("", "Закрыть", "Закрыть руководство");
    layout->addWidget(close, 0, Qt::AlignRight);
    QObject::connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    open(file);
    d.exec();
}

bool preferencesDialog(QWidget *parent, Project &project, Preferences &prefs, int initialTab)
{
    auto p = project.pdf;
    auto ui = prefs;
    auto root = project.root;
    QDialog d(parent);
    d.setObjectName("preferences");
    d.setWindowTitle("Настройки SARH");
    d.resize(740, 630);
    auto *layout = new QVBoxLayout(&d);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    auto *tabs = new QTabWidget;
    layout->addWidget(tabs);
    auto tab = [&](QString title) {
        auto *area = new QScrollArea;
        area->setWidgetResizable(true);
        auto *page = new QWidget;
        auto *form = new QFormLayout(page);
        form->setContentsMargins(18, 18, 18, 18);
        form->setHorizontalSpacing(16);
        form->setVerticalSpacing(10);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        area->setWidget(page);
        tabs->addTab(area, title);
        return form;
    };
    auto field = [&](QFormLayout *form, QString text, QString &value, QString hint = "") {
        auto *e = new QLineEdit(value);
        e->setPlaceholderText(hint);
        e->setClearButtonEnabled(true);
        e->setAccessibleName(text);
        QObject::connect(e, &QLineEdit::textChanged, &d, [&value](const QString &s) { value = s.trimmed(); });
        form->addRow(text, e);
        return e;
    };
    auto number = [&](QFormLayout *form, QString text, int &value, int low, int high, QString suffix = "") {
        auto *e = new QSpinBox;
        e->setRange(low, high);
        e->setValue(value);
        e->setSuffix(suffix);
        QObject::connect(e, &QSpinBox::valueChanged, &d, [&value](int n) { value = n; });
        form->addRow(text, e);
    };
    auto box = [&](QFormLayout *form, QString text, bool &value) {
        auto *e = new QCheckBox(text);
        e->setChecked(value);
        QObject::connect(e, &QCheckBox::toggled, &d, [&value](bool on) { value = on; });
        form->addRow(e);
        return e;
    };
    auto choices = [&](QFormLayout *form, QString text, QStringList choices, int index) {
        auto *e = new QComboBox;
        e->addItems(choices);
        e->setCurrentIndex(index);
        form->addRow(text, e);
        return e;
    };
    auto font = [&](QFormLayout *form, QString text, QString &value) {
        auto names = QFontDatabase::families(QFontDatabase::Cyrillic);
        if (!names.contains("Source Code Pro Medium"))
            names.prepend("Source Code Pro Medium");
        if (!names.contains(value))
            names.prepend(value);
        auto *e = choices(form, text, names, names.indexOf(value));
        e->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        QObject::connect(e, &QComboBox::currentTextChanged, &d, [&value](const QString &s) { value = s; });
        return e;
    };
    auto note = [&](QFormLayout *form, QString text) {
        auto *l = label(text, "muted");
        l->setWordWrap(true);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(l);
    };
    auto path = [&](QFormLayout *form, QString text, QString &value, bool folder) {
        auto *row = new QHBoxLayout;
        auto *e = new QLineEdit(value);
        e->setClearButtonEnabled(true);
        e->setPlaceholderText(folder ? "Можно собрать только страницы Markdown" : "Не выбран");
        auto *pick = button("open", "Выбрать", text);
        row->addWidget(e);
        row->addWidget(pick);
        form->addRow(text, row);
        QObject::connect(pick, &QPushButton::clicked, &d, [=, &d] {
            QString file = folder
                               ? QFileDialog::getExistingDirectory(&d, "Исходный код", e->text())
                               : QFileDialog::getOpenFileName(&d, "Логотип", e->text(),
                                                              "Изображения (*.png *.jpg *.jpeg *.ico *.svg)");
            if (!file.isEmpty())
                e->setText(file);
        });
        QObject::connect(e, &QLineEdit::textChanged, &d, [&value](const QString &s) { value = s.trimmed(); });
    };
    auto *cover = tab("Титул");
    auto *title = field(cover, "Название / тема", p.title, "Введите название");
    title->setObjectName("pdfTitle");
    auto *variant = choices(cover, "Оформление", {"Лабораторная работа", "Документация приложения"},
                            p.coverStyle == "lab" ? 0 : 1);
    auto *report = field(cover, "Вид работы", p.report, "КУРСОВОЙ ПРОЕКТ");
    auto *id = field(cover, "Номер работы", p.number);
    id->setEnabled(p.coverStyle == "lab");
    QObject::connect(variant, &QComboBox::currentIndexChanged, &d, [=, &p](int n) {
        p.coverStyle = n ? "project" : "lab";
        id->setEnabled(!n);
        if (p.report == PdfOptions().report || p.report == "КУРСОВОЙ ПРОЕКТ")
            report->setText(n ? "КУРСОВОЙ ПРОЕКТ" : PdfOptions().report);
    });
    field(cover, "Версия", p.version);
    path(cover, "Логотип", p.logo, false);
    field(cover, "Город", p.city);
    number(cover, "Год", p.year, 1900, 2200);
    box(cover, "Добавить титульный лист", p.cover);
    note(cover, "Пустые поля не попадут в документ. Сведения об учебном заведении и авторе находятся на "
                "вкладке «Автор».");
    auto *author = tab("Автор");
    field(author, "Ведомство", p.ministry);
    auto *institution = new QPlainTextEdit(p.institution);
    institution->setMaximumHeight(88);
    institution->setPlaceholderText("Название организации. Enter добавляет строку.");
    institution->setFrameShape(QFrame::Box);
    institution->setStyleSheet("border:1px solid " + ink.line + ";");
    author->addRow("Организация", institution);
    QObject::connect(institution, &QPlainTextEdit::textChanged, &d,
                     [&] { p.institution = institution->toPlainText(); });
    field(author, "Отделение", p.department);
    field(author, "Автор", p.author);
    field(author, "Курс", p.course);
    field(author, "Группа", p.group);
    field(author, "Специальность", p.specialty);
    field(author, "Проверил", p.reviewer);
    auto *print = tab("PDF");
    font(print, "Текст", p.serif);
    font(print, "Без засечек", p.sans);
    QStringList sizes{"10", "11", "12", "14"};
    auto *size = choices(print, "Кегль текста, пт", sizes, sizes.indexOf(QString::number(p.bodySize)));
    QObject::connect(size, &QComboBox::currentTextChanged, &d, [&](QString t) { p.bodySize = t.toInt(); });
    number(print, "Поля А4", p.margin, 10, 40, " мм");
    box(print, "Содержание со ссылками", p.toc);
    number(print, "Глубина содержания", p.tocDepth, 0, 4);
    box(print, "Колонтитулы", p.headers);
    box(print, "Предметный указатель", p.index);
    note(print, "Глубина 0 оставляет только главы. Для тела программы и примеров откройте «Код». Шрифты "
                "Adobe уже входят в комплект.");
    auto *fontRow = new QHBoxLayout;
    auto *install = button("import", "Установить шрифты", "Копировать шрифты SARH в профиль Linux");
    auto *fonts = button("book", "Источники и лицензии", "Инструкция по установке");
    fontRow->addWidget(install);
    fontRow->addWidget(fonts);
    fontRow->addStretch();
    print->addRow(fontRow);
    QObject::connect(install, &QPushButton::clicked, &d, [&] { installFonts(&d); });
    QObject::connect(fonts, &QPushButton::clicked, &d, [&] { manual(&d, "assets/fonts/README.md"); });
    auto *code = tab("Код");
    path(code, "Папка исходников", root, true);
    font(code, "Моноширинный шрифт", p.mono);
    number(code, "Кегль кода", p.codeSize, 6, 18, " пт");
    QStringList styles{"color", "gray", "mono"};
    auto *colors = choices(code, "Подсветка PDF", {"Цветная", "Оттенки серого", "Чёрный текст"},
                           styles.indexOf(p.codeStyle));
    QObject::connect(colors, &QComboBox::currentIndexChanged, &d, [&](int n) { p.codeStyle = styles[n]; });
    box(code, "Документация кода через Doxygen", p.api);
    box(code, "Добавить листинги исходников", p.listings);
    box(code, "Включить элементы без комментариев", p.extractAll);
    box(code, "Включить закрытые члены классов", p.extractPrivate);
    box(code, "Графы связей классов и файлов (Graphviz)", p.graphs);
    note(code,
         "Папку можно заменить без изменения страниц. Сборку запускайте только для доверенных проектов.");
    auto *look = tab("Вид");
    auto *theme = choices(look, "Тема", {"Бумага", "Графит", "Чертёж"}, ui.theme);
    theme->setObjectName("theme");
    QObject::connect(theme, &QComboBox::currentIndexChanged, &d, [&](int n) { ui.theme = n; });
    font(look, "Интерфейс", ui.family);
    number(look, "Размер интерфейса", ui.size, 9, 15, " пт");
    font(look, "Редактор", ui.editor);
    number(look, "Размер в редакторе", ui.editSize, 8, 26, " пт");
    box(look, "Номера строк", ui.numbers);
    box(look, "Прокручивать просмотр вместе с текстом", ui.sync);
    box(look, "Плавное появление подсказок и просмотра", ui.motion);
    note(look, "Файл настроек\n" + configPath());
    auto *config = button("open", "Показать папку настроек", "Открыть в файловом менеджере");
    look->addRow(config);
    QObject::connect(config, &QPushButton::clicked, &d, [] {
        auto dir = QFileInfo(configPath()).absolutePath();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });
    tabs->addTab(systemTab(p), "Система");
    tabs->setCurrentIndex(initialTab);
    auto *actions = new QHBoxLayout;
    auto *remember = new QCheckBox("Запомнить оформление для новых проектов");
    remember->setToolTip("Включая сведения об авторе, без названия, версии, номера и папки кода");
    actions->addWidget(remember);
    actions->addStretch();
    auto *cancel = button("", "Отмена", "Закрыть без изменений");
    actions->addWidget(cancel);
    auto *save = button("check", "Применить", "Применить настройки", true);
    actions->addWidget(save);
    layout->addLayout(actions);
    save->setObjectName("applySettings");
    QObject::connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
    QObject::connect(save, &QPushButton::clicked, &d, [&] {
        if (p.title.isEmpty()) {
            tabs->setCurrentIndex(0);
            title->setFocus();
            return;
        }
        if (!root.isEmpty())
            root = QFileInfo(root).absoluteFilePath();
        if (!p.logo.isEmpty())
            p.logo = QFileInfo(p.logo).absoluteFilePath();
        if (remember->isChecked()) {
            auto defaults = pdfJson(p);
            for (auto key : {"title", "number", "version", "year"})
                defaults.remove(key);
            QSettings s(configPath(), QSettings::IniFormat);
            s.beginGroup("pdf");
            for (auto it = defaults.constBegin(); it != defaults.constEnd(); ++it)
                s.setValue(it.key(), it.value().toVariant());
        }
        d.accept();
    });
    if (!d.exec())
        return false;
    prefs = ui;
    prefs.save();
    project.root = root;
    project.pdf = p;
    return true;
}
