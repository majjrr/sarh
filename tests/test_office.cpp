#include "office.h"
#include "layouttools.h"
#include "templates.h"

#include <QFile>
#include <QImage>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace
{
QByteArray run(const QString &tool, const QStringList &args)
{
    QProcess proc;
    proc.start(tool, args);
    if (!proc.waitForFinished(15000) || proc.exitCode() != 0)
        return {};
    return proc.readAllStandardOutput();
}

QByteArray xml(const QString &odt, const QString &entry)
{
    return run("python3",
               {"-I", "-c",
                "import sys, zipfile, xml.etree.ElementTree as ET\n"
                "z = zipfile.ZipFile(sys.argv[1])\n"
                "assert z.infolist()[0].filename == 'mimetype' and not z.infolist()[0].compress_type\n"
                "assert z.read('mimetype') == b'application/vnd.oasis.opendocument.text'\n"
                "data = z.read(sys.argv[2])\n"
                "ET.fromstring(data)\n"
                "sys.stdout.buffer.write(data)",
                odt, entry});
}
} // namespace

class TestOffice : public QObject
{
    Q_OBJECT

  private slots:
    void failurePreservesFiles()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto pdf = tmp.filePath("report.pdf");
        QFile original(tmp.filePath("report.odt"));
        QVERIFY(original.open(QFile::WriteOnly));
        original.write("keep me");
        original.close();
        Project p;
        p.pdf.office = true;
        std::atomic_bool stop{false};
        auto empty = buildOffice(p, pdf, stop, {});
        QVERIFY(!empty.ok && empty.message.contains("страниц"));
        p.pages.append({"Title", "# Title\n\nBody", "title.md", {}});
        p.pdf.officeTemplate = original.fileName();
        auto same = buildOffice(p, pdf, stop, {});
        QVERIFY(!same.ok && same.message.contains("совпадает"));
        p.pdf.officeTemplate = tmp.filePath("missing.ott");
        QVERIFY(!buildOffice(p, pdf, stop, {}).ok);
        stop = true;
        auto canceled = buildOffice(p, pdf, stop, {});
        QVERIFY(!canceled.ok && canceled.message.contains("отменена"));
        QVERIFY(!QFile::exists(pdf));
        QVERIFY(original.open(QFile::ReadOnly));
        QCOMPARE(original.readAll(), "keep me");
    }

    void courseOrder()
    {
        for (auto tool : {"python3", "libreoffice", "pdftotext"})
            if (QStandardPaths::findExecutable(tool).isEmpty())
                QSKIP("Needs Python 3, LibreOffice Writer and Poppler");
        QTemporaryDir tmp;
        Project p;
        p.pdf.title = "Проект";
        applyPreset(p.pdf, true);
        p.pages = templatePages(5);
        // Keep only the first two numbered chapters in this small fixture.
        p.pages = p.pages.mid(0, 6);
        std::atomic_bool stop{false};
        const auto pdf = tmp.filePath("course.pdf");
        auto result = buildOffice(p, pdf, stop, {});
        QVERIFY2(result.ok, qPrintable(result.message));
        auto text = run("pdftotext", {"-layout", pdf, "-"}).split('\f');
        QVERIFY(text.size() >= 8);
        QVERIFY(text[0].contains("ПРОЕКТ"));
        QVERIFY(text[1].contains("ЗАДАНИЕ"));
        QVERIFY(text[2].contains("РЕФЕРАТ"));
        QVERIFY(text[3].contains("СОДЕРЖАНИЕ") && !text[3].contains("РЕФЕРАТ"));
        QVERIFY(text[4].contains("СОКРАЩЕНИЙ"));
        QVERIFY(text[5].contains("ВВЕДЕНИЕ"));
        QVERIFY(text[6].contains("МОДЕЛЬ") && text[6].contains("1.1"));
        QVERIFY(text[7].contains("ТЕХНОЛОГИИ"));
    }

    void report()
    {
        for (auto tool : {"python3", "libreoffice", "pdftotext"})
            if (QStandardPaths::findExecutable(tool).isEmpty())
                QSKIP("Needs Python 3, LibreOffice Writer and Poppler");
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto pdf = tmp.filePath("Тест 1.pdf"), odt = tmp.filePath("Тест 1.odt");
        Project p;
        p.pdf.office = true;
        p.pdf.title = "Развёртывание C++ & Qt";
        p.pdf.author = "Тестовый автор";
        p.pdf.discipline = "Разработка";
        p.pdf.bodySize = 13;
        p.pdf.leftMm = 30;
        p.pdf.rightMm = 15;
        p.pdf.linePercent = 150;
        p.pdf.officeStyles = R"({"coverLines":"# {{title}}\n{{author}}\n{{discipline}}"})";
        QImage image(200, 80, QImage::Format_RGB32);
        image.fill(Qt::darkBlue);
        QVERIFY(image.save(tmp.filePath("image.png")));
        p.pages.append({"Введение",
                        "# Введение {#intro}\n\n**Очень** полезный *текст*.\n\n"
                        "![Пример](image.png)\n\n| Параметр | Результат |\n| --- | --- |\n| A | B |\n\n"
                        "Листинг 1 — test.cpp\n\n```cpp\nint main() {\n  return 0;\n}\n```\n",
                        "intro.md", tmp.path()});
        p.pages.append({"Вывод", "## Вывод\n\n[Назад](@ref intro)", "end.md", tmp.path()});
        p.pages.append({"Hidden", "NeverCopyMe", "hidden.md", {}, false});
        std::atomic_bool stop{false};
        QList<int> stages;
        auto result = buildOffice(p, pdf, stop, [&](int n, const QString &) { stages.append(n); });
        QVERIFY2(result.ok, qPrintable(result.message));
        QCOMPARE(stages.last(), 100);
        QVERIFY(std::is_sorted(stages.begin(), stages.end()));
        auto content = xml(odt, "content.xml");
        auto styles = xml(odt, "styles.xml");
        QVERIFY(content.contains("C++ &amp; Qt"));
        QVERIFY(content.contains("Параметр") && content.contains("Результат"));
        QVERIFY(content.contains("Pictures/img1.png") && content.contains("text:bookmark-ref"));
        QVERIFY(content.contains("SARH_line") && content.contains("SARH_keyword"));
        QVERIFY(!content.contains("NeverCopyMe") && !content.contains("{#intro}"));
        QVERIFY(styles.contains("fo:margin-left=\"30mm\"") && styles.contains("fo:margin-right=\"15mm\""));
        QVERIFY(styles.contains("fo:line-height=\"150%\""));
        auto text = run("pdftotext", {"-layout", pdf, "-"});
        QVERIFY(text.contains("Qt") && text.contains("Содержание") && text.contains("Параметр"));
        QVERIFY(text.contains("return") && !text.contains("00001"));

        // An existing ODT can supply named styles, never its body or pictures.
        p.pdf.officeTemplate = odt;
        p.pdf.officeStyles = R"({"h1":"SARH_h1"})";
        p.pdf.cover = p.pdf.toc = p.pdf.headers = false;
        p.pages = {{"Second", "# Second\n\nChanged.", "second.md", {}}};
        auto next = buildOffice(p, tmp.filePath("new.pdf"), stop, {});
        QVERIFY2(next.ok, qPrintable(next.message));
        auto nextXml = xml(tmp.filePath("new.odt"), "content.xml");
        QVERIFY(nextXml.contains("Changed.") && !nextXml.contains("Тестовый") &&
                !nextXml.contains("Pictures/"));
        QVERIFY(xml(tmp.filePath("new.odt"), "styles.xml").contains("Tpl_SARH_h1"));
        QCOMPARE(xml(odt, "content.xml"), content);
    }
};
QTEST_MAIN(TestOffice)
#include "test_office.moc"
