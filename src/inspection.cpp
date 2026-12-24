#include "inspection.h"
#include "storage.h"
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QUrl>

namespace PageSyntax
{
const QRegularExpression validId(R"(^[A-Za-z_][A-Za-z0-9_-]*$)");
const QSet<QString> reserved{"index", "refman", "files", "dirs", "annotated", "hierarchy", "namespaces"};
const QRegularExpression picture(
    R"re(!\[([^\]]*)\]\((<[^>]+>|(?:[^()]|\([^)]*\))+?)\s*(?:"[^"]*")?\)|<img\b[^>]*?\bsrc=["']([^"']+)["'][^>]*>)re",
    QRegularExpression::CaseInsensitiveOption);
const QRegularExpression reference(R"([@\\](?:ref|subpage)\h+([\w.-]+))");
const QRegularExpression
    directive(R"re(^\s*[@\\]image\h+latex\h+(?:"([^"]+)"|(\S+))(?:\h+"([^"]*)")?\s*$)re");
const QRegularExpression link(R"(\]\(([^)]+\.md)\))");
const QRegularExpression marker(R"(^\s*(\x60{3,}|~{3,})(.*)$)");
QString imagePath(const Page &page, const QString &root, QString path)
{
    path = path.trimmed();
    if (path.startsWith('<') && path.endsWith('>'))
        path = path.mid(1, path.size() - 2);
    if (path.startsWith("file:"))
        path = QUrl(path).toLocalFile();
    else
        path = QUrl::fromPercentEncoding(path.toUtf8());

    QString base = !page.baseDir.isEmpty() ? page.baseDir : root;
    if (!QDir::isAbsolutePath(path) && !base.isEmpty())
        path = QDir::cleanPath(QDir(base).filePath(path));
    return path;
}
bool printableImage(const QString &path)
{
    const QFileInfo file(path);
    static const QSet<QString> formats{"png", "jpg", "jpeg", "webp", "bmp", "gif"};
    return QDir::isAbsolutePath(path) && file.isFile() && file.size() <= 32 * 1024 * 1024 &&
           formats.contains(file.suffix().toLower());
}
} // namespace PageSyntax

Inspection inspectPages(const Project &project)
{
    using namespace PageSyntax;
    Inspection result;
    constexpr int limit = 200;
    auto add = [&](int page, int line, QString message, int tab = -1) {
        if (result.findings.size() >= limit) {
            result.truncated = true;
            return;
        }
        result.findings.append(Finding{page, line, message.left(400), tab});
    };

    if (project.pdf.cover && !project.pdf.logo.isEmpty() &&
        (!QFileInfo(project.pdf.logo).isFile() || !QImageReader(project.pdf.logo).canRead()))
        add(-1, 0, "Логотип недоступен. Выберите другой файл на вкладке «Титул».", 0);
    if (project.pdf.office && !project.pdf.officeTemplate.isEmpty() && !QFileInfo(project.pdf.officeTemplate).isFile())
        add(-1,0,"Шаблон не найден. Укажите файл или выберите встроенные стили на вкладке «Writer».",4);
    const bool code = project.pdf.api && !project.root.isEmpty();
    if (code && (!QFileInfo(project.root).isDir() || !QDir(project.root).isReadable()))
        add(-1, 0, "Папка исходников недоступна. Проверьте путь на вкладке «Код».", 3);

    QSet<QString> ids, names, omitted, omittedFiles;
    for (int i = 0; i < project.pages.size(); ++i) {
        const auto &p = project.pages[i];
        auto id = pageId(p);
        if (id.isEmpty()) {
            static const QRegularExpression malformed(R"(^\s*#\h+[^\r\n]*?\{#([^}]+)\}\h*(?:\r?\n|$))");
            id = malformed.match(p.markdown).captured(1);
        }
        if (!p.enabled) {
            omitted.insert(id);
            omittedFiles.insert(p.fileName);
            continue;
        }
        ++result.pages;
        if (p.markdown.trimmed().isEmpty())
            add(i, 1, "Пустая страница. Введите текст или исключите её из PDF.");
        if (!id.isEmpty()) {
            if (reserved.contains(id) || !validId.match(id).hasMatch())
                add(i, 1,
                    "Выберите другую метку вместо «" + id +
                        "». Начните с латинской буквы или подчёркивания.");
            else if (ids.contains(id))
                add(i, 1, "Метка «" + id + "» повторяется. Ссылки ведут к первой главе.");
            ids.insert(id);
        }
        names.insert(p.fileName);
    }
    if (!result.pages && project.pdf.office)
        add(-1,0,"Добавьте в отчёт Writer хотя бы одну страницу.",4);
    else if (!result.pages && !code)
        add(-1, 0, "Включите хотя бы одну страницу или укажите папку с исходниками.", 3);

    // Check only chapter references. Standalone @ref can also name C++ symbols,
    // which Doxygen resolves later when it reads the source files.
    const QRegularExpression inlineCode(R"((\x60+)[^\x60]*\1)");
    const QRegularExpression pageLink(R"(\]\(\s*[@\\]ref\s+([\w.-]+)\s*\)|[@\\]subpage\s+([\w.-]+))");
    for (int i = 0; i < project.pages.size() && !result.truncated; ++i) {
        const auto &p = project.pages[i];
        if (!p.enabled)
            continue;
        QString fence;
        int lineNo = 0, start = 0;
        auto inspectImage = [&](const QString &target) {
            ++result.pictures;
            auto path = imagePath(p, project.root, target);
            if (!printableImage(path) || !QImageReader(path).canRead())
                add(i, lineNo, "Рисунок не войдёт в PDF. Проверьте файл «" + target + "».");
        };
        auto inspectLink = [&](const QString &key, bool file) {
            ++result.links;
            if ((file ? names : ids).contains(key))
                return;
            if ((file ? omittedFiles : omitted).contains(key))
                add(i, lineNo,
                    "Ссылка на исключённую страницу «" + key + "». Верните её в PDF или измените ссылку.");
            else
                add(i, lineNo, "Среди включённых страниц нет «" + key + "». Проверьте ссылку.");
        };
        for (auto part : QStringView(p.markdown).tokenize(u'\n')) {
            if (result.truncated)
                break;
            ++lineNo;
            auto text = part.toString();
            auto mark = marker.match(text);
            if (mark.hasMatch()) {
                if (fence.isEmpty()) {
                    fence = mark.captured(1);
                    start = lineNo;
                } else if (mark.captured(1).startsWith(fence) && mark.captured(2).trimmed().isEmpty())
                    fence.clear();
                continue;
            }
            if (!fence.isEmpty())
                continue;
            text.remove(inlineCode);
            auto cmd = directive.match(text);
            if (cmd.hasMatch()) {
                inspectImage(cmd.captured(cmd.captured(1).isEmpty() ? 2 : 1));
                continue;
            }
            for (auto it = picture.globalMatch(text); it.hasNext() && !result.truncated;) {
                auto img = it.next();
                inspectImage(img.captured(img.captured(3).isEmpty() ? 2 : 3));
            }
            for (auto it = pageLink.globalMatch(text); it.hasNext() && !result.truncated;) {
                auto ref = it.next();
                inspectLink(ref.captured(ref.captured(1).isEmpty() ? 2 : 1), false);
            }
            for (auto it = PageSyntax::link.globalMatch(text); it.hasNext() && !result.truncated;) {
                auto path = it.next().captured(1);
                if (QUrl(path).isRelative() && !path.startsWith("//"))
                    inspectLink(QFileInfo(path).fileName(), true);
            }
        }
        if (!fence.isEmpty())
            add(i, start, "Блок кода не закрыт. В конце поставьте " + fence + " на отдельной строке.");
    }
    return result;
}
