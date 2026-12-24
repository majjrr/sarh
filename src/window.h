#pragma once
#include "editor.h"
#include "types.h"

class Window : public QMainWindow
{
    Q_OBJECT
  public:
    explicit Window(const QString &initial = {});
    bool openPath(const QString &path);
    void showTour();

  protected:
    bool eventFilter(QObject *,QEvent *) override;
    void closeEvent(QCloseEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
    void resizeEvent(QResizeEvent *) override;

  private:
    void topBar(QVBoxLayout *v);
    void sidebar();
    void workArea();
    void status(QVBoxLayout *v);
    void apply();
    void refresh(int n = 0);
    void select(int n);
    void render(bool reset = false);
    void info();
    void dirty();
    bool settings(int tab);
    void preferences(int tab = 0);
    void review();
    void add();
    void remove();
    void rename();
    void shift(int offset);
    void exclude();
    void duplicate();
    void pageMenu(QPoint position);
    void templates();
    void openMenu();
    bool attachPages(const QList<Page> &pages);
    void import(const QStringList &paths);
    void helpMenu();
    void build();
    bool save(bool copy = false);
    bool confirm();
    void find(bool backward);
    void toggleFind();
    void shortcut(const QKeySequence &keys, std::function<void()> action);
    void updateTitle();
    void warn(QString msg);

    Preferences prefs;
    Project project;
    QString path;
    bool modified = false, refreshing = false;
    int row = -1;
    QSplitter *split;
    QListWidget *pages;
    Editor *editor;
    Preview *preview;
    QWidget *panel, *paper, *searchPanel, *pageTools, *format;
    QPushButton *view = nullptr, *bookName = nullptr, *navigation = nullptr;
    QPushButton *credit = nullptr;
    QLabel *folio = nullptr, *chapter = nullptr, *file = nullptr, *pos = nullptr, *saved = nullptr,
           *zoom = nullptr, *summary = nullptr;
    QLineEdit *query;
    QTimer previewTimer, infoTimer;
};
