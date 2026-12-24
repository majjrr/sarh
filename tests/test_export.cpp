#include "diagnostics.h"
#include "export.h"
#include "motion.h"
#include "style.h"

#include <QScopeGuard>
#include <QtTest>

namespace {
QPushButton *action(QWidget &dialog, const QString &glyph)
{
    for (auto *button : dialog.findChildren<QPushButton *>())
        if (button->property("glyph") == glyph)
            return button;
    return nullptr;
}

bool canRender()
{
    for (const auto &tool : checkDependencies(false, false))
        if (tool.required && !tool.available)
            return false;
    return !QStandardPaths::findExecutable("pdfinfo").isEmpty()
        && !QStandardPaths::findExecutable("pdftoppm").isEmpty();
}

void inspectExport(const QString &path, const std::function<void(QDialog &)> &test, bool writer = false)
{
    Project project;
    project.pdf.office = writer;
    project.pdf.cover = project.pdf.toc = project.pdf.index = false;
    project.pages = {{"Введение", "# Введение\n\nПервая страница", "one.md", {}},
                     {"Задачи", "# Задачи\n\nВторая страница", "two.md", {}}};

    // QDialog::exec has its own event loop. Ensure an assertion failure in
    // the callback also closes the dialog and lets the test runner continue.
    bool seen = false;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) {
            QApplication::closeAllWindows();
            return;
        }
        seen = true;
        test(*dialog);
        if (dialog->isVisible())
            dialog->close();
    });
    exportPdf(nullptr, project, path);
    QVERIFY(seen);
}
} // namespace

class TestExport : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QApplication::setQuitOnLastWindowClosed(false);
        loadFonts();
        setTheme(Preferences{});
    }

    void motionTracksRealProgress()
    {
        BuildProgress progress;
        progress.resize(640, 172);
        progress.show();
        progress.start(true);
        progress.setValue(37);
        QTest::qWait(320);
        QCOMPARE(progress.value(), 37);
        const auto moving = progress.grab().toImage();
        QVERIFY(QTest::qWaitFor([&] { return progress.grab().toImage() != moving; }));
        QCOMPARE(progress.value(), 37);
        progress.start(false);
        progress.setValue(37);
        const auto still = progress.grab().toImage();
        QTest::qWait(100);
        QCOMPARE(progress.grab().toImage(), still);
        progress.setValue(100);
        QVERIFY(progress.grab().toImage() != still);
    }

    void missingWriter()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        qputenv("PATH", directory.path().toUtf8());
        const auto output = directory.filePath("report.pdf");
        inspectExport(output, [](QDialog &dialog) {
            auto *retry = action(dialog, "tools");
            auto *log = dialog.findChild<QPlainTextEdit *>();
            QVERIFY(retry && log);
            QVERIFY(QTest::qWaitFor([&] { return retry->isVisible(); }));
            QVERIFY(log->toPlainText().contains("libreoffice"));
            QVERIFY(log->toPlainText().contains("python3"));
            QVERIFY(!log->toPlainText().contains("doxygen"));
            QVERIFY(!log->toPlainText().contains("xelatex"));
        }, true);
        QVERIFY(!QFile::exists(output));
    }

    void missingTools()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        qputenv("PATH", directory.path().toUtf8());
        const auto output = directory.filePath("не создан.pdf");
        inspectExport(output, [](QDialog &dialog) {
            auto *retry = action(dialog, "tools");
            auto *copy = action(dialog, "copy");
            auto *log = dialog.findChild<QPlainTextEdit *>();
            QVERIFY(retry && copy && log);
            QVERIFY(QTest::qWaitFor([&] { return retry->isVisible(); }));
            QVERIFY(log->toPlainText().contains("doxygen"));
            QVERIFY(log->toPlainText().contains("xelatex"));
            const auto command = installCommand(checkDependencies(false, false));
            QCOMPARE(copy->isVisible(), !command.isEmpty());
            if (!command.isEmpty()) {
                copy->click();
                QCOMPARE(QApplication::clipboard()->text(), command);
            }
        });
        QVERIFY(!QFile::exists(output));
    }

    void retryAndViewPages()
    {
        if (!canRender())
            QSKIP("Requires Doxygen, XeLaTeX and Poppler.");
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        qputenv("PATH", directory.path().toUtf8());
        const auto output = directory.filePath("документ с пробелами.pdf");
        inspectExport(output, [&](QDialog &dialog) {
            auto *retry = action(dialog, "tools");
            auto *done = action(dialog, "check");
            auto *toggle = action(dialog, "list");
            auto *log = dialog.findChild<QPlainTextEdit *>();
            QVERIFY(retry && done && toggle && log);
            QVERIFY(QTest::qWaitFor([&] { return retry->isVisible(); }));
            qputenv("PATH", path);
            retry->click();
            QVERIFY(QTest::qWaitFor([&] { return done->isVisible(); }, 60000));
            QVERIFY2(toggle->isVisible(), qPrintable(log->toPlainText()));
            auto *page = dialog.findChild<QSpinBox *>();
            auto *scroll = dialog.findChild<QScrollArea *>();
            auto *zoom = action(dialog, "plus");
            QVERIFY(page && scroll && zoom);
            QCOMPARE(page->maximum(), 2);
            auto *sheet = qobject_cast<QLabel *>(scroll->widget());
            QVERIFY(sheet);
            QVERIFY(QTest::qWaitFor([&] { return !sheet->pixmap().isNull(); }, 10000));
            const auto key = sheet->pixmap().cacheKey();
            QTest::keyClick(done, Qt::Key_PageDown);
            QVERIFY(QTest::qWaitFor([&] { return page->value() == 2; }));
            QVERIFY(QTest::qWaitFor([&] {
                return !sheet->pixmap().isNull() && sheet->pixmap().cacheKey() != key;
            }));
            const int height = sheet->height();
            zoom->click();
            QVERIFY(QTest::qWaitFor([&] { return sheet->height() > height; }));
            toggle->click();
            QVERIFY(log->isVisible());
            QVERIFY(log->toPlainText().contains("XeLaTeX"));
            toggle->click();
            QVERIFY(scroll->isVisible());
        });
        QFile pdf(output);
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        QCOMPARE(pdf.peek(5), "%PDF-");
    }

    void cancelPreservesPreviousPdf()
    {
        if (!canRender())
            QSKIP("Requires Doxygen, XeLaTeX and Poppler.");
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QFile output(directory.filePath("предыдущий.pdf"));
        QVERIFY(output.open(QIODevice::WriteOnly));
        output.write("previous");
        output.close();
        inspectExport(output.fileName(), [](QDialog &dialog) {
            auto *stop = action(dialog, "close");
            auto *retry = action(dialog, "tools");
            auto *log = dialog.findChild<QPlainTextEdit *>();
            QVERIFY(stop && retry && log);
            QVERIFY(QTest::qWaitFor([&] { return log->toPlainText().contains("XeLaTeX."); }, 15000));
            stop->click();
            QVERIFY(QTest::qWaitFor([&] { return retry->isVisible(); }));
            QVERIFY(log->toPlainText().contains("отменена"));
            retry->click();
            QVERIFY(stop->isVisible());
            dialog.close(); // the dialog must stop its second worker before destruction
        });
        QVERIFY(output.open(QIODevice::ReadOnly));
        QCOMPARE(output.readAll(), "previous");
    }
};

QTEST_MAIN(TestExport)
#include "test_export.moc"
