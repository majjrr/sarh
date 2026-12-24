#include "builder.h"
#include "buildlayout.h"

#include <QImage>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {
bool toolsInstalled()
{
    for (QString name : {"doxygen", "xelatex", "makeindex", "pdftotext"}) {
        if (QStandardPaths::findExecutable(name).isEmpty())
            return false;
    }
    return true;
}

QString fonts()
{
    return QCoreApplication::applicationDirPath() + "/assets/fonts";
}

QString readPdf(const QString &path)
{
    QProcess process;
    process.start("pdftotext", {"-layout", path, "-"});
    if (!process.waitForFinished(10000) || process.exitCode() != 0)
        return {};
    return QString::fromUtf8(process.readAllStandardOutput());
}
} // namespace

class TestBuilder : public QObject {
    Q_OBJECT

private slots:
    void failurePreservesDestination()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile file(dir.filePath("отчёт.pdf"));
        QVERIFY(file.open(QFile::WriteOnly));
        file.write("original");
        file.close();

        Project project;
        project.pages = {{"Скрытая глава", "123", "test.md", {}, false}};
        std::atomic_bool stop{false};
        auto result = buildPdf(project, file.fileName(), fonts(), stop, {});
        QVERIFY(!result.ok);
        QVERIFY(result.message.contains("страниц"));

        stop = true;
        project.pages[0].enabled = true;
        result = buildPdf(project, file.fileName(), fonts(), stop, {});
        QVERIFY(!result.ok);
        QVERIFY(result.message.contains("отменена"));

        stop = false;
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", dir.path().toUtf8());
        result = buildPdf(project, file.fileName(), fonts(), stop, {});
        qputenv("PATH", path);
        QVERIFY(!result.ok);
        QVERIFY(result.message.contains("doxygen"));
        QVERIFY(file.open(QFile::ReadOnly));
        QCOMPARE(file.readAll(), "original");
    }

    void markdownAndApi()
    {
        if (!toolsInstalled())
            QSKIP("Integration test requires Doxygen, XeLaTeX, MakeIndex and Poppler.");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir src(dir.filePath("пример с пробелами"));
        QVERIFY(src.mkpath("include"));
        QVERIFY(src.mkpath("build"));
        QFile header(src.filePath("include/example.hpp"));
        QVERIFY(header.open(QFile::WriteOnly));
        header.write("/** @file example.hpp\n * @brief Точное сравнение.\n */\n"
                     "/** @brief Вычисляет разность. */\n"
                     "int subtract(int lhs, int rhs) { return lhs - rhs; }\n");
        header.close();
        QFile ignored(src.filePath("build/ignored.cpp"));
        QVERIFY(ignored.open(QFile::WriteOnly));
        ignored.write("int ignoredVariable = 888;\n");
        ignored.close();

        QImage icon(64, 32, QImage::Format_RGB32);
        icon.fill(Qt::darkBlue);
        QVERIFY(icon.save(src.filePath("проба 1.png")));

        Project project;
        project.root = src.path();
        project.pdf.title = "Пример № 5 #100% C++ & Qt";
        project.pdf.author = "Тест_1";
        project.pdf.logo = src.filePath("проба 1.png");
        project.pdf.codeSize = 11;
        project.pdf.codeStyle = "gray";
        project.pages = {
            {"Введение", "@page intro Введение\n\nПриветствие.\n\n![Образец](проба%201.png)\n",
             "intro.md", src.path()},
            {"Скрытая глава", "Секретные данные", "hide.md", {}, false},
            {"Главная", "\\mainpage Главная\n\nОсновная часть.\n\n[Перейти](intro.md)\n\n@subpage check\n",
             "main.md", src.path()},
            {"Проверка", "# Проверка {#check}\n\n| x | y |\n|---|---|\n| 2 | 4 |\n", "test.md", {}},
        };
        std::atomic_bool stop{false};
        int progress = -1;
        const QString path = dir.filePath("готовый отчёт.pdf");
        auto result = buildPdf(project, path, fonts(), stop, [&](int value, const QString &) {
            progress = value;
        });
        QVERIFY2(result.ok, qPrintable(result.message));
        QCOMPARE(progress, 100);
        auto text = readPdf(path);
        QVERIFY(text.contains("СОДЕРЖАНИЕ"));
        QVERIFY(text.contains("Образец"));
        QVERIFY(text.indexOf("Приветствие") >= 0);
        QVERIFY(text.indexOf("Приветствие") < text.indexOf("Основная часть"));
        QVERIFY(!text.contains("Секретные данные"));
        QVERIFY(text.contains("Вычисляет разность"));
        QVERIFY(text.contains("Предметный указатель"));
        QVERIFY(!text.contains("ignoredVariable"));
        QVERIFY(!text.contains(src.path()));
        QVERIFY(!src.exists("latex"));
        QVERIFY(!src.exists("Doxyfile"));
    }

    void sourceOnlyWithoutListings()
    {
        if (!toolsInstalled())
            QSKIP("Integration test requires Doxygen, XeLaTeX, MakeIndex and Poppler.");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile source(dir.filePath("example.cpp"));
        QVERIFY(source.open(QFile::WriteOnly));
        source.write("/** @file example.cpp\n * @brief Просмотр данных.\n */\n"
                     "int readData() { return 728531; }\n");
        source.close();
        Project project;
        project.root = dir.path();
        project.pdf.listings = false;
        project.pdf.index = false;
        const QString path = dir.filePath("api.pdf");
        std::atomic_bool stop{false};
        auto result = buildPdf(project, path, fonts(), stop, {});
        QVERIFY2(result.ok, qPrintable(result.message));
        auto text = readPdf(path);
        QVERIFY(text.contains("Просмотр данных"));
        QVERIFY(!text.contains("728531"));
    }

    void listingNumbers_data()
    {
        QTest::addColumn<bool>("padded");
        QTest::newRow("compact") << false;
        QTest::newRow("legacy") << true;
    }

    void layoutSource()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile refman(dir.filePath("refman.tex"));
        QVERIFY(refman.open(QFile::WriteOnly));
        refman.write("%--- Begin generated contents ---\n\\input{sample_source}\n"
                     "%--- End generated contents ---\n");
        refman.close();
        QFile listing(dir.filePath("sample_source.tex"));
        QVERIFY(listing.open(QFile::WriteOnly));
        listing.write(R"(\DoxyCodeLine{\Hypertarget{sample_source_l00001}00001\ 00003}
\DoxyCodeLine{\Hypertarget{sample_source_l00002}\mbox{\hyperlink{foo}{00002}}\ 00005}
\DoxyCodeLine{\Hypertarget{sample_source_l00010}\doxymbox{\hyperlink{bar}{00010}}\ 00007}
)");
        listing.close();
        PdfOptions p;
        p.author = "Орлов_20% {{title}}";
        p.title = "Пример";
        p.coverTex = BuildLayout::defaultCover(p);
        p.customLayout = true;
        p.leftMm = 30;
        p.rightMm = 15;
        p.linePercent = 150;
        auto error = BuildLayout::prepare(QDir(dir.path()), p, QDir(fonts()), {}, true);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(refman.open(QFile::ReadOnly));
        auto tex = QString::fromUtf8(refman.readAll());
        QVERIFY(tex.contains(R"(Орлов\_20\% \{\{title\}\})"));
        QVERIFY(tex.contains("left=30mm,right=15mm,top=20mm,bottom=20mm"));
        QVERIFY(tex.contains(R"(\linespread{1.5})"));
        QVERIFY(tex.contains(R"(\setlength{\parindent}{12.5mm})"));
        QVERIFY(!tex.contains("{{title}}"));
        QVERIFY(listing.open(QFile::ReadOnly));
        const auto printed = listing.readAll();
        QVERIFY(printed.contains(R"(\Hypertarget{sample_source_l00001}\hphantom{0000}1\ 00003)"));
        QVERIFY(printed.contains(R"(\mbox{\hyperlink{foo}{\hphantom{0000}2}}\ 00005)"));
        QVERIFY(printed.contains(R"(\doxymbox{\hyperlink{bar}{\hphantom{000}10}}\ 00007)"));
    }

    void listingNumbers()
    {
        if (!toolsInstalled())
            QSKIP("Integration test requires Doxygen, XeLaTeX, MakeIndex and Poppler.");
        QFETCH(bool, padded);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile source(dir.filePath("sample.hpp"));
        QVERIFY(source.open(QFile::WriteOnly));
        source.write("int alpha = 00007;\n");
        for (int i = 2; i < 10; ++i)
            source.write("// test\n");
        source.write("int omega = 123;\n");
        source.close();

        Project project;
        project.root = dir.path();
        auto &pdf = project.pdf;
        QCOMPARE(pdf.paddedNumbers, false);
        pdf.paddedNumbers = padded;
        pdf.index = pdf.toc = false;
        pdf.customLayout = true;
        pdf.leftMm = 30;
        pdf.rightMm = 15;
        pdf.linePercent = 150;
        pdf.bodySize = 13;
        pdf.title = "Пример № 10";
        pdf.author = "Орлов & К";
        pdf.preambleTex = R"(\newcommand{\seriesname}{Справочник})";
        if (padded)
            pdf.preambleTex.prepend(BuildLayout::defaultPreamble(pdf));
        pdf.coverTex = R"(\begin{titlepage}
\seriesname\par
{{title}}\par
{{#author}}Автор {{author}}\par{{/author}}
{{#group}}Без группы{{/group}}
\end{titlepage})";

        std::atomic_bool stop{false};
        const QString path = dir.filePath("listing.pdf");
        auto result = buildPdf(project, path, fonts(), stop, {});
        QVERIFY2(result.ok, qPrintable(result.message));
        const auto text = readPdf(path);
        QVERIFY(text.contains("Справочник"));
        QVERIFY(text.contains("Орлов & К"));
        QVERIFY(!text.contains("Без группы"));
        auto listing = [&](int n, QString token) {
            QString number = QString("%1").arg(n, padded ? 5 : 1, 10, QChar('0'));
            return text.contains(QRegularExpression(
                QString(R"((?m)^\h*%1\h+%2)").arg(number, token)));
        };
        QVERIFY2(listing(1, R"(int\h+alpha\h*=\h*00007)"), qPrintable(text));
        QVERIFY2(listing(9, "//"), qPrintable(text));
        QVERIFY2(listing(10, R"(int\h+omega)"), qPrintable(text));
    }

    void plainMarkdownOnly()
    {
        if (!toolsInstalled())
            QSKIP("Integration test requires Doxygen, XeLaTeX, MakeIndex and Poppler.");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Project project;
        project.pdf.cover = project.pdf.toc = project.pdf.index = false;
        project.pdf.api = project.pdf.headers = false;
        project.pdf.bodySize = 14;
        project.pages = {{"Одна страница", "Простой текст без заголовка.", "notes.md", {}}};

        const QString path = dir.filePath("page.pdf");
        std::atomic_bool stop{false};
        auto result = buildPdf(project, path, fonts(), stop, {});
        QVERIFY2(result.ok, qPrintable(result.message));
        auto text = readPdf(path);
        QVERIFY(text.contains("Одна страница"));
        QVERIFY(text.contains("Простой текст"));
        QVERIFY(!text.contains("СОДЕРЖАНИЕ"));
        QVERIFY(!text.contains("Предметный указатель"));
        QVERIFY(!text.contains("Doxygen"));
    }
};

QTEST_GUILESS_MAIN(TestBuilder)
#include "test_builder.moc"
