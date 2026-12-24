#include "window.h"
#include "layouttools.h"
#include "storage.h"
#include "dialogs.h"
#include "motion.h"
#include "guide.h"
#include "review.h"
#include <QTest>
#include <QSignalSpy>

class UiTest : public QObject
{
    Q_OBJECT
    QTemporaryDir tmp;
    void screenshot(QWidget *w, QString name)
    {
        if (!qEnvironmentVariableIsSet("SARH_TEST_IMAGES"))
            return;
        w->grab().save(qEnvironmentVariable("SARH_TEST_IMAGES") + "/" + name + ".png");
    }
  private slots:
    void initTestCase()
    {
        QVERIFY(tmp.isValid());
        qputenv("XDG_CONFIG_HOME", tmp.path().toUtf8());
        qApp->setStyle("Fusion");
        qApp->setApplicationVersion("3.0.1");
        qApp->setQuitOnLastWindowClosed(false);
        loadFonts();
    }
    void editAndReorder()
    {
        Window w;
        w.show();
        w.resize(1300, 780);
        QTest::qWait(500);
        auto click = [&](QString id) {
            auto *b = w.findChild<QPushButton *>(id);
            QVERIFY(b);
            b->click();
        };
        QVERIFY(w.findChild<QWidget *>("tour"));
        screenshot(&w, "tour");
        for (int i = 0;
             i < 25 && w.findChild<QWidget *>("tour") && w.findChild<QWidget *>("tour")->isVisible(); ++i)
            click("tourNext");
        QTest::qWait(220);
        QVERIFY(!w.findChild<QWidget *>("tour"));
        auto *e = w.findChild<Editor *>();
        auto *preview = w.findChild<Preview *>();
        auto *pages = w.findChild<QListWidget *>("pages");
        QVERIFY(e && preview && pages);
        QCOMPARE(pages->count(), 9);
        QVERIFY(preview->toPlainText().contains("Цель и задачи"));
        screenshot(&w, "editor");
        pages->setCurrentRow(2);
        screenshot(&w, "code");
        click("up");
        QCOMPARE(pages->currentRow(), 1);
        click("exclude");
        QVERIFY(!pages->currentItem()->data(Qt::UserRole).toBool());
        click("exclude");
        QVERIFY(pages->currentItem()->data(Qt::UserRole).toBool());
        e->setPlainText("# Новый заголовок {#intro}\n\nПример");
        QVERIFY(QTest::qWaitFor([&] { return preview->toPlainText().contains("Пример"); }));
        QCOMPARE(pages->currentItem()->text(), "Новый заголовок");
        e->moveCursor(QTextCursor::End);
        click("bold");
        QVERIFY(e->toPlainText().endsWith("**текст**"));
        click("preview");
        QVERIFY(!preview->isVisible());
        click("preview");
        QVERIFY(preview->isVisible());
        w.resize(840, 530);
        QTest::qWait(230);
        screenshot(&w, "small");
    }
    void demo()
    {
        Window w(dataPath("examples/calculator"));
        w.show();
        w.resize(1320, 800);
        QTest::qWait(250);
        auto *pages = w.findChild<QListWidget *>("pages");
        QCOMPARE(pages->count(), 3);
        auto *preview = w.findChild<Preview *>();
        QVERIFY(preview->toPlainText().contains("Среднее значение"));
        screenshot(&w, "demo");
        preview->anchorClicked(QUrl("#algorithm"));
        QCOMPARE(pages->currentRow(), 1);
        auto run = [&](QString id, std::function<void(QDialog *)> test) {
            bool seen = false;
            QTimer::singleShot(200, &w, [&] {
                auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!d)
                    return;
                seen = true;
                test(d);
                if (d->isVisible())
                    d->reject();
            });
            w.findChild<QPushButton *>(id)->click();
            QVERIFY(seen);
        };
        run("projectName", [&](QDialog *d) {
            QCOMPARE(d->objectName(), QString("projectSettings"));
            screenshot(d, "settings");
            auto *tabs = d->findChild<QTabWidget *>();
            QVERIFY(tabs);
            QCOMPARE(tabs->count(), 5);
            tabs->setCurrentIndex(2);
            QTest::qWait(70);
            screenshot(d, "pdf");
            d->findChild<QLineEdit *>("pdfTitle")->setText("Отмена");
            d->reject();
        });
        QVERIFY(w.windowTitle().contains("Среднее значение"));
        run("preferences", [&](QDialog *d) {
            QCOMPARE(d->objectName(), QString("preferences"));
            auto *tabs = d->findChild<QTabWidget *>();
            QCOMPARE(tabs->count(), 3);
            screenshot(d, "themes");
            for (int i = 0; i < themes().size(); ++i) {
                auto *b = d->findChild<QAbstractButton *>("theme" + QString::number(i));
                QVERIFY(b);
                b->click();
                QVERIFY(b->isChecked());
            }
            d->findChild<QAbstractButton *>("theme1")->click();
            tabs->setCurrentIndex(1);
            screenshot(d, "behavior");
            d->findChild<QCheckBox *>("splash")->setChecked(false);
            tabs->setCurrentIndex(2);
            screenshot(d, "diagnostics");
            d->findChild<QPushButton *>("applySettings")->click();
        });
        QVERIFY(!w.windowTitle().startsWith("*"));
        Preferences p;
        p.read();
        QCOMPARE(p.theme, 1);
        QVERIFY(!p.splash);
        QTest::qWait(150);
        screenshot(&w, "dark");
        run("preferences", [&](QDialog *d) {
            d->findChild<QAbstractButton *>("theme4")->click();
            d->reject();
        });
        p.read();
        QCOMPARE(p.theme, 1);
        pages->setCurrentRow(0);
        auto *e = w.findChild<Editor *>();
        e->moveCursor(QTextCursor::End);
        e->insertPlainText("\n[См. приложение](@ref appendix)\n\n![Окно](images/result.png)\n");
        QTest::qWait(200);
        run("review", [&](QDialog *d) {
            QCOMPARE(d->objectName(), QString("reviewDialog"));
            auto *items = d->findChild<QListWidget *>("findings");
            QVERIFY(items);
            QCOMPARE(items->count(), 2);
            screenshot(d, "review");
            items->setCurrentRow(1);
            d->findChild<QPushButton *>("jump")->click();
        });
        QVERIFY(e->textCursor().selectedText().contains("result.png"));
    }

    void splashAndPreferences()
    {
        Preferences p;
        p.save();
        setTheme(p);
        Splash splash;
        QSignalSpy spy(&splash, &Splash::finished);
        splash.start();
        QTest::keyClick(&splash, Qt::Key_Escape);
        QCOMPARE(spy.count(), 1);
        QVERIFY(!splash.isVisible());
        splash.start();
        QTest::mouseClick(&splash, Qt::LeftButton);
        QCOMPARE(spy.count(), 2);
        splash.start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 3, 5000);
        QSettings(configPath(), QSettings::IniFormat).setValue("interface/theme", 120);
        p.read();
        QCOMPARE(p.theme, 0);
    }

    void reviewFlow()
    {
        Project p;
        p.pages = {{"Глава", "# Глава", "ok.md", {}}};
        for (const auto &bad : {false, true}) {
            if (bad)
                p.pages.first().markdown += "\n[x](missing.md)";
            bool checked = false;
            QTimer::singleShot(300, [&] {
                auto *d = qobject_cast<QDialog *>(qApp->activeModalWidget());
                if (!d)
                    return;
                const auto *list = d->findChild<QListWidget *>("findings");
                checked = list && list->count() == int(bad);
                for (auto *w : qApp->topLevelWidgets())
                    if (qobject_cast<QProgressDialog *>(w) && w->isVisible())
                        checked = false;
                d->reject();
            });
            reviewDialog(nullptr, p);
            QVERIFY(checked);
        }
    }

    void sharedStyle()
    {
        const auto path = tmp.filePath("college.json");
        auto chooseFile = [&](const QString &file) {
            QTimer::singleShot(100, this, [file] {
                auto *dialog = qobject_cast<QDialog *>(qApp->activeModalWidget());
                if (auto *picker = qobject_cast<QFileDialog *>(dialog)) {
                    picker->setDirectory(QFileInfo(file).absolutePath());
                    if (auto *name = picker->findChild<QLineEdit *>("fileNameEdit"))
                        name->setText(QFileInfo(file).fileName());
                    else
                        picker->selectFile(file);
                    if (picker->selectedFiles().value(0) != file)
                        dialog->reject();
                    else
                        dialog->accept();
                } else if (dialog) {
                    dialog->reject();
                }
            });
        };
        PdfOptions p;
        applyPreset(p, true);
        p.author = "Private Author";
        p.title = "Private Title";
        p.officeTemplate = "/private/college.ott";
        p.officeStyles = R"({"coverLines":"# {{title}}"})";
        chooseFile(path);
        exportStyle(nullptr, p);
        QFile saved(path);
        QVERIFY(saved.open(QFile::ReadOnly));
        const auto bytes = saved.readAll();
        QVERIFY(!bytes.contains("Private ") && !bytes.contains("/private"));
        PdfOptions copy;
        copy.title = "Local Title";
        chooseFile(path);
        QVERIFY(importStyle(nullptr, copy));
        QCOMPARE(copy.title, "Local Title");
        QCOMPARE(copy.officeStyles, p.officeStyles);
        QCOMPARE(copy.beforeToc, 2);
        QVERIFY(copy.chapterBreaks);
        chooseFile(dataPath("examples/college.json"));
        QVERIFY(importStyle(nullptr, copy));
        QCOMPARE(copy.beforeToc, 0);
        QVERIFY(!copy.chapterBreaks);
        QCOMPARE(copy.linePercent, 125);
    }

    void writerPreferences()
    {
        Project p;
        p.pdf.title = "Проверка настройки";
        bool preset = false, custom = false;
        QTimer poll;
        connect(&poll, &QTimer::timeout, this, [&] {
            auto *d = qobject_cast<QDialog *>(qApp->activeModalWidget());
            if (!d)
                return;
            if (d->objectName() != "projectSettings") {
                d->reject();
                return;
            }
            if (!preset) {
                screenshot(d, "writer");
                preset = true;
                d->findChild<QPushButton *>("coursePreset")->click();
                return;
            }
            poll.stop();
            QTimer::singleShot(90, d, [&] {
                auto *templateDialog = qobject_cast<QDialog *>(qApp->activeModalWidget());
                if (!templateDialog)
                    return;
                if (templateDialog->objectName() != "advancedTemplates") {
                    templateDialog->reject();
                    return;
                }
                auto *tabs = templateDialog->findChild<QTabWidget *>();
                tabs->setCurrentIndex(0);
                screenshot(templateDialog, "advanced");
                static_cast<QPlainTextEdit *>(tabs->widget(0))
                    ->setPlainText("# {{title}}\nАвтор | {{author}}");
                custom = true;
                templateDialog->findChild<QPushButton *>("applyTemplates")->click();
            });
            d->findChild<QPushButton *>("writerGear")->click();
            d->findChild<QPushButton *>("applySettings")->click();
        });
        poll.start(140);
        QVERIFY(projectDialog(nullptr, p, 4));
        QVERIFY(preset && custom);
        QVERIFY(p.pdf.office && p.pdf.customLayout);
        QCOMPARE(p.pdf.leftMm, 30);
        QCOMPARE(p.pdf.rightMm, 15);
        QCOMPARE(p.pdf.bodySize, 14);
        QCOMPARE(p.pdf.linePercent, 150);
        QCOMPARE(p.pdf.indentMm, 12.5);
        QVERIFY(p.pdf.officeStyles.contains("{{author}}"));
        QCOMPARE(p.pdf.title, "Проверка настройки");
    }

    void plainTextAndShortcuts()
    {
        QSettings settings(configPath(), QSettings::IniFormat);
        settings.setValue("tour/completed", true);
        Window w;
        w.show();
        auto *e = w.findChild<Editor *>();
        const QString original = "# Раздел {#part}\n\nТекст.";
        e->setPlainText(original);
        QTimer::singleShot(80, &w, [&] {
            auto *d = qobject_cast<QDialog *>(qApp->activeModalWidget());
            if (!d)
                return;
            if (auto *edit = d->findChild<QTextEdit *>("formattedText")) {
                edit->moveCursor(QTextCursor::End);
                edit->insertPlainText(" Добавление.");
                screenshot(d, "visual");
                d->findChild<QPushButton *>("applyText")->click();
            } else
                d->reject();
        });
        w.findChild<QPushButton *>("writeText")->click();
        QVERIFY(e->toPlainText().startsWith("# Раздел {#part}"));
        QVERIFY(e->toPlainText().contains("Добавление."));
        e->undo();
        QCOMPARE(e->toPlainText(), original);
        auto *list = w.findChild<QListWidget *>("pages");
        list->entered(list->model()->index(1, 0));
        auto *button = w.findChild<QPushButton *>("quickExclude");
        QVERIFY(button && button->isVisible());
        button->click();
        QCOMPARE(list->currentRow(), 1);
        QVERIFY(!list->currentItem()->data(Qt::UserRole).toBool());
    }

    void preferencesReset()
    {
        Project p;
        Preferences ui;
        ui.theme = 4;
        ui.zoom = 150;
        ui.save();
        QSettings settings(configPath(), QSettings::IniFormat);
        settings.setValue("pdf/title", "Тест");
        bool reset = false;
        QTimer::singleShot(80, [&] {
            auto *d = qobject_cast<QDialog *>(qApp->activeModalWidget());
            if (!d)
                return;
            QTimer::singleShot(60, [] {
                if (auto *box = qobject_cast<QMessageBox *>(qApp->activeModalWidget()))
                    box->button(QMessageBox::Yes)->click();
            });
            d->findChild<QPushButton *>("resetPreferences")->click();
        });
        QVERIFY(preferencesDialog(nullptr, p, ui, 0, &reset));
        QVERIFY(reset);
        QCOMPARE(ui.theme, 0);
        QCOMPARE(ui.zoom, 100);
        QCOMPARE(defaultPdf().title, PdfOptions{}.title);
        QVERIFY(!settings.contains("tour/completed"));
    }

    void guideAndCredits()
    {
        Preferences p;
        p.save();
        setTheme(p);
        bool read = false, copied = false, movieControls = false;
        QTimer::singleShot(250, [&] {
            auto *d = qobject_cast<QDialog *>(qApp->activeModalWidget());
            if (!d)
                return;
            screenshot(d, "guide");
            auto *topics = d->findChild<QListWidget *>("topics");
            auto *text = d->findChild<QTextBrowser *>("guideText");
            if (topics && text) {
                read = topics->count() == 5;
                auto *motion = d->findChild<QPushButton *>("guideMotion");
                if (motion && motion->isVisible()) {
                    for (auto *movie : text->findChildren<QMovie *>()) {
                        if (movie->state() != QMovie::Running)
                            continue;
                        motion->click();
                        movieControls = movie->state() == QMovie::Paused;
                        motion->click();
                        movieControls = movieControls && movie->state() == QMovie::Running;
                        break;
                    }
                }
                for (int i = 0; i < topics->count(); ++i) {
                    topics->setCurrentRow(i);
                    QTest::qWait(75);
                    read = read && text->toPlainText().size() > 400;
                    screenshot(d, "topic" + QString::number(i));
                }
                d->findChild<QPushButton *>("guideBack")->click();
                read = read && topics->currentRow() == 3;
            }
            d->accept();
        });
        manual(nullptr);
        QVERIFY(read);
        if (QMovie::supportedFormats().contains("gif"))
            QVERIFY(movieControls);
        QTimer::singleShot(250, [&] {
            auto *d = qobject_cast<QDialog *>(qApp->activeModalWidget());
            if (!d)
                return;
            screenshot(d, "about");
            if (auto *copy = d->findChild<QPushButton *>("copyContact")) {
                copy->click();
                copied = qApp->clipboard()->text() == "@madgek";
            }
            d->accept();
        });
        aboutSarh(nullptr, false);
        QVERIFY(copied);
        bool sources = false;
        QTimer::singleShot(150, [&] {
            if (auto *d = qobject_cast<QDialog *>(qApp->activeModalWidget())) {
                if (auto *t = d->findChild<QTextBrowser *>("guideText"))
                    sources = t->toPlainText().contains("Шрифты в комплекте SARH");
                d->reject();
            }
        });
        manual(nullptr, "assets/fonts/README.md");
        QVERIFY(sources);
    }
};
QTEST_MAIN(UiTest)
#include "test_ui.moc"
