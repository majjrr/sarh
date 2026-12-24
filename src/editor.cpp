#include "editor.h"
#include "storage.h"

namespace
{
class MarkdownHighlighter final : public QSyntaxHighlighter
{
    const Ink &colors;

  public:
    MarkdownHighlighter(QTextDocument *doc, const Ink &palette) : QSyntaxHighlighter(doc), colors(palette) {}
    void highlightBlock(const QString &s) override
    {
        // Carry the fence across lines. An identically spelled delimiter closes it.
        const int before = previousBlockState();
        int mark = s.trimmed().startsWith("\x60\x60\x60") ? 1 : s.trimmed().startsWith("~~~") ? 2 : 0;
        setCurrentBlockState(before > 0 ? before : 0);
        auto format = [](QString c, bool bold = false, bool italic = false) {
            QTextCharFormat f;
            f.setForeground(QColor(c));
            if (bold)
                f.setFontWeight(QFont::Bold);
            f.setFontItalic(italic);
            return f;
        };
        if (mark && (before <= 0 || mark == before)) {
            setCurrentBlockState(before > 0 ? 0 : mark);
            setFormat(0, s.size(), format(colors.warning, true));
            return;
        }
        auto match = [&](const QString &re, QTextCharFormat f) {
            static QHash<QString, QRegularExpression> rules;
            if (!rules.contains(re))
                rules.insert(re, QRegularExpression(re));
            auto i = rules[re].globalMatch(s);
            while (i.hasNext()) {
                auto m = i.next();
                setFormat(m.capturedStart(), m.capturedLength(), f);
            }
        };
        if (before > 0) {
            setFormat(0, s.size(), format(colors.link));
            match(
                R"(\b(int|char|void|double|auto|class|const|static|return|if|else|throw|while|for|struct|true|false|namespace|using|include|bool|public|private|switch|case)\b)",
                format(colors.accent, true));
            match(R"("[^"]*"|\b\d+\b)", format(colors.warning));
            match("//.*", format(colors.muted, false, true));
            return;
        }
        match(R"(^#{1,6}\s.*$)", format(colors.accent, true));
        match(R"(^\s*(?:\d+[.)]|[>+*-])\s)", format(colors.warning, true));
        match(R"(\*\*[^*]+\*\*|__[^_]+__)", format(colors.fg, true));
        match(R"((?<!\*)\*[^*\n]+\*(?!\*))", format(colors.fg, false, true));
        match(R"(!?\[[^\]]+\])", format(colors.link));
        match(R"((?<=\])\([^)]+\)|\{#[^}]+\}|</?[\w]+[^>]*>)", format(colors.muted));
        match(R"([@\\](ref|brief|page|mainpage|param|see|return|image|code|endcode)\b)",
              format(colors.accent, true));
        match("\x60[^\x60]*\x60", format(colors.warning));
    }
};
} // namespace
Editor::Editor() : Editor(ink)
{
}

Editor::Editor(const Ink &palette) : colors(palette)
{
    setObjectName("markdown");
    setAccessibleName("Текст страницы Markdown");
    setPlaceholderText("Напишите текст страницы…");
    setTabChangesFocus(false);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    gutter = new QWidget(this);
    gutter->installEventFilter(this);
    highlighter = new MarkdownHighlighter(document(), colors);
    connect(this, &QPlainTextEdit::blockCountChanged, this, &Editor::margins);
    connect(this, &QPlainTextEdit::updateRequest, this, [this](QRect, int) { gutter->update(); });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &Editor::currentLine);
    document()->setDocumentMargin(12);
}
QPixmap Editor::themeSample(const Ink &colors, const QString &family, bool numbers)
{
    // Use the real gutter and MarkdownHighlighter without touching the
    // application's active theme, selection or undo history.
    Editor sample(colors);
    sample.setAttribute(Qt::WA_DontShowOnScreen);
    sample.setReadOnly(true);
    sample.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sample.setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sample.setLineWrapMode(QPlainTextEdit::NoWrap);
    QPalette palette = sample.palette();
    palette.setColor(QPalette::Base, QColor(colors.surface));
    palette.setColor(QPalette::Text, QColor(colors.fg));
    sample.setPalette(palette);
    sample.setPlainText("# Глава 2\n**Данные**\n- [Метод](#api)\n- \x60vector<int>\x60");
    Preferences prefs;
    prefs.editor = family;
    prefs.editSize = 15;
    prefs.numbers = numbers;
    sample.apply(prefs);
    const int height = sample.fontMetrics().height() * 4 + 24;
    sample.resize(height * 2, height);
    return sample.grab();
}

void Editor::apply(const Preferences &p)
{
    QFont f(p.editor, p.editSize);
    f.setStyleHint(QFont::Monospace);
    setFont(f);
    setTabStopDistance(4 * fontMetrics().horizontalAdvance(' '));
    numbers = p.numbers;
    gutter->setVisible(numbers);
    margins();
    currentLine();
    highlighter->rehighlight();
}
void Editor::currentLine()
{
    QTextEdit::ExtraSelection s;
    s.cursor = textCursor();
    s.cursor.clearSelection();
    s.format.setBackground(QColor(colors.bg));
    s.format.setProperty(QTextFormat::FullWidthSelection, true);
    setExtraSelections({s});
    gutter->update();
}
void Editor::margins()
{
    int w = numbers ? fontMetrics().horizontalAdvance(QString::number(qMax(99, blockCount()))) + 22 : 0;
    setViewportMargins(w, 0, 0, 0);
    gutter->setGeometry(0, 0, w, height());
}
void Editor::resizeEvent(QResizeEvent *e)
{
    QPlainTextEdit::resizeEvent(e);
    margins();
}
bool Editor::eventFilter(QObject *obj, QEvent *event)
{
    if (obj != gutter || event->type() != QEvent::Paint)
        return QPlainTextEdit::eventFilter(obj, event);
    QPainter p(gutter);
    p.fillRect(gutter->rect(), QColor(colors.surface));
    QFont f = font();
    f.setPointSize(qMax(8, f.pointSize() - 1));
    p.setFont(f);
    for (auto b = firstVisibleBlock(); b.isValid(); b = b.next()) {
        auto y = blockBoundingGeometry(b).translated(contentOffset()).top();
        if (y > height())
            break;
        p.setPen(QColor(b == textCursor().block() ? colors.accent : colors.muted));
        p.drawText(0, qRound(y), gutter->width() - 6, fontMetrics().height(),
                   Qt::AlignVCenter | Qt::AlignRight, QString::number(b.blockNumber() + 1));
    }
    return true;
}
void Editor::insertMarkup(const QString &key)
{
    if (isReadOnly())
        return;
    QTextCursor c = textCursor();
    QString selection = c.selectedText().replace(QChar::ParagraphSeparator, '\n');
    auto wrap = [&](const QString &left, const QString &right, QString text) {
        if (!selection.isEmpty())
            text = selection;
        c.insertText(left + text + right);
        c.setPosition(c.position() - right.size());
        c.setPosition(c.position() - text.size(), QTextCursor::KeepAnchor);
    };
    c.beginEditBlock();
    if (key == "bold")
        wrap("**", "**", "текст");
    else if (key == "italic")
        wrap("*", "*", "текст");
    else if (key == "code")
        wrap("\n\x60\x60\x60"
             "cpp\n",
             "\n\x60\x60\x60\n", "// код");
    else if (key == "link")
        wrap("[", "](https://example.org)", "ссылка");
    else if (key == "table")
        c.insertText("\n| Параметр | Значение |\n| --- | --- |\n| Пример | 1 |\n\n");
    else {
        c.movePosition(QTextCursor::StartOfBlock);
        c.insertText(key == "h" ? "## " : "- ");
    }
    c.endEditBlock();
    setTextCursor(c);
    setFocus();
}

Preview::Preview()
{
    setObjectName("paper");
    setAccessibleName("Предпросмотр Markdown");
    setOpenLinks(false);
    setOpenExternalLinks(false);
    setReadOnly(true);
    document()->setDocumentMargin(0);
}
QVariant Preview::loadResource(int type, const QUrl &url)
{
    if (type != QTextDocument::ImageResource)
        return {};
    auto current = document()->baseUrl().resolved(url);
    if (!current.isLocalFile() || !current.host().isEmpty())
        return {};
    QFileInfo file(current.toLocalFile());
    if (!file.isFile() || file.size() > 32 * 1024 * 1024 ||
        !QStringList{"png", "jpg", "jpeg", "webp", "bmp", "gif"}.contains(file.suffix().toLower()))
        return {};
    QImageReader reader(file.absoluteFilePath());
    auto size = reader.size();
    if (size.width() > widthLimit)
        reader.setScaledSize(size.scaled(widthLimit, 32768, Qt::KeepAspectRatio));
    return reader.read();
}
void Preview::render(const Page &page, const PdfOptions &pdf, int zoom, bool resetScroll)
{
    auto *bar = verticalScrollBar();
    int scroll = bar->value();
    QString md = page.markdown;
    md.replace(QRegularExpression(R"(\s*\{#[\w.-]+\}(?=\r?\n|$))"), "");
    md.replace(QRegularExpression(R"(^\s*[\\@]mainpage\s+)"), "# ");
    md.replace(QRegularExpression(R"(^\s*[\\@]page\s+\S+\s+)"), "# ");
    md.replace(QRegularExpression(R"(\([@\\]ref\s+([\w.-]+)\))"), "(#\\1)");
    md.replace(QRegularExpression(R"re(\[?[@\\]ref\s+([\w.-]+)\s+"([^"]+)"\]?)re"), "[\\2](#\\1)");
    md.replace(QRegularExpression(R"([@\\]ref\s+([\w.-]+))"), "[\\1](#\\1)");
    auto *doc = document();
    doc->clear();
    doc->setUndoRedoEnabled(false);
    doc->setDocumentMargin(2);
    doc->setBaseUrl(page.baseDir.isEmpty() ? QUrl() : QUrl::fromLocalFile(page.baseDir + "/"));
    widthLimit = qMax(180, viewport()->width() - 12);
    doc->setDefaultFont(QFont(pdf.serif, qMax(8, pdf.bodySize * zoom / 100)));
    doc->setMarkdown(md, QTextDocument::MarkdownDialectGitHub);
    for (auto b = doc->begin(); b.isValid(); b = b.next()) {
        QTextCursor c(b);
        auto block = b.blockFormat();
        int level = block.headingLevel();
        bool code = block.hasProperty(QTextFormat::BlockCodeLanguage) ||
                    block.hasProperty(QTextFormat::BlockCodeFence);
        if (code) {
            block.setBackground(QColor(paperInk.bg));
            block.setLineHeight(100, QTextBlockFormat::ProportionalHeight);
            block.setTextIndent(6);
        } else {
            block.setTopMargin(level ? 14 : 4);
            block.setBottomMargin(level ? 8 : 4);
            block.setLineHeight(pdf.office || pdf.customLayout ? pdf.linePercent : 123, QTextBlockFormat::ProportionalHeight);
            if ((pdf.office || pdf.customLayout) && !level && !b.textList())
                block.setTextIndent(qMin(0.25, pdf.indentMm / qMax(1,210-pdf.leftMm-pdf.rightMm))*widthLimit);
        }
        c.setBlockFormat(block);
        if (level || code) {
            c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            QTextCharFormat f;
            f.setFontFamilies({code ? pdf.mono : pdf.serif});
            f.setFontPointSize((code ? pdf.codeSize : pdf.bodySize * (level == 1 ? 1.55 : 1.2)) * zoom /
                               100.);
            if (level)
                f.setFontWeight(QFont::Bold);
            c.mergeCharFormat(f);
        }
    }
    for (auto b = doc->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            auto fr = it.fragment();
            auto f = fr.charFormat();
            if (!f.isAnchor() && !f.isImageFormat())
                continue;
            if (f.isAnchor()) {
                f.setForeground(QColor(paperInk.accent));
                f.setFontUnderline(false);
            }
            if (f.isImageFormat() && f.toImageFormat().width() > widthLimit)
                f.setProperty(QTextFormat::ImageWidth, widthLimit);
            QTextCursor c(doc);
            c.setPosition(fr.position());
            c.setPosition(fr.position() + fr.length(), QTextCursor::KeepAnchor);
            c.setCharFormat(f);
        }
    }
    bar->setValue(resetScroll ? 0 : scroll);
}
