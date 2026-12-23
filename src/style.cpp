#include "style.h"
#include "storage.h"
#include <QSvgRenderer>

Ink ink, paperInk;

const QList<Theme> &themes()
{
    // The positions are saved in settings.ini. Append new themes instead of
    // changing existing IDs. The chooser groups them by brightness.
    // clang-format off
    static const QList<Theme> palettes{
        {"Бумага", false,
         {"#F3F6F5", "#FFFFFF", "#1F302F", "#566A68", "#D9E1DE", "#086B5B", "#FFFFFF",
          "#D8EDE6", "#945012", "#B9392C", "#285DA0"}},
        {"Графит", true,
         {"#1B2124", "#222A2D", "#E0EBE8", "#A6B8B7", "#38474A", "#78D6BB", "#122C27",
          "#244B43", "#FFBC6B", "#FFA397", "#9FC3FF"}, 0},
        {"Чертёж", false,
         {"#EAF0F5", "#FCFDFE", "#20354B", "#50677C", "#CEDAE5", "#245D91", "#FFFFFF",
          "#D6E6F7", "#93500E", "#AC3730", "#175D71"}},
        {"Пергамент", false,
         {"#F3EBDD", "#FFFAF0", "#382D23", "#705C46", "#E0D3BF", "#8B401F", "#FFFFFF",
          "#F4DFC9", "#765500", "#B13027", "#1E6259"}},
        {"Сирень", false,
         {"#F0ECF5", "#FCFAFF", "#382E46", "#655776", "#DDD5E7", "#764184", "#FFFFFF",
          "#E9DBF1", "#945109", "#AC3441", "#394EA0"}},
        {"Сад", false,
         {"#EAF0E2", "#F8FCF3", "#293727", "#54654F", "#D1DFCB", "#396227", "#FFFFFF",
          "#D8EACA", "#8F4E12", "#AC3730", "#245D7A"}},
        {"Полночь", true,
         {"#111C2E", "#19273D", "#E4ECFA", "#A9BED7", "#354A67", "#91C5FF", "#10284A",
          "#233F65", "#FFC070", "#FF998D", "#81DCCD"}, 2},
        {"Уголь", true,
         {"#1D1B19", "#292521", "#FAEEDF", "#C7B6A1", "#51463C", "#FFB977", "#382110",
          "#533722", "#F5D672", "#FF9F9F", "#8ED8C7"}, 3},
        {"Слива", true,
         {"#201A28", "#2B2335", "#F1E9F9", "#C3B1D1", "#4F3E5F", "#E1ABF4", "#301739",
          "#4F335D", "#FFD288", "#FFA0AC", "#A9CBFF"}, 4},
        {"Хвоя", true,
         {"#10211F", "#192E29", "#E3EFE6", "#A9C3BA", "#375449", "#ABDE8E", "#183320",
          "#2B493A", "#FCCA86", "#FFA79A", "#84D8EA"}, 5},
    };
    // clang-format on
    return palettes;
}

static int themeIndex(int id)
{
    return id >= 0 && id < themes().size() ? id : 0;
}

void Preferences::read()
{
    QSettings s(configPath(), QSettings::IniFormat);
    s.beginGroup("interface");
    theme = themeIndex(s.value("theme", 0).toInt());
    family = s.value("family", family).toString();
    editor = s.value("editor", editor).toString();
    size = qBound(9, s.value("size", size).toInt(), 15);
    editSize = qBound(8, s.value("editSize", editSize).toInt(), 26);
    motion = s.value("motion", true).toBool();
    splash = s.value("splash", true).toBool();
    preview = s.value("preview", true).toBool();
    numbers = s.value("numbers", true).toBool();
    sync = s.value("sync", true).toBool();
    zoom = qBound(70, s.value("zoom", 100).toInt(), 180);
}
void Preferences::save() const
{
    QSettings s(configPath(), QSettings::IniFormat);
    s.beginGroup("interface");
    s.setValue("theme", theme);
    s.setValue("family", family);
    s.setValue("editor", editor);
    s.setValue("size", size);
    s.setValue("editSize", editSize);
    s.setValue("motion", motion);
    s.setValue("splash", splash);
    s.setValue("preview", preview);
    s.setValue("numbers", numbers);
    s.setValue("sync", sync);
    s.setValue("zoom", zoom);
}
void loadFonts()
{
    QDir dir(dataPath("assets/fonts"));
    for (auto name : dir.entryList({"*.otf"}))
        QFontDatabase::addApplicationFont(dir.filePath(name));
}
void setTheme(const Preferences &p)
{
    const Theme &theme = themes().at(themeIndex(p.theme));
    ink = theme.colors;
    paperInk = theme.dark ? themes().at(themeIndex(theme.paper)).colors : ink;
    qApp->setFont(QFont(p.family, p.size));
    QPalette pal;
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText})
        pal.setColor(role, QColor(ink.fg));
    for (auto role : {QPalette::Base, QPalette::ToolTipBase, QPalette::Window, QPalette::Button})
        pal.setColor(role, QColor(ink.surface));
    pal.setColor(QPalette::AlternateBase, QColor(ink.bg));
    pal.setColor(QPalette::Highlight, QColor(ink.accent));
    pal.setColor(QPalette::HighlightedText, QColor(ink.on));
    pal.setColor(QPalette::PlaceholderText, QColor(ink.muted));
    pal.setColor(QPalette::Link, QColor(ink.link));
    pal.setColor(QPalette::LinkVisited, QColor(ink.link));
    pal.setColor(QPalette::Light, QColor(theme.dark ? ink.line : ink.surface));
    pal.setColor(QPalette::Midlight, QColor(theme.dark ? ink.surface : ink.bg));
    pal.setColor(QPalette::Mid, QColor(ink.line));
    pal.setColor(QPalette::Dark, QColor(theme.dark ? ink.bg : ink.muted));
    pal.setColor(QPalette::Shadow, QColor(theme.dark ? ink.bg : ink.fg));
    pal.setColor(QPalette::BrightText, QColor(ink.error));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        pal.setColor(QPalette::Disabled, role, QColor(ink.muted));
    pal.setColor(QPalette::Disabled, QPalette::Base, QColor(ink.bg));
    pal.setColor(QPalette::Disabled, QPalette::Highlight, QColor(ink.select));
    pal.setColor(QPalette::Disabled, QPalette::HighlightedText, QColor(ink.muted));
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    pal.setColor(QPalette::Accent, QColor(ink.accent));
#endif
    qApp->setPalette(pal);
    QString css = R"css(
        QMainWindow, QDialog, #top, #bar, #area {background:%2;}
        #side, #status, #canvas, #pages {background:%1;}
        #divider, QSplitter::handle {background:%5;}
        QSplitter::handle:hover {background:%6;}
        QCheckBox {spacing:8px; min-height:24px;}
        QCheckBox:disabled, QLabel:disabled {color:%4;}
        QCheckBox::indicator {width:15px;height:15px;}
        QCheckBox::indicator:unchecked {width:13px; height:13px; border:1px solid %4; background:%2; border-radius:3px;}
        QCheckBox::indicator:unchecked:hover {border-color:%6; background:%8;}
        QLineEdit:disabled, QComboBox:disabled, QSpinBox:disabled {background:%1; color:%4;}
        QLabel#muted {color:%4;}
        QLabel#heading {font-weight:600;}
        QLabel#bad {color:%9;}
        QLabel#good {color:%6;}
        QPushButton {border:1px solid transparent; padding:4px 9px; border-radius:4px; min-height:22px; background:transparent;}
        QPushButton[compact="true"] {padding:3px; min-width:24px; min-height:24px;}
        QPushButton:hover, QMenu::item:selected, QListWidget::item:hover {background:%8;}
        QPushButton:checked {background:%8;color:%6;}
        QPushButton:pressed {background:%5;}
        QPushButton:disabled {color:%4;}
        QPushButton:focus, QComboBox:focus, QLineEdit:focus,QSpinBox:focus, QPushButton[role="outline"]:focus {border:1px solid %6;}
        QPushButton[role="outline"] {border:1px solid %5;}
        QPushButton[role="primary"] {background:%6;color:%7;padding:5px 14px; font-weight:600;}
        QPushButton[role="primary"]:hover {background:%3;color:%2;}
        QPushButton[role="primary"]:focus {border:1px solid %3;}
        QPushButton[role="primary"]:disabled {background:%5;color:%4;}
        QPushButton::menu-indicator {image:none;}
        QToolTip, QMenu, #coach {background:%2;color:%3;border:1px solid %5; padding:5px;}
        QMenu::item {padding:5px 18px;border-radius:4px;}
        QMenu::separator {height:1px;background:%5;margin:4px;}
        QLineEdit, QComboBox, QSpinBox {background:%2; border:1px solid %5; border-radius:4px; padding:4px 6px; min-height:22px;}
        QComboBox {padding-right:25px;}
        QComboBox::drop-down {width:24px; border:none;}
        QSpinBox {padding-right:24px;}
        QSpinBox::up-button, QSpinBox::down-button {width:24px; border:0px;}
        QSpinBox::up-button:hover, QSpinBox::down-button:hover, QComboBox::drop-down:hover {background:%8;}
        QComboBox::down-arrow,QSpinBox::down-arrow {image:url("@down@");width:11px;height:7px;}
        QSpinBox::up-arrow {image:url("@up@");width:11px;height:7px;}
        QComboBox QAbstractItemView {background:%2; selection-background-color:%8; selection-color:%3;}
        QPlainTextEdit, QTextBrowser, QListWidget, QScrollArea {border:0;}
        QTabWidget::pane {border:1px solid %5;}
        QTabBar::tab {padding:8px 14px;background:%1;color:%4;border-bottom:2px solid %5;}
        QTabBar::tab:hover {background:%8;color:%3;}
        QTabBar::tab:selected {background:%2;color:%6;border-color:%6;}
        QScrollBar:vertical {background:transparent;width:10px;}
        QScrollBar:horizontal {background:transparent;height:10px;}
        QScrollBar::handle {background:%5;border-radius:4px; min-width:24px; min-height:24px;}
        QScrollBar::handle:hover {background:%4;}
        QScrollBar::add-line,QScrollBar::sub-line {height:0;width:0;}
        QScrollBar::add-page,QScrollBar::sub-page {background:transparent;}
        QProgressBar {background:%1; border:0; max-height:5px;}
        QProgressBar::chunk {background:%6;}
        #sheet {background:white;border:1px solid %5;}
        #paper {color:@text@;background:white;selection-background-color:@highlight@;selection-color:white;}
        #paperTitle {color:@caption@;}
        #coach {border:1px solid %6;border-radius:8px;}
    )css";
    css.replace("@text@", paperInk.fg)
        .replace("@highlight@", paperInk.accent)
        .replace("@caption@", paperInk.muted);
    css.replace("@down@", dataPath("assets/down.svg")).replace("@up@", dataPath("assets/up.svg"));
    qApp->setStyleSheet(
        css.arg(ink.bg, ink.surface, ink.fg, ink.muted, ink.line, ink.accent, ink.on, ink.select, ink.error));
    for (auto *w : QApplication::allWidgets()) {
        if (w->property("glyph").isValid()) {
            auto *b = qobject_cast<QPushButton *>(w);
            if (b)
                b->setIcon(icon(b->property("glyph").toString(),
                                b->property("role") == "primary" ? ink.on : ink.fg));
        }
    }
}

QIcon icon(const QString &key, QString color)
{
    static const QHash<QString, QString> paths = {
        {"open", "M3 19V5H10L12 8H20V11M3 19L6 11H22L19 19Z"},
        {"save", "M4 3H17L21 7V21H3V3ZM8 3V10H16V3M7 21V14H17V21"},
        {"file", "M5 3H14L19 8V21H5ZM14 3V8H19M8 12H16M8 16H13"},
        {"more", "M5 12h.2M12 12h.2M19 12h.2"},
        {"plus", "M12 4V20M4 12H20"},
        {"import", "M12 3V15L7 10M12 15L17 10M3 15V20H21V15"},
        {"pdf", "M4 16V21H20V16M12 15V3M7 8L12 3L17 8"},
        {"gear", "M9.6 2h4.8l.5 2.8 1.8 1 2.6-1 2.4 4.1-2.2 1.9v2.4l2.2 1.9-2.4 4.1-2.6-1-1.8 1-.5 "
                 "2.8H9.6l-.5-2.8-1.8-1-2.6 1-2.4-4.1 2.2-1.9v-2.4L2.3 8.9l2.4-4.1 2.6 1 1.8-1ZM15.5 12a3.5 "
                 "3.5 0 1 1-7 0 3.5 3.5 0 1 1 7 0"},
        {"settings", "M3 6H8M12 6H21M3 12H14M18 12H21M3 18H6M10 18H21M12 6a2 2 0 1 1-4 0a2 2 0 1 1 4 0M18 "
                     "12a2 2 0 1 1-4 0a2 2 0 1 1 4 0M10 18a2 2 0 1 1-4 0a2 2 0 1 1 4 0"},
        {"check", "M4 12L9 17L20 6"},
        {"edit", "M3 21L4 16L17 3L21 7L8 20ZM14 6L18 10"},
        {"eye", "M2 12Q12 -3 22 12Q12 27 2 12ZM15 12a3 3 0 1 1-6 0a3 3 0 1 1 6 0"},
        {"side", "M3 4H21V20H3ZM9 4V20"},
        {"up", "M12 20V4L5 11M12 4L19 11"},
        {"down", "M12 4V20L5 13M12 20L19 13"},
        {"close", "M5 5L19 19M5 19L19 5"},
        {"trash", "M3 6H21M9 6V3H15V6M5 6L6 21H18L19 6M10 10V17M14 10V17"},
        {"help", "M22 12a10 10 0 1 1-20 0a10 10 0 1 1 20 0M9 9a3 3 0 1 1 4 3Q12 12 12 14M12 17v.2"},
        {"book", "M12 6Q7 3 2 5V19Q7 17 12 20Q17 17 22 19V5Q17 3 12 6V20"},
        {"tools", "M2 12H7L10 4L14 20L17 12H22"},
        {"bold", "M7 4H13a4 4 0 0 1 0 8H7ZM7 12H14a4 4 0 0 1 0 8H7Z"},
        {"italic", "M10 4H19M5 20H14M14 4L10 20"},
        {"h", "M3 5V19M13 5V19M3 12H13M17 13Q18 9 21 12Q23 14 17 19H22"},
        {"code", "M7 7L2 12L7 17M17 7L22 12L17 17M14 4L10 20"},
        {"list", "M4 6H5M4 12H5M4 18H5M9 6H21M9 12H21M9 18H21"},
        {"picture", "M3 4H21V20H3ZM3 17L9 11L13 15L16 12L21 17M15 8a1 1 0 1 1 2 0a1 1 0 1 1-2 0"},
        {"link", "M10 14L14 10M8 10L5 13a4 4 0 0 0 6 6L14 16M10 8L13 5a4 4 0 0 1 6 6L16 14"},
        {"search", "M17 10a7 7 0 1 1-14 0a7 7 0 1 1 14 0M15 15L21 21"},
        {"table", "M3 4H21V20H3ZM3 9H21M3 15H21M10 9V20"},
        {"minus", "M5 12H19"},
        {"left", "M15 5L8 12L15 19"},
        {"right", "M9 5L16 12L9 19"},
        {"doc", "M3 4H21V20H3ZM8 4V20M12 9H17M12 13H16"},
        {"copy", "M8 8H20V21H8ZM4 16V3H16"}};
    if (!paths.contains(key))
        return {};
    if (color.isEmpty())
        color = ink.fg;
    QString svg =
        QString(
            R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path stroke="%1" stroke-width="%2" fill="none" stroke-linejoin="round" stroke-linecap="round" d="%3"/></svg>)svg")
            .arg(color,
                 key == "more"   ? "3"
                 : key == "bold" ? "2.5"
                                 : "1.7",
                 paths[key]);
    QSvgRenderer r(svg.toUtf8());
    QPixmap pix(48, 48);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    r.render(&painter);
    painter.end();
    pix.setDevicePixelRatio(2);
    return QIcon(pix);
}
QPushButton *button(const QString &key, const QString &text, const QString &help, bool primary)
{
    auto *b = new QPushButton(icon(key, primary ? ink.on : ink.fg), text);
    b->setProperty("glyph", key);
    b->setProperty("compact", text.isEmpty());
    if (primary)
        b->setProperty("role", "primary");
    b->setIconSize({18, 18});
    b->setCursor(Qt::PointingHandCursor);
    b->setToolTip(help);
    b->setAccessibleName(text.isEmpty() ? help : text);
    b->setAutoDefault(false);
    return b;
}
QLabel *label(const QString &text, const QString &role)
{
    auto *l = new QLabel(text);
    l->setObjectName(role);
    l->setTextFormat(Qt::PlainText);
    return l;
}
QFrame *line(bool vertical)
{
    auto *l = new QFrame;
    l->setObjectName("divider");
    if (vertical)
        l->setFixedWidth(1);
    else
        l->setFixedHeight(1);
    return l;
}
void fadeIn(QWidget *w, bool enabled)
{
    if (!enabled)
        return;
    auto *effect = new QGraphicsOpacityEffect(w);
    w->setGraphicsEffect(effect);
    auto *a = new QPropertyAnimation(effect, "opacity", w);
    a->setDuration(160);
    a->setStartValue(0.0);
    a->setEndValue(1.0);
    a->setEasingCurve(QEasingCurve::OutCubic);
    QObject::connect(a, &QPropertyAnimation::finished, w, [w, effect] {
        if (w->graphicsEffect() == effect)
            w->setGraphicsEffect(nullptr);
    });
    a->start(QAbstractAnimation::DeleteWhenStopped);
}
