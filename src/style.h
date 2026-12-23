#pragma once
#include <QtWidgets>

struct Preferences {
    int theme = 0, size = 11, editSize = 11;
    QString family = "Source Sans 3", editor = "Source Code Pro";
    bool motion = true, preview = true, numbers = true, sync = true, splash = true;
    int zoom = 100;
    void read();
    void save() const;
};

struct Ink {
    QString bg, surface, fg, muted, line, accent, on, select, warning, error, link;
};
struct Theme {
    QString name;
    bool dark;
    Ink colors;
    int paper = -1; // corresponding light palette for the document in dark mode
};
const QList<Theme> &themes();
extern Ink ink, paperInk;
void setTheme(const Preferences &p);
void loadFonts();
QIcon icon(const QString &key, QString color = {});
QPushButton *button(const QString &key, const QString &label, const QString &help, bool primary = false);
QLabel *label(const QString &text, const QString &role = "");
QFrame *line(bool vertical = false);
void fadeIn(QWidget *w, bool enabled);
