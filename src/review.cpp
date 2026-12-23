#include "review.h"
#include "inspection.h"
#include "style.h"
#include <QtConcurrent>

ReviewResult reviewDialog(QWidget *parent, const Project &project, bool beforeExport)
{
    QFutureWatcher<Inspection> watcher;
    QProgressDialog wait("Проверяем страницы…", "Отмена", 0, 0, parent);
    wait.setWindowTitle("SARH");
    wait.setWindowModality(Qt::WindowModal);
    wait.setMinimumDuration(0);
    wait.setAutoClose(false);
    QEventLoop loop;
    QObject::connect(&watcher, &QFutureWatcherBase::finished, &loop, &QEventLoop::quit);
    QObject::connect(&wait, &QProgressDialog::canceled, &loop, &QEventLoop::quit);
    watcher.setFuture(QtConcurrent::run([project] { return inspectPages(project); }));
    // Avoid flashing a dialog for ordinary reports. Do not let a second edit or
    // export change the page indices while the worker is inspecting a snapshot.
    QTimer grace;
    grace.setSingleShot(true);
    QObject::connect(&grace, &QTimer::timeout, &loop, &QEventLoop::quit);
    grace.start(180);
    if (!watcher.isFinished())
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    grace.stop();
    if (!watcher.isFinished()) {
        wait.show();
        loop.exec();
    }
    wait.hide();
    if (wait.wasCanceled() || !watcher.isFinished())
        return {};
    auto report = watcher.result();
    ReviewResult choice;
    const bool clean = report.findings.isEmpty();
    if (beforeExport && clean) {
        choice.proceed = true;
        return choice;
    }
    QDialog d(parent);
    d.setObjectName("reviewDialog");
    d.setWindowTitle("Проверка страниц");
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(22, 20, 22, 18);
    v->setSpacing(12);
    auto *heading =
        label(clean              ? "Замечаний нет"
              : report.truncated ? "Первые 200 замечаний"
                                 : QString("Замечаний перед сборкой — %1").arg(report.findings.size()),
              clean ? "good" : "heading");
    heading->setFont(QFont("Source Sans 3", 17, QFont::DemiBold));
    v->addWidget(heading);
    auto counts = QString("Страниц в PDF — %1      Ссылок между главами — %2      Рисунков — %3")
                      .arg(report.pages)
                      .arg(report.links)
                      .arg(report.pictures);
    v->addWidget(label(counts, "muted"));
    v->addWidget(line());
    auto *list = new QListWidget;
    list->setObjectName("findings");
    list->setWordWrap(true);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setStyleSheet("QListWidget::item {padding: 10px 8px; border-bottom: 1px solid " + ink.line +
                        ";}"
                        " QListWidget::item:selected {color:" +
                        ink.fg + "; background:" + ink.select + ";}");
    v->addWidget(list, 1);
    list->setVisible(!clean);
    for (const auto &item : report.findings) {
        auto title =
            item.page < 0
                ? QString("Проект")
                : QString("%1    ·    строка %2").arg(project.pages.at(item.page).fileName).arg(item.line);
        list->addItem(title + "\n" + item.message);
    }
    list->setCurrentRow(0);
    auto *tip = label(clean ? "Проверены метки, ссылки на главы, файлы рисунков и границы блоков кода."
                            : "Выберите замечание и нажмите «Перейти». Текст останется без изменений.",
                      "muted");
    tip->setWordWrap(true);
    v->addWidget(tip);
    auto *actions = new QHBoxLayout;
    auto *close = button("", "Закрыть", "Вернуться в редактор", clean);
    actions->addWidget(close);
    actions->addStretch();
    auto *skip = button("pdf", "Всё равно собрать", "Продолжить сборку с замечаниями");
    actions->addWidget(skip);
    skip->setObjectName("proceed");
    skip->setVisible(beforeExport);
    auto *go = button("right", "Перейти", "Открыть указанную строку или параметры проекта", true);
    go->setObjectName("jump");
    go->setVisible(!clean);
    actions->addWidget(go);
    v->addLayout(actions);
    QObject::connect(close, &QPushButton::clicked, &d, &QDialog::reject);
    QObject::connect(skip, &QPushButton::clicked, &d, [&] {
        choice.proceed = true;
        d.accept();
    });
    QObject::connect(go, &QPushButton::clicked, &d, [&] {
        if (list->currentRow() < 0)
            return;
        auto item = report.findings.at(list->currentRow());
        choice = {item.page, item.line, item.tab, false};
        d.accept();
    });
    QObject::connect(list, &QListWidget::itemActivated, go, &QPushButton::click);
    if (!clean)
        list->setFocus();
    d.resize(660, clean ? 200 : 410);
    d.exec();
    return choice;
}
