#include "guide.h"
#include "dialogs.h"
#include "motion.h"
#include "storage.h"

namespace
{
const QString repo = "https://github.com/majjrr/sarh";
const QString telegram = "https://t.me/madgek";

QString localGuide(const QUrl &url)
{
    if (!url.isLocalFile() || !url.host().isEmpty())
        return {};
    const auto root = QDir(dataPath(".")).canonicalPath();
    auto path = QFileInfo(url.toLocalFile()).canonicalFilePath();
    if (root.isEmpty() || !path.startsWith(root + '/'))
        return {};
    return QDir(root).relativeFilePath(path);
}

class Reader final : public QTextBrowser
{
    struct Illustration {
        int pos;
        QSize size;
        QMovie *movie;
    };
    QList<Illustration> pictures;
    bool animate = false;

    void resizePictures()
    {
        const int space = qMax(100, viewport()->width() - 48);
        for (auto &item : pictures) {
            QSize size = item.size;
            if (size.width() > space)
                size.scale(space, 10000, Qt::KeepAspectRatio);
            QTextCursor cursor(document());
            cursor.setPosition(item.pos);
            cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
            QTextImageFormat f = cursor.charFormat().toImageFormat();
            if (f.width() == size.width() && f.height() == size.height())
                continue;
            f.setWidth(size.width());
            f.setHeight(size.height());
            cursor.setCharFormat(f);
        }
    }

    void updateAnimation()
    {
        for (const auto &item : pictures) {
            if (!item.movie)
                continue;
            QTextCursor cursor(document());
            cursor.setPosition(item.pos);
            const auto rect = cursorRect(cursor);
            bool show = animate && isVisible() && rect.bottom() >= 0 && rect.top() < viewport()->height();
            if (show && item.movie->state() == QMovie::NotRunning)
                item.movie->start();
            else if (item.movie->state() != QMovie::NotRunning)
                item.movie->setPaused(!show);
        }
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QTextBrowser::resizeEvent(event);
        resizePictures();
        updateAnimation();
    }
    void showEvent(QShowEvent *event) override
    {
        QTextBrowser::showEvent(event);
        updateAnimation();
    }

    QVariant loadResource(int type, const QUrl &url) override
    {
        if (type != QTextDocument::ImageResource)
            return {};
        auto file = localGuide(document()->baseUrl().resolved(url));
        return file.isEmpty() ? QImage() : QImage(dataPath(file));
    }

  public:
    Reader()
    {
        setObjectName("guideText");
        setOpenLinks(false);
        setOpenExternalLinks(false);
        setAccessibleName("Текст руководства");
        connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { updateAnimation(); });
    }
    void animated(bool enabled)
    {
        animate = enabled;
        updateAnimation();
    }
    bool hasMovie() const
    {
        return std::any_of(pictures.cbegin(), pictures.cend(), [](const auto &item) { return item.movie; });
    }
    void read(const QString &path)
    {
        for (auto &item : pictures)
            delete item.movie;
        pictures.clear();
        QFile file(dataPath(path));
        if (!file.open(QFile::ReadOnly)) {
            setPlainText("Не удалось открыть встроенное руководство.\n" + file.fileName());
            return;
        }
        auto *doc = document();
        doc->setUndoRedoEnabled(false);
        doc->setDocumentMargin(18);
        doc->setBaseUrl(QUrl::fromLocalFile(QFileInfo(file).absolutePath() + "/"));
        doc->setDefaultFont(QFont("Source Sans 3", qMax(12, qApp->font().pointSize())));
        doc->setMarkdown(QString::fromUtf8(file.readAll()), QTextDocument::MarkdownDialectGitHub);
        for (auto block = doc->begin(); block.isValid(); block = block.next()) {
            QTextCursor cursor(block);
            auto fmt = block.blockFormat();
            int h = fmt.headingLevel();
            bool code = fmt.hasProperty(QTextFormat::BlockCodeLanguage) ||
                        fmt.hasProperty(QTextFormat::BlockCodeFence);
            if (code) {
                fmt.setBackground(QColor(ink.bg));
                fmt.setLeftMargin(6);
                fmt.setTextIndent(6);
            } else {
                fmt.setTopMargin(h && block.position() ? 16 : 4);
                fmt.setBottomMargin(h ? 9 : 5);
            }
            cursor.setBlockFormat(fmt);
            if (h || code) {
                QTextCharFormat style;
                style.setFontFamilies({code     ? "Source Code Pro"
                                       : h == 1 ? "Source Serif 4"
                                                : "Source Sans 3"});
                style.setFontPointSize(code ? 10 : h == 1 ? 23 : h == 2 ? 16 : 13);
                style.setForeground(QColor(h == 2 ? ink.accent : ink.fg));
                cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                cursor.mergeCharFormat(style);
            }
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                auto fragment = it.fragment();
                if (!fragment.charFormat().isImageFormat())
                    continue;
                auto image = fragment.charFormat().toImageFormat();
                auto url = doc->baseUrl().resolved(QUrl(image.name()));
                auto fileName = localGuide(url);
                if (fileName.isEmpty())
                    continue;
                const auto source = dataPath(fileName);
                auto size = QImageReader(source).size();
                if (!size.isValid())
                    continue;
                QMovie *movie = nullptr;
                const int pos = fragment.position();
                if (fileName.endsWith(".gif", Qt::CaseInsensitive)) {
                    movie = new QMovie(source, {}, this);
                    connect(movie, &QMovie::frameChanged, this, [this, url, pos, movie] {
                        document()->addResource(QTextDocument::ImageResource, url, movie->currentImage());
                        document()->markContentsDirty(pos, 1);
                    });
                }
                pictures.append({pos, size, movie});
            }
        }
        resizePictures();
        moveCursor(QTextCursor::Start);
        verticalScrollBar()->setValue(0);
        updateAnimation();
    }
};

void showImage(QWidget *parent, const QString &path)
{
    QDialog d(parent);
    d.setWindowTitle("Иллюстрация");
    auto *v = new QVBoxLayout(&d);
    auto *area = new QScrollArea;
    auto *image = label("");
    image->setPixmap(QPixmap(dataPath(path)));
    area->setWidget(image);
    area->setAlignment(Qt::AlignCenter);
    v->addWidget(area);
    d.resize(parent->size());
    d.exec();
}
} // namespace

void manual(QWidget *parent, const QString &file)
{
    QDialog d(parent);
    d.setObjectName("guide");
    d.setWindowTitle("Руководство SARH");
    d.resize(QSize(1020, 710).boundedTo(d.screen()->availableSize() - QSize(32, 64)));
    auto *outer = new QHBoxLayout(&d);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *side = new QFrame;
    side->setStyleSheet("QFrame#guideShelf, #guideShelf QListWidget {background:" + ink.bg +
                        ";} "
                        "QListWidget::item {padding:8px; border-radius:4px;} "
                        "QListWidget::item:selected {color:" +
                        ink.accent + ";background:" + ink.select + ";}");
    side->setObjectName("guideShelf");
    auto *nav = new QVBoxLayout(side);
    nav->setContentsMargins(12, 20, 12, 16);
    auto *title = label("  Справка", "heading");
    title->setFont(QFont("Source Sans 3", 16, QFont::DemiBold));
    nav->addWidget(title);
    nav->addSpacing(12);
    auto *list = new QListWidget;
    list->setObjectName("topics");
    list->setAccessibleName("Разделы руководства");
    list->setIconSize({18, 18});
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    struct Section {
        QString name, file, glyph;
    };
    const QList<Section> sections{{"Руководство", "docs/USER.md", "book"},
                                  {"Установка", "docs/INSTALL.md", "import"},
                                  {"Шрифты", "docs/FONTS.md", "h"},
                                  {"Сборка PDF", "docs/ENGINE.md", "pdf"},
                                  {"Разработка", "docs/DEVELOPER.md", "code"}};
    for (auto &topic : sections)
        new QListWidgetItem(icon(topic.glyph), topic.name, list);
    list->setFixedWidth(qMax(176, list->sizeHintForColumn(0) + 24));
    nav->addWidget(list, 1);
    auto *pause = button("", "Пауза", "Остановить или запустить анимацию в руководстве");
    pause->setObjectName("guideMotion");
    pause->setProperty("role", "outline");
    nav->addWidget(pause);
    auto *author = button("link", "@madgek", "Вопросы автору в Telegram");
    nav->addWidget(author);
    QObject::connect(author, &QPushButton::clicked, &d, [] { QDesktopServices::openUrl(QUrl(telegram)); });
    outer->addWidget(side);
    outer->addWidget(line(true));
    auto *layout = new QVBoxLayout;
    layout->setContentsMargins(10, 8, 10, 8);
    outer->addLayout(layout, 1);
    auto *tools = new QHBoxLayout;
    auto *back = button("left", "", "Назад · Alt+←");
    back->setObjectName("guideBack");
    tools->addWidget(back);
    auto *search = new QLineEdit;
    search->setPlaceholderText("Найти в разделе   ·   Ctrl+F");
    search->setClearButtonEnabled(true);
    tools->addWidget(search);
    auto *next = button("search", "", "Найти следующее · Enter");
    tools->addWidget(next);
    auto *close = button("close", "Закрыть", "Закрыть руководство · Esc");
    tools->addWidget(close);
    layout->addLayout(tools);
    layout->addWidget(line());
    auto *text = new Reader;
    layout->addWidget(text, 1);
    Preferences prefs;
    prefs.read();
    bool animated = prefs.motion;
    auto update = [&] {
        pause->setText(animated ? "Пауза анимации" : "Включить анимацию");
        pause->setVisible(text->hasMovie());
        text->animated(animated);
    };
    QObject::connect(pause, &QPushButton::clicked, &d, [&] {
        animated = !animated;
        update();
    });
    QList<QPair<QString, int>> history;
    QString current;
    auto open = [&](const QString &path, bool remember = true) {
        if (remember && !current.isEmpty() && path != current)
            history.append({current, text->verticalScrollBar()->value()});
        current = path;
        back->setEnabled(!history.isEmpty());
        QSignalBlocker b(list);
        int row = -1;
        for (int i = 0; i < sections.size(); ++i)
            if (sections[i].file == path)
                row = i;
        list->setCurrentRow(row);
        search->clear();
        text->read(path);
        update();
    };
    QObject::connect(list, &QListWidget::currentRowChanged, &d, [&](int n) {
        if (n >= 0)
            open(sections[n].file);
    });
    QObject::connect(back, &QPushButton::clicked, &d, [&] {
        if (history.isEmpty())
            return;
        auto prev = history.takeLast();
        open(prev.first, false);
        text->verticalScrollBar()->setValue(prev.second);
    });
    QObject::connect(text, &QTextBrowser::anchorClicked, &d, [&](const QUrl &target) {
        if (target.scheme() == "https") {
            QDesktopServices::openUrl(target);
            return;
        }
        const auto url = text->document()->baseUrl().resolved(target);
        auto path = localGuide(url);
        if (path.endsWith(".png") || path.endsWith(".svg"))
            showImage(&d, path);
        if (!path.isEmpty() && QFileInfo(dataPath(path)).isDir())
            QDesktopServices::openUrl(QUrl::fromLocalFile(dataPath(path)));
        if (path.endsWith(".md"))
            open(path);
        if (!target.fragment().isEmpty())
            text->scrollToAnchor(target.fragment());
    });
    QObject::connect(next, &QPushButton::clicked, &d, [&] {
        if (search->text().isEmpty())
            return;
        if (!text->find(search->text())) {
            text->moveCursor(QTextCursor::Start);
            if (!text->find(search->text()))
                QToolTip::showText(search->mapToGlobal(QPoint(0, 32)), "Нет совпадений", search);
        }
    });
    QObject::connect(search, &QLineEdit::returnPressed, next, &QPushButton::click);
    QObject::connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    new QShortcut(QKeySequence::Find, &d, [=] {
        search->setFocus();
        search->selectAll();
    });
    new QShortcut(QKeySequence("Alt+Left"), &d, [=] { back->click(); });
    open(file);
    text->setFocus();
    d.exec();
}

void aboutSarh(QWidget *parent, bool motion)
{
    QDialog d(parent);
    d.setWindowTitle("О программе");
    d.setObjectName("aboutSarh");
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(28, 24, 28, 20);
    v->setSpacing(10);
    auto *head = new QHBoxLayout;
    auto *logo = label("");
    logo->setPixmap(QIcon(dataPath("assets/sarh.svg")).pixmap(86, 86));
    head->addWidget(logo);
    head->addSpacing(10);
    auto *brand = label("SARH");
    brand->setFont(QFont("Source Sans 3", 32, QFont::Bold));
    head->addWidget(brand);
    auto *version = label(qApp->applicationVersion(), "good");
    version->setFont(QFont("Source Code Pro", 12, QFont::Medium));
    head->addWidget(version);
    head->addStretch();
    auto *replay = button("eye", "Заставка", "Посмотреть анимацию ещё раз");
    replay->setObjectName("replaySplash");
    head->addWidget(replay);
    QObject::connect(replay, &QPushButton::clicked, &d, [&] {
        auto *s = new Splash(&d);
        s->setWindowModality(Qt::WindowModal);
        QObject::connect(s, &Splash::finished, s, &QObject::deleteLater);
        s->start();
    });
    v->addLayout(head);
    auto *tagline = label("Отчёты и документация в PDF");
    tagline->setFont(QFont("Source Serif 4", 18, QFont::DemiBold));
    v->addWidget(tagline);
    auto *desc = label("Объединяет страницы Markdown, комментарии Doxygen и исходный код C++ в одном "
                       "документе. Работает локально.");
    desc->setWordWrap(true);
    v->addWidget(desc);
    v->addSpacing(8);
    v->addWidget(line());
    v->addSpacing(8);
    v->addWidget(label("Автор и главный разработчик", "muted"));
    auto *name = label("Белопольский Степан Сергеевич");
    name->setFont(QFont("Source Sans 3", 15, QFont::DemiBold));
    name->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(name);
    auto *row = new QHBoxLayout;
    row->addWidget(label("По всем вопросам"));
    auto *contact = button("link", "Telegram  @madgek", "Написать автору в Telegram", true);
    row->addWidget(contact);
    auto *copy = button("copy", "", "Скопировать @madgek");
    copy->setObjectName("copyContact");
    row->addWidget(copy);
    row->addStretch();
    v->addLayout(row);
    QObject::connect(copy, &QPushButton::clicked, &d, [=] {
        QApplication::clipboard()->setText("@madgek");
        copy->setIcon(icon("check", ink.accent));
        QTimer::singleShot(1300, copy, [copy] { copy->setIcon(icon("copy")); });
    });
    QObject::connect(contact, &QPushButton::clicked, &d, [] { QDesktopServices::openUrl(QUrl(telegram)); });
    v->addSpacing(10);
    v->addWidget(line());
    auto *bottom = new QHBoxLayout;
    bottom->addWidget(label("Код MIT   ·   Шрифты SIL OFL 1.1", "muted"));
    bottom->addStretch();
    auto *github = button("link", "GitHub", "Исходный код и новые выпуски");
    auto *close = button("", "Закрыть", "Закрыть · Esc");
    bottom->addWidget(github);
    bottom->addWidget(close);
    v->addLayout(bottom);
    QObject::connect(github, &QPushButton::clicked, &d, [] { QDesktopServices::openUrl(QUrl(repo)); });
    QObject::connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    d.resize(540, d.sizeHint().height());
    fadeIn(&d, motion);
    d.exec();
}
