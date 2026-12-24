#include "tour.h"
#include "storage.h"

Tour::Tour(QWidget *parent, bool animation) : QWidget(parent), motion(animation)
{
    setObjectName("tour");
    tips = {
        {"open", "С чего начать",
         "Выберите папку с исходниками C++ или откройте сохранённый проект SARH. Для знакомства откройте "
         "пример с расчётом среднего значения."},
        {"projectName", "Название отчёта",
         "Нажмите на название, чтобы открыть титульный лист. Здесь выбирают единый PDF или отчёт Writer. Шестерёнка открывает шаблон титула."},
        {"save", "Ваш проект",
         "Ctrl+S сохранит копии страниц, их порядок и оформление в одном файле .sarh. Ссылки на "
         "исходники и рисунки остаются внешними."},
        {"templates", "Готовая структура",
         "Выберите лабораторную работу, документацию приложения или чистый лист. Текущие страницы можно "
         "заменить или оставить и дополнить."},
        {"pages", "Порядок глав",
         "Щёлкните по названию для редактирования. Перетаскивайте главы или используйте стрелки внизу. "
         "Правый щелчок открывает команды страницы."},
        {"add", "Добавить страницу",
         "Дайте странице имя. Редактор создаст заголовок и идентификатор для ссылок."},
        {"import", "Свои материалы",
         "Выберите файлы Markdown, ODT или ZIP с текстами и рисунками. Решите, добавить страницы к "
         "существующим или заменить их."},
        {"pageTools", "Правка структуры",
         "Стрелки изменяют порядок, карандаш меняет заголовок. Глаз исключает главу из PDF, корзина "
         "удаляет её из проекта."},
        {"markdown", "Текст и код",
         "Пишите Markdown в центре. Заголовок первой строки задаёт название главы. Не меняйте метку в "
         "фигурных скобках, если на неё ссылаются другие страницы."},
        {"writeText","Письмо без разметки","Откройте «Текст», чтобы править абзацы, заголовки и списки визуально. Кнопка «Разметка» покажет результат перед вставкой."},
        {"format", "Разметка",
         "Выделите фразу и примените жирный шрифт или курсив. Здесь же можно вставить список, блок кода, "
         "ссылку, таблицу и изображение. Для поиска нажмите Ctrl+F."},
        {"preview", "Проверка текста",
         "Кнопка «Просмотр» открывает рядом с текстом оформленный лист. Масштаб меняют плюс и минус. "
         "Ссылки на главы можно нажимать. Точную вёрстку покажет готовый PDF."},
        {"settings", "Титул и оформление",
         "Выберите в Writer профиль лабораторной или курсовой и свой OTT. На вкладке «Код» можно "
         "заменить папку исходников."},
        {"preferences", "Настройки приложения",
         "Шестерёнка открывает галерею тем и настройки редактора. Здесь можно отключить заставку и анимацию. "
         "Быстрый доступ — Ctrl+,"},
        {"review", "Проверить страницы",
         "Нажмите F7, чтобы найти пропущенные рисунки, ссылки на исключённые главы и незакрытые блоки кода. "
         "Выберите строку в списке для перехода к ней."},
        {"system", "Проверка системы",
         "Если не хватает программы или модуля, здесь появятся команды установки для вашей системы. "
         "Шрифты Adobe уже входят в комплект."},
        {"build", "Собрать PDF",
         "Укажите, куда сохранить результат. SARH покажет этапы сборки и журнал, затем откроет "
         "готовый PDF внутри приложения."},
        {"help", "Если понадобится помощь",
         "Кнопка со знаком вопроса открывает руководство, повтор подсказок и информацию о версии. "
         "Нажмите Esc, чтобы вернуться к работе."}};
    card = new QFrame(this);
    card->setObjectName("coach");
    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(18, 16, 18, 16);
    v->setSpacing(10);
    auto *top = new QHBoxLayout;
    counter = label("", "good");
    auto *close = button("close", "Закрыть", "Выйти из подсказок · Esc");
    top->addWidget(counter);
    top->addStretch();
    top->addWidget(close);
    v->addLayout(top);
    title = label("", "heading");
    auto f = font();
    f.setPointSize(f.pointSize() + 3);
    f.setBold(true);
    title->setFont(f);
    title->setWordWrap(true);
    v->addWidget(title);
    body = label("");
    body->setWordWrap(true);
    v->addWidget(body);
    auto *row = new QHBoxLayout;
    prev = button("left", "Назад", "Назад");
    next = button("right", "Далее", "Далее · Enter", true);
    next->setObjectName("tourNext");
    row->addWidget(prev);
    row->addStretch();
    row->addWidget(next);
    v->addLayout(row);
    connect(close, &QPushButton::clicked, this, [this] { step(tips.size()); });
    connect(next, &QPushButton::clicked, this, [this] { step(index + 1); });
    connect(prev, &QPushButton::clicked, this, [this] { step(index - 1); });
    setGeometry(parent->rect());
    setFocusPolicy(Qt::StrongFocus);
    qApp->installEventFilter(this);
    show();
    raise();
    step(0);
}
void Tour::step(int n)
{
    if (n >= tips.size()) {
        QSettings(configPath(), QSettings::IniFormat).setValue("tour/completed", true);
        hide();
        deleteLater();
        return;
    }
    index = qMax(0, n);
    prev->setEnabled(index > 0);
    counter->setText(QString("Знакомство с SARH    %1 / %2").arg(index + 1).arg(tips.size()));
    next->setText(index + 1 == tips.size() ? "Готово" : "Далее");
    title->setText(tips[index].title);
    body->setText(tips[index].description);
    locate();
    fadeIn(card, motion);
    next->setFocus();
}
void Tour::locate()
{
    if (tips.isEmpty())
        return;
    QWidget *target = parentWidget()->findChild<QWidget *>(tips[index].target);
    highlight = {};
    if (target && target->isVisible())
        highlight = QRect(target->mapTo(parentWidget(), QPoint{}), target->size()).adjusted(-3, -3, 3, 3);
    int w = qMin(404, width() - 32);
    int h = card->layout()->heightForWidth(w) + 10;
    card->resize(w, h);
    int x = highlight.left(), y = highlight.bottom() + 12;
    if (highlight.height() > height() / 2) {
        x = highlight.right() + 14;
        if (x + w > width() - 12)
            x = highlight.left() - 14 - w;
        y = (height() - h) / 2;
    } else if (y + h > height() - 12)
        y = highlight.top() - h - 14;
    card->move(qBound(12, x, width() - w - 12), qBound(12, y, qMax(12, height() - h - 12)));
    update();
}
void Tour::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRect(rect());
    path.addRoundedRect(highlight, 5, 5);
    p.fillPath(path, QColor(11, 26, 26, 122));
    p.setPen(QPen(QColor(ink.accent), 2));
    p.drawRoundedRect(highlight, 5, 5);
}
void Tour::resizeEvent(QResizeEvent *)
{
    locate();
}
bool Tour::eventFilter(QObject *o, QEvent *event)
{
    if (o == parentWidget() && event->type() == QEvent::Resize)
        setGeometry(parentWidget()->rect());
    if (!isVisible() || !window()->isActiveWindow())
        return false;
    if (event->type() == QEvent::Shortcut)
        return true;
    if (event->type() == QEvent::KeyPress) {
        auto key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Escape)
            step(tips.size());
        else if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Right)
            step(index + 1);
        else if (key == Qt::Key_Left)
            step(index - 1);
        else if (key == Qt::Key_Space && isAncestorOf(QApplication::focusWidget()))
            return false;
        else if (key == Qt::Key_Tab) {
            auto *b = qobject_cast<QPushButton *>(focusWidget());
            auto items = card->findChildren<QPushButton *>();
            int n = (items.indexOf(b) + 1) % items.size();
            if (!items[n]->isEnabled())
                ++n;
            items[n]->setFocus();
        }
        return true;
    }
    return false;
}
