#include "buildlayout.h"

#include <QFile>
#include <QRegularExpression>

namespace {
// Only user-entered plain text goes through this function. Do not feed Markdown
// to it, as Doxygen has already escaped that part of the document.
QString escape(const QString &text)
{
    QString result;
    for (QChar ch : text) {
        switch (ch.unicode()) {
        case '\\': result += "\\textbackslash{}"; break;
        case '^': result += "\\textasciicircum{}"; break;
        case '~': result += "\\textasciitilde{}"; break;
        case '#': case '$': case '%': case '&': case '{': case '}': case '_':
            result += '\\';
            result += ch;
            break;
        default: result += ch.isSpace() ? ' ' : ch;
        }
    }
    return result;
}

QString cover(const PdfOptions &p)
{
    if (!p.cover)
        return {};
    QString result = R"(\hypersetup{pageanchor=false}
\begin{titlepage}
\centering
\setlength{\parskip}{0pt}
)";
    auto paragraph = [&](const QString &text, int size, bool bold = false) {
        if (!text.trimmed().isEmpty()) {
            QStringList lines;
            for (const auto &line : text.split('\n', Qt::SkipEmptyParts))
                lines += escape(line);
            result += QString("{\\fontsize{%1}{%2}\\selectfont%3 %4\\par}\n\\vspace{4pt}\n")
                          .arg(size).arg(qRound(size * 1.22))
                          .arg(bold ? "\\bfseries" : "", lines.join("\\\\{}"));
        }
    };
    paragraph(p.ministry, 14);
    result += "\\vspace{3mm}\n";
    paragraph(p.institution, 14, true);
    result += "\\vfill\n";
    paragraph(p.department, 14);
    result += "\\vfill\n";
    bool project = p.coverStyle == "project";
    QString logo = "\\includegraphics[width=40mm,height=30mm,keepaspectratio]{sarh-logo.png}\\par\\vfill\n";
    if (!project && !p.logo.isEmpty())
        result += logo;
    paragraph(p.report, 18);
    result += "\\vspace{4mm}\n";
    if (project) {
        paragraph("ДОКУМЕНТАЦИЯ ПРИЛОЖЕНИЯ", 20, true);
        result += "\\vspace{4mm}\n";
    } else if (!p.number.isEmpty()) {
        paragraph("ЛАБОРАТОРНАЯ РАБОТА № " + p.number, 20, true);
        paragraph("по теме", 18, true);
    }
    paragraph(p.title, 20, true);
    if (!p.version.isEmpty())
        paragraph("Версия " + p.version, 14);
    result += "\\vspace{\\stretch{2}}\n";
    if (project && !p.logo.isEmpty())
        result += logo;
    result += project ? "{\\centering\n" : "{\\raggedright\n";
    auto field = [&](const QString &name, const QString &value) {
        if (!value.isEmpty())
            paragraph(name + " " + value, 14);
    };
    field(project ? "Автор" : "Выполнил", p.author);
    field("Курс", p.course);
    field("Группа", p.group);
    field("Специальность", p.specialty);
    field("Проверил", p.reviewer);
    result += "}\n\\vspace{\\stretch{2}}\n";
    QString cityAndYear = p.city;
    if (p.year > 0) {
        if (!cityAndYear.isEmpty())
            cityAndYear += ", ";
        cityAndYear += QString::number(p.year) + " г.";
    }
    paragraph(cityAndYear, 14);
    return result + "\\end{titlepage}\n\\hypersetup{pageanchor=true}\n";
}

// Prefer the bundled OpenType files, even if an older version of the same
// family is installed. Other families are resolved by fontspec via fontconfig.
QString setFont(const QString &command, const QString &family, const QDir &fonts,
                const QDir &latex, QString &output)
{
    QString stem;
    if (family == "Source Serif 4")
        stem = "SourceSerif4";
    else if (family == "Source Sans 3")
        stem = "SourceSans3";
    else if (family == "Source Code Pro Medium" || family == "Source Code Pro")
        stem = "SourceCodePro";
    else {
        static const QRegularExpression valid(R"(^[\p{L}\p{N} .'+:_()-]+$)");
        if (family.trimmed().isEmpty() || !valid.match(family).hasMatch())
            return "Проверьте название шрифта «" + family + "».";
        output += command + "{" + family + "}\n";
        return {};
    }
    // Code Pro's native italic lacks Cyrillic in some releases.
    bool code = stem == "SourceCodePro";
    QString regular = stem + (family.endsWith(" Medium") ? "-Medium.otf" : "-Regular.otf");
    QString bold = stem + "-Bold.otf";
    QString italic = code ? regular : stem + "-It.otf";
    QString boldItalic = code ? bold : stem + "-BoldIt.otf";
    for (const auto &name : {regular, bold, italic, boldItalic}) {
        QString dest = latex.filePath(name);
        if (!QFile::exists(dest) && !QFile::copy(fonts.filePath(name), dest))
            return "Не удалось скопировать шрифт " + fonts.filePath(name) + ".";
    }
    output += command + "{" + regular + "}[Path=./,BoldFont=" + bold + ",ItalicFont=" + italic
              + ",BoldItalicFont=" + boldItalic;
    if (code)
        output += ",ItalicFeatures={FakeSlant=0.16},BoldItalicFeatures={FakeSlant=0.16}";
    output += "]\n";
    return {};
}

QString codeStyle(const PdfOptions &p)
{
    int size = qBound(6, p.codeSize, 18);
    // Let XeTeX wrap even an unbroken token instead of silently cutting off
    // code at the paper edge. A high penalty keeps spaces preferable.
    QString result = QString(R"(\patchcmd{\DoxyCode}{\scriptsize}{\fontsize{%1}{%2}\selectfont}{}{}
\patchcmd{\DoxyVerb}{\footnotesize}{\fontsize{%1}{%2}\selectfont}{}{}
\AtBeginEnvironment{DoxyCode}{\XeTeXinterchartokenstate=1 \XeTeXinterchartoks 0 0 = {\penalty600\relax}}
)").arg(size).arg(size * 1.25);
    if (p.codeStyle == "mono" || p.codeStyle == "gray") {
        for (const QString name : {"comment", "keyword", "keywordtype", "keywordflow",
                                   "preprocessor", "stringliteral", "charliteral", "xmlcdata"}) {
            double gray = 0.0;
            if (p.codeStyle == "gray")
                gray = name == "comment" ? 0.43 : name.startsWith("keyword") ? 0.12 : 0.28;
            result += "\\definecolor{" + name + "}{gray}{" + QString::number(gray) + "}\n";
        }
    }
    return result;
}

QString preamble(const PdfOptions &p, const QString &fonts, bool legacyArray)
{
    // Doxygen 1.9.x ships a patched tabu.sty which requires this array version.
    QString result = QString(R"(\RequirePackage{iftex}
\special{pdf:minorversion 7}
\documentclass[twoside,openany,%1pt]{extbook}
\usepackage{ifthen}
)").arg(p.bodySize);
    if (legacyArray) {
        // Modern colortbl also calls helpers not present in the old array.
        result += R"(\usepackage{array}[=2016-10-06]
\makeatletter
\providecommand{\insert@pcolumn}{\insert@column}
\providecommand{\do@row@strut}{}
\makeatother
)";
    }
    result += "\\usepackage{doxygen}\n\\usepackage{graphicx,etoolbox,fontspec}\n";
    result += fonts;
    result += R"(\usepackage[russian]{babel}
\usepackage{makeidx}
\usepackage[nointegrals]{wasysym}
\doxyallsectionsfont{\bfseries\color{darkgray}}
\renewcommand{\DoxyLabelFont}{\bfseries\color{darkgray}}
\newcommand{\+}{\discretionary{\mbox{\scriptsize$\hookleftarrow$}}{}{}}
\newcommand{\doxygenemoji}[2]{#1}
\newcommand\hrulefilll{\leavevmode\leaders\hrule\hskip 0pt plus 1filll\kern 0pt}
\usepackage{changepage}
\usepackage{geometry}
)";
    result += QString("\\geometry{a4paper,margin=%1mm,headheight=18pt,headsep=6pt,footskip=20pt}\n")
                  .arg(qBound(10, p.margin, 40));
    result += R"(\setlength{\emergencystretch}{25pt}
\setlength{\parindent}{0pt}
\newcommand{\doxynormalparskip}{\setlength{\parskip}{2ex plus 1ex minus 1ex}}
\newcommand{\doxytocparskip}{\setlength{\parskip}{1ex}}
\doxynormalparskip
\usepackage{fancyhdr}
\fancypagestyle{plain}{%
\fancyhf{}
\fancyfoot[C]{\thepage}
)";
    if (p.headers) {
        result += "\\fancyhead[L]{\\adjustbox{max width=.65\\textwidth}{\\sffamily\\bfseries\\scriptsize "
                  + escape(p.title) + "}}\n";
        result += R"(\fancyhead[R]{\adjustbox{max width=.33\textwidth}{\sffamily\bfseries\scriptsize Создано системой Doxygen}}
\renewcommand{\headrulewidth}{0.4pt}
\renewcommand{\footrulewidth}{0.4pt}
)";
    } else {
        result += "\\renewcommand{\\headrulewidth}{0pt}\n";
    }
    result += R"(}
\pagestyle{plain}
\usepackage[numbers]{natbib}
\usepackage[titles]{tocloft}
\setlength{\cftbeforechapskip}{6pt}
\setcounter{secnumdepth}{5}
)";
    result += QString("\\setcounter{tocdepth}{%1}\n").arg(qBound(0, p.tocDepth, 4));
    if (p.index)
        result += "\\makeindex\n";
    result += codeStyle(p);
    result += R"(\usepackage[xetex,unicode,colorlinks=true,linkcolor=blue,citecolor=blue,urlcolor=blue,bookmarksnumbered=true]{hyperref}
\newcommand{\clearemptydoublepage}{\clearpage}
\let\cleardoublepage\clearpage
\usepackage{caption}
\captionsetup{labelsep=space,justification=centering,font=bf,skip=4pt}
\IfFormatAtLeastTF{2023/05/01}{\usepackage[deeplevels]{etoc}}{\usepackage[deeplevels]{etoc_doxygen}}
\etocsettocstyle{\doxytocparskip}{\doxynormalparskip}
\etocsetlevel{subsubsubsection}{4}
\etocsetlevel{subsubsubsubsection}{5}
\etocsetlevel{subsubsubsubsubsection}{6}
\etocsetlevel{subsubsubsubsubsubsection}{7}
\etocsetlevel{paragraph}{8}
\etocsetlevel{subparagraph}{9}
\renewcommand{\numberline}[1]{#1~}
)";
    result += "\\hypersetup{pdftitle={" + escape(p.title) + "},pdfauthor={" + escape(p.author) + "}}\n";
    result += "\\begin{document}\n\\raggedbottom\n";
    result += cover(p);
    if (p.toc) {
        result += R"(\pagenumbering{roman}
\begin{center}
\vspace*{1cm}{\LARGE\bfseries СОДЕРЖАНИЕ}
\end{center}
\tableofcontents
\clearpage
)";
    }
    return result + "\\pagenumbering{arabic}\n";
}
} // namespace

QString BuildLayout::prepare(const QDir &latex, const PdfOptions &p, const QDir &fonts,
                             const QStringList &pageIds, bool includeApi)
{
    QFile file(latex.filePath("refman.tex"));
    if (!file.open(QIODevice::ReadOnly))
        return "Doxygen не создал refman.tex. Проверьте путь к исходникам и журнал.";
    QString original = QString::fromUtf8(file.readAll());
    file.close();
    QString begin = "%--- Begin generated contents ---", end = "%--- End generated contents ---";
    qsizetype first = original.indexOf(begin), last = original.indexOf(end);
    if (first < 0 || last <= first)
        return "Неизвестный формат refman.tex. Проверьте версию Doxygen.";
    QString fontSetup;
    for (auto [command, family] : QList<QPair<QString, QString>>{{"\\setmainfont", p.serif},
                                    {"\\setsansfont", p.sans}, {"\\setmonofont", p.mono}}) {
        QString error = setFont(command, family, fonts, latex, fontSetup);
        if (!error.isEmpty())
            return error;
    }
    QString document = preamble(p, fontSetup, original.contains("\\usepackage{array}[=2016"));
    QString content = original.mid(first + begin.size(), last - first - begin.size());

    // Doxygen always puts mainpage first. Rebuild only our list in the order
    // selected in the editor, keeping Doxygen's generated API sections intact.
    for (const auto &id : pageIds) {
        QString input = "\\input{" + id + "}";
        if (!QFile::exists(latex.filePath(id + ".tex")) || !content.contains(input))
            return "Doxygen не сформировал страницу «" + id + "». Проверьте её заголовок и идентификатор.";
        content.remove(input);
        document += input + "\n";
    }
    if (includeApi) {
        content.remove(QRegularExpression(R"(\\input\{sarhpage\d+_8md\})"));
        if (content.trimmed().isEmpty() && pageIds.isEmpty())
            return "Doxygen не нашёл документированных сущностей. Проверьте комментарии или включите извлечение всех элементов.";
        document += content;
    }
    if (p.index)
        document += R"(
\IfFileExists{refman.ind}{%
\backmatter\clearpage\phantomsection
\addcontentsline{toc}{chapter}{\indexname}
\printindex}{}
)";
    document += "\n\\end{document}\n";
    QByteArray bytes = document.toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.flush())
        return "Не удалось записать refman.tex. " + file.errorString();
    return {};
}
