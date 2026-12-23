#pragma once
#include "style.h"
#include "types.h"

class Editor : public QPlainTextEdit
{
    Q_OBJECT
  public:
    Editor();
    static QPixmap themeSample(const Ink &colors, const QString &family, bool numbers);
    void apply(const Preferences &p);
    void insertMarkup(const QString &key);

  protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *, QEvent *) override;

  private:
    explicit Editor(const Ink &colors);
    const Ink &colors;
    void currentLine();
    void margins();
    QWidget *gutter;
    QSyntaxHighlighter *highlighter;
    bool numbers = true;
};

class Preview : public QTextBrowser
{
    Q_OBJECT
  public:
    Preview();
    void render(const Page &page, const PdfOptions &pdf, int zoom, bool resetScroll = false);

  protected:
    QVariant loadResource(int type, const QUrl &name) override;

  private:
    int widthLimit = 500;
};
