#include "motion.h"
#include "publish.h"
#include "export.h"
#include "storage.h"
#include "window.h"
#include <QtTest>

namespace
{
void capture(QWidget &widget, const QString &name)
{
    if (qEnvironmentVariableIsSet("SARH_TEST_IMAGES"))
        widget.grab().save(qEnvironmentVariable("SARH_TEST_IMAGES") + "/" + name + ".png");
}
} // namespace

class TestAction : public QObject
{
    Q_OBJECT
    QTemporaryDir config;

  private slots:
    void initTestCase()
    {
        QVERIFY(config.isValid());
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
        qApp->setAttribute(Qt::AA_DontUseNativeDialogs);
        qApp->setStyle("Fusion");
        qApp->setQuitOnLastWindowClosed(false);
        loadFonts();
    }

    void writerProof()
    {
        if (QStandardPaths::findExecutable("libreoffice").isEmpty() ||
            QStandardPaths::findExecutable("python3").isEmpty() ||
            QStandardPaths::findExecutable("pdftoppm").isEmpty() ||
            QStandardPaths::findExecutable("pdfinfo").isEmpty())
            QSKIP("Writer preview needs Python, LibreOffice and Poppler.");
        Project p;
        p.pdf.office = true;
        p.pdf.title = "Пробная вёрстка";
        p.root = config.filePath("no-sources");
        p.pages = {{"Глава", "# Глава\n\nТекст.", "one.md", {}}};
        QTimer poll;
        QElapsedTimer timer;
        timer.start();
        bool found = false;
        connect(&poll, &QTimer::timeout, this, [&] {
            auto *d = qobject_cast<QDialog *>(qApp->activeModalWidget());
            if (!d)
                return;
            if (timer.elapsed() > 30000 || d->objectName() != "exportDialog") {
                d->reject();
                return;
            }
            for (auto *scroll : d->findChildren<QScrollArea *>()) {
                auto *sheet = qobject_cast<QLabel *>(scroll->widget());
                if (sheet && sheet->isVisible() && !sheet->pixmap().isNull()) {
                    auto *odt = d->findChild<QPushButton *>("openOdt");
                    found = odt && !odt->isVisible() && d->windowTitle().contains("Пробный PDF");
                    d->accept();
                    return;
                }
            }
        });
        poll.start(100);
        previewPdf(nullptr, p);
        QVERIFY(found);
    }

    void mainButton_data()
    {
        QTest::addColumn<bool>("writer");
        QTest::newRow("PDF") << false;
        QTest::newRow("ODT + PDF + API") << true;
    }

    void mainButton()
    {
        QFETCH(bool, writer);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Project doc;
        doc.pdf.office = writer;
        doc.pdf.title = "Среднее значение";
        doc.pdf.cover = doc.pdf.toc = doc.pdf.index = false;
        const auto example = dataPath("examples/calculator");
        QCOMPARE(importMarkdown(doc.pages, findMarkdown(example)), QString());
        if (writer)
            doc.root = example;
        for (const auto &tool : projectDependencies(doc))
            if (tool.required && !tool.available)
                QSKIP(qPrintable(tool.detail));
        if (QStandardPaths::findExecutable("pdfinfo").isEmpty() ||
            QStandardPaths::findExecutable("pdftoppm").isEmpty())
            QSKIP("Requires Poppler.");
        const auto projectFile = dir.filePath("report.sarh");
        const auto output = dir.filePath(doc.pdf.title + ".pdf");
        QCOMPARE(saveProject(doc, projectFile), QString());
        QSettings settings(configPath(), QSettings::IniFormat);
        settings.setValue("tour/completed", true);
        settings.setValue("window/export", dir.path());
        settings.setValue("interface/theme", writer ? 1 : 0);
        settings.sync();

        Window window(projectFile);
        window.show();
        auto *build = window.findChild<BuildButton *>("build");
        QVERIFY(build && build->isVisible());
        bool saveDialog = false, working = false, preview = false, code = false;
        int workingFrames = 0;
        QString error, log;
        QTimer poll;
        QElapsedTimer clock;
        clock.start();
        // The real click enters two nested modal event loops. Drive both and
        // close unexpected dialogs so a regression cannot leave CI waiting.
        connect(&poll, &QTimer::timeout, &window, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            if (clock.elapsed() > 90000) {
                error = "Build timed out";
                dialog->close();
                return;
            }
            if (auto *save = qobject_cast<QFileDialog *>(dialog)) {
                saveDialog = true;
                save->selectFile(output);
                dialog->accept();
                return;
            }
            if (dialog->objectName() != "exportDialog") {
                error = "Unexpected dialog " + dialog->windowTitle();
                dialog->reject();
                return;
            }
            auto *progress = dialog->findChild<BuildProgress *>();
            auto *stage = dialog->findChild<QLabel *>("buildStage");
            if (progress && stage && progress->isVisible() && !stage->text().isEmpty() &&
                progress->value() > 0 && progress->value() < 100) {
                if (!working || (progress->value() >= 30 && ++workingFrames == 7))
                    capture(*dialog, writer ? "writer-export" : "export");
                working = true;
            }
            if (auto *journal = dialog->findChild<QPlainTextEdit *>())
                log = journal->toPlainText();
            for (auto *button : dialog->findChildren<QPushButton *>())
                if (button->property("glyph") == "tools" && button->isVisible()) {
                    error = "Build failed";
                    dialog->reject();
                    return;
                }
            for (auto *scroll : dialog->findChildren<QScrollArea *>()) {
                auto *sheet = qobject_cast<QLabel *>(scroll->widget());
                if (!sheet || !sheet->isVisible() || sheet->pixmap().isNull())
                    continue;
                if (!preview) {
                    preview = true;
                    capture(*dialog, writer ? "writer-preview" : "export-preview");
                    if (writer) {
                        auto *select = dialog->findChild<QComboBox *>("pdfSelection");
                        auto *odt = dialog->findChild<QPushButton *>("openOdt");
                        if (select && select->isVisible() && odt && odt->isVisible()) {
                            select->setCurrentIndex(1);
                            return;
                        }
                        error = "Missing PDF selector or ODT button";
                    }
                } else {
                    code = true;
                    capture(*dialog, "api-preview");
                }
                dialog->accept();
                return;
            }
        });
        poll.start(50);
        QTest::mouseClick(build, Qt::LeftButton);
        poll.stop();
        QVERIFY2(error.isEmpty(), qPrintable(error + "\n" + log));
        QVERIFY(saveDialog && working && preview);
        QCOMPARE(code, writer);
        QFile pdf(output);
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        QCOMPARE(pdf.peek(5), "%PDF-");
        if (writer) {
            QVERIFY(QFileInfo(officePath(output)).size() > 0);
            QVERIFY(QFileInfo(apiPath(output)).size() > 0);
        }
    }
};

QTEST_MAIN(TestAction)
#include "test_action.moc"
