#include "inspection.h"
#include "templates.h"
#include <QTest>
#include <QImage>
#include <QTemporaryDir>

class InspectionTest : public QObject
{
    Q_OBJECT
  private slots:
    void templatesAreValid()
    {
        for (int i = 0; i < templateNames().size(); ++i) {
            Project project;
            project.pages = templatePages(i);
            const auto report = inspectPages(project);
            if (i == 3) {
                QCOMPARE(report.findings.size(), 1);
                QVERIFY(report.findings.first().message.contains("Пустая страница"));
            } else
                QVERIFY2(report.findings.isEmpty(), qPrintable(report.findings.value(0).message));
            QCOMPARE(report.pages, project.pages.size());
        }
    }
    void linksAndLocations()
    {
        Project p;
        p.pages = {{"Главная",
                    "# Старт {#mainpage}\n[Раздел](@ref a)\n[Цель](dir/b.md)\n[Опыт](@ref "
                    "c)\n[Сайт](https://example.org/a.md)\n",
                    "index.md",
                    {}},
                   {"Глава", "# Цель {#a}", "a.md", {}},
                   {"Ещё", "# Дубликат {#a}", "ab.md", {}},
                   {"Вне PDF", "# Вне PDF {#b}\n~~~", "b.md", {}, false}};
        auto r = inspectPages(p);
        QCOMPARE(r.pages, 3);
        QCOMPARE(r.links, 3);
        QCOMPARE(r.findings.size(), 3);
        QCOMPARE(r.findings[0].page, 2);
        QCOMPARE(r.findings[1].line, 3);
        QVERIFY(r.findings[1].message.contains("исключённую"));
        QCOMPARE(r.findings.last().line, 4);
        p.pages[3].enabled = true;
        r = inspectPages(p);
        QCOMPARE(r.findings.last().line, 2);
        QCOMPARE(r.findings.last().page, 3);
    }
    void ignoreCode()
    {
        Project p;
        p.pages = {{"Пример",
                    "# Пример\n````cpp\n```\n[a](@ref b)\n![](none.png)\n````\n`[a](b.md)`\n~~~cpp\nx",
                    "a.md",
                    {}}};
        auto r = inspectPages(p);
        QCOMPARE(r.findings.size(), 1);
        QCOMPARE(r.links, 0);
        QCOMPARE(r.pictures, 0);
        QCOMPARE(r.findings.first().line, 8);
    }
    void localResources()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QImage img(100, 50, QImage::Format_RGB32);
        img.fill(Qt::green);
        QVERIFY(img.save(dir.filePath("one two.png")));
        Project p;
        p.root = dir.path();
        p.pages = {{"Рисунки",
                    "# Рисунки\n![Пример](one%20two.png)\n<img src='bad.png'>\n@image latex \"one "
                    "two.png\"\n![Нет](https://example.org/test.png)\n",
                    "a.md",
                    {}}};
        p.pdf.logo = dir.filePath("missing.png");
        auto r = inspectPages(p);
        QCOMPARE(r.findings.size(), 3);
        QCOMPARE(r.findings[0].tab, 0);
        QCOMPARE(r.findings[1].line, 3);
        QCOMPARE(r.findings[2].line, 5);
        QCOMPARE(r.pictures, 4);
        p.pdf.cover = false;
        p.pages[0].enabled = false;
        QVERIFY(inspectPages(p).findings.isEmpty());
        p.pdf.api = false;
        QCOMPARE(inspectPages(p).findings.size(), 1);
    }
    void boundedList()
    {
        Project p;
        p.pages = {{"Список", QString("[x](a.md)\n").repeated(260), "list.md", {}}};
        auto r = inspectPages(p);
        QCOMPARE(r.findings.size(), 200);
        QVERIFY(r.truncated);
    }
};
QTEST_GUILESS_MAIN(InspectionTest)
#include "test_inspection.moc"
