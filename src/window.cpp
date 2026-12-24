#include "window.h"
#include "motion.h"
#include "guide.h"
#include "review.h"
#include "dialogs.h"
#include "export.h"
#include "storage.h"
#include "templates.h"
#include "tour.h"
#include "zipimport.h"
#include "publish.h"
#include "odtimport.h"
#include "layouttools.h"

namespace
{
class PageDelegate final : public QStyledItemDelegate
{
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &) const override
    {
        return {160, qMax(39, o.fontMetrics.height() + 16)};
    }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &idx) const override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        bool selected = o.state & QStyle::State_Selected;
        bool hidden = !idx.data(Qt::UserRole).toBool();
        QRect r = o.rect.adjusted(6, 1, -6, -1);
        p->setPen(Qt::NoPen);
        if (selected || o.state & QStyle::State_MouseOver) {
            p->setBrush(QColor(selected ? ink.select : ink.surface));
            p->drawRoundedRect(r, 4, 4);
        }
        auto f = o.font;
        QFont number("Source Code Pro", qMax(9, f.pointSize() - 1),
                     selected ? QFont::DemiBold : QFont::Normal);
        p->setFont(number);
        p->setPen(QColor(selected ? ink.accent : ink.muted));
        p->drawText(r.adjusted(10, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft,
                    QString::number(idx.row() + 1).rightJustified(2, '0'));
        f.setWeight(selected ? QFont::DemiBold : QFont::Normal);
        f.setStrikeOut(hidden);
        p->setFont(f);
        p->setPen(QColor(hidden ? ink.muted : selected ? ink.accent : ink.fg));
        r.adjust(QFontMetrics(number).horizontalAdvance("00") + 21, 0, -8, 0);
        p->drawText(r, Qt::AlignLeft | Qt::AlignVCenter,
                    QFontMetrics(f).elidedText(idx.data().toString(), Qt::ElideRight, r.width()));
        p->restore();
    }
};
QVBoxLayout *column(QWidget *w)
{
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    return v;
}
QHBoxLayout *strip(QVBoxLayout *layout, QString id = "bar", int pad = 10, int height = 44)
{
    auto *w = new QWidget;
    w->setObjectName(id);
    w->setMinimumHeight(height);
    auto *r = new QHBoxLayout(w);
    r->setContentsMargins(pad, 4, pad, 4);
    r->setSpacing(4);
    layout->addWidget(w);
    return r;
}
template <class F>
QPushButton *tool(QBoxLayout *row, QString id, QString glyph, QString text, QString hint, F click,
                  bool primary = false)
{
    auto *b = button(glyph, text, hint, primary);
    b->setObjectName(id);
    row->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, b, click);
    return b;
}
void separator(QHBoxLayout *row)
{
    auto *s = line(true);
    s->setFixedHeight(19);
    row->addSpacing(4);
    row->addWidget(s);
    row->addSpacing(4);
}
void showMenu(QMenu &menu, QWidget *button)
{
    menu.exec(button->mapToGlobal(QPoint(0, button->height() + 2)));
}
QString newId()
{
    return "page_" + QUuid::createUuid().toString(QUuid::Id128).left(8);
}
QString withSuffix(QString path, QString suffix)
{
    if (path.isEmpty() || path.endsWith(suffix, Qt::CaseInsensitive))
        return path;
    path += suffix;
    if (QFileInfo::exists(path) &&
        QMessageBox::question(nullptr, "Файл уже есть", "Заменить файл?\n" + path) != QMessageBox::Yes)
        return {};
    return path;
}
} // namespace
Window::Window(const QString &initial)
{
    prefs.read();
    setTheme(prefs);
    setAcceptDrops(true);
    setMinimumSize(820, 500);
    resize(1320, 800);
    auto *root = new QWidget;
    setCentralWidget(root);
    auto *v = column(root);
    topBar(v);
    v->addWidget(line());
    split = new QSplitter;
    split->setHandleWidth(1);
    split->setChildrenCollapsible(false);
    v->addWidget(split, 1);
    sidebar();
    workArea();
    v->addWidget(line());
    status(v);
    split->setSizes({276, 544, 516});
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setStretchFactor(2, 1);
    QSettings s(configPath(), QSettings::IniFormat);
    restoreGeometry(s.value("window/geometry").toByteArray());
    connect(split, &QSplitter::splitterMoved, this, [this] { previewTimer.start(); });
    split->restoreState(s.value("window/split").toByteArray());
    apply();
    prefs.save();
    previewTimer.setSingleShot(true);
    previewTimer.setInterval(145);
    connect(&previewTimer, &QTimer::timeout, this, [this] { render(); });
    infoTimer.setSingleShot(true);
    infoTimer.setInterval(200);
    connect(&infoTimer, &QTimer::timeout, this, &Window::info);
    shortcut(QKeySequence::Open, [this] {
        auto f = QFileDialog::getOpenFileName(this, "Открыть проект", {}, "Проект SARH (*.sarh)");
        if (!f.isEmpty())
            openPath(f);
    });
    shortcut(QKeySequence::Save, [this] { save(); });
    shortcut(QKeySequence::SaveAs, [this] { save(true); });
    shortcut(QKeySequence::New, [this] { add(); });
    shortcut(QKeySequence::Find, [this] { toggleFind(); });
    shortcut(QKeySequence::Bold, [this] { editor->insertMarkup("bold"); });
    shortcut(QKeySequence::Italic, [this] { editor->insertMarkup("italic"); });
    shortcut(QKeySequence("Ctrl+Return"), [this] { build(); });
    shortcut(QKeySequence("Ctrl+Shift+V"), [this] { view->click(); });
    shortcut(QKeySequence("Ctrl+1"), [this] { navigation->click(); });
    shortcut(QKeySequence("Ctrl+,"), [this] { preferences(); });
    shortcut(QKeySequence("Ctrl+Alt+P"), [this] { settings(0); });
    shortcut(QKeySequence("Ctrl+Shift+P"), [this] { previewPdf(this, project); });
    shortcut(QKeySequence("F7"), [this] { review(); });
    shortcut(QKeySequence("F1"), [this] { manual(this); });
    shortcut(QKeySequence("Ctrl+Shift+E"), [this] { exclude(); });
    shortcut(QKeySequence("Ctrl+Shift+Delete"), [this] { remove(); });
    shortcut(QKeySequence("Ctrl+Shift+T"), [this] { findChild<QPushButton *>("writeText")->click(); });
    shortcut(QKeySequence("F2"), [this] { rename(); });
    shortcut(QKeySequence("Alt+Up"), [this] { shift(-1); });
    shortcut(QKeySequence("Alt+Down"), [this] { shift(1); });
    shortcut(QKeySequence("Escape"), [this] {
        searchPanel->hide();
        editor->setFocus();
    });
    project.pdf = defaultPdf();
    project.pages = templatePages(0);
    refresh();
    editor->setFocus();
    if (!initial.isEmpty())
        openPath(initial);
    else {
        const auto last = s.value("window/last").toString();
        if (QFileInfo(last).isFile())
            openPath(last);
    }
    if (!s.value("tour/completed", false).toBool())
        QTimer::singleShot(180, this, &Window::showTour);
}
void Window::shortcut(const QKeySequence &seq, std::function<void()> action)
{
    auto *s = new QShortcut(seq, this);
    connect(s, &QShortcut::activated, this, std::move(action));
}
void Window::topBar(QVBoxLayout *v)
{
    auto *r = strip(v, "top", 14, 60);
    auto *logo = label("");
    logo->setPixmap(QIcon(dataPath("assets/sarh.svg")).pixmap(34, 34));
    r->addWidget(logo);
    auto *brand = label("SARH");
    brand->setFont(QFont("Source Sans 3", 16, QFont::Bold));
    r->addWidget(brand);
    r->addSpacing(14);
    navigation = tool(r, "navigation", "side", "", "Скрыть или показать страницы · Ctrl+1",
                      [this] { panel->setVisible(panel->isHidden()); });
    tool(r, "open", "open", "Открыть  ▾", "Проект, исходники или пример", [this] { openMenu(); });
    tool(r, "save", "save", "", "Сохранить проект · Ctrl+S", [this] { save(); });
    r->addStretch();
    bookName = new ProjectButton;
    bookName->setMaximumWidth(360);
    r->addWidget(bookName);
    connect(bookName, &QPushButton::clicked, this, [this] { settings(0); });
    r->addStretch();
    tool(r, "help", "help", "", "Инструкция и подсказки · F1", [this] { helpMenu(); });
    tool(r, "preferences", "gear", "", "Настройки приложения · Ctrl+,", [this] { preferences(); });
    tool(r, "settings", "settings", "Проект", "Титул, PDF и код · Ctrl+Alt+P", [this] { settings(0); });
    r->addSpacing(4);
    auto *buildButton = new BuildButton;
    r->addWidget(buildButton);
    connect(buildButton, &QPushButton::clicked, this, &Window::build);
}
void Window::sidebar()
{
    panel = new QWidget;
    panel->setObjectName("side");
    panel->setMinimumWidth(204);
    panel->setMaximumWidth(440);
    split->addWidget(panel);
    auto *v = column(panel);
    auto *header = strip(v, "side", 14, 47);
    header->addWidget(label("Страницы", "heading"));
    header->addStretch();
    tool(header, "import", "import", "", "Импортировать MD, ZIP или текст ODT", [this] {
        import(QFileDialog::getOpenFileNames(
            this, "Страницы Markdown, ZIP или текст Writer", project.root,
            "Страницы и архивы (*.md *.markdown *.MD *.zip *.ZIP *.odt *.ODT)"));
    });
    tool(header, "add", "plus", "", "Добавить страницу · Ctrl+N", [this] { add(); });
    v->addWidget(line());
    pages = new QListWidget;
    pages->setObjectName("pages");
    pages->setItemDelegate(new PageDelegate(pages));
    pages->setAccessibleName("Порядок страниц");
    pages->setMouseTracking(true);
    pages->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    pages->setDragDropMode(QAbstractItemView::InternalMove);
    pages->setDefaultDropAction(Qt::MoveAction);
    pages->setContextMenuPolicy(Qt::CustomContextMenu);
    v->addSpacing(6);
    v->addWidget(pages, 1);
    connect(pages, &QListWidget::currentRowChanged, this, [this](int n) {
        if (!refreshing)
            select(n);
    });
    connect(pages, &QListWidget::customContextMenuRequested, this, &Window::pageMenu);
    connect(pages, &QListWidget::itemDoubleClicked, this, [this] { rename(); });
    connect(pages->model(), &QAbstractItemModel::rowsAboutToBeMoved, this, [this] { refreshing = true; });
    connect(pages->model(), &QAbstractItemModel::rowsMoved, this,
            [this](const QModelIndex &, int from, int, const QModelIndex &, int to) {
                int target = from < to ? to - 1 : to;
                project.pages.move(from, target);
                refreshing = false;
                select(target);
                dirty();
            });
    auto *quick = new QWidget(pages->viewport());
    quick->setObjectName("quickActions");
    quick->setAttribute(Qt::WA_StyledBackground);
    auto *actions = new QHBoxLayout(quick);
    actions->setContentsMargins(2, 0, 2, 0);
    actions->setSpacing(1);
    auto action = [&](const QString &id, const QString &key, const QString &title, void (Window::*fn)()) {
        auto *b = tool(actions, id, key, "", title, [this, quick, fn] {
            auto idx = pages->indexAt(quick->geometry().center());
            quick->hide();
            if (!idx.isValid())
                return;
            pages->setCurrentRow(idx.row());
            (this->*fn)();
        });
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };
    action("quickRename", "edit", "Переименовать · F2", &Window::rename);
    auto *eye = action("quickExclude", "eye", "Исключить из PDF · Ctrl+Shift+E", &Window::exclude);
    action("quickDelete", "trash", "Удалить из проекта · Ctrl+Shift+Del", &Window::remove);
    quick->hide();
    connect(pages, &QAbstractItemView::entered, quick, [this, quick, eye](const QModelIndex &idx) {
        auto r = pages->visualRect(idx);
        if (!idx.isValid() || pages->viewport()->width() < 220 ||
            QApplication::mouseButtons() != Qt::NoButton) {
            quick->hide();
            return;
        }
        quick->setStyleSheet("QWidget#quickActions{background:" + ink.surface + ";border:1px solid " +
                             ink.line + ";border-radius:5px;}");
        quick->adjustSize();
        quick->move(r.right() - quick->width() - 7, r.center().y() - quick->height() / 2);
        eye->setToolTip(idx.data(Qt::UserRole).toBool() ? "Исключить из PDF · Ctrl+Shift+E"
                                                        : "Вернуть в PDF · Ctrl+Shift+E");
        quick->show();
    });
    connect(pages, &QAbstractItemView::viewportEntered, quick, &QWidget::hide);
    connect(pages->verticalScrollBar(), &QScrollBar::valueChanged, quick, &QWidget::hide);
    connect(pages->model(), &QAbstractItemModel::modelAboutToBeReset, quick, &QWidget::hide);
    pages->viewport()->installEventFilter(this);
    auto *items = strip(v, "pageTools", 8);
    pageTools = items->parentWidget();
    items->addStretch();
    tool(items, "up", "up", "", "Поднять · Alt+↑", [this] { shift(-1); });
    tool(items, "down", "down", "", "Опустить · Alt+↓", [this] { shift(1); });
    tool(items, "rename", "edit", "", "Переименовать · F2", [this] { rename(); });
    tool(items, "exclude", "eye", "", "Исключить из PDF или вернуть · Ctrl+Shift+E", [this] { exclude(); });
    tool(items, "delete", "trash", "", "Удалить страницу · Ctrl+Shift+Del", [this] { remove(); });
    items->addStretch();
    v->addWidget(line());
    auto *bottom = strip(v, "side", 8, 53);
    auto *presets = tool(bottom, "templates", "book", "Шаблоны страниц", "Выбрать структуру отчёта",
                         [this] { templates(); });
    presets->setProperty("role", "outline");
}
bool Window::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == pages->viewport() && (event->type() == QEvent::Leave || event->type() == QEvent::Resize ||
                                         event->type() == QEvent::MouseButtonPress))
        pages->viewport()->findChild<QWidget *>("quickActions")->hide();
    return QMainWindow::eventFilter(watched, event);
}
void Window::workArea()
{
    auto *area = new QWidget;
    area->setObjectName("area");
    area->setMinimumWidth(320);
    split->addWidget(area);
    auto *v = column(area);
    auto *r = strip(v, "bar", 12, 47);
    auto *md = label("MD", "good");
    md->setFont(QFont("Source Code Pro", 10, QFont::Bold));
    r->addWidget(md);
    r->addSpacing(4);
    file = label("", "heading");
    file->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    r->addWidget(file, 1);
    tool(r, "writeText", "edit", "Текст", "Редактировать без разметки · Ctrl+Shift+T", [this] {
        QString output;
        if (row < 0 || !writePage(this, project.pages[row], project.pdf, output))
            return;
        auto cursor = editor->textCursor();
        cursor.select(QTextCursor::Document);
        cursor.insertText(output);
        editor->moveCursor(QTextCursor::Start);
        editor->setFocus();
    });
    tool(r, "search", "search", "", "Найти на странице · Ctrl+F", [this] { toggleFind(); });
    view = tool(r, "preview", "doc", "Просмотр", "Показать или скрыть лист · Ctrl+Shift+V", [this] {
        prefs.preview = view->isChecked();
        paper->setVisible(prefs.preview);
        if (prefs.preview) {
            render();
            fadeIn(paper, prefs.motion);
        }
    });
    view->setCheckable(true);
    v->addWidget(line());
    auto *fmt = strip(v, "format", 8, 42);
    format = fmt->parentWidget();
    fmt->setSpacing(1);
    for (auto pair : QList<QPair<QString, QString>>{{"h", "Подзаголовок"},
                                                    {"bold", "Полужирный · Ctrl+B"},
                                                    {"italic", "Курсив · Ctrl+I"},
                                                    {"list", "Маркированный список"},
                                                    {"code", "Блок кода C++"},
                                                    {"link", "Ссылка"},
                                                    {"table", "Таблица"}}) {
        tool(fmt, pair.first, pair.first, "", pair.second,
             [this, pair] { editor->insertMarkup(pair.first); });
    }
    tool(fmt, "picture", "picture", "", "Вставить изображение", [this] {
        auto f = QFileDialog::getOpenFileName(this, "Изображение", project.root,
                                              "Изображение (*.png *.jpg *.jpeg *.bmp *.webp)");
        if (f.isEmpty() || row < 0)
            return;
        auto base = project.pages[row].baseDir;
        QString image =
            base.isEmpty()
                ? QUrl::fromLocalFile(f).toString(QUrl::FullyEncoded)
                : QString::fromLatin1(QUrl::toPercentEncoding(QDir(base).relativeFilePath(f), "/"));
        image.replace("(", "%28").replace(")", "%29");
        editor->insertPlainText("\n![Иллюстрация](" + image + ")\n");
    });
    fmt->addStretch();
    auto *search = strip(v, "searchPanel", 8);
    searchPanel = search->parentWidget();
    searchPanel->hide();
    query = new QLineEdit;
    query->setPlaceholderText("Найти на странице");
    search->addWidget(query);
    connect(query, &QLineEdit::returnPressed, this, [this] { find(false); });
    tool(search, "prev", "up", "", "Предыдущее совпадение", [this] { find(true); });
    tool(search, "next", "down", "", "Следующее совпадение", [this] { find(false); });
    tool(search, "close", "close", "", "Закрыть · Esc", [this] { toggleFind(); });
    v->addWidget(line());
    editor = new Editor;
    editor->setAcceptDrops(false);
    v->addWidget(editor, 1);
    connect(editor, &Editor::textChanged, this, [this] {
        if (refreshing || row < 0)
            return;
        Page &p = project.pages[row];
        auto value = editor->toPlainText();
        if (value == p.markdown)
            return;
        p.markdown = value;
        auto title = pageTitle(p.markdown, p.title);
        if (title != p.title) {
            p.title = title;
            pages->item(row)->setText(title);
            pages->item(row)->setToolTip(title);
        }
        dirty();
        previewTimer.start();
        infoTimer.start();
    });
    connect(editor, &Editor::cursorPositionChanged, this, &Window::info);
    paper = new QWidget;
    paper->setObjectName("canvas");
    paper->setMinimumWidth(255);
    split->addWidget(paper);
    auto *right = column(paper);
    auto *tools = strip(right, "bar", 12, 47);
    auto *previewLabel = label("Предпросмотр", "heading");
    previewLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    tools->addWidget(previewLabel, 1);
    tool(tools, "proof", "pdf", "", "Пробный PDF без сохранения · Ctrl+Shift+P",
         [this] { previewPdf(this, project); });
    auto scale = [this](int n) {
        prefs.zoom = qBound(70, prefs.zoom + n, 180);
        render();
    };
    tool(tools, "zoomOut", "minus", "", "Уменьшить", [scale] { scale(-10); });
    zoom = label("100%", "muted");
    tools->addWidget(zoom);
    tool(tools, "zoomIn", "plus", "", "Увеличить", [scale] { scale(10); });
    right->addWidget(line());
    auto *margins = new QHBoxLayout;
    margins->setContentsMargins(16, 16, 16, 16);
    auto *sheet = new QFrame;
    sheet->setObjectName("sheet");
    auto *inside = new QVBoxLayout(sheet);
    inside->setContentsMargins(24, 22, 24, 16);
    auto *running = new QHBoxLayout;
    folio = label("", "paperTitle");
    chapter = label("", "paperTitle");
    chapter->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    folio->setFont(QFont("Source Code Pro", 9));
    chapter->setFont(QFont("Source Sans 3", 10, QFont::DemiBold));
    running->addWidget(chapter, 1);
    running->addWidget(folio);
    inside->addLayout(running);
    auto *rule = line();
    rule->setStyleSheet("background:#AEBBB7;");
    inside->addWidget(rule);
    inside->addSpacing(10);
    preview = new Preview;
    inside->addWidget(preview, 1);
    margins->addWidget(sheet);
    right->addLayout(margins, 1);
    connect(preview, &Preview::anchorClicked, this, [this](const QUrl &url) {
        for (int i = 0; i < project.pages.size(); ++i) {
            const auto &p = project.pages[i];
            if ((!url.fragment().isEmpty() && url.fragment() == pageId(p)) ||
                (url.fragment().isEmpty() && url.fileName() == p.fileName)) {
                pages->setCurrentRow(i);
                return;
            }
        }
        if (url.scheme() == "https" || url.scheme() == "http")
            QDesktopServices::openUrl(url);
        else if (!url.fragment().isEmpty())
            preview->scrollToAnchor(url.fragment());
    });
    connect(editor->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        if (!prefs.sync || refreshing)
            return;
        auto *bar = preview->verticalScrollBar();
        bar->setValue(
            qRound(double(value) * bar->maximum() / qMax(1, editor->verticalScrollBar()->maximum())));
    });
}
void Window::status(QVBoxLayout *v)
{
    auto *r = strip(v, "status", 12, 32);
    r->setContentsMargins(12, 1, 12, 1);
    tool(r, "system", "tools", "Система", "Проверить компоненты и получить команды установки",
         [this] { preferences(2); });
    tool(r, "review", "check", "Проверка", "Найти недостающие рисунки, битые ссылки и ошибки разметки · F7",
         [this] { review(); });
    separator(r);
    saved = label("", "muted");
    r->addWidget(saved);
    r->addStretch();
    credit = tool(
        r, "contact", "", "@madgek",
        "Автор и главный разработчик — Белопольский Степан Сергеевич. По всем вопросам в Telegram @madgek",
        [] { QDesktopServices::openUrl(QUrl("https://t.me/madgek")); });
    credit->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    r->setStretchFactor(credit, 6);
    r->addStretch();
    summary = label("", "muted");
    r->addWidget(summary);
    separator(r);
    pos = label("", "muted");
    r->addWidget(pos);
}

void Window::apply()
{
    static_cast<ProjectButton *>(bookName)->setMotion(prefs.motion);
    findChild<BuildButton *>()->setMotion(prefs.motion);
    credit->setStyleSheet(QString("QPushButton {color:%1; font-size:%2pt; padding: 1px 3px;} "
                                  "QPushButton:hover {color:%3; text-decoration:underline;}")
                              .arg(ink.muted)
                              .arg(qMax(9, prefs.size - 1))
                              .arg(ink.accent));
    editor->apply(prefs);
    view->setChecked(prefs.preview);
    paper->setVisible(prefs.preview);
    preview->setFont(QFont(project.pdf.serif, project.pdf.bodySize));
    pages->setFont(QFont(prefs.family, prefs.size));
    pages->viewport()->update();
}
void Window::refresh(int n)
{
    refreshing = true;
    pages->clear();
    for (const Page &p : std::as_const(project.pages)) {
        auto *item = new QListWidgetItem(p.title, pages);
        item->setData(Qt::UserRole, p.enabled);
        item->setToolTip(p.title + (p.enabled ? "" : "\nИсключена из PDF"));
    }
    pages->setCurrentRow(qMin(n, int(project.pages.size()) - 1));
    refreshing = false;
    select(pages->currentRow());
    updateTitle();
}
void Window::select(int n)
{
    if (n >= project.pages.size())
        return;
    refreshing = true;
    row = n;
    pageTools->setEnabled(n >= 0);
    findChild<QPushButton *>("writeText")->setEnabled(n >= 0);
    format->setEnabled(n >= 0);
    editor->setReadOnly(n < 0);
    if (n < 0) {
        file->setText("Нет страниц");
        editor->clear();
        editor->setPlaceholderText("Нажмите + или импортируйте страницы Markdown.");
    } else {
        const Page &p = project.pages[n];
        file->setText(p.fileName);
        file->setToolTip(p.fileName);
        editor->setPlaceholderText("Напишите текст страницы…");
        editor->setPlainText(p.markdown);
        editor->moveCursor(QTextCursor::Start);
        findChild<QPushButton *>("up")->setEnabled(n > 0);
        findChild<QPushButton *>("down")->setEnabled(n + 1 < project.pages.size());
        auto *toggle = findChild<QPushButton *>("exclude");
        toggle->setCheckable(true);
        toggle->setChecked(!p.enabled);
        toggle->setToolTip((p.enabled ? QString("Исключить из PDF") : QString("Вернуть в PDF")) +
                           " · Ctrl+Shift+E");
    }
    refreshing = false;
    info();
    render(true);
}
void Window::render(bool reset)
{
    if (!prefs.preview || !preview)
        return;
    zoom->setText(QString::number(prefs.zoom) + "%");
    if (row < 0) {
        preview->clear();
        chapter->clear();
        folio->clear();
        return;
    }
    auto p = project.pages[row];
    if (p.baseDir.isEmpty())
        p.baseDir = project.root;
    folio->setText(
        p.enabled
            ? QString("%1 / %2").arg(row + 1, 2, 10, QChar('0')).arg(project.pages.size(), 2, 10, QChar('0'))
            : "Вне PDF");
    chapter->setText(
        chapter->fontMetrics().elidedText(project.pdf.title, Qt::ElideRight, qMax(100, chapter->width())));
    chapter->setToolTip(project.pdf.title);
    preview->render(p, project.pdf, prefs.zoom, reset);
}
void Window::info()
{
    if (!pos || refreshing)
        return;
    auto c = editor->textCursor();
    pos->setText(QString("Стр. %1   Стлб. %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1));
    summary->setText(QString("В PDF %1 из %2    ·    %3 знаков")
                         .arg(std::count_if(project.pages.cbegin(), project.pages.cend(),
                                            [](const Page &p) { return p.enabled; }))
                         .arg(project.pages.size())
                         .arg(qMax(0, editor->document()->characterCount() - 1)));
}
void Window::dirty()
{
    if (!modified) {
        modified = true;
        updateTitle();
    }
}
void Window::updateTitle()
{
    auto title = project.pdf.title;
    setWindowTitle((modified ? "* " : "") + title + " — SARH");
    auto *buildButton = findChild<BuildButton *>();
    buildButton->setText(project.pdf.office ? "Собрать отчёт" : "Собрать PDF");
    buildButton->setToolTip((separateApi(project) ? QString("ODT, PDF и отдельная документация кода")
                             : project.pdf.office ? QString("ODT и PDF")
                                                  : QString("Единый PDF")) +
                            " · Ctrl+Enter");
    bookName->setText(title);
    bookName->setAccessibleName("Титульный лист. " + title);
    const QString full = "Белопольский Степан Сергеевич   ·   @madgek";
    credit->setText(credit->fontMetrics().horizontalAdvance(full) + 18 <= credit->width()       ? full
                    : credit->width() > credit->fontMetrics().horizontalAdvance("@madgek") + 12 ? "@madgek"
                                                                                                : "");
    bookName->setToolTip(title + "\nИзменить титульный лист");
    saved->setText(modified ? "Есть изменения" : path.isEmpty() ? "Новый проект" : "Сохранено");
    saved->setToolTip(path);
}
bool Window::settings(int tab)
{
    auto old = project.pdf;
    auto root = project.root;
    if (!projectDialog(this, project, tab))
        return false;
    if (pdfJson(old) != pdfJson(project.pdf) || root != project.root)
        dirty();
    preview->setFont(QFont(project.pdf.serif, project.pdf.bodySize));
    updateTitle();
    render();
    return true;
}
void Window::preferences(int tab)
{
    bool reset = false;
    if (!preferencesDialog(this, project, prefs, tab, &reset))
        return;
    refreshing = true;
    setTheme(prefs);
    if (reset) {
        showNormal();
        resize(QSize(1320, 800).boundedTo(screen()->availableSize() - QSize(30, 80)));
        panel->show();
        split->setSizes({276, 544, 516});
    }
    apply();
    refreshing = false;
    updateTitle();
    render();
}
void Window::review()
{
    const auto result = reviewDialog(this, project);
    if (result.page >= 0) {
        pages->setCurrentRow(result.page);
        auto block = editor->document()->findBlockByNumber(result.line - 1);
        if (block.isValid()) {
            QTextCursor cursor(block);
            cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            editor->setTextCursor(cursor);
            editor->centerCursor();
        }
        editor->setFocus();
    } else if (result.tab >= 0) {
        settings(result.tab);
    }
}
void Window::add()
{
    bool ok;
    auto name = QInputDialog::getText(this, "Новая страница", "Название главы", QLineEdit::Normal,
                                      "Новая страница", &ok)
                    .trimmed();
    if (!ok || name.isEmpty())
        return;
    auto id = newId();
    int next = row + 1;
    project.pages.insert(next, {name, "# " + name + " {#" + id + "}\n\n", id + ".md", project.root});
    dirty();
    refresh(next);
    editor->moveCursor(QTextCursor::End);
    editor->setFocus();
}
void Window::remove()
{
    if (row < 0)
        return;
    if (QMessageBox::question(
            this, "Удаление страницы",
            "Удалить из проекта «" + project.pages[row].title + "»?\nИсходный файл останется на диске.",
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
        return;
    project.pages.removeAt(row);
    dirty();
    refresh(row);
}
void Window::rename()
{
    if (row < 0)
        return;
    auto &p = project.pages[row];
    bool ok;
    auto name =
        QInputDialog::getText(this, "Переименовать", "Название главы", QLineEdit::Normal, p.title, &ok)
            .trimmed();
    if (!ok || name.isEmpty() || name == p.title)
        return;
    renamePage(p, name);
    dirty();
    refresh(row);
}
void Window::shift(int offset)
{
    int n = row + offset;
    if (row < 0 || n < 0 || n >= project.pages.size())
        return;
    project.pages.move(row, n);
    dirty();
    refresh(n);
}
void Window::exclude()
{
    if (row < 0)
        return;
    auto &p = project.pages[row];
    p.enabled = !p.enabled;
    dirty();
    refresh(row);
}
void Window::duplicate()
{
    if (row < 0)
        return;
    Page p = project.pages[row];
    QString id = newId();
    p.fileName = id + ".md";
    p.title += " (копия)";
    p.markdown.remove(QRegularExpression(R"(^\s*(#\s+|[\\@](mainpage|page)\s+)[^\n]*\n?)"));
    p.markdown.prepend("# " + p.title + " {#" + id + "}\n\n");
    project.pages.insert(row + 1, p);
    dirty();
    refresh(row + 1);
}
void Window::pageMenu(QPoint position)
{
    auto *item = pages->itemAt(position);
    if (!item)
        return;
    pages->setCurrentItem(item);
    QMenu menu(this);
    menu.addAction("Переименовать", this, &Window::rename);
    menu.addAction("Создать копию", this, &Window::duplicate);
    menu.addAction("Переместить вверх", this, [this] { shift(-1); })->setEnabled(row > 0);
    menu.addAction("Переместить вниз", this, [this] { shift(1); })
        ->setEnabled(row + 1 < project.pages.size());
    menu.addAction(project.pages[row].enabled ? "Исключить из PDF" : "Вернуть в PDF", this, &Window::exclude);
    menu.addSeparator();
    menu.addAction("Удалить", this, &Window::remove);
    menu.exec(pages->viewport()->mapToGlobal(position));
}
void Window::templates()
{
    QMenu menu(this);
    auto names = templateNames();
    for (int n = 0; n < names.size(); ++n) {
        auto pagesToAdd = templatePages(n);
        menu.addAction(names[n] + "  ·  " + QString::number(pagesToAdd.size()), this, [this, pagesToAdd, n] {
            if (attachPages(pagesToAdd) && n != 3) {
                if (n == 4 || n == 5) {
                    applyPreset(project.pdf, n == 5);
                    updateTitle();
                    render();
                    return;
                }
                project.pdf.coverStyle = n ? "project" : "lab";
                if (project.pdf.report == "КУРСОВОЙ ПРОЕКТ" || project.pdf.report == PdfOptions().report)
                    project.pdf.report = n ? "КУРСОВОЙ ПРОЕКТ" : PdfOptions().report;
            }
        });
    }
    QDir personal(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/templates");
    menu.addSeparator();
    const auto files = personal.entryInfoList({"*.sarh"}, QDir::Files | QDir::NoSymLinks, QDir::Name);
    if (!files.isEmpty()) {
        auto *own = menu.addMenu("Мои шаблоны");
        auto *erase = menu.addMenu("Удалить шаблон…");
        for (const auto &file : files) {
            const auto title = file.completeBaseName();
            own->addAction(title, this, [this, file] {
                Project preset;
                const auto error = loadProject(preset, file.absoluteFilePath());
                if (!error.isEmpty()) {
                    warn(error);
                    return;
                }
                attachPages(preset.pages);
            });
            erase->addAction(title, this, [this, file, title] {
                if (QMessageBox::question(this, "Шаблоны", "Удалить шаблон «" + title + "»?",
                                          QMessageBox::Yes | QMessageBox::Cancel,
                                          QMessageBox::Cancel) == QMessageBox::Yes)
                    if (!QFile::remove(file.absoluteFilePath()))
                        warn("Не удалось удалить шаблон.");
            });
        }
    }
    menu.addAction("Сохранить страницы как шаблон…", this,
                   [this, personal] {
                       bool ok;
                       auto name = QInputDialog::getText(this, "Мои шаблоны", "Название набора страниц",
                                                         QLineEdit::Normal, project.pdf.title, &ok)
                                       .trimmed();
                       if (!ok || name.isEmpty())
                           return;
                       if (name.size() > 100 || name.startsWith('.') || name.contains('/') ||
                           name.contains(QChar::Null)) {
                           warn("Для названия выберите до 100 символов без косой черты и точки в начале.");
                           return;
                       }
                       if (!QDir().mkpath(personal.absolutePath())) {
                           warn("Нет доступа к папке шаблонов.");
                           return;
                       }
                       auto dest = personal.filePath(name + ".sarh");
                       if (QFileInfo::exists(dest) &&
                           QMessageBox::question(this, "Мои шаблоны", "Заменить шаблон «" + name + "»?",
                                                 QMessageBox::Yes | QMessageBox::Cancel,
                                                 QMessageBox::Cancel) != QMessageBox::Yes)
                           return;
                       Project preset;
                       preset.pages = project.pages;
                       auto error = saveProject(preset, dest);
                       if (!error.isEmpty())
                           warn(error);
                       else
                           QToolTip::showText(panel->mapToGlobal(QPoint(10, panel->height() - 50)),
                                              "Шаблон сохранён", panel);
                   })
        ->setEnabled(!project.pages.isEmpty());
    showMenu(menu, findChild<QPushButton *>("templates"));
}
bool Window::attachPages(const QList<Page> &items)
{
    if (items.isEmpty())
        return false;
    bool replace = project.pages.isEmpty();
    if (!replace) {
        QMessageBox m(QMessageBox::Question, "Страницы",
                      "Как добавить страницы? Всего выбрано " + QString::number(items.size()) + ".",
                      QMessageBox::NoButton, this);
        m.setInformativeText(
            "Замена удалит текущие страницы из проекта. Файлы на диске останутся без изменений.");
        auto *append = m.addButton("Добавить в конец", QMessageBox::AcceptRole);
        auto *instead = m.addButton("Заменить", QMessageBox::DestructiveRole);
        m.addButton(QMessageBox::Cancel);
        m.exec();
        if (m.clickedButton() != append && m.clickedButton() != instead)
            return false;
        replace = m.clickedButton() == instead;
    }
    if (replace)
        project.pages.clear();
    int next = project.pages.size();
    project.pages.append(items);
    dirty();
    refresh(next);
    return replace;
}
void Window::import(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    QList<Page> added;
    QStringList md;
    QString err;
    for (const QString &f : paths) {
        if (f.endsWith(".odt", Qt::CaseInsensitive)) {
            err = importOdt(added, f);
            if (!err.isEmpty()) {
                warn(err);
                return;
            }
        } else if (f.endsWith(".zip", Qt::CaseInsensitive)) {
            QApplication::setOverrideCursor(Qt::WaitCursor);
            auto files = importZip(f, &err);
            QApplication::restoreOverrideCursor();
            if (!err.isEmpty()) {
                warn(err);
                return;
            }
            md.append(files);
        } else
            md << f;
    }
    err = importMarkdown(added, md);
    if (!err.isEmpty())
        warn(err);
    else if (attachPages(added)) {
        if (paths.size() == 1 && paths.first().endsWith(".odt", Qt::CaseInsensitive)) {
            if (!project.pdf.office)
                applyPreset(project.pdf, false);
            project.pdf.cover = false;
            project.pdf.toc = false;
            project.pdf.title = QFileInfo(paths.first()).completeBaseName();
            updateTitle();
            render();
        }
        for (const auto &item : std::as_const(added)) {
            QString logo = QDir(item.baseDir).absoluteFilePath("../pic/logo.png");
            if (project.pdf.logo.isEmpty() && QFile::exists(logo)) {
                project.pdf.logo = QDir::cleanPath(logo);
                break;
            }
        }
    }
}
void Window::openMenu()
{
    QMenu menu(this);
    menu.addAction(icon("open"), "Папка с исходниками…", this, [this] {
        auto dir = QFileDialog::getExistingDirectory(this, "Корень проекта C++", project.root);
        if (!dir.isEmpty())
            openPath(dir);
    });
    menu.addAction(icon("file"), "Открыть .sarh…    Ctrl+O", this, [this] {
        auto f = QFileDialog::getOpenFileName(this, "Открыть проект", {}, "Проект SARH (*.sarh)");
        if (!f.isEmpty())
            openPath(f);
    });
    menu.addAction(icon("book"), "Новый отчёт Writer…", this, [this] {
        if (!confirm())
            return;
        Project next;
        next.pdf = defaultPdf();
        applyPreset(next.pdf, false);
        next.pages = templatePages(4);
        if (!projectDialog(this, next, 4))
            return;
        project = next;
        path.clear();
        modified = true;
        refresh();
    });
    menu.addAction("Новый проект", this, [this] {
        if (!confirm())
            return;
        project = {};
        project.pdf = defaultPdf();
        project.pages = templatePages(0);
        path.clear();
        modified = false;
        refresh();
    });
    menu.addAction("Открыть пример C++", this, [this] { openPath(dataPath("examples/calculator")); });
    menu.addSeparator();
    menu.addAction("Импорт MD / ZIP / текста ODT…", this,
                   [this] { findChild<QPushButton *>("import")->click(); });
    menu.addAction("Вставить листинги из файлов…", this, [this] {
        if (row < 0) {
            warn("Сначала выберите страницу для листинга.");
            return;
        }
        auto list = QFileDialog::getOpenFileNames(
            this, "Листинги для текущей страницы", project.root,
            "Исходники (*.cpp *.cc *.c *.h *.hpp *.qml *.ui *.qrc *.txt *.cmake *.py *.sh);;Все файлы (*)");
        if (list.isEmpty())
            return;
        QString insert;
        int n = 0;
        QRegularExpression listing(R"((?:^|\n)Листинг\s+(\d+)\s*—)");
        for (const auto &page : std::as_const(project.pages)) {
            auto it = listing.globalMatch(page.markdown);
            while (it.hasNext())
                n = qMax(n, it.next().captured(1).toInt());
        }
        for (auto file : list) {
            QFile f(file);
            if (!f.open(QIODevice::ReadOnly) || f.size() > 1024 * 1024 || insert.size() > 4000000) {
                warn("Выберите текстовые файлы до 1 МБ каждый и до 4 МБ за один раз.");
                return;
            }
            auto bytes = f.readAll();
            auto code = QString::fromUtf8(bytes);
            if (bytes.contains(char(0)) || code.toUtf8() != bytes || code.contains("```")) {
                warn("Для листинга нужен текст UTF-8 без тройных обратных кавычек.");
                return;
            }
            auto ext = QFileInfo(file).suffix().toLower();
            if (ext == "h" || ext == "hpp" || ext == "cc")
                ext = "cpp";
            if (QFileInfo(file).fileName() == "CMakeLists.txt")
                ext = "cmake";
            insert +=
                QString("\n\nЛистинг %1 — %2\n\n```%3\n").arg(++n).arg(QFileInfo(file).fileName(), ext) +
                code + (code.endsWith('\n') ? "" : "\n") + "```\n\n";
        }
        editor->insertPlainText(insert);
    });
    menu.addAction("Шаблон CMake…", this, [this] { cmakeDialog(this); });
    menu.addAction("Выгрузить страницы в MD…", this, [this] {
        auto dir = QFileDialog::getExistingDirectory(this, "Пустая папка для страниц Markdown");
        if (dir.isEmpty())
            return;
        auto err = exportMarkdown(project.pages, dir);
        if (!err.isEmpty())
            warn(err);
        else
            QMessageBox::information(this, "Страницы выгружены", dir);
    });
    menu.addAction("Сохранить как…    Ctrl+Shift+S", this, [this] { save(true); });
    showMenu(menu, findChild<QPushButton *>("open"));
}
bool Window::openPath(const QString &name)
{
    QFileInfo file(name);
    if (!file.exists()) {
        warn("Не найден файл или каталог\n" + name);
        return false;
    }
    if (name.endsWith(".ott", Qt::CaseInsensitive)) {
        Project draft = project;
        draft.pdf.officeTemplate = file.absoluteFilePath();
        draft.pdf.office = true;
        if (!projectDialog(this, draft, 4))
            return false;
        project = draft;
        dirty();
        render();
        return true;
    }
    if (!file.isDir() && !name.endsWith(".sarh", Qt::CaseInsensitive)) {
        import({file.absoluteFilePath()});
        return true;
    }
    Project next;
    QString err;
    if (file.isDir()) {
        next.root = file.absoluteFilePath();
        next.pdf = defaultPdf();
        next.pdf.title = file.fileName();
        auto files = findMarkdown(next.root);
        if (!files.isEmpty())
            err = importMarkdown(next.pages, files);
        else
            next.pages = templatePages(0);
        QString logo = QDir(next.root).filePath("doc/pic/logo.png");
        if (QFile::exists(logo))
            next.pdf.logo = logo;
        if (next.root == dataPath("examples/calculator")) {
            next.pdf.title = "Среднее значение";
            next.pdf.report = "КУРСОВОЙ ПРОЕКТ";
            next.pdf.coverStyle = "project";
            next.pdf.logo = dataPath("assets/sarh.svg");
        }
    } else
        err = loadProject(next, file.absoluteFilePath());
    if (!err.isEmpty()) {
        warn(err);
        return false;
    }
    if (!confirm())
        return false;
    project = std::move(next);
    modified = false;
    path = file.isDir() ? QString() : file.absoluteFilePath();
    refresh();
    return true;
}
void Window::helpMenu()
{
    QMenu menu(this);
    menu.addAction("Руководство    F1", this, [this] { manual(this); });
    menu.addAction("Показать подсказки", this, &Window::showTour);
    menu.addAction("Проверить страницы    F7", this, [this] { review(); });
    menu.addAction("Зависимости и команды установки", this, [this] { preferences(2); });
    menu.addAction("Настройки приложения    Ctrl+,", this, [this] { preferences(); });
    menu.addSeparator();
    menu.addAction("О программе", this, [this] { aboutSarh(this, prefs.motion); });
    showMenu(menu, findChild<QPushButton *>("help"));
}
void Window::build()
{
    if (project.pdf.title == PdfOptions().title) {
        if (!settings(0))
            return;
        if (project.pdf.title == PdfOptions().title &&
            QMessageBox::question(this, "Название документа", "Собрать PDF с названием «Новый проект»?") !=
                QMessageBox::Yes)
            return;
    }
    if (customTeX(project) &&
        QMessageBox::question(
            this, "Пользовательские шаблоны TeX",
            "Этот проект выполняет изменённый код XeLaTeX. Его можно проверить в параметрах проекта через "
            "шестерёнку. Доверяете шаблонам и хотите начать сборку?",
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
        return;
    auto name = project.pdf.title;
    name.replace('/', '-');
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (!QDir(dir).exists())
        dir = QDir::homePath();
    QSettings s(configPath(), QSettings::IniFormat);
    auto dest = withSuffix(QFileDialog::getSaveFileName(
                               this, project.pdf.office ? "Сохранить PDF и одноимённый ODT" : "Сохранить PDF",
                               QDir(s.value("window/export", dir).toString()).filePath(name + ".pdf"),
                               "Документ PDF (*.pdf)"),
                           ".pdf");
    if (dest.isEmpty())
        return;
    if (project.pdf.office) {
        QStringList outputs{officePath(dest)}, existing;
        if (separateApi(project))
            outputs << apiPath(dest);
        for (const auto &out : outputs)
            if (QFileInfo::exists(out))
                existing << out;
        if (!existing.isEmpty() &&
            QMessageBox::question(this, "Дополнительные файлы",
                                  "Сборка также заменит следующие файлы. Продолжить?\n" + existing.join('\n'),
                                  QMessageBox::Yes | QMessageBox::Cancel,
                                  QMessageBox::Cancel) != QMessageBox::Yes)
            return;
    }
    s.setValue("window/export", QFileInfo(dest).absolutePath());
    exportPdf(this, project, dest);
}
bool Window::save(bool copy)
{
    QString to = path;
    if (copy || to.isEmpty()) {
        auto title = project.pdf.title;
        title.replace('/', '-');
        to = withSuffix(
            QFileDialog::getSaveFileName(this, "Сохранить проект", title + ".sarh", "Проект SARH (*.sarh)"),
            ".sarh");
        if (to.isEmpty())
            return false;
    }
    auto err = saveProject(project, to);
    if (!err.isEmpty()) {
        warn(err);
        return false;
    }
    path = to;
    modified = false;
    updateTitle();
    QSettings(configPath(), QSettings::IniFormat).setValue("window/last", path);
    return true;
}
bool Window::confirm()
{
    if (!modified)
        return true;
    QMessageBox m(QMessageBox::Question, "Изменения в проекте",
                  "Сохранить изменения в проекте «" + project.pdf.title + "»?", QMessageBox::NoButton, this);
    auto *yes = m.addButton("Сохранить", QMessageBox::AcceptRole);
    auto *no = m.addButton("Не сохранять", QMessageBox::DestructiveRole);
    m.addButton("Отмена", QMessageBox::RejectRole);
    m.setDefaultButton(yes);
    m.exec();
    return m.clickedButton() == no || (m.clickedButton() == yes && save());
}
void Window::showTour()
{
    if (findChild<QWidget *>("tour"))
        return;
    panel->show();
    new Tour(this, prefs.motion);
}
void Window::closeEvent(QCloseEvent *e)
{
    if (!confirm()) {
        e->ignore();
        return;
    }
    prefs.save();
    QSettings s(configPath(), QSettings::IniFormat);
    s.setValue("window/geometry", saveGeometry());
    s.setValue("window/split", split->saveState());
    s.setValue("window/last", path);
    e->accept();
}
void Window::resizeEvent(QResizeEvent *e)
{
    QMainWindow::resizeEvent(e);
    if (!bookName || !saved)
        return;
    QTimer::singleShot(0, this, [this] {
        updateTitle();
        previewTimer.start();
    });
}
void Window::toggleFind()
{
    if (searchPanel->isHidden()) {
        searchPanel->show();
        query->selectAll();
        query->setFocus();
    } else {
        searchPanel->hide();
        editor->setFocus();
    }
}
void Window::find(bool backward)
{
    if (query->text().isEmpty())
        return;
    auto mode = backward ? QTextDocument::FindBackward : QTextDocument::FindFlags();
    if (!editor->find(query->text(), mode)) {
        auto cursor = editor->textCursor();
        editor->moveCursor(backward ? QTextCursor::End : QTextCursor::Start);
        if (!editor->find(query->text(), mode)) {
            editor->setTextCursor(cursor);
            QToolTip::showText(query->mapToGlobal(QPoint(0, 32)), "Нет совпадений", query);
        }
    }
}
void Window::warn(QString msg)
{
    QMessageBox::warning(this, "SARH", msg);
}
void Window::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls() && e->mimeData()->urls().first().isLocalFile())
        e->acceptProposedAction();
}
void Window::dropEvent(QDropEvent *e)
{
    QStringList files;
    for (auto &url : e->mimeData()->urls())
        if (url.isLocalFile())
            files << url.toLocalFile();
    if (files.isEmpty())
        return;
    if (files.size() == 1 &&
        (QFileInfo(files.first()).isDir() || files.first().endsWith(".ott", Qt::CaseInsensitive) ||
         files.first().endsWith(".sarh", Qt::CaseInsensitive)))
        openPath(files.first());
    else
        import(files.filter(
            QRegularExpression(R"(\.(md|markdown|zip|odt)$)", QRegularExpression::CaseInsensitiveOption)));
    e->acceptProposedAction();
}
