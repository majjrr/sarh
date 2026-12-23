#include "window.h"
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
        qApp->setApplicationVersion("2.0.0");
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
            QCOMPARE(tabs->count(), 4);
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
        QVERIFY(reviewDialog(nullptr, p, true).proceed);
        p.pages.first().markdown += "\n[x](missing.md)";
        QTimer::singleShot(150, [] {
            if (auto *w = qApp->activeModalWidget())
                if (auto *b = w->findChild<QPushButton *>("proceed"))
                    b->click();
        });
        QVERIFY(reviewDialog(nullptr, p, true).proceed);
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
