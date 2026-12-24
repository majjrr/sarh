#include "office.h"
#include "inspection.h"
#include "storage.h"

#include <QDir>
#include <QElapsedTimer>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTextList>
#include <QTextTable>
#include <QUrl>

#include <csignal>
#include <unistd.h>

namespace
{
struct Failure {
    QString reason;
};
using Log = std::function<void(int, const QString &)>;

void checkStop(const std::atomic_bool &stop)
{
    if (stop)
        throw Failure{"Сборка отменена."};
}

void writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    if (!file.open(QFile::WriteOnly) || file.write(bytes) != bytes.size() || !file.flush())
        throw Failure{"Не удалось подготовить документ Writer. " + file.errorString()};
}

// Parse with the same Markdown engine as Preview. Only ordinary text, links,
// image pixels and structural information cross the boundary to the ODF writer.
struct Document {
    const Project &project;
    QDir stage;
    const Log &log;
    const std::atomic_bool &stop;
    int pictures = 0;
    QHash<QString, QString> links;

    QJsonObject image(const QString &path, QString caption, bool logo = false)
    {
        const QFileInfo file(path);
        if (PageSyntax::printableImage(path) || (logo && file.isFile() && file.size() <= 32 * 1024 * 1024)) {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const auto size = reader.size();
            if (size.isValid() && qint64(size.width()) * size.height() <= 40000000) {
                auto pixels = reader.read();
                QString name = QString("img%1.png").arg(++pictures);
                if (!pixels.isNull() && pixels.save(stage.filePath(name)))
                    return {{"image", name},
                            {"width", pixels.width()},
                            {"height", pixels.height()},
                            {"alt", caption}};
            }
        }
        log(5, "Рисунок не найден или недоступен. " + path);
        return {{"text", caption}};
    }

    QJsonArray spans(const QTextBlock &block, const Page &page)
    {
        QJsonArray result;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto format = fragment.charFormat();
            if (format.isImageFormat()) {
                const auto ref = format.toImageFormat();
                result.append(image(PageSyntax::imagePath(page, project.root, ref.name()),
                                    ref.stringProperty(QTextFormat::ImageAltText)));
                continue;
            }
            QJsonObject span{{"text", fragment.text()}};
            if (format.fontWeight() >= QFont::Bold && !block.blockFormat().headingLevel())
                span["bold"] = true;
            if (format.fontItalic())
                span["italic"] = true;
            if (format.fontFixedPitch())
                span["mono"] = true;
            if (format.fontStrikeOut())
                span["strike"] = true;
            const auto url = QUrl(format.anchorHref());
            if (url.scheme() == "https" || url.scheme() == "http" || url.scheme() == "mailto")
                span["link"] = url.toString();
            else if (url.isRelative() && !url.isEmpty()) {
                QString target = url.fragment().isEmpty() ? url.fileName() : url.fragment();
                if (links.contains(target))
                    span["link"] = "#" + links.value(target);
            }
            result.append(span);
        }
        return result;
    }

    QString markdown(const Page &page)
    {
        auto lines = page.markdown.split('\n');
        QString fence;
        static const QRegularExpression anchors(R"(^([#]{1,6}\h+.+?)\s*\{#[\w.-]+\}\s*$)");
        static const QRegularExpression heading(R"(^\s*[@\\](?:mainpage|page\h+[\w.-]+)\h+)");
        static const QRegularExpression ref(R"(\]\(\s*[@\\]ref\s+([\w.-]+)\s*\))");
        for (auto &line : lines) {
            auto mark = PageSyntax::marker.match(line);
            if (mark.hasMatch()) {
                if (fence.isEmpty())
                    fence = mark.captured(1);
                else if (mark.captured(1).startsWith(fence) && mark.captured(2).trimmed().isEmpty())
                    fence.clear();
                continue;
            }
            if (!fence.isEmpty())
                continue;
            auto directive = PageSyntax::directive.match(line);
            if (directive.hasMatch()) {
                auto path = directive.captured(directive.captured(1).isEmpty() ? 2 : 1);
                line = "\n![" + directive.captured(3) + "](<" + path + ">)\n";
            } else {
                const auto pic = PageSyntax::picture.match(line);
                if (pic.hasMatch() && !pic.captured(3).isEmpty())
                    line.replace(pic.capturedStart(), pic.capturedLength(), "![](<" + pic.captured(3) + ">)");
                line.replace(anchors, "\\1").replace(heading, "# ").replace(ref, "](#\\1)");
            }
        }
        return lines.join('\n');
    }

    QJsonArray blocks()
    {
        int n = 0;
        for (const auto &p : project.pages) {
            if (!p.enabled || p.markdown.trimmed().isEmpty())
                continue;
            const auto name = QString("SARH%1").arg(++n);
            for (const auto &key : {pageId(p), p.fileName})
                if (!key.isEmpty() && !links.contains(key))
                    links.insert(key, name);
        }
        QJsonArray result;
        n = 0;
        for (const auto &page : project.pages) {
            checkStop(stop);
            if (!page.enabled || page.markdown.trimmed().isEmpty())
                continue;
            QTextDocument doc;
            doc.setMarkdown(markdown(page),
                            QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) |
                                QTextDocument::MarkdownNoHTML);
            bool first = true;
            ++n;
            QTextTable *last = nullptr;
            for (auto b = doc.begin(); b != doc.end(); b = b.next()) {
                checkStop(stop);
                const auto format = b.blockFormat();
                QJsonObject item;
                if (auto *table = QTextCursor(b).currentTable()) {
                    if (table == last)
                        continue;
                    last = table;
                    QJsonArray rows;
                    for (int row = 0; row < table->rows(); ++row) {
                        checkStop(stop);
                        QJsonArray cells;
                        for (int col = 0; col < table->columns(); ++col) {
                            // Qt can prepend an empty block to the first header cell.
                            const auto cell = table->cellAt(row, col);
                            QJsonArray parts;
                            for (auto block = cell.firstCursorPosition().block();
                                 block.isValid() && block.position() <= cell.lastCursorPosition().position();
                                 block = block.next()) {
                                if (block.text().isEmpty())
                                    continue;
                                if (!parts.isEmpty())
                                    parts.append(QJsonObject{{"text", "\n"}});
                                for (const auto &span : spans(block, page))
                                    parts.append(span);
                            }
                            cells.append(parts);
                        }
                        rows.append(cells);
                    }
                    item["rows"] = rows;
                } else if (format.hasProperty(QTextFormat::BlockCodeLanguage) || format.nonBreakableLines()) {
                    item["code"] = b.text();
                } else if (!b.text().trimmed().isEmpty()) {
                    item["spans"] = spans(b, page);
                    item["level"] = format.headingLevel();
                    if (auto *list = b.textList()) {
                        item["list"] =
                            list->format().style() == QTextListFormat::ListDecimal ? "number" : "dash";
                        item["listStart"] = list->itemNumber(b) == 0;
                    }
                } else {
                    continue;
                }
                if (n == 1 && !project.pdf.cover && page.title == "Титульный лист" &&
                    page.fileName.endsWith(".cover.md"))
                    item["front"] = true;
                if (first)
                    item["bookmark"] = QString("SARH%1").arg(n);
                first = false;
                result.append(item);
            }
        }
        return result;
    }
};

// The converter receives only a freshly generated ODT in a new private profile.
// Cancellation terminates the child group, never an existing desktop session.
void run(const QString &tool, const QStringList &args, const QDir &stage, const std::atomic_bool &stop,
         const Log &log, int progress)
{
    checkStop(stop);
    QProcess worker;
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("FONTCONFIG_FILE", stage.filePath("fonts.conf"));
    env.insert("SAL_USE_VCLPLUGIN", "svp");
    worker.setProcessEnvironment(env);
    worker.setWorkingDirectory(stage.path());
    worker.setChildProcessModifier([] { ::setpgid(0, 0); });
    worker.setProcessChannelMode(QProcess::MergedChannels);
    worker.start(tool, args, QProcess::ReadOnly);
    if (!worker.waitForStarted(5000))
        throw Failure{"Не удалось запустить " + tool + ". " + worker.errorString()};
    QElapsedTimer elapsed;
    elapsed.start();
    while (!worker.waitForFinished(100) && worker.state() != QProcess::NotRunning) {
        if (stop || elapsed.elapsed() >= 180000) {
            auto pid = worker.processId();
            if (pid > 0)
                ::kill(-pid, SIGKILL);
            worker.kill();
            worker.waitForFinished(3000);
            checkStop(stop);
            throw Failure{"Превышено время ожидания " + tool + " (3 минуты)."};
        }
    }
    checkStop(stop);
    QString output = QString::fromUtf8(worker.readAll()).trimmed().right(2000);
    if (!output.isEmpty())
        log(progress, output);
    if (worker.exitStatus() != QProcess::NormalExit || worker.exitCode())
        throw Failure{"Ошибка " + tool + ". " + output};
}

void stageFile(const QString &src, QSaveFile &dest, const QByteArray &magic, const std::atomic_bool &stop)
{
    QFile file(src);
    if (!file.open(QFile::ReadOnly) || file.peek(magic.size()) != magic)
        throw Failure{"Не удалось создать " + QFileInfo(src).fileName() +
                      ". Проверьте установку LibreOffice Writer и журнал."};
    if (!dest.open(QFile::WriteOnly))
        throw Failure{"Не удалось открыть «" + dest.fileName() + "». " + dest.errorString()};
    while (!file.atEnd()) {
        checkStop(stop);
        const auto chunk = file.read(1024 * 1024);
        if (chunk.isEmpty() || dest.write(chunk) != chunk.size())
            throw Failure{"Ошибка записи. Проверьте доступ и свободное место."};
    }
}

bool sameFile(const QString &a, const QString &b)
{
    return !b.isEmpty() && ((QFileInfo::exists(a) && QFileInfo(a) == QFileInfo(b)) ||
                            QFileInfo(a).absoluteFilePath() == QFileInfo(b).absoluteFilePath());
}
} // namespace

BuildResult buildOffice(const Project &project, const QString &outputPath, std::atomic_bool &stop, Log log)
{
    if (!log)
        log = [](int, const QString &) {};
    try {
        checkStop(stop);
        if (!outputPath.endsWith(".pdf", Qt::CaseInsensitive))
            throw Failure{"Имя результата должно оканчиваться на .pdf."};
        const auto odtPath = outputPath.chopped(4) + ".odt";
        const auto &p = project.pdf;
        if (sameFile(odtPath, p.officeTemplate) || sameFile(outputPath, p.officeTemplate) ||
            sameFile(odtPath, outputPath))
            throw Failure{
                "Файл результата совпадает с шаблоном или другим результатом. Выберите другое имя."};
        QTemporaryDir tmp;
        if (!tmp.isValid())
            throw Failure{"Не удалось создать временную папку."};
        const QDir dir(tmp.path());
        log(5, "Чтение страниц и рисунков");
        Document doc{project, dir, log, stop, 0, {}};
        auto blocks = doc.blocks();
        if (blocks.isEmpty())
            throw Failure{"Нет включённых непустых страниц для отчёта Writer."};
        QJsonObject data{{"options", pdfJson(p)}, {"blocks", blocks}, {"template", p.officeTemplate}};
        if (p.cover && !p.logo.isEmpty())
            data["logo"] = doc.image(p.logo, {}, true);
        writeFile(dir.filePath("data.json"), QJsonDocument(data).toJson(QJsonDocument::Compact));
        auto fonts = dataPath("assets/fonts").toHtmlEscaped();
        writeFile(dir.filePath("fonts.conf"), ("<fontconfig><include>/etc/fonts/fonts.conf</include><dir>" +
                                               fonts + "</dir></fontconfig>")
                                                  .toUtf8());
        log(25, p.officeTemplate.isEmpty() ? "Подготовка встроенных стилей Writer"
                                           : "Чтение стилей из " + p.officeTemplate);
        run("python3", {"-I", dataPath("assets/office.py")}, dir, stop, log, 25);
        log(50, "Документ ODT сформирован");
        const auto profile = QUrl::fromLocalFile(dir.filePath("profile")).toString(QUrl::FullyEncoded);
        log(65, "LibreOffice Writer · вёрстка PDF");
        run("libreoffice",
            {"-env:UserInstallation=" + profile, "--headless", "--norestore", "--convert-to",
             "pdf:writer_pdf_Export", "--outdir", dir.path(), "report.odt"},
            dir, stop, log, 65);
        log(94, "Проверка и сохранение ODT и PDF");
        QSaveFile odt(odtPath), pdf(outputPath);
        stageFile(dir.filePath("report.odt"), odt, "PK", stop);
        stageFile(dir.filePath("report.pdf"), pdf, "%PDF-", stop);
        checkStop(stop);
        if (!odt.commit())
            throw Failure{"Не удалось сохранить ODT. " + odt.errorString()};
        if (!pdf.commit())
            throw Failure{"ODT сохранён, но PDF записать не удалось. " + pdf.errorString()};
        log(100, "Готово. " + odtPath + "\n" + outputPath);
        return {true, "Документ Writer сохранён в " + odtPath};
    } catch (const Failure &e) {
        return {false, e.reason};
    }
}
