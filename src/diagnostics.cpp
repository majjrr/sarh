#include "diagnostics.h"

#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>

namespace {
enum class Distribution { Ubuntu, Fedora, Other };

Distribution distribution()
{
    const QString id = QSysInfo::productType();
    if (id == "fedora")
        return Distribution::Fedora;
    if (id == "ubuntu" || id == "debian")
        return Distribution::Ubuntu;
    return Distribution::Other;
}

struct TexGroup {
    QStringList files;
    QStringList apt;
    QStringList dnf;
};

// Doxygen itself generates doxygen.sty, so it cannot be probed with kpsewhich.
Dependency checkTeX(Distribution system)
{
    const QList<TexGroup> groups = {
        {{"fontspec.sty", "extbook.cls", "xcolor.sty", "caption.sty", "fancyvrb.sty", "float.sty"},
         {"texlive-latex-recommended"}, {"texlive-collection-latexrecommended"}},
        {{"iftex.sty", "amssymb.sty"}, {"texlive-base"}, {"doxygen-latex"}},
        {{"russianb.ldf"}, {"texlive-lang-cyrillic"}, {"texlive-collection-langcyrillic"}},
        {{"geometry.sty", "makeidx.sty", "fancyhdr.sty", "etoolbox.sty",
          "ifthen.sty", "array.sty", "babel.sty", "calc.sty", "tabularx.sty",
          "multicol.sty", "verbatim.sty",
          "natbib.sty", "longtable.sty", "hyperref.sty", "graphicx.sty"},
         {"texlive-latex-base"}, {"texlive-collection-latex"}},
        {{"adjustbox.sty", "etoc.sty", "tocloft.sty", "sectsty.sty", "tabu.sty",
          "stackengine.sty", "tabularray.sty", "varwidth.sty", "multirow.sty",
          "hanging.sty", "enumitem.sty", "xltabular.sty", "alphalph.sty"},
         {"texlive-latex-extra"}, {"doxygen-latex"}},
        {{"changepage.sty"}, {"texlive-latex-extra"}, {"texlive-changepage"}},
        {{"wasysym.sty"}, {"texlive-fonts-recommended"}, {"texlive-wasysym"}},
        {{"ulem.sty"}, {"texlive-plain-generic"}, {"texlive-ulem"}},
    };
    QStringList args;
    for (const auto &group : groups)
        args.append(group.files);

    QSet<QString> found;
    QString problem;
    const auto path = QStandardPaths::findExecutable("kpsewhich");
    if (path.isEmpty()) {
        problem = "Не найден kpsewhich для проверки модулей";
    } else {
        QProcess probe;
        probe.start(path, args, QIODevice::ReadOnly);
        if (!probe.waitForFinished(4000) || probe.exitStatus() != QProcess::NormalExit) {
            probe.kill();
            probe.waitForFinished(500);
            problem = "Не удалось выполнить kpsewhich";
        } else {
            // Missing files produce a non-zero exit status. Parse the names that
            // were found instead of relying on the position of empty lines.
            for (const auto &line : probe.readAllStandardOutput().split('\n'))
                found.insert(QFileInfo(QString::fromLocal8Bit(line.trimmed())).fileName());
        }
    }

    QStringList missing, packages;
    for (const auto &group : groups) {
        for (const auto &file : group.files) {
            if (!found.contains(file)) {
                missing.append(file);
                packages.append(system == Distribution::Fedora ? group.dnf : group.apt);
            }
        }
    }
    if (!problem.isEmpty())
        packages.prepend("texlive-xetex");
    packages.removeDuplicates();
    if (problem.isEmpty()) {
        problem = missing.isEmpty()
            ? QString("Кириллица и вёрстка, проверено файлов — %1").arg(args.size())
            : QString("Отсутствуют %1").arg(missing.join(", "));
    }
    return {"Модули TeX Live", problem, missing.isEmpty(), true, packages};
}
} // namespace

QString systemName()
{
    return QSysInfo::prettyProductName();
}

QList<Dependency> checkDependencies(bool graphs, bool index)
{
    const auto system = distribution();
    const bool fedora = system == Distribution::Fedora;
    QList<Dependency> result;
    auto tool = [&result](const QString &label, const QString &executable, bool required,
                          const QStringList &packages) {
        const auto path = QStandardPaths::findExecutable(executable);
        const auto detail = path.isEmpty() ? QString("Не найден %1 в PATH").arg(executable) : path;
        result.append({label, detail, !path.isEmpty(), required, packages});
    };
    tool("Doxygen", "doxygen", true, {"doxygen", "doxygen-latex"});
    tool("XeLaTeX", "xelatex", true, {"texlive-xetex"});
    result.append(checkTeX(system));
    tool("MakeIndex", "makeindex", index, {fedora ? "texlive-makeindex" : "texlive-binaries"});
    tool("Graphviz", "dot", graphs, {"graphviz"});
    tool("Просмотр PDF", QStandardPaths::findExecutable("pdfinfo").isEmpty() ? "pdfinfo" : "pdftoppm",
         false, {"poppler-utils"});
    tool("Doxywizard", "doxywizard", false, {fedora ? "doxygen-doxywizard" : "doxygen-gui"});
    tool("Doxyqml", "doxyqml", false, {fedora ? "python3-doxyqml" : "doxyqml"});
    return result;
}

QString installCommand(const QList<Dependency> &dependencies, bool includeOptional)
{
    QStringList packages;
    for (const auto &dependency : dependencies) {
        if (!dependency.available && (includeOptional || dependency.required))
            packages.append(dependency.packages);
    }
    packages.removeDuplicates();
    if (packages.isEmpty())
        return {};
    switch (distribution()) {
    case Distribution::Fedora:
        return "sudo dnf install " + packages.join(' ');
    case Distribution::Ubuntu:
        return "sudo apt install " + packages.join(' ');
    default:
        return {};
    }
}

QString installCommand(const Dependency &dependency)
{
    return installCommand(QList<Dependency>{dependency}, true);
}
