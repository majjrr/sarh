#include "export.h"
#include "motion.h"
#include "publish.h"
#include "storage.h"
#include "style.h"

#include <QtConcurrentRun>

namespace {
using Log = std::function<void(int, const QString &)>;

struct Outcome {
    bool saved = false;
    QString message;
    QString command;
    int pages = 0, apiPages = 0;
    bool partial = false;
};

int pageCount(const QString &info, const QString &path)
{
    QProcess probe;
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C");
    probe.setProcessEnvironment(env);
    probe.start(info, {path}, QIODevice::ReadOnly);
    if (probe.waitForFinished(5000) && probe.exitStatus() == QProcess::NormalExit && !probe.exitCode()) {
        const QRegularExpression pages(R"(^Pages:\s*(\d+))", QRegularExpression::MultilineOption);
        return pages.match(QString::fromUtf8(probe.readAllStandardOutput())).captured(1).toInt();
    }
    probe.kill();
    probe.waitForFinished(500);
    return 0;
}

// Run probes as well as the actual build away from the GUI thread. Missing
// preview tools are reported separately and never prevent creation of the PDF.
Outcome runExport(const Project &project, const QString &path, const QString &fonts,
                  std::atomic_bool &stop, const Log &log)
{
    const auto tools = projectDependencies(project);
    if (stop)
        return {false, "Сборка отменена.", {}};
    QStringList missing;
    for (const auto &tool : tools)
        if (tool.required && !tool.available)
            missing << tool.name + " · " + tool.detail;
    if (!missing.isEmpty())
        return {false, "Для сборки нужны компоненты\n" + missing.join('\n'), installCommand(tools)};

    const bool api = separateApi(project);
    bool reportSaved = false;
    const auto result = buildDocuments(project, path, fonts, stop, [&](int value, const QString &line) {
        if (api && value >= 50)
            reportSaved = true;
        log(value, line);
    });
    if (!result.ok)
        return {false, result.message, {}, 0, 0, reportSaved};

    const auto info = QStandardPaths::findExecutable("pdfinfo");
    if (info.isEmpty() || QStandardPaths::findExecutable("pdftoppm").isEmpty()) {
        Dependency poppler{"Просмотр PDF", {}, false, false, {"poppler-utils"}};
        return {true, "PDF сохранён. Для просмотра в SARH установите poppler-utils.", installCommand(poppler)};
    }
    const auto pages = pageCount(info, path);
    const auto apiPages = api && !stop ? pageCount(info, apiPath(path)) : 0;
    if (!pages || (api && !apiPages))
        return {true, "PDF сохранён. Не удалось определить число страниц через pdfinfo.", {}, pages, apiPages};
    return {true, {}, {}, pages, apiPages};
}

// In a two-document job each generator owns half of the progress scale.
// Use the step signalled by the generator, not the elapsed time or log text.
QString stageName(int value, bool writer)
{
    if (value == 0)
        return "Проверка компонентов";
    if (value >= 100)
        return "Подготовка просмотра";
    if (writer) {
        if (value >= 94)
            return "Сохранение ODT и PDF";
        if (value >= 64)
            return "LibreOffice Writer · вёрстка PDF";
        if (value >= 50)
            return "Документ ODT сформирован";
        return value >= 24 ? "Подготовка стилей Writer" : "Чтение страниц и рисунков";
    }
    if (value >= 96)
        return "Сохранение PDF";
    if (value >= 36) {
        // XeLaTeX reports 37, 54, 71 and 88. In a combined job the
        // conversion to half the scale may round an odd value down by one.
        const int pass = 1 + (value - 36) / 17;
        if ((value - 36) % 17 >= 5 && value < 88)
            return "MakeIndex · предметный указатель";
        return QString("XeLaTeX · проход %1").arg(pass);
    }
    if (value >= 28)
        return "Вёрстка титула и глав";
    return value >= 14 ? "Doxygen · разбор исходников" : "Подготовка исходных файлов";
}

class PdfViewer final : public QWidget {
    const QString path;
    QScrollArea *scroll = new QScrollArea;
    QLabel *sheet = label("Открываем PDF…");
    QSpinBox *number = new QSpinBox;
    QComboBox *zoom = new QComboBox;
    QPushButton *previous = button("left", {}, "Предыдущая страница (Page Up)");
    QPushButton *next = button("right", {}, "Следующая страница (Page Down)");
    QPushButton *smaller = button("minus", {}, "Уменьшить (Ctrl+−)");
    QPushButton *larger = button("plus", {}, "Увеличить (Ctrl++)");
    QProcess renderer;
    QTimer debounce, timeout;
    bool pending = false;
    int shownPage = 0, wheelDelta = 0;

    // At 96 dpi the long edge of an A4 sheet is about 1123 logical pixels.
    int heightAtZoom() const {
        const int scale = zoom->currentData().toInt();
        if (scale > 0)
            return qRound(1123 * scale / 100.0);
        const auto viewport = scroll->viewport()->size();
        const int widthFit = qRound((viewport.width() - 24) * 297.0 / 210);
        return scale == -1 ? widthFit : qMin(widthFit, viewport.height() - 24);
    }

    void changeZoom(int direction) {
        const int current = qRound(heightAtZoom() * 100.0 / 1123);
        const int first = 2, last = zoom->count() - 1;
        for (int i = direction > 0 ? first : last; i >= first && i <= last; i += direction) {
            if ((zoom->itemData(i).toInt() - current) * direction > 0) {
                zoom->setCurrentIndex(i);
                return;
            }
        }
    }

    void schedule() {
        previous->setEnabled(number->value() > 1);
        next->setEnabled(number->value() < number->maximum());
        const int percent = qRound(heightAtZoom() * 100.0 / 1123);
        smaller->setEnabled(percent > zoom->itemData(2).toInt());
        larger->setEnabled(percent < zoom->itemData(zoom->count() - 1).toInt());
        pending = true;
        debounce.start();
    }

    void render() {
        if (!pending || renderer.state() != QProcess::NotRunning)
            return;
        pending = false;
        const auto page = QString::number(number->value());
        const int pixels = qBound(128, qRound(heightAtZoom() * devicePixelRatioF()), 4096);
        timeout.start();
        renderer.start("pdftoppm", {"-f", page, "-l", page, "-singlefile", "-scale-to",
                                     QString::number(pixels), "-png", path}, QIODevice::ReadOnly);
    }

    void rendered() {
        timeout.stop();
        QPixmap pixmap;
        const auto bytes = renderer.readAllStandardOutput();
        renderer.readAllStandardError();
        if (pending) {
            debounce.start();
            return;
        }
        if (renderer.exitStatus() != QProcess::NormalExit || renderer.exitCode()
            || !pixmap.loadFromData(bytes, "PNG")) {
            sheet->setText("Не удалось показать страницу.\nПроверьте PDF и пакет poppler-utils.");
        } else {
            pixmap.setDevicePixelRatio(pixmap.height() / double(qMax(1, heightAtZoom())));
            sheet->setPixmap(pixmap);
        }
        sheet->adjustSize();
        if (shownPage != number->value())
            scroll->verticalScrollBar()->setValue(0);
        shownPage = number->value();
    }

    bool eventFilter(QObject *watched, QEvent *event) override {
        if (watched == scroll->viewport()) {
            if (event->type() == QEvent::Resize && zoom->currentData().toInt() <= 0)
                schedule();
            if (event->type() == QEvent::Wheel) {
                auto *wheel = static_cast<QWheelEvent *>(event);
                if (wheel->modifiers().testFlag(Qt::ControlModifier) && wheel->angleDelta().y()) {
                    changeZoom(wheel->angleDelta().y() > 0 ? 1 : -1);
                    return true;
                }
                // A whole sheet has no scroll range. A wheel notch turns a
                // page here, and scrolls normally at higher zoom levels.
                if (wheel->modifiers() == Qt::NoModifier && !scroll->verticalScrollBar()->maximum()) {
                    if (wheel->phase() == Qt::ScrollBegin)
                        wheelDelta = 0;
                    wheelDelta += wheel->angleDelta().y();
                    if (qAbs(wheelDelta) >= 120) {
                        number->stepBy(-wheelDelta / 120);
                        wheelDelta %= 120;
                    }
                    return true;
                }
            }
        }
        return QWidget::eventFilter(watched, event);
    }

public:
    PdfViewer(const QString &file, int count) : path(file) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *bar = new QHBoxLayout;
        bar->setContentsMargins(12, 4, 12, 4);
        bar->setSpacing(6);
        number->setRange(1, count);
        number->setAccessibleName("Номер страницы PDF");
        number->setAlignment(Qt::AlignCenter);
        number->setButtonSymbols(QAbstractSpinBox::NoButtons);
        number->setMinimumWidth(48);
        number->setKeyboardTracking(false);
        bar->addWidget(previous);
        bar->addWidget(number);
        bar->addWidget(label("из " + QString::number(count), "muted"));
        bar->addWidget(next);
        bar->addStretch();
        zoom->setAccessibleName("Масштаб PDF");
        zoom->addItem("Весь лист", 0);
        zoom->addItem("По ширине", -1);
        for (int percent : {25, 50, 75, 100, 125, 150, 175, 200, 250})
            zoom->addItem(QString::number(percent) + " %", percent);
        bar->addWidget(smaller);
        bar->addWidget(zoom);
        bar->addWidget(larger);
        layout->addLayout(bar);
        scroll->setAlignment(Qt::AlignCenter);
        scroll->setObjectName("canvas");
        sheet->setAlignment(Qt::AlignCenter);
        sheet->setAccessibleName("Текущая страница PDF");
        scroll->setWidget(sheet);
        layout->addWidget(scroll, 1);
        scroll->viewport()->installEventFilter(this);

        connect(previous, &QPushButton::clicked, number, &QSpinBox::stepDown);
        connect(next, &QPushButton::clicked, number, &QSpinBox::stepUp);
        connect(smaller, &QPushButton::clicked, this, [this] { changeZoom(-1); });
        connect(larger, &QPushButton::clicked, this, [this] { changeZoom(1); });
        connect(number, &QSpinBox::valueChanged, this, &PdfViewer::schedule);
        connect(zoom, &QComboBox::currentIndexChanged, this, &PdfViewer::schedule);
        previous->setShortcut(QKeySequence(Qt::Key_PageUp));
        next->setShortcut(QKeySequence(Qt::Key_PageDown));
        smaller->setShortcut(QKeySequence::ZoomOut);
        larger->setShortcut(QKeySequence::ZoomIn);
        debounce.setSingleShot(true);
        debounce.setInterval(65);
        timeout.setSingleShot(true);
        timeout.setInterval(15000);
        connect(&debounce, &QTimer::timeout, this, &PdfViewer::render);
        connect(&timeout, &QTimer::timeout, &renderer, &QProcess::kill);
        connect(&renderer, &QProcess::finished, this, &PdfViewer::rendered);
        connect(&renderer, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                rendered();
        });
        schedule();
    }

    ~PdfViewer() override {
        scroll->viewport()->removeEventFilter(this);
        renderer.disconnect(this);
        if (renderer.state() != QProcess::NotRunning) {
            renderer.kill();
            renderer.waitForFinished(1000);
        }
    }
};

class ExportDialog final : public QDialog {
    const Project project;
    const QString path;
    const bool draft;
    std::atomic_bool stop{false};
    QFutureWatcher<Outcome> watcher;
    bool busy = false, closeWhenDone = false;
    QStackedWidget *content = new QStackedWidget;
    QPlainTextEdit *log = new QPlainTextEdit;
    BuildProgress *progress = new BuildProgress;
    QWidget *panel = new QWidget;
    QLabel *stage = label("");
    QLabel *elapsed = label("", "muted");
    QLabel *fileName = label("", "muted");
    QTimer ticker;
    QElapsedTimer clock;
    QComboBox *documents = new QComboBox;
    Preferences prefs;
    QLabel *title = label("", "heading");
    QLabel *badge = label("");
    QLabel *percent = label("", "muted");
    QPushButton *toggle = button("list", "Журнал", "Показать журнал сборки или вернуться к PDF");
    QPushButton *copy = button("copy", "Скопировать команду", "Скопировать команду установки");
    QPushButton *odt = button("file", "Открыть ODT", "Редактировать отчёт в текстовом процессоре");
    QPushButton *folder = button("open", "Открыть папку", "Открыть папку с готовым документом");
    QPushButton *retry = button("tools", "Повторить", "Снова проверить компоненты и собрать PDF");
    QPushButton *cancel = button("close", "Остановить", "Остановить сборку PDF");
    QPushButton *done = button("check", "Закрыть", "Вернуться к редактированию", true);
    QString command;

    void status(const QString &message, const QString &glyph, const QString &color) {
        title->setText(message);
        badge->setPixmap(icon(glyph, color).pixmap(22, 22));
    }

    void updateTime() {
        const auto seconds = clock.elapsed() / 1000;
        QString part;
        if (separateApi(project))
            part = progress->value() < 50 ? "Отчёт · 1 из 2" : "Документация кода · 2 из 2";
        else
            part = project.pdf.office ? "Отчёт Writer" : "Документация PDF";
        elapsed->setText(part + QString("     Прошло %1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0')));
    }

    void report(int value, const QString &message) {
        if (!busy)
            return;
        log->appendPlainText(QTime::currentTime().toString("HH:mm:ss  ") + message);
        value = qMax(value, progress->value());
        progress->setValue(value);
        percent->setText(QString::number(value) + " %");
        const bool pair = separateApi(project);
        const bool writer = project.pdf.office && (!pair || value < 50);
        const int phase = pair ? (writer ? value : value - 50) * 2 : value;
        stage->setText(pair && value == 50 ? "Подготовка исходных файлов" : stageName(phase, writer));
        progress->setAccessibleDescription(stage->text());
        updateTime();
    }

    void start() {
        busy = true;
        stop = false;
        status(project.pdf.office ? "Сборка отчёта" : "Сборка PDF", "tools", ink.accent);
        command.clear();
        for (auto *b : {copy, folder, odt, done, retry, toggle})
            b->hide();
        cancel->setEnabled(true);
        cancel->show();
        progress->start(prefs.motion);
        panel->show();
        clock.start();
        ticker.start();
        percent->show();
        log->clear();
        report(0, "Проверка компонентов · " + systemName());
        watcher.setFuture(QtConcurrent::run([this, fonts = dataPath("assets/fonts")] {
            return runExport(project, path, fonts, stop, [this](int value, const QString &message) {
                QMetaObject::invokeMethod(this, [this, value, message] { report(value, message); },
                                          Qt::QueuedConnection);
            });
        }));
    }

    void completed() {
        busy = false;
        if (closeWhenDone) {
            reject();
            return;
        }
        const auto result = watcher.result();
        ticker.stop();
        cancel->hide();
        folder->setVisible(!draft && (result.saved || result.partial));
        odt->setVisible(!draft && project.pdf.office && (result.saved || result.partial));
        retry->setVisible(!result.saved);
        if (result.saved) {
            status(draft ? "Пробный PDF" : project.pdf.office ? "Документы сохранены" : "PDF сохранён", "check", ink.accent);
            stage->setText("Готово");
        } else if (result.partial) {
            status("Отчёт сохранён, код не собран", "close", ink.warning);
        } else if (stop) {
            status("Сборка остановлена", "close", ink.muted);
        } else {
            status("Не удалось создать PDF", "close", ink.error);
        }
        if (!result.message.isEmpty())
            log->appendPlainText("\n" + result.message);
        command = result.command;
        if (!command.isEmpty()) {
            log->appendPlainText("\nВыполните команду в терминале\n" + command);
            copy->setText("Скопировать команду");
            copy->show();
        }
        // Keep the last fold visible while Poppler renders the first page.
        if (result.pages > 0) {
            content->addWidget(new PdfViewer(path, result.pages));
            if (result.apiPages > 0)
                content->addWidget(new PdfViewer(apiPath(path), result.apiPages));
        }
        if (result.saved && prefs.motion)
            QTimer::singleShot(290, this, &ExportDialog::showResult);
        else
            showResult();
    }

    void showResult() {
        progress->stop();
        panel->hide();
        percent->hide();
        if (content->count() > 1) {
            content->setCurrentIndex(1);
            toggle->show();
            documents->setVisible(content->count() > 2);
        }
        done->show();
        done->setFocus();
    }

    void showFile(const QString &file) {
        fileName->setText("·  " + fontMetrics().elidedText(QFileInfo(file).fileName(), Qt::ElideMiddle, 310));
        fileName->setToolTip(file);
    }

    void requestStop() {
        stop = true;
        cancel->setEnabled(false);
        status("Останавливаем сборку…", "tools", ink.warning);
    }

    void reject() override {
        if (busy) {
            closeWhenDone = true;
            requestStop();
        } else {
            QDialog::reject();
        }
    }

    void saveLog() {
        const QString file = QFileDialog::getSaveFileName(this, "Сохранить журнал",
                                                          path + ".log", "Журналы (*.log *.txt)");
        if (file.isEmpty())
            return;
        const QFileInfo target(file);
        const auto conflicts = [&](const QString &result) {
            return target.absoluteFilePath() == result || (target.exists() && target == QFileInfo(result));
        };
        if (conflicts(path) || (project.pdf.office && conflicts(officePath(path))) ||
            (separateApi(project) && conflicts(apiPath(path)))) {
            QMessageBox::warning(this, "Журнал", "Выберите для журнала отдельный файл.");
            return;
        }
        QSaveFile out(file);
        const auto bytes = log->toPlainText().toUtf8() + '\n';
        if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
            QMessageBox::warning(this, "Журнал", out.errorString());
    }

public:
    ExportDialog(QWidget *parent, const Project &doc, const QString &file, bool preview = false)
        : QDialog(parent), project(doc), path(QFileInfo(file).absoluteFilePath()), draft(preview) {
        setWindowTitle(draft ? "Пробный PDF · удалится при закрытии" : "Экспорт PDF · SARH");
        setObjectName("exportDialog");
        prefs.read();
        setWindowFlag(Qt::WindowMaximizeButtonHint);
        resize(QSize(840, 720).boundedTo(screen()->availableSize() - QSize(48, 96)));
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *head = new QHBoxLayout;
        head->setContentsMargins(16, 12, 16, 12);
        head->setSpacing(8);
        head->addWidget(badge);
        head->addWidget(title);
        fileName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        showFile(path);
        head->addWidget(fileName, 1);
        head->addWidget(percent);
        documents->setObjectName("pdfSelection");
        documents->setAccessibleName("Документ для просмотра");
        documents->addItems({"Отчёт", "Код · Doxygen"});
        documents->hide();
        head->addWidget(documents);
        head->addWidget(toggle);
        toggle->setCheckable(true);
        layout->addLayout(head);
        layout->addWidget(line());

        auto *upper = new QVBoxLayout(panel);
        upper->setContentsMargins(0, 0, 0, 0);
        upper->setSpacing(6);
        upper->addWidget(progress, 1);
        stage->setObjectName("buildStage");
        stage->setFont(QFont(font().family(), font().pointSize() + 4, QFont::DemiBold));
        stage->setAlignment(Qt::AlignCenter);
        elapsed->setAlignment(Qt::AlignCenter);
        upper->addWidget(stage);
        upper->addWidget(elapsed);
        upper->addSpacing(14);
        upper->addWidget(line());
        layout->addWidget(panel, 1);

        ticker.setInterval(500);
        connect(&ticker, &QTimer::timeout, this, &ExportDialog::updateTime);
        log->setReadOnly(true);
        log->setAccessibleName("Журнал сборки");
        log->setFont(QFont("Source Code Pro", qMax(9, font().pointSize() - 1)));
        log->document()->setDocumentMargin(16);
        content->addWidget(log);
        layout->addWidget(content, 1);
        layout->addWidget(line());
        auto *foot = new QHBoxLayout;
        foot->setContentsMargins(12, 10, 12, 10);
        foot->setSpacing(6);
        auto *save = button("save", "Сохранить журнал", "Сохранить текст журнала в файл");
        foot->addWidget(save);
        foot->addStretch();
        odt->setObjectName("openOdt");
        for (auto *b : {copy, folder, odt, retry, cancel, done})
            foot->addWidget(b);
        layout->addLayout(foot);

        connect(&watcher, &QFutureWatcher<Outcome>::finished, this, &ExportDialog::completed);
        connect(toggle, &QPushButton::toggled, this, [this](bool showLog) {
            content->setCurrentIndex(showLog ? 0 : 1 + documents->currentIndex());
            documents->setEnabled(!showLog);
            toggle->setText(showLog ? "К PDF" : "Журнал");
            toggle->setAccessibleName(toggle->text());
            toggle->setIcon(icon(showLog ? "eye" : "list"));
        });
        connect(documents, &QComboBox::currentIndexChanged, this, [this](int index) {
            content->setCurrentIndex(1 + index);
            showFile(index == 0 ? path : apiPath(path));
        });
        connect(odt, &QPushButton::clicked, this, [this] {
            if (!QDesktopServices::openUrl(QUrl::fromLocalFile(officePath(path))))
                QMessageBox::information(this, "Документ Writer", officePath(path));
        });
        connect(folder, &QPushButton::clicked, this, [this] {
            const auto directory = QFileInfo(path).absolutePath();
            if (!QDesktopServices::openUrl(QUrl::fromLocalFile(directory)))
                QMessageBox::information(this, "Папка с документом", directory);
        });
        connect(copy, &QPushButton::clicked, this, [this] {
            QGuiApplication::clipboard()->setText(command);
            copy->setText("Скопировано");
        });
        connect(save, &QPushButton::clicked, this, &ExportDialog::saveLog);
        connect(retry, &QPushButton::clicked, this, &ExportDialog::start);
        connect(cancel, &QPushButton::clicked, this, &ExportDialog::requestStop);
        connect(done, &QPushButton::clicked, this, &ExportDialog::accept);
        start();
    }

    ~ExportDialog() override {
        // Also covers session shutdown while a nested modal event loop exits.
        stop = true;
        watcher.waitForFinished();
    }
};
} // namespace

void exportPdf(QWidget *parent, const Project &project, const QString &path)
{
    ExportDialog dialog(parent, project, path);
    dialog.exec();
}


void previewPdf(QWidget *parent, Project project)
{
    if (project.pdf.office)
        project.pdf.api = false;
    if (customTeX(project) && QMessageBox::question(parent,"Пользовательские шаблоны TeX","Для просмотра нужно выполнить изменённый код XeLaTeX. Доверяете шаблонам?",QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)
        return;
    if (QStandardPaths::findExecutable("pdfinfo").isEmpty() || QStandardPaths::findExecutable("pdftoppm").isEmpty()) {
        Dependency poppler{"Просмотр PDF", {}, false, false, {"poppler-utils"}};
        QMessageBox::warning(parent,"Пробный PDF","Для просмотра нужен пакет poppler-utils.\n"+installCommand(poppler));
        return;
    }
    QTemporaryDir directory;
    if (!directory.isValid()) {
        QMessageBox::warning(parent,"Пробный PDF",directory.errorString());
        return;
    }
    ExportDialog dialog(parent,project,directory.filePath("просмотр.pdf"),true);
    dialog.exec();
}
