#include "builder.h"

#include <QImage>
#include <QProcess>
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
