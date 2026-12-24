#include "storage.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringDecoder>

QString dataPath(const QString &relative)
{
    QDir dir(QCoreApplication::applicationDirPath());
    if (!dir.exists("assets/sarh.svg"))
        dir = QDir(dir.absoluteFilePath("../share/sarh"));
    return QDir::cleanPath(dir.absoluteFilePath(relative));
}
QString configPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/sarh/settings.ini";
}

static const QRegularExpression heading(
    R"(^\s*(#\s+|[\\@]mainpage\s+|[\\@]page\s+[\w.-]+\s+)([^\r\n]*?)([ \t]*\{#([\w.-]+)\})?[ \t]*(?=\r?\n|$))");
QString pageTitle(const QString &text, const QString &fallback)
{
    auto title = heading.match(text).captured(2).trimmed();
    return title.isEmpty() ? fallback : title;
}
QString pageId(const Page &page)
{
    auto m = heading.match(page.markdown);
    if (m.captured(1).contains("mainpage"))
        return "mainpage";
    if (m.captured(1).contains("page"))
        return m.captured(1).simplified().section(' ', 1);
    return m.captured(4);
}
void renamePage(Page &page, const QString &title)
{
    auto m = heading.match(page.markdown);
    if (m.hasMatch())
        page.markdown.replace(m.capturedStart(2), m.capturedLength(2), title);
    else
        page.markdown.prepend("# " + title + "\n\n");
    page.title = title;
}

namespace
{
using StringField = QString PdfOptions::*;
using BoolField = bool PdfOptions::*;
static const QMap<QString, StringField> strings = {{"title", &PdfOptions::title},
                                                   {"version", &PdfOptions::version},
                                                   {"logo", &PdfOptions::logo},
                                                   {"ministry", &PdfOptions::ministry},
                                                   {"institution", &PdfOptions::institution},
                                                   {"department", &PdfOptions::department},
                                                   {"report", &PdfOptions::report},
                                                   {"number", &PdfOptions::number},
                                                   {"author", &PdfOptions::author},
                                                   {"course", &PdfOptions::course},
                                                   {"group", &PdfOptions::group},
                                                   {"specialty", &PdfOptions::specialty},
                                                   {"reviewer", &PdfOptions::reviewer},
                                                   {"city", &PdfOptions::city},
                                                   {"serif", &PdfOptions::serif},
                                                   {"sans", &PdfOptions::sans},
                                                   {"mono", &PdfOptions::mono},
                                                   {"coverStyle", &PdfOptions::coverStyle},
                                                   {"discipline", &PdfOptions::discipline},
                                                   {"workDate", &PdfOptions::workDate},
                                                   {"variant", &PdfOptions::variant},
                                                   {"officeTemplate", &PdfOptions::officeTemplate},
                                                   {"officeStyles", &PdfOptions::officeStyles},
                                                   {"coverTex", &PdfOptions::coverTex},
                                                   {"preambleTex", &PdfOptions::preambleTex},
                                                   {"codeStyle", &PdfOptions::codeStyle}};
static const QMap<QString, BoolField> flags = {{"cover", &PdfOptions::cover},
                                               {"toc", &PdfOptions::toc},
                                               {"headers", &PdfOptions::headers},
                                               {"index", &PdfOptions::index},
                                               {"api", &PdfOptions::api},
                                               {"listings", &PdfOptions::listings},
                                               {"extractAll", &PdfOptions::extractAll},
                                               {"extractPrivate", &PdfOptions::extractPrivate},
                                               {"office", &PdfOptions::office},
                                               {"customLayout", &PdfOptions::customLayout},
                                               {"chapterBreaks", &PdfOptions::chapterBreaks},
                                               {"paddedNumbers", &PdfOptions::paddedNumbers},
                                               {"graphs", &PdfOptions::graphs}};
QString relative(const QDir &dir, const QString &path)
{
    return path.isEmpty() ? path : dir.relativeFilePath(path);
}
QString absolute(const QDir &dir, const QString &path)
{
    return path.isEmpty() ? path : QDir::cleanPath(dir.absoluteFilePath(path));
}
QString readFile(const QString &path, QByteArray &data)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return path + "\n" + f.errorString();
    if (f.size() > 64 * 1024 * 1024)
        return "Файл больше 64 МБ\n" + path;
    data = f.readAll();
    return f.error() == QFile::NoError ? QString() : f.errorString();
}
} // namespace
QJsonObject pdfJson(const PdfOptions &p)
{
    QJsonObject obj{{"year", p.year},         {"bodySize", p.bodySize},   {"codeSize", p.codeSize},
                    {"margin", p.margin},     {"leftMm", p.leftMm},       {"rightMm", p.rightMm},
                    {"topMm", p.topMm},       {"bottomMm", p.bottomMm},   {"linePercent", p.linePercent},
                    {"indentMm", p.indentMm}, {"beforeToc", p.beforeToc}, {"tocDepth", p.tocDepth}};
    for (auto i = strings.begin(); i != strings.end(); ++i)
        obj[i.key()] = p.*i.value();
    for (auto i = flags.begin(); i != flags.end(); ++i)
        obj[i.key()] = p.*i.value();
    return obj;
}
PdfOptions readPdf(const QJsonObject &obj)
{
    PdfOptions p;
    for (auto i = strings.begin(); i != strings.end(); ++i)
        p.*i.value() = obj[i.key()].toString(p.*i.value());
    for (auto i = flags.begin(); i != flags.end(); ++i)
        p.*i.value() = obj[i.key()].toBool(p.*i.value());
    p.year = qBound(1900, obj["year"].toInt(p.year), 2200);
    int body = obj["bodySize"].toInt();
    if (QList<int>{10, 11, 12, 13, 14}.contains(body))
        p.bodySize = body;
    p.codeSize = qBound(6, obj["codeSize"].toInt(p.codeSize), 18);
    p.margin = qBound(10, obj["margin"].toInt(p.margin), 40);
    p.leftMm = qBound(5, obj["leftMm"].toInt(p.leftMm), 60);
    p.rightMm = qBound(5, obj["rightMm"].toInt(p.rightMm), 60);
    p.topMm = qBound(5, obj["topMm"].toInt(p.topMm), 60);
    p.bottomMm = qBound(5, obj["bottomMm"].toInt(p.bottomMm), 60);
    p.linePercent = qBound(90, obj["linePercent"].toInt(p.linePercent), 250);
    p.beforeToc = qBound(0, obj["beforeToc"].toInt(p.beforeToc), 20);
    p.indentMm = qBound(0., obj["indentMm"].toDouble(p.indentMm), 40.);
    p.tocDepth = qBound(0, obj["tocDepth"].toInt(p.tocDepth), 4);
    if (p.coverStyle != "project")
        p.coverStyle = "lab";
    if (p.codeStyle != "mono" && p.codeStyle != "gray")
        p.codeStyle = "color";
    return p;
}
QString saveProject(const Project &p, const QString &path)
{
    QDir dir = QFileInfo(path).absoluteDir();
    QJsonArray pages;
    for (const Page &s : p.pages)
        pages.append(QJsonObject{{"title", s.title},
                                 {"markdown", s.markdown},
                                 {"fileName", s.fileName},
                                 {"baseDir", relative(dir, s.baseDir)},
                                 {"enabled", s.enabled}});
    auto pdf = pdfJson(p.pdf);
    pdf["officeTemplate"] = relative(dir, p.pdf.officeTemplate);
    pdf["logo"] = relative(dir, p.pdf.logo);
    auto bytes = QJsonDocument(QJsonObject{{"format", "sarh/1"},
                                           {"root", relative(dir, p.root)},
                                           {"pages", pages},
                                           {"pdf", pdf}})
                     .toJson();
    if (bytes.size() > 64 * 1024 * 1024)
        return "Проект больше 64 МБ. Разделите его на части.";
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
        return f.errorString();
    return {};
}
QString loadProject(Project &out, const QString &path)
{
    QByteArray data;
    auto err = readFile(path, data);
    if (!err.isEmpty())
        return err;
    QJsonParseError parse;
    auto o = QJsonDocument::fromJson(data, &parse).object();
    if (parse.error)
        return "Ошибка чтения проекта\n" + parse.errorString();
    if (o["format"] != "sarh/1" || !o["pages"].isArray() || !o["pdf"].isObject())
        return "Неизвестный формат проекта SARH";
    Project p;
    QDir dir = QFileInfo(path).absoluteDir();
    p.root = absolute(dir, o["root"].toString());
    p.pdf = readPdf(o["pdf"].toObject());
    p.pdf.officeTemplate = absolute(dir, p.pdf.officeTemplate);
    p.pdf.logo = absolute(dir, p.pdf.logo);
    for (const auto item : o["pages"].toArray()) {
        auto page = item.toObject();
        if (!page["markdown"].isString())
            return "Не удалось прочитать страницу";
        p.pages.append({page["title"].toString(), page["markdown"].toString(),
                        QFileInfo(page["fileName"].toString()).fileName(),
                        absolute(dir, page["baseDir"].toString()), page["enabled"].toBool(true)});
    }
    out = std::move(p);
    return {};
}
QString importMarkdown(QList<Page> &out, const QStringList &paths)
{
    QList<Page> pages;
    for (const auto &path : paths) {
        QFileInfo info(path);
        QByteArray data;
        auto err = readFile(path, data);
        if (!err.isEmpty())
            return err;
        QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
        QString md = decoder(data);
        if (decoder.hasError())
            return "Нужна кодировка UTF-8\n" + path;
        pages.append({pageTitle(md, info.completeBaseName()), md, info.fileName(), info.absolutePath()});
    }
    std::stable_partition(pages.begin(), pages.end(), [](const Page &p) { return pageId(p) == "mainpage"; });
    out.append(pages);
    return {};
}
QStringList findMarkdown(const QString &root)
{
    for (auto sub : {"doc/md", "docs/md", "md", "docs", "doc", "."}) {
        QDir dir(QDir(root).filePath(sub));
        QStringList files;
        for (const auto &i :
             dir.entryInfoList({"*.md", "*.markdown"}, QDir::Files | QDir::NoSymLinks, QDir::Name))
            files << i.absoluteFilePath();
        if (!files.isEmpty())
            return files;
    }
    return {};
}
QString exportMarkdown(const QList<Page> &pages, const QString &folder)
{
    int index = 0;
    for (const Page &page : pages) {
        auto name = QFileInfo(page.fileName).completeBaseName();
        name.remove(QRegularExpression(R"(^\d+[_-])"));
        if (name.isEmpty())
            name = "page";
        QString path = QDir(folder).filePath(QString("%1_%2.md").arg(++index, 2, 10, QChar('0')).arg(name));
        QFile f(path);
        if (!f.open(QIODevice::NewOnly | QIODevice::WriteOnly))
            return "Не удалось создать файл. Выберите пустую папку.\n" + path + "\n" + f.errorString();
        auto data = page.markdown.toUtf8();
        if (f.write(data) != data.size() || !f.flush())
            return f.errorString();
    }
    return {};
}
