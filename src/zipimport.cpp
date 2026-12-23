#include "zipimport.h"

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

QStringList importZip(const QString &path, QString *error)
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
        const bool markdown = ext == "md" || ext == "markdown";
        if ((!markdown && ext != "png" && ext != "jpg" && ext != "jpeg")
            || relative.startsWith("__MACOSX/") || info.fileName().startsWith("._"))
            continue;
        if (api.encrypted(entry))
            return fail("Для импорта выберите архив ZIP без пароля.");
        const auto expected = api.size(entry);
        if (expected < 0 || expected > (markdown ? 2 : 16) * MiB || expected > limit - total)
            return fail("Превышен размер данных. Допустимо 2 МБ на страницу, 16 МБ на рисунок и 64 МБ суммарно.");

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
        return fail("В ZIP нет страниц с расширением .md или .markdown.");

    pages.sort(Qt::CaseInsensitive);
    std::stable_partition(pages.begin(), pages.end(), [](const QString &file) {
        return QFileInfo(file).completeBaseName().compare("main", Qt::CaseInsensitive) == 0;
    });
    directory.setAutoRemove(false);
    return pages;
}
