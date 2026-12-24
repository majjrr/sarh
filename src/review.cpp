#include "review.h"
#include "inspection.h"
#include "style.h"
#include <QtConcurrent>

ReviewResult reviewDialog(QWidget *parent, const Project &project)
{
    QDialog d(parent);
    d.setObjectName("reviewDialog");
    d.setWindowTitle("Проверка страниц");
    auto *v = new QVBoxLayout(&d);
    v->setContentsMargins(22, 20, 22, 18);
    v->setSpacing(12);
    auto *heading = label("Ищем недостающие рисунки и ошибки разметки", "heading");
    heading->setFont(QFont("Source Sans 3", 16, QFont::DemiBold));
    v->addWidget(heading);
    auto *counts = label("Проверяем ссылки, метки и границы блоков кода. Окно можно закрыть.", "muted");
    counts->setWordWrap(true);
    v->addWidget(counts);
    v->addWidget(line());
    auto *list = new QListWidget;
    list->setObjectName("findings");
    list->setWordWrap(true);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setStyleSheet("QListWidget::item {padding: 10px 8px; border-bottom: 1px solid " + ink.line +
                        ";} QListWidget::item:selected {color:" + ink.fg + "; background:" + ink.select +
                        ";}");
    v->addWidget(list, 1);
    list->hide();
    auto *tip = label("Проверка не меняет текст и не запускает сборку.", "muted");
    tip->setWordWrap(true);
    v->addWidget(tip);
    auto *actions = new QHBoxLayout;
    auto *close = button("", "Закрыть", "Вернуться в редактор");
    actions->addWidget(close);
    actions->addStretch();
    auto *go = button("right", "Перейти", "Открыть указанную строку или параметры проекта", true);
    go->setObjectName("jump");
    go->hide();
    actions->addWidget(go);
    v->addLayout(actions);
    ReviewResult choice;
    QFutureWatcher<Inspection> watcher;
    QObject::connect(close, &QPushButton::clicked, &d, &QDialog::reject);
    QObject::connect(go, &QPushButton::clicked, &d, [&] {
        if (list->currentRow() < 0 || !watcher.isFinished())
            return;
        const auto item = watcher.result().findings.at(list->currentRow());
        choice = {item.page, item.line, item.tab};
        d.accept();
    });
    QObject::connect(list, &QListWidget::itemActivated, go, &QPushButton::click);
    QObject::connect(&watcher, &QFutureWatcherBase::finished, &d, [&] {
        const auto report = watcher.result();
        const bool clean = report.findings.isEmpty();
        heading->setText(clean              ? QString("Замечаний нет")
                         : report.truncated ? QString("Первые 200 замечаний")
                                            : QString("Замечаний — %1").arg(report.findings.size()));
        counts->setText(QString("Страниц в PDF — %1      Ссылок между главами — %2      Рисунков — %3")
                            .arg(report.pages)
                            .arg(report.links)
                            .arg(report.pictures));
        if (clean) {
            tip->setText("Проверены метки, ссылки на главы, файлы рисунков и границы блоков кода.");
            return;
        }
        for (const auto &item : report.findings) {
            auto title = item.page < 0 ? QString("Проект")
                                       : QString("%1    ·    строка %2")
                                             .arg(project.pages.at(item.page).fileName)
                                             .arg(item.line);
            list->addItem(title + "\n" + item.message);
        }
        tip->setText("Выберите замечание и нажмите «Перейти». Сборку можно запустить в любое время.");
        list->setCurrentRow(0);
        list->show();
        go->show();
        go->setDefault(true);
        list->setFocus();
        d.resize(660, 410);
    });
    d.resize(660, 200);
    watcher.setFuture(QtConcurrent::run([project] { return inspectPages(project); }));
    d.exec();
    return choice;
}
