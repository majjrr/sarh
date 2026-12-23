#include "builder.h"
#include "buildlayout.h"

#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QImageReader>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>

#include <algorithm>
#include <csignal>
#include <unistd.h>

namespace {
using Log = std::function<void(int, const QString &)>;
struct Failure { QString message; };
const QString cancelMessage = "Сборка отменена.";

void checkStop(const std::atomic_bool &cancelled)
{
    if (cancelled)
        throw Failure{cancelMessage};
}

void writeFile(const QString &path, const QString &contents)
{
    QFile file(path);
    auto bytes = contents.toUtf8();
    if (!file.open(QFile::WriteOnly) || file.write(bytes) != bytes.size() || !file.flush())
        throw Failure{"Не удалось записать " + path + ". " + file.errorString()};
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QFile::ReadOnly) ? file.readAll() : QByteArray();
}

void publish(const QDir &dir, const QString &destination, const std::atomic_bool &cancelled)
{
    QFile source(dir.filePath("refman.pdf"));
    if (!source.open(QFile::ReadOnly) || source.peek(5) != "%PDF-")
        throw Failure{"XeLaTeX не создал PDF. Проверьте содержимое страниц."};
    QSaveFile target(destination);
    if (!target.open(QFile::WriteOnly))
        throw Failure{"Не удалось открыть «" + destination + "». " + target.errorString()};
    while (!source.atEnd()) {
        auto chunk = source.read(1024 * 1024);
        if (chunk.isEmpty() || target.write(chunk) != chunk.size())
            throw Failure{"Ошибка копирования PDF. Проверьте доступ и свободное место."};
        checkStop(cancelled);
    }
    if (!target.commit())
        throw Failure{"Не удалось сохранить PDF. " + target.errorString()};
}

// Each invocation has its own process group, so stopping XeLaTeX or Doxygen
// also stops xdvipdfmx or dot, without affecting a different running build.
QString run(const QString &tool, const QStringList &args, const QDir &dir,
            const std::atomic_bool &cancelled, const Log &log, int progress)
{
    checkStop(cancelled);
    QString binary = QStandardPaths::findExecutable(tool);
    if (binary.isEmpty())
        throw Failure{"Не найден " + tool + ". Откройте проверку зависимостей."};

    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("openin_any", "p");
    env.insert("openout_any", "p");
    if (tool == "doxygen" && dir.exists("graph-fonts.conf"))
        env.insert("FONTCONFIG_FILE", dir.absoluteFilePath("graph-fonts.conf"));
    process.setProcessEnvironment(env);
    process.setWorkingDirectory(dir.absolutePath());
    process.setChildProcessModifier([] { ::setpgid(0, 0); });
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(binary, args, QProcess::ReadOnly);
    if (!process.waitForStarted(5000))
        throw Failure{"Не удалось запустить " + tool + ". " + process.errorString()};

    QByteArray tail;
    auto read = [&] {
        tail += process.readAll();
        if (tail.size() > 65536)
            tail = tail.right(65536);
    };
    QElapsedTimer timer;
    timer.start();
    while (!process.waitForFinished(100) && process.state() != QProcess::NotRunning) {
        read();
        if (cancelled || timer.elapsed() >= 600000) {
            qint64 pid = process.processId();
            if (pid > 0)
                ::kill(-pid, SIGKILL);
            process.kill();
            process.waitForFinished(3000);
            checkStop(cancelled);
            throw Failure{"Превышено время ожидания " + tool + " (10 минут)."};
        }
    }
    read();
    checkStop(cancelled);
    QString output = QString::fromUtf8(tail).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode()) {
        log(progress, output.right(4000));
        throw Failure{"Ошибка " + tool + ".\n" + output.right(900)};
    }
    if (tool == "doxygen" && !output.isEmpty()) {
        log(progress, output.right(4000));
        if (output.contains(QRegularExpression(R"((?:^|\n|: )error:)")))
            throw Failure{"Doxygen сообщил об ошибке. Проверьте журнал сборки."};
    }
    return output;
}

// Do not run a Doxyfile, build script, or filters from an imported project.
// Only source files enter the snapshot. Its root also hides the user's home
// directory and project path from generated listings.
struct Sources {
    int count = 0;
    bool qml = false;
    bool filterSafe = true;
};

void snapshot(const QDir &src, const QDir &dest, Sources &sources, const std::atomic_bool &cancelled,
              const QString &stageRoot)
{
    static const QSet<QString> skip{"tests", "test", "node_modules", "out", "_deps",
                                    "vendor", "target", "dist", "build"};
    static const QSet<QString> extensions{"c", "cc", "cpp", "cxx", "h", "hh", "hxx", "hpp",
                                          "inl", "ipp", "ixx", "cppm", "qml"};
    const auto files = src.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const auto &info : files) {
        checkStop(cancelled);
        const QString name = info.fileName();
        if (info.isDir()) {
            if (skip.contains(name) || name.startsWith("build-") || name.startsWith("cmake-build")
                || info.canonicalFilePath() == stageRoot)
                continue;
            snapshot(QDir(info.absoluteFilePath()), QDir(dest.filePath(name)), sources, cancelled, stageRoot);
        } else if (info.isFile() && extensions.contains(info.suffix().toLower())) {
            if (!dest.mkpath(".") || !QFile::copy(info.filePath(), dest.filePath(name)))
                throw Failure{"Не удалось скопировать исходник " + info.filePath()};
            ++sources.count;
            if (info.suffix().toLower() == "qml") {
                sources.qml = true;
                // Doxygen passes paths to external filters via the shell.
                // Do not invoke that optional feature on ambiguous paths.
                static const QRegularExpression safePath(R"(^[\p{L}\p{N}/._ +()-]+$)");
                sources.filterSafe &= safePath.match(dest.filePath(name)).hasMatch();
            }
        }
    }
}

QString doxygenConfig(const PdfOptions &p, bool useDoxyqml)
{
    QString result = R"(PROJECT_NAME = SARH
OUTPUT_LANGUAGE = Russian
OUTPUT_DIRECTORY = .
INPUT = .
INPUT_ENCODING = UTF-8
RECURSIVE = YES
FILE_PATTERNS = *.c *.cc *.cpp *.h *.hh *.hpp *.hxx *.cxx *.ipp *.inl *.cppm *.ixx *.qml *.md *.C *.H *.CPP *.HPP
EXTENSION_MAPPING = qml=C++ inl=C++ ipp=C++ ixx=C++ cppm=C++
EXCLUDE_SYMLINKS = YES
EXCLUDE = latex
STRIP_FROM_PATH = .
STRIP_FROM_INC_PATH = .
CASE_SENSE_NAMES = YES
FULL_PATH_NAMES = YES
JAVADOC_AUTOBRIEF = YES
MARKDOWN_SUPPORT = YES
IMAGE_PATH = .
QUIET = YES
WARN_IF_UNDOCUMENTED = NO
GENERATE_HTML = NO
GENERATE_LATEX = YES
LATEX_CMD_NAME = xelatex
PAPER_TYPE = a4
PDF_HYPERLINKS = YES
UML_LOOK = YES
DOT_NUM_THREADS = 2
)";
    if (useDoxyqml)
        result += "FILTER_PATTERNS = *.qml=doxyqml\n";
    auto option = [&](const QString &name, bool yes) {
        result += name + (yes ? " = YES\n" : " = NO\n");
    };
    option("HAVE_DOT", p.graphs);
    option("EXTRACT_ALL", p.extractAll);
    option("EXTRACT_PRIVATE", p.extractPrivate);
    option("EXTRACT_STATIC", p.extractPrivate);
    option("SOURCE_BROWSER", p.listings);
    option("VERBATIM_HEADERS", p.listings);
    return result;
}

// Graphviz runs before XeLaTeX and does not see Qt's application fonts.
// Make the selected sans family available only to this Doxygen subprocess.
void graphFonts(const QDir &stage, const QString &fontDir, const QString &sans)
{
    const QString config = R"(<fontconfig>
<include ignore_missing="yes">/etc/fonts/fonts.conf</include>
<dir>%1</dir>
<match><edit name="family" mode="assign"><string>%2</string></edit></match>
</fontconfig>)";
    writeFile(stage.filePath("graph-fonts.conf"),
              config.arg(QDir(fontDir).absolutePath().toHtmlEscaped(), sans.toHtmlEscaped()));
}

struct Chapter {
    QString id, title, body;
    const Page *page;
};

Chapter chapter(const Page &page)
{
    Chapter result{{}, page.title, page.markdown, &page};
    result.body.remove(QChar::ByteOrderMark);
    const QRegularExpression header(R"(^\s*(?:#\h+|[@\\](mainpage|page)\h+)([^\r\n]*)(?:[\r\n]+|$))");
    auto match = header.match(result.body);
    if (match.hasMatch()) {
        result.body.remove(0, match.capturedLength());
        QString title = match.captured(2).trimmed();
        if (match.captured(1) == "mainpage") {
            result.id = "mainpage";
        } else if (match.captured(1) == "page") {
            result.id = title.simplified().section(' ', 0, 0);
            title = title.mid(result.id.size()).trimmed();
        } else {
            auto tag = QRegularExpression(R"(\{#([^}]+)\}\s*$)").match(title);
            if (tag.hasMatch()) {
                result.id = tag.captured(1);
                title.truncate(tag.capturedStart());
            }
        }
        if (result.title.trimmed().isEmpty())
            result.title = title.trimmed();
    }
    result.title = result.title.simplified();
    if (result.title.isEmpty())
        result.title = QFileInfo(page.fileName).completeBaseName();
    if (result.title.isEmpty())
        result.title = "Раздел";
    return result;
}

class Markdown {
public:
    Markdown(const QDir &stage, const Project &project, const Log &log)
        : stage(stage), project(project), log(log) {}

    QStringList writePages(const std::atomic_bool &cancelled)
    {
        QList<Chapter> chapters;
        QStringList ids;
        const QRegularExpression valid(R"(^[A-Za-z_][A-Za-z0-9_-]*$)");
        QSet<QString> used{"index", "refman", "files", "dirs", "annotated", "hierarchy", "namespaces"};
        for (const Page &page : project.pages) {
            checkStop(cancelled);
            if (!page.enabled)
                continue;
            Chapter item = chapter(page);
            const auto originalId = item.id;
            if (used.contains(item.id) || !valid.match(item.id).hasMatch()) {
                int n = chapters.size() + 1;
                do {
                    item.id = "sarhchapter" + QString::number(n++);
                } while (used.contains(item.id));
                if (!originalId.isEmpty()) {
                    log(8, "Повторный или недопустимый идентификатор «" + originalId
                           + "» заменён в PDF на " + item.id + ".");
                }
            }
            if (!originalId.isEmpty() && !aliases.contains(originalId))
                aliases.insert(originalId, item.id);
            used.insert(item.id);
            ids += item.id == "mainpage" ? "index" : item.id;
            if (!page.fileName.isEmpty())
                links.insert(page.fileName, item.id);
            chapters.append(item);
        }

        int n = 0;
        for (const auto &item : chapters) {
            checkStop(cancelled);
            QString filename = QString("sarhpage%1.md").arg(++n, 5, 10, QChar('0'));
            QString heading = "# " + item.title + " {#" + item.id + "}\n\n";
            writeFile(stage.filePath(filename), heading + render(item) + "\n");
        }
        return ids;
    }

private:
    // Replace both local Markdown images and HTML <img> with Doxygen's
    // printable equivalent. The original source and image stay unchanged.
    QString image(const Page &page, QString path, QString caption)
    {
        path = path.trimmed();
        if (path.startsWith('<') && path.endsWith('>'))
            path = path.mid(1, path.size() - 2);
        if (path.startsWith("file:"))
            path = QUrl(path).toLocalFile();
        else
            path = QUrl::fromPercentEncoding(path.toUtf8());

        QString base = !page.baseDir.isEmpty() ? page.baseDir : project.root;
        if (!QDir::isAbsolutePath(path) && !base.isEmpty())
            path = QDir::cleanPath(QDir(base).filePath(path));
        QImageReader reader(path);
        reader.setAutoTransform(true);
        QImage picture;
        const QFileInfo file(path);
        static const QSet<QString> formats{"png", "jpg", "jpeg", "webp", "bmp", "gif"};
        if (QDir::isAbsolutePath(path) && file.isFile() && file.size() <= 32 * 1024 * 1024
            && formats.contains(file.suffix().toLower()))
            picture = reader.read();
        if (picture.isNull()) {
            log(10, "Страница «" + page.title + "». Изображение недоступно, пропущено в PDF: " + path);
            return caption.isEmpty() ? "(изображение недоступно)" : caption;
        }
        QString name = QString("sarhpic%1.png").arg(++imageNumber);
        if (!picture.save(stage.filePath(name)))
            throw Failure{"Не удалось сохранить копию изображения " + path};
        int width = qMax(1, std::min({210 - 2 * project.pdf.margin - 4,
                                  195 * picture.width() / picture.height(), qRound(picture.width() * 0.265)}));
        caption = caption.replace('"', '\'').simplified();
        QString text = caption.isEmpty() ? "" : " \"" + caption + "\"";
        return "\n\n@image latex " + name + text + " width=" + QString::number(width) + "mm\n\n";
    }

    QString render(const Chapter &item)
    {
        const QRegularExpression picture(R"re(!\[([^\]]*)\]\((<[^>]+>|(?:[^()]|\([^)]*\))+?)\s*(?:"[^"]*")?\)|<img\b[^>]*?\bsrc=["']([^"']+)["'][^>]*>)re",
                                           QRegularExpression::CaseInsensitiveOption);
        const QRegularExpression alt(R"re(\balt=["']([^"']*)["'])re");
        const QRegularExpression reference(R"([@\\](?:ref|subpage)\h+([\w.-]+))");
        const QRegularExpression directive(R"re(^\s*[@\\]image\h+latex\h+(?:"([^"]+)"|(\S+))(?:\h+"([^"]*)")?\s*$)re");
        const QRegularExpression link(R"(\]\(([^)]+\.md)\))");
        const QRegularExpression marker(R"(^\s*(\x60{3,}|~{3,})(.*)$)");
        QString fence;
        QStringList lines = item.body.split('\n');
        for (auto &line : lines) {
            auto mark = marker.match(line);
            if (mark.hasMatch()) {
                if (fence.isEmpty()) {
                    fence = mark.captured(1);
                    if (mark.captured(2).contains("mermaid", Qt::CaseInsensitive)) {
                        line = fence + "text";
                        log(10, "Mermaid на странице «" + item.title + "» выводится как исходный код.");
                    }
                } else if (mark.captured(1).startsWith(fence) && mark.captured(2).trimmed().isEmpty()) {
                    fence.clear();
                }
                continue;
            }
            if (!fence.isEmpty())
                continue;
            auto imageCommand = directive.match(line);
            if (imageCommand.hasMatch()) {
                const int pathGroup = imageCommand.captured(1).isEmpty() ? 2 : 1;
                line = image(*item.page, imageCommand.captured(pathGroup), imageCommand.captured(3));
                continue;
            }
            // A \subpage normally moves the target into its parent chapter.
            // In the editor all enabled chapters have their own position.
            qsizetype start = 0;
            while (true) {
                auto match = reference.match(line, start);
                if (!match.hasMatch())
                    break;
                QString key = match.captured(1);
                if (aliases.contains(key)) {
                    QString replacement = "@ref " + aliases.value(key);
                    line.replace(match.capturedStart(), match.capturedLength(), replacement);
                    start = match.capturedStart() + replacement.size();
                } else {
                    start = match.capturedEnd();
                }
            }
            start = 0;
            while (true) {
                auto match = link.match(line, start);
                if (!match.hasMatch())
                    break;
                QString key = QFileInfo(match.captured(1)).fileName();
                if (links.contains(key)) {
                    const QString replacement = "](@ref " + links.value(key) + ")";
                    line.replace(match.capturedStart(), match.capturedLength(), replacement);
                    start = match.capturedStart() + replacement.size();
                } else {
                    start = match.capturedEnd();
                }
            }
            start = 0;
            while (true) {
                auto match = picture.match(line, start);
                if (!match.hasMatch())
                    break;
                bool html = !match.captured(3).isEmpty();
                QString path = match.captured(html ? 3 : 2);
                QString caption = html ? alt.match(match.captured()).captured(1) : match.captured(1);
                QString replacement = image(*item.page, path, caption);
                line.replace(match.capturedStart(), match.capturedLength(), replacement);
                start = match.capturedStart() + replacement.size();
            }
        }
        if (!fence.isEmpty()) {
            lines += fence;
            log(10, "В конце страницы «" + item.title + "» в PDF закрыт незавершённый блок кода.");
        }
        return lines.join('\n');
    }

    QDir stage;
    const Project &project;
    const Log &log;
    QHash<QString, QString> links;
    QHash<QString, QString> aliases;
    int imageNumber = 0;
};

void typeset(const QDir &dir, bool index, const std::atomic_bool &cancelled, const Log &log)
{
    const QStringList args{"-no-shell-escape", "-interaction=nonstopmode", "-halt-on-error",
                           "-file-line-error", "refman.tex"};
    QByteArray previous, previousIndex;
    QString output;
    for (int pass = 1; pass <= 4; ++pass) {
        int progress = 20 + 17 * pass;
        log(progress, QString("XeLaTeX. Проход %1").arg(pass));
        output = run("xelatex", args, dir, cancelled, log, progress);
        bool indexChanged = false;
        if (index && pass < 4) {
            QByteArray currentIndex = readFile(dir.filePath("refman.idx"));
            indexChanged = !currentIndex.isEmpty() && currentIndex != previousIndex;
            if (indexChanged) {
                log(progress + 5, "MakeIndex. Предметный указатель");
                run("makeindex", {"refman.idx"}, dir, cancelled, log, progress + 5);
                previousIndex = currentIndex;
            }
        }
        QByteArray current = readFile(dir.filePath("refman.aux")) + readFile(dir.filePath("refman.toc"));
        if (pass > 1 && !indexChanged && current == previous && !output.contains("Rerun to get"))
            break;
        previous = current;
    }
    if (output.contains("Missing character:"))
        log(92, "В выбранных шрифтах нет некоторых символов. Проверьте PDF или смените шрифты.");
    if (output.contains("undefined references"))
        log(92, "В документе остались неразрешённые ссылки. Проверьте имена страниц и метки.");
}
} // namespace

BuildResult buildPdf(const Project &project, const QString &outputPath, const QString &fontDir,
                     std::atomic_bool &cancelled, std::function<void(int, const QString &)> log)
{
    if (!log)
        log = [](int, const QString &) {};
    try {
        checkStop(cancelled);
        if (outputPath.isEmpty())
            throw Failure{"Укажите путь к PDF."};
        QTemporaryDir tmp(QDir::temp().filePath("sarh-XXXXXX"));
        if (!tmp.isValid())
            throw Failure{"Не удалось создать временную папку. " + tmp.errorString()};
        QDir stage(tmp.path());
        QDir latex(stage.filePath("latex"));
        const auto &p = project.pdf;
        log(2, "Подготовка исходных файлов");
        Sources sources;
        if (p.api && !project.root.isEmpty()) {
            QDir root(project.root);
            if (!root.exists() || !root.isReadable())
                throw Failure{"Не удалось прочитать папку проекта " + project.root};
            snapshot(root, stage, sources, cancelled, stage.canonicalPath());
            log(6, QString("Найдено исходных файлов: %1").arg(sources.count));
        }
        QStringList ids = Markdown(stage, project, log).writePages(cancelled);
        if (ids.isEmpty() && !sources.count)
            throw Failure{"Нет материала для PDF. Включите хотя бы одну страницу или укажите папку с исходниками C/C++."};
        bool useDoxyqml = sources.qml && sources.filterSafe
                          && !QStandardPaths::findExecutable("doxyqml").isEmpty();
        if (sources.qml && !sources.filterSafe)
            log(12, "Doxyqml отключён из-за специальных символов в пути к QML.");
        else if (sources.qml && !useDoxyqml)
            log(12, "Doxyqml не найден. Для QML доступны только возможности стандартного анализатора Doxygen.");
        if (p.graphs)
            graphFonts(stage, fontDir, p.sans);
        writeFile(stage.filePath("Doxyfile"), doxygenConfig(p, useDoxyqml));
        log(15, "Doxygen. Обработка комментариев и страниц");
        run("doxygen", {"Doxyfile"}, stage, cancelled, log, 15);
        log(28, "Вёрстка титула и глав");
        if (p.cover && !p.logo.isEmpty()) {
            if (!QFileInfo(p.logo).isFile())
                throw Failure{"Не найден логотип «" + p.logo + "»."};
            QImageReader reader(p.logo);
            reader.setAutoTransform(true);
            if (reader.format() == "svg")
                reader.setScaledSize(reader.size().scaled(1000, 1000, Qt::KeepAspectRatio));
            if (!reader.read().save(latex.filePath("sarh-logo.png")))
                throw Failure{"Не удалось прочитать логотип «" + p.logo + "». Выберите PNG или JPEG."};
        }
        QString error = BuildLayout::prepare(latex, p, QDir(fontDir), ids, sources.count > 0);
        if (!error.isEmpty())
            throw Failure{error};

        typeset(latex, p.index, cancelled, log);
        checkStop(cancelled);
        log(96, "Сохранение PDF");
        publish(latex, outputPath, cancelled);
        log(100, "Готово. " + outputPath);
        return {true, outputPath};
    } catch (const Failure &failure) {
        return {false, failure.message};
    }
}
