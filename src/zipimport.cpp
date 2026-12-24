#include "zipimport.h"
#include "odtimport.h"
#include <QHash>
#include <QSet>
#include <QXmlStreamReader>
#include <QUrl>

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <sys/stat.h>

struct archive;
struct archive_entry;

namespace {
// libarchive 3 on Linux. Resolve just the read API so a missing package
// never prevents the editor from starting. No extraction callbacks, external
// filters or archive-supplied permissions are used.
struct ZipApi {
    QLibrary library{"archive", 13};

    template<class Signature>
    Signature *symbol(const char *name) {
        return reinterpret_cast<Signature *>(library.resolve(name));
    }

    archive *(*create)() = symbol<archive *()>("archive_read_new");
    int (*destroy)(archive *) = symbol<int(archive *)>("archive_read_free");
    int (*zip)(archive *) = symbol<int(archive *)>("archive_read_support_format_zip_seekable");
    int (*open)(archive *, int, size_t) = symbol<int(archive *, int, size_t)>("archive_read_open_fd");
    int (*next)(archive *, archive_entry **) = symbol<int(archive *, archive_entry **)>("archive_read_next_header");
    ssize_t (*read)(archive *, void *, size_t) = symbol<ssize_t(archive *, void *, size_t)>("archive_read_data");
    mode_t (*type)(archive_entry *) = symbol<mode_t(archive_entry *)>("archive_entry_filetype");
    int64_t (*size)(archive_entry *) = symbol<int64_t(archive_entry *)>("archive_entry_size");
    const char *(*name)(archive_entry *) = symbol<const char *(archive_entry *)>("archive_entry_pathname_utf8");
    const char *(*hardlink)(archive_entry *) = symbol<const char *(archive_entry *)>("archive_entry_hardlink");
    int (*encrypted)(archive_entry *) = symbol<int(archive_entry *)>("archive_entry_is_encrypted");

    bool available() const {
        return create && destroy && zip && open && next && read && type && size && name && hardlink && encrypted;
    }
};

QString installCommand()
{
    const auto distro = QSysInfo::productType();
    const int version = QSysInfo::productVersion().section('.', 0, 0).toInt();
    if (distro == "fedora")
        return "sudo dnf install libarchive";
    if (distro == "ubuntu" || distro == "debian")
        return version < (distro == "ubuntu" ? 24 : 13)
            ? "sudo apt install libarchive13" : "sudo apt install libarchive13t64";
    return "Ubuntu 24.04+  sudo apt install libarchive13t64\nFedora  sudo dnf install libarchive";
}

bool safeName(const QString &path)
{
    static const QRegularExpression invalid(R"([\p{Cc}\p{Cf}\\:*?\[\]])");
    if (path.isEmpty() || path.size() > 1024 || path.contains(invalid)
        || path.contains(QChar::ReplacementCharacter) || QDir::isAbsolutePath(path))
        return false;
    const auto parts = path.split('/');
    return parts.size() <= 32 && std::none_of(parts.begin(), parts.end(), [](const QString &part) {
        return part.isEmpty() || part == "." || part == "..";
    });
}
} // namespace

static QStringList unpack(const QString &path, QString *error, bool odt)
{
    if (error)
        error->clear();
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return QStringList{};
    };
    constexpr qint64 MiB = 1024 * 1024;
    constexpr qint64 limit = 64 * MiB;
    QFile source(path);
    if (!QFileInfo(path).isFile() || !source.open(QIODevice::ReadOnly))
        return fail("Не удалось открыть архив ZIP. Проверьте путь и права доступа.");
    if (source.size() > limit)
        return fail("Архив ZIP больше 64 МБ. Выберите архив только со страницами и рисунками.");

    ZipApi api;
    if (!api.available())
        return fail("Для чтения ZIP нужна библиотека libarchive. Установите её командой\n" + installCommand());

    QDeadlineTimer deadline(10000);
    std::unique_ptr<archive, decltype(api.destroy)> reader(api.create(), api.destroy);
    if (!reader || api.zip(reader.get()) != 0 || api.open(reader.get(), source.handle(), 65536) != 0)
        return fail("Не удалось прочитать ZIP. Проверьте формат и целостность архива.");

    const auto data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString imports = data + "/imports";
    if (data.isEmpty() || !QDir().mkpath(imports))
        return fail("Не удалось создать каталог импорта.");
    QTemporaryDir directory(imports + "/zip-XXXXXX");
    if (!directory.isValid())
        return fail(directory.errorString());

    QStringList pages;
    qint64 total = 0;
    int count = 0;
    archive_entry *entry = nullptr;
    while (true) {
        const int status = api.next(reader.get(), &entry);
        if (status == 1) // ARCHIVE_EOF
            break;
        if (status != 0)
            return fail("Ошибка чтения ZIP. Проверьте архив и кодировку имён файлов.");
        if (++count > 512 || deadline.hasExpired())
            return fail("Импорт ZIP ограничен 512 элементами и 10 секундами.");
        if (api.type(entry) == S_IFDIR)
            continue;
        if (api.type(entry) != S_IFREG || api.hardlink(entry))
            return fail("Архив содержит ссылку или специальный файл. Выберите ZIP с обычными файлами.");
        const auto relative = QString::fromUtf8(api.name(entry));
        if (!safeName(relative))
            return fail("Недопустимый путь в ZIP. Используйте относительные пути без «..» и масок.");
        const QFileInfo info(relative);
        const auto ext = info.suffix().toLower();
        const bool markdown = odt ? relative == "content.xml" : (ext == "md" || ext == "markdown");
        if (odt && !markdown && !relative.startsWith("Pictures/"))
            continue;
        static const QSet<QString> formats{"png", "jpg", "jpeg", "webp", "bmp", "gif"};
        if ((!markdown && !formats.contains(ext))
            || relative.startsWith("__MACOSX/") || info.fileName().startsWith("._"))
            continue;
        if (api.encrypted(entry))
            return fail("Для импорта выберите архив ZIP без пароля.");
        const auto expected = api.size(entry);
        if (expected < 0 || expected > (markdown && !odt ? 2 : 16) * MiB || expected > limit - total)
            return fail(odt ? "Превышен размер ODT. Допустимо 16 МБ на XML или рисунок и 64 МБ суммарно."
                            : "Превышен размер данных. Допустимо 2 МБ на страницу, 16 МБ на рисунок и 64 МБ суммарно.");

        const auto dest = directory.filePath(relative);
        QFile out(dest);
        if (!QDir().mkpath(QFileInfo(dest).absolutePath())
            || !out.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return fail("Проверьте права на запись и повторяющиеся имена в ZIP.\n" + relative);
        char buffer[65536];
        qint64 offset = 0;
        while (true) {
            if (deadline.hasExpired())
                return fail("Импорт ZIP занял больше 10 секунд. Разделите архив на части.");
            const auto bytes = api.read(reader.get(), buffer, sizeof(buffer));
            if (bytes == 0)
                break;
            if (bytes < 0 || bytes > expected - offset)
                return fail("Повреждён файл в ZIP.\n" + relative);
            if (out.write(buffer, bytes) != bytes)
                return fail(out.errorString());
            offset += bytes;
        }
        if (offset != expected)
            return fail("Неполный файл в ZIP.\n" + relative);
        if (!out.flush())
            return fail(out.errorString());
        total += offset;
        if (markdown)
            pages.append(dest);
    }
    if (pages.isEmpty())
        return fail(odt ? "В документе нет content.xml." : "В ZIP нет страниц с расширением .md или .markdown.");

    pages.sort(Qt::CaseInsensitive);
    std::stable_partition(pages.begin(), pages.end(), [](const QString &file) {
        return QFileInfo(file).completeBaseName().compare("main", Qt::CaseInsensitive) == 0;
    });
    directory.setAutoRemove(false);
    return pages;
}

QStringList importZip(const QString &path, QString *error)
{
    return unpack(path, error, false);
}

namespace {
const QLatin1String officeNs("urn:oasis:names:tc:opendocument:xmlns:office:1.0");
const QLatin1String styleNs("urn:oasis:names:tc:opendocument:xmlns:style:1.0");
const QLatin1String textNs("urn:oasis:names:tc:opendocument:xmlns:text:1.0");
const QLatin1String tableNs("urn:oasis:names:tc:opendocument:xmlns:table:1.0");
const QLatin1String drawingNs("urn:oasis:names:tc:opendocument:xmlns:drawing:1.0");

// ODT paragraphs are literal text, not Markdown links or Doxygen commands.
// The only pictures we turn into markup are extracted draw:image elements.
QString literal(QString text)
{
    return text.replace('&', "&amp;")
        .replace('<', "&lt;")
        .replace('\\', "&#92;")
        .replace('@', "&#64;")
        .replace('[', "\\[")
        .replace('*', "\\*")
        .replace('`', "\\`");
}

struct OdtText {
    struct Part {
        int level;
        QString value;
    };
    QList<Part> parts;
    int top = 7;
    bool cover = false;
    QString code;
    QStringList cells;
    bool header = true;
    bool list = false;

    void push(QString value, int level = 0)
    {
        if (level)
            top = qMin(top, level);
        parts.append({level, std::move(value)});
    }

    void flushCode()
    {
        if (code.isEmpty())
            return;
        // Never allow a literal fence in an imported listing to end the block.
        int maxRun = 2, run = 0;
        for (auto c : std::as_const(code)) {
            run = c == '`' ? run + 1 : 0;
            maxRun = qMax(maxRun, run);
        }
        QString fence(maxRun + 1, '`');
        push(fence + "\n" + code + fence + "\n\n");
        code.clear();
    }

    void paragraph(const QString &value, int level, bool pre, int indent, bool numbered)
    {
        if (pre) {
            code += value + '\n';
            return;
        }
        flushCode();
        QString text = value.trimmed();
        if (text.isEmpty())
            return;
        if (!cells.isEmpty()) {
            if (!cells.last().isEmpty())
                cells.last() += " ";
            cells.last() += text.replace('\n', ' ').replace('|', "\\|");
            return;
        }
        if (list && !indent)
            push("\n");
        list = indent > 0;
        if (level)
            push(text.simplified(), level);
        else if (indent)
            push(QString(2 * (indent - 1), ' ') + (numbered ? "1. " : "- ") + text + "\n");
        else
            push(text + "\n\n");
    }

    void finishRow()
    {
        if (!cells.isEmpty() &&
            !std::all_of(cells.cbegin(), cells.cend(), [](const QString &s) { return s.isEmpty(); })) {
            push("| " + cells.join(" | ") + " |\n");
            if (header) {
                push("|" + QString(" --- |").repeated(cells.size()) + "\n");
                header = false;
            }
        }
        cells.clear();
    }

    QList<Page> pages(const QString &base, const QString &dir) const
    {
        QList<Page> result;
        QString title = base, body;
        bool titleSheet = cover;
        auto finish = [&] {
            if (body.trimmed().isEmpty())
                return;
            QString suffix =
                result.isEmpty() ? QString() : QString("_%1").arg(result.size() + 1, 2, 10, QChar('0'));
            if (titleSheet) {
                suffix = ".cover";
                title = "Титульный лист";
                titleSheet = false;
            }
            result.append({title, body.trimmed() + "\n", base + suffix + ".md", dir});
            body.clear();
        };
        // Writer templates often start the hierarchy at outline level 2 or 3.
        // Shift the shallowest level to one without flattening its subsections.
        for (const auto &part : parts) {
            if (part.level && (titleSheet || part.level == top) && result.size() < 499) {
                finish();
                title = part.value;
            }
            if (part.level)
                body += QString(part.level - top + 1, '#') + " " + part.value + "\n\n";
            else
                body += part.value;
        }
        finish();
        return result;
    }
};
} // namespace

QString importOdt(QList<Page> &out, const QString &path)
{
    QString error;
    auto files = unpack(path, &error, true);
    if (files.isEmpty())
        return error;
    auto dir = QFileInfo(files.first()).absoluteDir();
    QFile content(files.first());
    auto fail = [&](QString message) {
        content.close();
        dir.removeRecursively();
        return message;
    };
    if (!content.open(QIODevice::ReadOnly))
        return fail(content.errorString());

    QXmlStreamReader reader(&content);
    QDeadlineTimer deadline(10000);
    OdtText result;
    QHash<QString, QString> parents;
    QSet<QString> coverStyles{"SARH_Cover_cover", "SARH_Cover_title"};
    const QSet<QString> codeStyles{"Оформление_20_кода", "Консольный_20_вывод", "Preformatted_20_Text",
                                   "SARH_code"};
    QString paragraph;
    bool pre = false, numberColumn = false, inBody = false, writerBody = false;
    int images = 0;
    int level = 0, depth = 0, nested = 0, indent = 0;
    QList<bool> ordered;
    qsizetype total = 0;
    while (!reader.atEnd()) {
        auto token = reader.readNext();
        if (token == QXmlStreamReader::DTD || token == QXmlStreamReader::EntityReference)
            return fail("Неподдерживаемые сущности XML в документе.");
        if (total + paragraph.size() > 16000000 || result.parts.size() > 100000 || deadline.hasExpired())
            return fail("Документ слишком велик. Разделите его на части.");
        const auto name = reader.name();
        auto ns = reader.namespaceUri();
        if (reader.isCharacters() && nested > 0) {
            paragraph += pre ? reader.text().toString() : literal(reader.text().toString());
            continue;
        }
        if (reader.isStartElement()) {
            if (++depth > 128)
                return fail("Слишком глубокая вложенность в документе Writer.");
            if (depth == 1 && (ns != officeNs || name != u"document-content"))
                return fail("Ожидался файл Writer ODT.");
            const auto attributes = reader.attributes();
            if (ns == styleNs && name == u"style") {
                auto key = attributes.value(styleNs, "name").toString();
                if (attributes.value(styleNs, "master-page-name") == u"First_20_Page")
                    coverStyles.insert(key);
                parents.insert(key, attributes.value(styleNs, "parent-style-name").toString());
            } else if (depth == 2 && ns == officeNs && name == u"body") {
                writerBody = true;
            } else if (depth == 3 && writerBody && ns == officeNs && name == u"text") {
                inBody = true;
            } else if (!inBody) {
                continue;
            } else if ((ns == officeNs && name == u"annotation") ||
                       (ns == textNs && (name == u"tracked-changes" || name == u"table-of-content")) ||
                       (ns == drawingNs && name == u"object")) {
                reader.skipCurrentElement();
                --depth;
            } else if (ns == textNs && (name == u"p" || name == u"h")) {
                if (++nested != 1)
                    continue;
                level = name == u"h" ? qBound(1, attributes.value(textNs, "outline-level").toInt(), 6) : 0;
                auto style = attributes.value(textNs, "style-name").toString();
                if (!level && result.parts.isEmpty() && coverStyles.contains(style))
                    result.cover = true;
                style = parents.value(style, style);
                pre = codeStyles.contains(style);
                numberColumn = style == "SARH_line";
                paragraph.clear();
            } else if (ns == textNs && name == u"list") {
                auto style = attributes.value(textNs, "style-name");
                ordered.append(style.startsWith(u"Numbering") || style == u"SARH_number");
            } else if (ns == textNs && name == u"list-item") {
                ++indent;
            } else if (ns == tableNs && name == u"table") {
                result.header = true;
            } else if (ns == tableNs && (name == u"table-cell" || name == u"covered-table-cell")) {
                result.cells.append(QString());
            } else if (nested && ns == textNs && name == u"s") {
                paragraph += QString(qBound(1, attributes.value(textNs, "c").toInt(), 256), ' ');
            } else if (nested && ns == textNs && name == u"line-break") {
                paragraph += pre ? "\n" : "  \n";
            } else if (nested && ns == textNs && name == u"tab") {
                paragraph += "    ";
            } else if (nested && ns == drawingNs && name == u"image") {
                const auto ref = attributes.value("http://www.w3.org/1999/xlink", "href");
                auto src = QUrl::fromPercentEncoding(ref.toUtf8());
                if (src.startsWith("./"))
                    src.remove(0, 2);
                if (src.startsWith("Pictures/") && safeName(src) && QFileInfo(dir.filePath(src)).isFile()) {
                    paragraph +=
                        "\n\n![](" + QString::fromLatin1(QUrl::toPercentEncoding(src, "/")) + ")\n\n";
                    if (++images > 512)
                        return fail("Документ содержит более 512 рисунков.");
                }
            }
        } else if (reader.isEndElement()) {
            --depth;
            if (depth == 1 && ns == officeNs && name == u"body")
                writerBody = false;
            if (depth == 2 && ns == officeNs && name == u"text")
                inBody = false;
            if (!inBody)
                continue;
            if (ns == textNs && name == u"list-item")
                --indent;
            else if (ns == textNs && name == u"list" && !ordered.isEmpty())
                ordered.removeLast();
            else if (ns == textNs && (name == u"p" || name == u"h") && --nested == 0) {
                total += paragraph.size();
                if (!numberColumn)
                    result.paragraph(paragraph, level, pre, indent, !ordered.isEmpty() && ordered.last());
                paragraph.clear();
            } else if (ns == tableNs && name == u"table-row") {
                result.finishRow();
            } else if (ns == tableNs && name == u"table") {
                result.flushCode();
                result.push("\n");
            }
        }
    }
    if (reader.hasError())
        return fail("Повреждён content.xml в документе Writer.");
    result.flushCode();
    if (result.top == 7)
        result.cover = false;
    const auto pages =
        result.pages(QFileInfo(path).completeBaseName(), images ? dir.absolutePath() : QString());
    if (pages.isEmpty())
        return fail("Не удалось прочитать текст ODT. Проверьте содержимое и защиту документа.");
    content.close();
    content.remove();
    if (!images)
        dir.removeRecursively();
    out.append(pages);
    return {};
}
