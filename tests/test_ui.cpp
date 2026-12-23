#include "window.h"
#include "storage.h"
#include <QTest>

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
        for (int i = 0; i < 14; ++i)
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
        auto *settings = w.findChild<QPushButton *>("settings");
        QTimer::singleShot(240, &w, [&] {
            auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!d)
                return;
            screenshot(d, "settings");
            auto *tabs = d->findChild<QTabWidget *>();
            if (tabs) {
                tabs->setCurrentIndex(5);
                screenshot(d, "diagnostics");
                tabs->setCurrentIndex(2);
                screenshot(d, "pdf");
            }
            d->findChild<QComboBox *>("theme")->setCurrentIndex(1);
            d->findChild<QPushButton *>("applySettings")->click();
        });
        settings->click();
        QVERIFY(!w.windowTitle().startsWith("*"));
        QTest::qWait(100);
        screenshot(&w, "dark");
    }
};
QTEST_MAIN(UiTest)
#include "test_ui.moc"
