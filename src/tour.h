#pragma once
#include "style.h"

class Tour : public QWidget
{
  public:
    Tour(QWidget *parent, bool motion);

  protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

  private:
    void step(int n);
    void locate();
    struct Tip {
        QString target, title, description;
    };
    QList<Tip> tips;
    QFrame *card;
    QLabel *counter, *title, *body;
    QPushButton *next, *prev;
    QRect highlight;
    int index = 0;
    bool motion;
};
