#include "publish.h"
#include "storage.h"

#include "office.h"
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>

QString officePath(const QString &pdf)
{
    return pdf.chopped(4) + ".odt";
}
QString apiPath(const QString &pdf)
{
    return pdf.chopped(4) + "-api.pdf";
}
bool separateApi(const Project &p)
{
    return p.pdf.office && p.pdf.api && !p.root.isEmpty();
}
bool customTeX(const Project &p)
{
    return (!p.pdf.office || separateApi(p)) &&
           (!p.pdf.preambleTex.isEmpty() || (p.pdf.cover && !p.pdf.coverTex.isEmpty()));
}

QList<Dependency> projectDependencies(const Project &p)
{
    QList<Dependency> deps;
    if (!p.pdf.office || separateApi(p))
        deps = checkDependencies(p.pdf.graphs, p.pdf.index);
    for (const auto &name : {"libreoffice", "python3"}) {
        const auto exe = QStandardPaths::findExecutable(name);
        const bool writer = QString(name) == "libreoffice";
        deps.append({writer ? "LibreOffice Writer" : "Python 3",
                     exe.isEmpty() ? QString("Не найден %1").arg(name) : exe,
                     !exe.isEmpty(),
                     p.pdf.office,
                     {writer ? "libreoffice-writer" : "python3"}});
    }
    return deps;
}

BuildResult buildDocuments(const Project &project, const QString &path, const QString &fonts,
                           std::atomic_bool &cancelled, std::function<void(int, const QString &)> log)
{
    if (!log)
        log = [](int, const QString &) {};
    if (!project.pdf.office)
        return buildPdf(project, path, fonts, cancelled, log);

    const bool api = separateApi(project);
    Project docs = project;
    if (api) {
        docs.pages.clear();
        docs.pdf.office = false;
        docs.pdf.report = "ДОКУМЕНТАЦИЯ КОДА";
        docs.pdf.coverStyle = "project";
        docs.pdf.title += " · API";
        const auto readme = QDir(project.root).absoluteFilePath("README.md");
        if (QFileInfo(readme).isFile()) {
            auto error = importMarkdown(docs.pages, {readme});
            if (!error.isEmpty())
                return {false, error};
        }
    }
    auto report = buildOffice(project, path, cancelled,
                              [&](int value, const QString &s) { log(api ? value / 2 : value, s); });
    if (!report.ok || !api)
        return report;
    log(50, "Отчёт сохранён. Начинаем документацию кода.");
    auto result = buildPdf(docs, apiPath(path), fonts, cancelled,
                           [&](int value, const QString &s) { log(50 + value / 2, s); });
    return {result.ok,
            report.message + "\n" + (result.ok ? "" : "Документация кода не собрана. ") + result.message};
}
