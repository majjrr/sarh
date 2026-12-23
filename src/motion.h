#pragma once

#include <QColor>
#include <QPushButton>
#include <QVariantAnimation>

class QSvgRenderer;

class Splash final : public QWidget
{
    Q_OBJECT
  public:
    explicit Splash(QWidget *parent = nullptr);
    void start();
    void setProgress(qreal t);

  signals:
    void finished();

  protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void closeEvent(QCloseEvent *) override;

  private:
    struct Particle {
        QPointF target;
        QColor color;
        qreal angle, delay, size, orbit;
    };
    void makeParticles();
    void drawVortex(QPainter &painter, QPointF center, qreal side);
    void finish();

    QSvgRenderer *mark;
    QList<Particle> particles;
    QVariantAnimation timeline;
    qreal progress = 0;
    bool running = false;
};

class ProjectButton final : public QPushButton
{
    Q_OBJECT
  public:
    explicit ProjectButton(QWidget *parent = nullptr);
    void setMotion(bool enabled);
    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

  protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *) override;

  private:
    void transition();
    QVariantAnimation hover;
    qreal amount = 0;
    bool animated = true, inside = false;
};
