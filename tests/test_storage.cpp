#include "storage.h"
#include "templates.h"
#include <QTest>
#include <QTemporaryDir>

class StorageTest : public QObject
{
    Q_OBJECT
  private slots:
    void roundtrip()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        Project p;
        p.root = tmp.path();
        p.pages = templatePages(0);
        p.pages[0].baseDir = p.root + "/папка";
        p.pages[1].enabled = false;
        p.pdf.title = "Методы C++";
        p.pdf.author = "Автор";
        p.pdf.codeSize = 13;
        p.pdf.bodySize = 13;
        p.pdf.office = p.pdf.paddedNumbers = p.pdf.customLayout = true;
        p.pdf.officeTemplate = tmp.filePath("Стиль.ott");
        p.pdf.linePercent = 150;
        p.pdf.chapterBreaks = true;
        p.pdf.beforeToc = 2;
        p.pdf.leftMm = 30;
        p.pdf.rightMm = 15;
        p.pdf.indentMm = 13.5;
        p.pdf.officeStyles = R"({"body":"Body"})";
        p.pdf.coverTex = "{{title}}";
        p.pdf.preambleTex = "test";
        p.pdf.discipline = "Тест";
        p.pdf.variant = "7";
        p.pdf.workDate = "01.09.2026";
        p.pdf.logo = p.root + "/pic.png";
        p.pdf.toc = false;
        p.pdf.extractPrivate = false;
        auto path = tmp.filePath("Пример 01.sarh");
        QCOMPARE(saveProject(p, path), QString());
        Project q;
        QCOMPARE(loadProject(q, path), QString());
        QCOMPARE(pdfJson(q.pdf), pdfJson(p.pdf));
        QCOMPARE(q.root, p.root);
        QCOMPARE(q.pages.size(), p.pages.size());
        QCOMPARE(q.pages.first().baseDir, p.pages.first().baseDir);
        QCOMPARE(q.pages.first().markdown, p.pages.first().markdown);
        QVERIFY(!q.pages[1].enabled);
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("broken");
        f.close();
        QVERIFY(!loadProject(q, path).isEmpty());
        QCOMPARE(q.pdf.title, p.pdf.title);
    }
    void markdown()
    {
        QCOMPARE(pageTitle("# Введение {#mainpage}\n\nТекст", ""), "Введение");
        QCOMPARE(pageTitle("\\page hello Тест\n", ""), "Тест");
        QCOMPARE(pageTitle("@mainpage Документ\n", ""), "Документ");
        for (int i = 0; i < templateNames().size(); ++i) {
            auto pages = templatePages(i);
            QVERIFY(!pages.isEmpty());
            for (auto &p : pages) {
                auto id = pageId(p);
                renamePage(p, "Заголовок");
                QCOMPARE(pageId(p), id);
                QCOMPARE(pageTitle(p.markdown, ""), "Заголовок");
            }
        }
        auto files = findMarkdown(dataPath("examples/calculator"));
        QCOMPARE(files.size(), 3);
        QList<Page> pages;
        QVERIFY(importMarkdown(pages, files).isEmpty());
        QCOMPARE(pageId(pages[0]), "mainpage");
        QTemporaryDir tmp;
        QVERIFY(exportMarkdown(pages, tmp.path()).isEmpty());
        QVERIFY(!exportMarkdown(pages, tmp.path()).isEmpty());
        QCOMPARE(findMarkdown(tmp.path()).size(), 3);
    }
};
QTEST_GUILESS_MAIN(StorageTest)
#include "test_storage.moc"
