#include "zipimport.h"
#include <QDataStream>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

namespace {
struct Entry {
    QByteArray path;
    quint32 mode = 0100644;
    quint32 length = 7;
};

// Tiny uncompressed ZIPs for path and metadata tests. All records have
// the same payload and CRC so the tests need no zip command or Python.
QByteArray makeZip(const QList<Entry> &entries)
{
    QByteArray data, directory;
    QDataStream body(&data, QIODevice::WriteOnly), index(&directory, QIODevice::WriteOnly);
    body.setByteOrder(QDataStream::LittleEndian);
    index.setByteOrder(QDataStream::LittleEndian);
    for (const auto &entry : entries) {
        const quint32 offset = data.size();
        body << quint32(0x04034b50);
        index << quint32(0x02014b50) << quint16(0x0314);
        for (auto *stream : {&body, &index})
            *stream << quint16(20) << quint16(0x800) << quint16(0) << quint32(0)
                    << quint32(0x58cf1496) << quint32(7) << entry.length
                    << quint16(entry.path.size()) << quint16(0);
        index << quint16(0) << quint16(0) << quint16(0) << (entry.mode << 16) << offset;
        index.writeRawData(entry.path.constData(), entry.path.size());
        body.writeRawData(entry.path.constData(), entry.path.size());
        body.writeRawData("# Test\n", 7);
    }
    const quint32 start = data.size();
    body.writeRawData(directory.constData(), directory.size());
    body << quint32(0x06054b50) << quint32(0) << quint16(entries.size()) << quint16(entries.size())
         << quint32(directory.size()) << start << quint16(0);
    return data;
}
} // namespace

class ZipImportTest : public QObject {
    Q_OBJECT

    QTemporaryDir temp;
    QString input;

    QString writeArchive(const QByteArray &bytes) {
        QFile file(input);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
            return {};
        return input;
    }

    QStringList importedDirs() const {
        const auto data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        return QDir(data + "/imports").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    }

private slots:
    void initTestCase() {
        QVERIFY(temp.isValid());
        qputenv("XDG_DATA_HOME", temp.path().toUtf8());
        input = temp.filePath("пример (1).zip");
    }

    void pagesAndPictures() {
        const auto bytes = makeZip({{"doc/md/02.markdown"}, {"doc/md/main.md"}, {"doc/md/01.MD"},
                                    {"doc/pic/рисунок.PNG"}, {"doc/pic/b.jpeg"}, {"doc/pic/c.jpg"},
                                    {"doc/report.pdf"}, {"doc/lab.zip"}, {"doc/make.sh"}});
        QCOMPARE(writeArchive(bytes), input);
        QString error = "old";
        auto paths = importZip(input, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(paths.size(), 3);
        QVERIFY(paths[0].endsWith("/doc/md/main.md"));
        QVERIFY(paths[1].endsWith("/doc/md/01.MD"));
        QVERIFY(paths[2].endsWith("/doc/md/02.markdown"));
        auto md = QFileInfo(paths[0]).absoluteDir();
        QVERIFY(md.exists("../pic/рисунок.PNG"));
        QVERIFY(md.exists("../pic/b.jpeg"));
        QVERIFY(md.exists("../pic/c.jpg"));
        QVERIFY(!md.exists("../report.pdf"));
        QVERIFY(!md.exists("../lab.zip"));
        QVERIFY(!md.exists("../make.sh"));
        QFile page(paths[0]);
        QVERIFY(page.open(QIODevice::ReadOnly));
        QCOMPARE(page.readAll(), QByteArray("# Test\n"));
        auto again = importZip(input, nullptr);
        QCOMPARE(again.size(), 3);
        QVERIFY(again[0] != paths[0]);
    }

    void rejected_data() {
        QTest::addColumn<QByteArray>("bytes");
        QTest::newRow("invalid") << QByteArray("not a zip file");
        QTest::newRow("images only") << makeZip({{"pic.jpg"}});
        QTest::newRow("duplicate") << makeZip({{"x.md"}, {"x.md"}});
        QTest::newRow("symbolic link") << makeZip({{"main.md"}, {"x.md", 0120777}});
        QTest::newRow("oversize") << makeZip({{"x.md", 0100644, 3 * 1024 * 1024}});
        for (const auto *name : {"../outside.md", "aa/../../other.md", "/absolute.md",
                                 "C:/bad.md", "md/*.md", "a?.md", "bad\nname.md"})
            QTest::newRow(name) << makeZip({{"main.md"}, {name}});
        QList<Entry> many;
        for (int i = 0; i < 513; ++i)
            many.append({QByteArray::number(i) + ".md"});
        QTest::newRow("many files") << makeZip(many);
        auto damaged = makeZip({{"broken.md"}});
        damaged.replace("# Test", "# Fail");
        QTest::newRow("CRC") << damaged;
    }

    void rejected() {
        QFETCH(QByteArray, bytes);
        QCOMPARE(writeArchive(bytes), input);
        const auto before = importedDirs();
        QString error;
        QVERIFY(importZip(input, &error).isEmpty());
        QVERIFY(!error.isEmpty());
        QCOMPARE(importedDirs(), before);
    }
};

QTEST_GUILESS_MAIN(ZipImportTest)
#include "test_zipimport.moc"
