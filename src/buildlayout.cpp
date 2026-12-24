#include "buildlayout.h"

#include <QFile>
#include <QHash>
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

using Fields = QHash<QString, QString>;

Fields textFields(const PdfOptions &p)
{
    Fields fields{
        {"title", p.title}, {"version", p.version}, {"ministry", p.ministry},
        {"institution", p.institution}, {"department", p.department}, {"report", p.report},
        {"number", p.number}, {"discipline", p.discipline}, {"variant", p.variant},
        {"workDate", p.workDate}, {"author", p.author}, {"course", p.course},
        {"group", p.group}, {"specialty", p.specialty}, {"reviewer", p.reviewer},
        {"city", p.city}, {"year", p.year > 0 ? QString::number(p.year) : QString()}
    };
    for (QString &value : fields) {
        QStringList lines;
        for (const auto &line : value.split('\n', Qt::SkipEmptyParts))
            lines += escape(line);
        value = lines.join("\\\\{}");
    }
    if (!p.logo.isEmpty())
        fields["logo"] = R"(\includegraphics[width=40mm,height=30mm,keepaspectratio]{sarh-logo.png})";
    else
        fields["logo"] = QString();
    return fields;
}

// Optional sections are resolved before any field values enter the source.
// Do not process the contents of a substituted value as template syntax.
// Unknown double braces may simply be nested TeX groups.
QString expand(const QString &source, const Fields &fields)
{
    static const QRegularExpression optional(
        R"(\{\{#([a-zA-Z]+)\}\}(.*?)\{\{/\1\}\})", QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression token(R"(\{\{([a-zA-Z]+)\}\})");
    QString body;
    qsizetype start = 0;
    auto blocks = optional.globalMatch(source);
    while (blocks.hasNext()) {
        auto block = blocks.next();
        body += QStringView(source).mid(start, block.capturedStart() - start);
        if (!fields.value(block.captured(1)).trimmed().isEmpty())
            body += block.capturedView(2);
        start = block.capturedEnd();
    }
    body += QStringView(source).mid(start);
    QString result;
    start = 0;
    auto matches = token.globalMatch(body);
    while (matches.hasNext()) {
        auto match = matches.next();
        result += QStringView(body).mid(start, match.capturedStart() - start);
        result += fields.value(match.captured(1), match.captured());
        start = match.capturedEnd();
    }
    result += QStringView(body).mid(start);
    return result;
}
} // namespace

QString BuildLayout::defaultCover(const PdfOptions &p)
{
    const bool project = p.coverStyle == "project";
    QString result = R"(% SARH. Блок {{#author}}…{{/author}} выводится, если поле заполнено.
\hypersetup{pageanchor=false}
\begin{titlepage}
\centering
\setlength{\parskip}{0pt}
\newcommand{\sarhfield}[1]{{\fontsize{14}{17}\selectfont #1\par}\vspace{4pt}}
\newcommand{\sarhtitle}[1]{{\fontsize{20}{24}\selectfont\bfseries #1\par}\vspace{4pt}}
{{#ministry}}\sarhfield{ {{ministry}} }\vspace{3mm}{{/ministry}}
{{#institution}}\sarhfield{\bfseries {{institution}}}{{/institution}}
\vfill
{{#department}}\sarhfield{ {{department}} }{{/department}}
\vfill
)";
    const QString logo = "{{#logo}}{{logo}}\\par\\vfill{{/logo}}\n";
    if (!project)
        result += logo;
    result += "{\\fontsize{18}{22}\\selectfont {{report}}";
    if (!project)
        result += "{{#number}} №~{{number}}{{/number}}";
    result += "\\par}\\vspace{4mm}\n";
    result += R"({{#discipline}}\sarhfield{ {{discipline}} }{{/discipline}}
\sarhtitle{ {{title}} }
{{#variant}}\sarhfield{Вариант {{variant}}}{{/variant}}
{{#version}}\sarhfield{Версия {{version}}}{{/version}}
\vspace{\stretch{2}}
)";
    if (project)
        result += logo;
    result += project ? "{\\centering\n{{#author}}\\sarhfield{Автор {{author}}}{{/author}}\n" :
                        "{\\raggedright\n{{#author}}\\sarhfield{Выполнил {{author}}}{{/author}}\n";
    return result + R"({{#course}}\sarhfield{Курс {{course}}}{{/course}}
{{#group}}\sarhfield{Группа {{group}}}{{/group}}
{{#specialty}}\sarhfield{Специальность {{specialty}}}{{/specialty}}
{{#reviewer}}\sarhfield{Проверил {{reviewer}}}{{/reviewer}}
{{#workDate}}\sarhfield{Дата {{workDate}}}{{/workDate}}
}
\vspace{\stretch{2}}
\sarhfield{ {{#city}}{{city}}, {{/city}}{{#year}}{{year}} г.{{/year}} }
\end{titlepage}
\hypersetup{pageanchor=true}
)";
}

namespace {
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

} // namespace

QString BuildLayout::defaultPreamble(const PdfOptions &)
{
    return R"(\RequirePackage{iftex}
\special{pdf:minorversion 7}
\documentclass[twoside,openany,{{bodySize}}pt]{extbook}
\usepackage{ifthen}
{{compat}}
\usepackage{doxygen}
\usepackage{graphicx,etoolbox,fontspec}
{{fonts}}
\usepackage[russian]{babel}
\usepackage{makeidx}
\usepackage[nointegrals]{wasysym}
\doxyallsectionsfont{\bfseries\color{darkgray}}
\renewcommand{\DoxyLabelFont}{\bfseries\color{darkgray}}
\newcommand{\+}{\discretionary{\mbox{\scriptsize$\hookleftarrow$}}{}{}}
\newcommand{\doxygenemoji}[2]{#1}
\newcommand\hrulefilll{\leavevmode\leaders\hrule\hskip 0pt plus 1filll\kern 0pt}
\usepackage{changepage}
\usepackage{geometry}
\geometry{a4paper,{{margins}},headheight=18pt,headsep=6pt,footskip=20pt}
\setlength{\emergencystretch}{25pt}
\setlength{\parindent}{0pt}
\newcommand{\doxynormalparskip}{\setlength{\parskip}{2ex plus 1ex minus 1ex}}
\newcommand{\doxytocparskip}{\setlength{\parskip}{1ex}}
\doxynormalparskip
\usepackage{fancyhdr}
\fancypagestyle{plain}{%
\fancyhf{}
\fancyfoot[C]{\thepage}
\renewcommand{\headrulewidth}{0pt}
{{#headers}}
\fancyhead[L]{\adjustbox{max width=.65\textwidth}{\sffamily\bfseries\scriptsize {{title}}}}
\fancyhead[R]{\adjustbox{max width=.33\textwidth}{\sffamily\bfseries\scriptsize Создано системой Doxygen}}
\renewcommand{\headrulewidth}{0.4pt}
\renewcommand{\footrulewidth}{0.4pt}
{{/headers}}
}
\pagestyle{plain}
\usepackage[numbers]{natbib}
\usepackage[titles]{tocloft}
\setlength{\cftbeforechapskip}{6pt}
\setcounter{secnumdepth}{5}
\setcounter{tocdepth}{{{tocDepth}}}
{{#index}}\makeindex{{/index}}
{{codeStyle}}
\usepackage[xetex,unicode,colorlinks=true,linkcolor=blue,citecolor=blue,urlcolor=blue,bookmarksnumbered=true]{hyperref}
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
\hypersetup{pdftitle={{{title}}},pdfauthor={{{author}}}}
{{#customLayout}}
\usepackage{indentfirst}
\newcommand{\sarhbody}{%
  \setlength{\parindent}{{{indentMm}}mm}%
  \setlength{\parskip}{0pt}%
  \linespread{{{lineSpacing}}}\selectfont}
{{/customLayout}}
)";
}

namespace {
QString preamble(const PdfOptions &p, const QString &fonts, bool legacyArray)
{
    Fields fields = textFields(p);
    fields["bodySize"] = QString::number(p.bodySize == 13 ? 12 : p.bodySize);
    fields["fonts"] = fonts;
    fields["codeStyle"] = codeStyle(p);
    fields["index"] = p.index ? "1" : "";
    fields["headers"] = p.headers ? "1" : "";
    fields["tocDepth"] = QString::number(qBound(0, p.tocDepth, 4));
    fields["margins"] = p.customLayout
        ? QString("asymmetric,left=%1mm,right=%2mm,top=%3mm,bottom=%4mm")
              .arg(p.leftMm).arg(p.rightMm).arg(p.topMm).arg(p.bottomMm)
        : QString("margin=%1mm").arg(qBound(10, p.margin, 40));
    fields["customLayout"] = p.customLayout ? "1" : "";
    fields["lineSpacing"] = QString::number(p.linePercent / 100.0);
    fields["indentMm"] = QString::number(p.indentMm);
    // Doxygen 1.9.x ships a patched tabu.sty which requires this array version.
    fields["compat"] = legacyArray ? R"(\usepackage{array}[=2016-10-06]
\makeatletter
\providecommand{\insert@pcolumn}{\insert@column}
\providecommand{\do@row@strut}{}
\makeatother)" : "";

    // A short override can be appended without copying the complete preamble.
    QString source = p.preambleTex;
    if (!source.contains(QRegularExpression(R"((?:^|\n)\s*\\documentclass\b)")))
        source.prepend(BuildLayout::defaultPreamble(p));
    QString result = expand(source, fields);
    result += "\n\\begin{document}\n\\raggedbottom\n";
    if (p.cover)
        result += expand(p.coverTex.trimmed().isEmpty() ? BuildLayout::defaultCover(p) : p.coverTex,
                         fields) + "\n";
    if (p.toc) {
        result += R"(\pagenumbering{roman}
\begin{center}
\vspace*{1cm}{\LARGE\bfseries СОДЕРЖАНИЕ}
\end{center}
\tableofcontents
\clearpage
)";
    }
    result += "\\pagenumbering{arabic}\n";
    if (p.customLayout)
        result += "\\ifdefined\\sarhbody\\sarhbody\\fi\n";
    return result;
}

// Only change the printed number at the start of a listing. Keep Doxygen's
// _l00042 anchor, both hyperlink variants and every digit in the code itself.
// The phantom preserves column alignment across transitions like 9 -> 10.
QString compactNumbers(const QDir &latex)
{
    static const QRegularExpression number(
        R"((^\\DoxyCodeLine\{(?:\\Hypertarget\{[^}\n]+_l\d+\})?)"
        R"((?:\\(?:doxy)?mbox\{\\hyperlink\{[^}\n]+\}\{)?)(0+)([1-9]\d*)(?=(?:\}\})?\\ ))",
        QRegularExpression::MultilineOption);
    for (const auto &name : latex.entryList({"*_source.tex"}, QDir::Files | QDir::NoSymLinks)) {
        QFile listing(latex.filePath(name));
        if (!listing.open(QFile::ReadOnly))
            return "Не удалось прочитать листинг " + name + ". " + listing.errorString();
        auto source = QString::fromUtf8(listing.readAll());
        if (listing.error() != QFile::NoError)
            return "Не удалось прочитать листинг " + name + ". " + listing.errorString();
        listing.close();
        source.replace(number, R"(\1\hphantom{\2}\3)");
        const auto bytes = source.toUtf8();
        if (!listing.open(QFile::WriteOnly) || listing.write(bytes) != bytes.size() || !listing.flush())
            return "Не удалось изменить нумерацию строк в " + name + ". " + listing.errorString();
    }
    return {};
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
        if (p.listings && !p.paddedNumbers) {
            QString error = compactNumbers(latex);
            if (!error.isEmpty())
                return error;
        }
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
