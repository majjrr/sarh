#include "dialogs.h"
#include "diagnostics.h"
#include "storage.h"
#include "editor.h"
#include "publish.h"
#include "export.h"
#include "layouttools.h"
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
            obj[key] = value.toDouble();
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
QWidget *systemTab(const Project &project, QTabWidget *tabs)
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
    QObject::connect(check, &QPushButton::clicked, tab, [=] {
        check->setEnabled(false);
        copy->hide();
        result->setPlainText("Идёт проверка…");
        watch->setFuture(QtConcurrent::run(projectDependencies, project));
    });
    QObject::connect(copy, &QPushButton::clicked, tab,
                     [=] { QApplication::clipboard()->setText(copy->property("command").toString()); });
    copy->hide();
    QObject::connect(tabs, &QTabWidget::currentChanged, tab, [=] {
        if (tabs->currentWidget() == tab && result->document()->isEmpty())
            check->click();
    });
    return tab;
}
class SettingsDialog final : public QDialog
{
  public:
    QTabWidget *tabs = new QTabWidget;
    QHBoxLayout *actions = new QHBoxLayout;
    QPushButton *apply = button("check", "Применить", "Применить настройки", true);

    SettingsDialog(QWidget *parent, const QString &id, const QString &title, const QSize &size)
        : QDialog(parent)
    {
        setObjectName(id);
        setWindowTitle(title);
        resize(size.boundedTo(screen()->availableSize() - QSize(32, 80)));
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(16, 16, 16, 16);
        layout->setSpacing(12);
        layout->addWidget(tabs);
        auto *cancel = button("", "Отмена", "Закрыть без изменений");
        cancel->setObjectName("cancelSettings");
        apply->setObjectName("applySettings");
        apply->setDefault(true);
        actions->addStretch();
        actions->addWidget(cancel);
        actions->addWidget(apply);
        layout->addLayout(actions);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    }

    QWidget *tabPage(const QString &name)
    {
        auto *area = new QScrollArea;
        area->setWidgetResizable(true);
        auto *page = new QWidget;
        area->setWidget(page);
        tabs->addTab(area, name);
        return page;
    }
};

QComboBox *fontChoice(QString &value, const QString &name)
{
    auto names = QFontDatabase::families(QFontDatabase::Cyrillic);
    if (!names.contains("Source Code Pro Medium"))
        names.prepend("Source Code Pro Medium");
    if (!names.contains(value))
        names.prepend(value);
    auto *combo = new QComboBox;
    combo->setAccessibleName(name);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(12);
    combo->addItems(names);
    combo->setCurrentText(value);
    QObject::connect(combo, &QComboBox::currentTextChanged, combo, [&value](const QString &s) { value = s; });
    return combo;
}

QSpinBox *integerChoice(int &value, const QString &name, int min, int max, const QString &suffix)
{
    auto *spin = new QSpinBox;
    spin->setAccessibleName(name);
    spin->setRange(min, max);
    spin->setValue(value);
    spin->setSuffix(suffix);
    QObject::connect(spin, &QSpinBox::valueChanged, spin, [&value](int n) { value = n; });
    return spin;
}

QCheckBox *toggle(bool &value, const QString &text, const QString &name = {})
{
    auto *box = new QCheckBox(text);
    box->setObjectName(name);
    box->setChecked(value);
    QObject::connect(box, &QCheckBox::toggled, box, [&value](bool on) { value = on; });
    return box;
}

class ThemeButton final : public QAbstractButton
{
    const Theme &theme;
    QPixmap sample;

  public:
    explicit ThemeButton(int id) : theme(themes().at(id))
    {
        setCheckable(true);
        setObjectName("theme" + QString::number(id));
        setText(theme.name);
        setAccessibleName(theme.name);
        setToolTip((theme.dark ? "Тёмная тема «" : "Светлая тема «") + theme.name + "»");
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void renderSample(const Preferences &ui)
    {
        sample = Editor::themeSample(theme.colors, ui.editor, ui.numbers);
        update();
    }

    QSize sizeHint() const override { return {144, 84 + fontMetrics().height()}; }
    QSize minimumSizeHint() const override { return {98, sizeHint().height()}; }

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const int h = qMin(78, (width() - 6) / 2);
        const QRect view((width() - 2 * h) / 2, 80 - h, 2 * h, h);
        QPainterPath clip;
        clip.addRoundedRect(view, 4, 4);
        p.save();
        p.setClipPath(clip);
        p.drawPixmap(view, sample);
        p.restore();
        const auto color = isChecked() ? ink.accent : underMouse() || hasFocus() ? ink.muted : ink.line;
        p.setPen(QPen(QColor(color), isChecked() ? 2 : 1));
        p.drawPath(clip);
        if (hasFocus()) {
            p.setPen(QPen(QColor(ink.accent), 1, Qt::DotLine));
            p.drawRoundedRect(view.adjusted(-2, -2, 2, 2), 5, 5);
        }
        auto caption = font();
        if (isChecked())
            caption.setWeight(QFont::DemiBold);
        p.setFont(caption);
        p.setPen(QColor(isChecked() ? ink.accent : ink.fg));
        const int checkWidth = isChecked() ? 20 : 0;
        const auto name = p.fontMetrics().elidedText(text(), Qt::ElideRight, width() - checkWidth);
        const int w = p.fontMetrics().horizontalAdvance(name);
        const int left = (width() - w - checkWidth) / 2;
        if (isChecked())
            ::icon("check", ink.accent).paint(&p, left, 84, 16, fontMetrics().height());
        p.drawText(left + checkWidth, 84, w + 1, fontMetrics().height(), Qt::AlignVCenter, name);
    }
};

void appearanceTab(QWidget *page, Preferences &ui, QCheckBox *numbers)
{
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(18, 14, 18, 16);
    layout->setSpacing(8);
    auto *group = new QButtonGroup(page);
    QList<ThemeButton *> samples;
    for (bool dark : {false, true}) {
        layout->addWidget(label(dark ? "Тёмные темы" : "Светлые темы", "heading"));
        auto *row = new QHBoxLayout;
        row->setSpacing(8);
        for (int id = 0; id < themes().size(); ++id) {
            if (themes().at(id).dark != dark)
                continue;
            auto *option = new ThemeButton(id);
            group->addButton(option, id);
            samples.append(option);
            option->setChecked(ui.theme == id);
            row->addWidget(option, 1);
        }
        layout->addLayout(row);
        layout->addSpacing(4);
    }
    QObject::connect(group, &QButtonGroup::idToggled, page, [&ui](int id, bool on) {
        if (on)
            ui.theme = id;
    });
    layout->addWidget(line());
    layout->addSpacing(4);
    layout->addWidget(label("Шрифты", "heading"));
    auto *fonts = new QGridLayout;
    fonts->setHorizontalSpacing(12);
    fonts->setVerticalSpacing(8);
    fonts->setColumnStretch(1, 1);
    auto addFont = [&](int row, const QString &name, const QString &key, QString &family, int &size, int low,
                       int high) {
        auto *combo = fontChoice(family, "Шрифт · " + name);
        combo->setObjectName(key + "Font");
        auto *spin = integerChoice(size, "Размер · " + name, low, high, " пт");
        spin->setObjectName(key + "Size");
        auto *specimen = label("Аа 01");
        specimen->setAlignment(Qt::AlignCenter);
        specimen->setFixedWidth(120);
        auto updateFont = [=] { specimen->setFont(QFont(combo->currentText(), spin->value())); };
        QObject::connect(combo, &QComboBox::currentTextChanged, page, updateFont);
        QObject::connect(spin, &QSpinBox::valueChanged, page, updateFont);
        updateFont();
        fonts->addWidget(label(name), row, 0);
        fonts->addWidget(combo, row, 1);
        fonts->addWidget(spin, row, 2);
        fonts->addWidget(specimen, row, 3);
        return combo;
    };
    addFont(0, "Интерфейс", "ui", ui.family, ui.size, 9, 15);
    auto *editor = addFont(1, "Редактор", "editor", ui.editor, ui.editSize, 8, 26);
    layout->addLayout(fonts);
    layout->addStretch();

    auto updateSamples = [samples, &ui] {
        for (auto *option : samples)
            option->renderSample(ui);
    };
    QObject::connect(editor, &QComboBox::currentTextChanged, page, updateSamples);
    QObject::connect(numbers, &QCheckBox::toggled, page, updateSamples);
    updateSamples();
}

QCheckBox *behaviorTab(QWidget *page, Preferences &ui)
{
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(8);
    layout->addWidget(label("Запуск и анимация", "heading"));
    layout->addWidget(toggle(ui.splash, "Показывать заставку при запуске", "splash"));
    layout->addWidget(toggle(ui.motion, "Анимировать заставку, подсказки и предпросмотр", "motion"));
    layout->addSpacing(8);
    layout->addWidget(line());
    layout->addSpacing(8);
    layout->addWidget(label("Редактор и предпросмотр", "heading"));
    auto *numbers = toggle(ui.numbers, "Показывать номера строк", "numbers");
    layout->addWidget(numbers);
    layout->addWidget(toggle(ui.preview, "Показывать предпросмотр справа", "preview"));
    layout->addWidget(toggle(ui.sync, "Прокручивать предпросмотр вместе с текстом", "sync"));
    auto *row = new QHBoxLayout;
    auto *zoom = integerChoice(ui.zoom, "Масштаб предпросмотра", 70, 180, " %");
    zoom->setSingleStep(10);
    zoom->setObjectName("previewZoom");
    row->addWidget(label("Масштаб предпросмотра"));
    row->addWidget(zoom);
    row->addStretch();
    layout->addLayout(row);
    layout->addSpacing(8);
    layout->addWidget(line());
    layout->addSpacing(8);
    layout->addWidget(label("Файл настроек", "heading"));
    auto *config = new QHBoxLayout;
    auto *file = new QLineEdit(configPath());
    file->setAccessibleName("Путь к файлу настроек");
    file->setToolTip(configPath());
    file->setReadOnly(true);
    file->setCursorPosition(file->text().size());
    auto *copy = button("copy", "", "Скопировать путь к файлу настроек");
    auto *open = button("open", "Показать папку", "Открыть папку настроек в файловом менеджере");
    open->setProperty("role", "outline");
    QObject::connect(copy, &QPushButton::clicked, page, [=] {
        QApplication::clipboard()->setText(configPath());
        QToolTip::showText(copy->mapToGlobal(copy->rect().bottomLeft()), "Путь скопирован", copy);
    });
    QObject::connect(open, &QPushButton::clicked, page, [page] {
        const auto dir = QFileInfo(configPath()).absolutePath();
        if (!QDir().mkpath(dir) || !QDesktopServices::openUrl(QUrl::fromLocalFile(dir)))
            QMessageBox::warning(page, "Файл настроек", "Не удалось открыть папку\n" + dir);
    });
    config->addWidget(file, 1);
    config->addWidget(copy);
    config->addWidget(open);
    layout->addLayout(config);
    layout->addStretch();
    return numbers;
}
} // namespace

bool preferencesDialog(QWidget *parent, const Project &project, Preferences &prefs, int initialTab,
                       bool *wasReset)
{
    auto ui = prefs;
    SettingsDialog d(parent, "preferences", "Настройки приложения · SARH", {840, 620});
    auto *look = d.tabPage("Вид");
    auto *numbers = behaviorTab(d.tabPage("Поведение"), ui);
    appearanceTab(look, ui, numbers);
    d.tabs->addTab(systemTab(project, d.tabs), "Система");
    d.tabs->setCurrentIndex(initialTab);
    auto *reset =
        button("tools", "Сбросить настройки…", "Вернуть исходный вид, поведение и настройки новых проектов");
    reset->setObjectName("resetPreferences");
    d.actions->insertWidget(0, reset);
    QObject::connect(reset, &QPushButton::clicked, &d, [&] {
        if (QMessageBox::question(
                &d, "Сброс настроек",
                "Вернуть исходные темы, шрифты, размер окна и оформление новых проектов? При следующем "
                "запуске появятся подсказки. Открытый проект, файлы и ваши шаблоны сохранятся.",
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        QSettings settings(configPath(), QSettings::IniFormat);
        if (wasReset)
            *wasReset = true;
        settings.clear();
        settings.sync();
        ui = Preferences{};
        d.accept();
    });
    QObject::connect(d.apply, &QPushButton::clicked, &d, &QDialog::accept);
    if (!d.exec())
        return false;
    prefs = ui;
    prefs.save();
    return true;
}

bool projectDialog(QWidget *parent, Project &project, int initialTab)
{
    auto p = project.pdf;
    auto root = project.root;
    bool rememberStyle = false;
    for (;;) {
        SettingsDialog d(parent, "projectSettings", "Параметры проекта · SARH", {800, 690});
        auto *tabs = d.tabs;
        auto tab = [&](QString title) {
            auto *page = d.tabPage(title);
            auto *form = new QFormLayout(page);
            form->setContentsMargins(18, 18, 18, 18);
            form->setHorizontalSpacing(16);
            form->setVerticalSpacing(10);
            form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
            form->setRowWrapPolicy(QFormLayout::WrapLongRows);
            return form;
        };
        auto field = [&](QFormLayout *form, QString text, QString &value, QString hint = "") {
            auto *e = new QLineEdit(value);
            e->setPlaceholderText(hint);
            e->setClearButtonEnabled(true);
            e->setAccessibleName(text);
            QObject::connect(e, &QLineEdit::textChanged, &d,
                             [&value](const QString &s) { value = s.trimmed(); });
            form->addRow(text, e);
            return e;
        };
        auto number = [&](QFormLayout *form, QString text, int &value, int low, int high,
                          QString suffix = "") {
            form->addRow(text, integerChoice(value, text, low, high, suffix));
        };
        auto box = [&](QFormLayout *form, QString text, bool &value) { form->addRow(toggle(value, text)); };
        auto choices = [&](QFormLayout *form, QString text, QStringList choices, int index) {
            auto *e = new QComboBox;
            e->addItems(choices);
            e->setCurrentIndex(index);
            form->addRow(text, e);
            return e;
        };
        auto font = [&](QFormLayout *form, QString text, QString &value) {
            form->addRow(text, fontChoice(value, text));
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
                QString file =
                    folder ? QFileDialog::getExistingDirectory(&d, "Исходный код", e->text())
                           : QFileDialog::getOpenFileName(&d, "Логотип", e->text(),
                                                          "Изображения (*.png *.jpg *.jpeg *.ico *.svg)");
                if (!file.isEmpty())
                    e->setText(file);
            });
            QObject::connect(e, &QLineEdit::textChanged, &d,
                             [&value](const QString &s) { value = s.trimmed(); });
        };
        auto *cover = tab("Титул");
        auto *mode = choices(cover, "Результат",
                             {"Единый PDF   ·   Markdown и Doxygen", "Отчёт ODT + PDF   ·   код отдельно"},
                             int(p.office));
        mode->setObjectName("outputMode");
        QObject::connect(mode, &QComboBox::currentIndexChanged, &d, [&](int n) { p.office = n == 1; });
        auto gear = [&](QFormLayout *form, QString text, QString name, int index) {
            auto *b = gearButton(text, name);
            form->addRow("", b);
            QObject::connect(b, &QPushButton::clicked, &d,
                             [&, index] { editTemplates(&d, p, index < 0 ? (p.office ? 0 : 2) : index); });
        };
        gear(cover, "Шаблон титульного листа", "coverGear", -1);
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
        field(cover, "Дисциплина", p.discipline);
        field(cover, "Вариант", p.variant);
        field(cover, "Дата выполнения", p.workDate, "ДД.ММ.ГГГГ");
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
        gear(author, "Расположение полей на титуле", "authorGear", -1);
        auto *print = tab("PDF");
        font(print, "Текст", p.serif);
        font(print, "Без засечек", p.sans);
        QStringList sizes{"10", "11", "12", "13", "14"};
        auto *size = choices(print, "Кегль текста, пт", sizes, sizes.indexOf(QString::number(p.bodySize)));
        QObject::connect(size, &QComboBox::currentTextChanged, &d,
                         [&](QString t) { p.bodySize = t.toInt(); });
        auto *single = integerChoice(p.margin, "Поля А4", 10, 40, " мм");
        print->addRow("Общие поля XeLaTeX", single);
        auto *custom = toggle(p.customLayout, "Свои поля и интервалы для XeLaTeX", "customLayout");
        print->addRow(custom);
        auto *margins = new QGridLayout;
        int pos = 0;
        for (auto item : QList<QPair<QString, int *>>{{"Слева", &p.leftMm},
                                                      {"Справа", &p.rightMm},
                                                      {"Сверху", &p.topMm},
                                                      {"Снизу", &p.bottomMm}}) {
            margins->addWidget(label(item.first), pos / 2, (pos % 2) * 2);
            margins->addWidget(integerChoice(*item.second, item.first, 5, 60, " мм"), pos / 2,
                               (pos % 2) * 2 + 1);
            ++pos;
        }
        print->addRow("Поля листа A4", margins);
        number(print, "Межстрочный интервал", p.linePercent, 90, 250, " %");
        auto *indent = new QDoubleSpinBox;
        indent->setRange(0, 40);
        indent->setDecimals(1);
        indent->setSingleStep(0.5);
        indent->setSuffix(" мм");
        indent->setValue(p.indentMm);
        QObject::connect(indent, &QDoubleSpinBox::valueChanged, &d, [&](double v) { p.indentMm = v; });
        print->addRow("Красная строка", indent);
        single->setDisabled(p.customLayout);
        QObject::connect(custom, &QCheckBox::toggled, single, &QWidget::setDisabled);
        note(print, "Writer всегда использует четыре отдельных поля, интервал и красную строку. В "
                    "документации XeLaTeX кегль 13 пт округляется до 12 пт.");
        gear(print, "Преамбула XeLaTeX", "pdfGear", 3);
        box(print, "Содержание со ссылками", p.toc);
        number(print, "Глав до содержания в Writer", p.beforeToc, 0, 20);
        box(print, "Начинать главы Writer с новой страницы", p.chapterBreaks);
        note(print, "В курсовой первые две включённые главы — задание и реферат. Укажите 0, чтобы содержание "
                    "шло сразу после титула.");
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
        QObject::connect(fonts, &QPushButton::clicked, &d, [&] { manual(&d, "docs/FONTS.md"); });
        auto *code = tab("Код");
        path(code, "Папка исходников", root, true);
        font(code, "Моноширинный шрифт", p.mono);
        number(code, "Кегль кода", p.codeSize, 6, 18, " пт");
        QStringList styles{"color", "gray", "mono"};
        auto *colors = choices(code, "Подсветка PDF", {"Цветная", "Оттенки серого", "Чёрный текст"},
                               styles.indexOf(p.codeStyle));
        QObject::connect(colors, &QComboBox::currentIndexChanged, &d,
                         [&](int n) { p.codeStyle = styles[n]; });
        box(code, "Документация кода через Doxygen", p.api);
        box(code, "Добавить листинги исходников", p.listings);
        box(code, "Дополнять номера строк нулями (00001, 00002)", p.paddedNumbers);
        box(code, "Включить элементы без комментариев", p.extractAll);
        box(code, "Включить закрытые члены классов", p.extractPrivate);
        box(code, "Графы связей классов и файлов (Graphviz)", p.graphs);
        note(code,
             "Папку можно заменить без изменения страниц. Сборку запускайте только для доверенных проектов.");
        gear(code, "Стиль документации XeLaTeX", "codeGear", 3);
        auto *cmake = button("code", "Фрагмент CMake…", "Скопировать цель для сборки документации");
        cmake->setObjectName("cmake");
        code->addRow("", cmake);
        QObject::connect(cmake, &QPushButton::clicked, &d, [&] { cmakeDialog(&d); });
        auto *writer = tab("Writer");
        auto *useWriter = new QCheckBox("Собирать редактируемый ODT и его PDF");
        useWriter->setObjectName("useWriter");
        useWriter->setChecked(p.office);
        writer->addRow(useWriter);
        QObject::connect(mode, &QComboBox::currentIndexChanged, &d,
                         [=](int n) { useWriter->setChecked(n == 1); });
        QObject::connect(useWriter, &QCheckBox::toggled, &d,
                         [=](bool on) { mode->setCurrentIndex(int(on)); });
        note(writer, "В отчёт войдут выбранные страницы. Если на вкладке «Код» указана папка и включён "
                     "Doxygen, SARH создаст рядом отдельный PDF с README.md и документацией к исходникам.");
        writer->addRow(line());
        auto *presetRow = new QHBoxLayout;
        auto *lab = button("doc", "Лабораторная", "13 пт, 110 %, поля по 20 мм");
        auto *course = button("book", "Курсовая", "14 пт, 150 %, поля 30 / 15 / 20 / 20 мм");
        lab->setObjectName("labPreset");
        course->setObjectName("coursePreset");
        for (auto *b : {lab, course}) {
            b->setProperty("role", "outline");
            presetRow->addWidget(b);
            QObject::connect(b, &QPushButton::clicked, &d, [&, b] {
                applyPreset(p, b == course);
                d.done(2);
            });
        }
        writer->addRow("Профили ЕПК", presetRow);
        note(writer,
             "Профиль заменит настройки листа, вид работы, шрифты и стили Writer. Лабораторная — 13 пт и 110 "
             "%. Курсовая — 14 пт и 150 %. Вкладка «PDF» позволяет изменить каждое значение.");
        auto *tpl = new QLineEdit(p.officeTemplate);
        tpl->setObjectName("writerTemplate");
        tpl->setPlaceholderText("Встроенные стили SARH");
        tpl->setClearButtonEnabled(true);
        auto *browse = button("open", "Выбрать", "Применить стили из документа Writer");
        auto *choose = new QHBoxLayout;
        choose->addWidget(tpl, 1);
        choose->addWidget(browse);
        writer->addRow("Шаблон OTT / ODT", choose);
        QObject::connect(tpl, &QLineEdit::textChanged, &d,
                         [&](const QString &value) { p.officeTemplate = value.trimmed(); });
        QObject::connect(browse, &QPushButton::clicked, &d, [&] {
            const auto f = QFileDialog::getOpenFileName(&d, "Шаблон Writer", p.officeTemplate,
                                                        "Документы Writer (*.ott *.odt *.OTT *.ODT)");
            if (!f.isEmpty()) {
                tpl->setText(f);
                useWriter->setChecked(true);
            }
        });
        note(writer,
             "Из файла берутся стили. Текст, заполненный титул и примеры из него не копируются. Для переноса "
             "текста выберите «Открыть → Импорт». Размеры и поля из проекта имеют приоритет.");
        gear(writer, "Стили абзацев и титул Writer", "writerGear", 1);
        writer->addRow(line());
        auto *buttons = new QHBoxLayout;
        auto *save = button("save", "Экспорт JSON", "Выгрузить настройки без ФИО и локальных путей");
        auto *load = button("import", "Импорт JSON", "Загрузить сохранённое оформление");
        buttons->addWidget(load);
        buttons->addWidget(save);
        writer->addRow("Свой профиль", buttons);
        note(writer, "Для другого колледжа выберите его шаблон, укажите стили, настройте титул и поля. "
                     "Профиль хранит оформление обоих режимов. Передавайте файл OTT отдельно. Проверьте "
                     "текст собственных шаблонов перед отправкой.");
        QObject::connect(load, &QPushButton::clicked, &d, [&] {
            if (importStyle(&d, p))
                d.done(2);
        });
        QObject::connect(save, &QPushButton::clicked, &d, [&] { exportStyle(&d, p); });
        tabs->setCurrentIndex(initialTab);
        auto *remember = new QCheckBox("Запомнить оформление для новых проектов");
        remember->setChecked(rememberStyle);
        remember->setToolTip("Включая сведения об авторе, без названия, версии, номера и папки кода");
        d.actions->insertWidget(0, remember);
        auto *proof = button("eye", "Пробный PDF", "Проверить вёрстку с текущими полями без сохранения");
        proof->setObjectName("projectProof");
        d.actions->insertWidget(2, proof);
        QObject::connect(proof, &QPushButton::clicked, &d, [&] {
            Project draft = project;
            draft.pdf = p;
            draft.root = root;
            previewPdf(&d, draft);
        });
        QObject::connect(d.apply, &QPushButton::clicked, &d, [&] {
            if (p.title.isEmpty()) {
                tabs->setCurrentIndex(0);
                title->setFocus();
                return;
            }
            if (!root.isEmpty())
                root = QFileInfo(root).absoluteFilePath();
            if (!p.logo.isEmpty())
                p.logo = QFileInfo(p.logo).absoluteFilePath();
            if (!p.officeTemplate.isEmpty())
                p.officeTemplate = QFileInfo(p.officeTemplate).absoluteFilePath();
            if (p.office && !p.officeTemplate.isEmpty() && !QFileInfo(p.officeTemplate).isFile()) {
                tabs->setCurrentIndex(4);
                QMessageBox::warning(&d, "Шаблон Writer",
                                     "Файл не найден. Выберите другой шаблон или очистите поле.");
                return;
            }
            if (remember->isChecked()) {
                auto defaults = pdfJson(p);
                for (auto key : {"title", "number", "version", "year", "variant", "workDate"})
                    defaults.remove(key);
                QSettings s(configPath(), QSettings::IniFormat);
                s.beginGroup("pdf");
                for (auto it = defaults.constBegin(); it != defaults.constEnd(); ++it)
                    s.setValue(it.key(), it.value().toVariant());
            }
            d.accept();
        });
        int result = d.exec();
        if (result == 2) {
            rememberStyle = remember->isChecked();
            initialTab = 4;
            continue;
        }
        if (!result)
            return false;
        project.root = root;
        project.pdf = p;
        return true;
    }
}
