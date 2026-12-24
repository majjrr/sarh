#include "motion.h"
#include "storage.h"
#include "style.h"

#include <QSvgRenderer>
#include <algorithm>
#include <cmath>

namespace
{
constexpr int frameWidth = 640, frameHeight = 384;
constexpr qreal tau = 6.283185307179586;

qreal ramp(qreal from, qreal to, qreal x)
{
    const qreal u = qBound(0., (x - from) / (to - from), 1.);
    return u * u * (3 - 2 * u);
}

QColor blend(const QColor &from, const QColor &to, qreal a)
{
    return QColor::fromRgbF(from.redF() + (to.redF() - from.redF()) * a,
                            from.greenF() + (to.greenF() - from.greenF()) * a,
                            from.blueF() + (to.blueF() - from.blueF()) * a);
}

QFont face(const QString &name, int size, QFont::Weight weight = QFont::Normal)
{
    QFont font(name);
    font.setPixelSize(size);
    font.setWeight(weight);
    return font;
}

QFont projectFont(QFont font)
{
    font.setWeight(QFont::DemiBold);
    return font;
}
} // namespace

Splash::Splash(QWidget *parent)
    : QWidget(parent, Qt::SplashScreen | Qt::FramelessWindowHint),
      mark(new QSvgRenderer(dataPath("assets/sarh.svg"), this))
{
    setObjectName("splash");
    setWindowTitle("SARH");
    setAccessibleName("SARH. Отчёты Writer и документация Doxygen");
    setAccessibleDescription("Щёлкните мышью или нажмите любую клавишу, чтобы пропустить заставку.");
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_QuitOnClose, false);
    resize(frameWidth, frameHeight);
    makeParticles();
    timeline.setDuration(2600);
    timeline.setStartValue(0.);
    timeline.setEndValue(1.);
    connect(&timeline, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) { setProgress(value.toReal()); });
    connect(&timeline, &QVariantAnimation::finished, this, &Splash::finish);
}

// Sample the installed mark once. Every particle flies to its own spot in
// the book, including the orange bookmark. The last frame uses the SVG itself.
void Splash::makeParticles()
{
    QImage sample(256, 256, QImage::Format_ARGB32_Premultiplied);
    sample.fill(Qt::transparent);
    QPainter painter(&sample);
    mark->render(&painter);
    painter.end();

    QRandomGenerator random(0x53415248);
    for (int y = 7; y < 59; y += 5) {
        for (int x = 7; x < 60; x += 5) {
            const QColor color = sample.pixelColor(4 * x, 4 * y);
            if (color.alpha() < 128)
                continue;
            const int i = particles.size();
            const qreal depth = random.generateDouble();
            const qreal angle = tau * (i % 7 + 0.16 * random.generateDouble()) / 7;
            particles.append({QPointF(x - 32, y - 32) / 64., color, angle, 0.15 * depth,
                              3.5 + 21. * std::pow(1. - depth, 5), 76. + 76. * random.generateDouble()});
        }
    }
    // Keep nearer spheres in front of the smaller ones during the swirl.
    std::sort(particles.begin(), particles.end(),
              [](const Particle &a, const Particle &b) { return a.size < b.size; });
}

void Splash::start()
{
    timeline.stop();
    running = true;
    setProgress(0);
    auto *display = QGuiApplication::screenAt(QCursor::pos());
    const QRect room = (display ? display : screen())->availableGeometry();
    QSize size(frameWidth, frameHeight);
    if (room.width() < frameWidth + 32 || room.height() < frameHeight + 32)
        size.scale(room.size() * .92, Qt::KeepAspectRatio);
    resize(size);
    move(room.center() - rect().center());
    show();
    activateWindow();
    setFocus();
    timeline.start();
}

void Splash::setProgress(qreal t)
{
    progress = qBound(0., t, 1.);
    update();
}

void Splash::finish()
{
    if (!running)
        return;
    running = false;
    timeline.stop();
    hide();
    emit finished();
}

void Splash::mousePressEvent(QMouseEvent *event)
{
    event->accept();
    finish();
}

void Splash::keyPressEvent(QKeyEvent *event)
{
    event->accept();
    finish();
}

void Splash::closeEvent(QCloseEvent *event)
{
    event->accept();
    finish();
}

void Splash::drawVortex(QPainter &p, QPointF center, qreal side)
{
    if (progress >= .56)
        return;
    p.save();
    QPainterPath bounds;
    bounds.addRoundedRect(QRectF(1, 1, frameWidth - 2, frameHeight - 2), 7, 7);
    p.setClipPath(bounds);
    p.setOpacity(1 - ramp(.50, .56, progress));
    const QColor accent(ink.accent);
    struct Sphere {
        QPointF point;
        QColor color;
        qreal radius, lock;
    };
    QVarLengthArray<Sphere, 128> spheres;
    for (const Particle &dot : particles) {
        if (progress < dot.delay)
            continue;
        const qreal age = progress - dot.delay;
        const qreal lock = ramp(.32 + dot.delay * .32, .48 + dot.delay * .18, progress);
        const qreal radius = dot.size + (side * .035 - dot.size) * lock;
        // Start just past the edge intersected by this ray. Quadratic angular
        // travel accelerates each arm as the orbits contract towards the mark.
        const qreal edge = std::min((frameWidth * .5 + dot.size + 5) / std::abs(std::cos(dot.angle)),
                                    (frameHeight * .5 + dot.size + 5) / std::abs(std::sin(dot.angle)));
        auto position = [&](qreal t) {
            const qreal angle = dot.angle + 37. * t * t;
            const qreal r = (edge + (dot.orbit - edge) * ramp(0, .22, t)) * (1 - .63 * ramp(.22, .46, t));
            return center + (1 - lock) * r * QPointF(std::cos(angle), std::sin(angle)) +
                   lock * side * dot.target;
        };
        const QPointF point = position(age);
        // The flying particles take on the theme's colours. As they settle,
        // the page, cover and bookmark all return to their actual SVG inks.
        QColor color = dot.color;
        if (color.lightnessF() > .85)
            color = blend(accent, color, .52 + .48 * lock);
        else if (color.green() > color.red())
            color = blend(accent, color, .34 + .66 * lock);
        if (age > .09 && lock < .8 && dot.size > 7) {
            QColor trail = color;
            trail.setAlphaF(.33 * (1 - lock));
            QPainterPath arc(position(age - .048));
            arc.quadTo(position(age - .024), point);
            p.setPen(QPen(trail, 1.6, Qt::SolidLine, Qt::RoundCap));
            p.setBrush(Qt::NoBrush);
            p.drawPath(arc);
        }
        spheres.append({point, color, radius, lock});
    }
    p.setPen(Qt::NoPen);
    for (const auto &[point, color, radius, lock] : std::as_const(spheres)) {
        if (radius > 6) {
            const qreal light = (1 - lock) * ramp(6, 12, radius);
            QRadialGradient sphere(point, radius, point - QPointF(.32, .42) * radius);
            sphere.setColorAt(.0, blend(color, Qt::white, .31 * light));
            sphere.setColorAt(.55, color);
            sphere.setColorAt(1., blend(color, Qt::black, .17 * light));
            p.setBrush(sphere);
        } else {
            p.setBrush(color);
        }
        p.drawEllipse(point, radius, radius);
    }
    p.restore();
}

void Splash::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.scale(width() / qreal(frameWidth), height() / qreal(frameHeight));
    p.setPen(QPen(QColor(ink.line), 1));
    p.setBrush(QColor(ink.surface));
    p.drawRoundedRect(QRectF(.5, .5, frameWidth - 1, frameHeight - 1), 8, 8);

    const qreal shift = ramp(.53, .68, progress);
    const qreal side = 132 - 22 * shift;
    const QPointF center(frameWidth * .5 - 97 * shift, frameHeight * .5 - 65 * shift);
    drawVortex(p, center, side);
    if (progress <= .49)
        return;

    p.setOpacity(ramp(.49, .56, progress));
    mark->render(&p, QRectF(center.x() - side * .5, center.y() - side * .5, side, side));
    const qreal title = ramp(.57, .68, progress);
    p.setOpacity(title);
    QFont brand = face("Source Sans 3", 72, QFont::Bold);
    brand.setLetterSpacing(QFont::AbsoluteSpacing, 1.5);
    p.setFont(brand);
    p.setPen(QColor(ink.fg));
    p.drawText(QRectF(center.x() + side * .5 + 14, center.y() - 55, 245, 106),
               Qt::AlignVCenter | Qt::AlignLeft, "SARH");

    const qreal description = ramp(.6, .71, progress);
    p.setOpacity(description);
    p.setFont(face("Source Serif 4", 21));
    p.drawText(QRectF(0, center.y() + side * .5 + 12, frameWidth, 36), Qt::AlignCenter,
               "Отчёты Writer и документация Doxygen");

    const qreal credit = ramp(.63, .73, progress);
    p.setOpacity(credit);
    p.setPen(QPen(QColor(ink.line), 1));
    p.drawLine(QPointF(320 - 42 * credit, 262.5), QPointF(320 + 42 * credit, 262.5));
    p.setPen(QColor(ink.muted));
    p.setFont(face("Source Sans 3", 14));
    p.drawText(QRectF(0, 283, frameWidth, 21), Qt::AlignCenter, "Автор и главный разработчик");
    p.setFont(face("Source Sans 3", 16, QFont::DemiBold));
    p.setPen(QColor(ink.fg));
    p.drawText(QRectF(0, 303, frameWidth, 22), Qt::AlignCenter, "Белопольский Степан Сергеевич");
    p.setFont(face("Source Code Pro", 13, QFont::Medium));
    p.setPen(QColor(ink.accent));
    p.drawText(QRectF(0, 326, frameWidth, 21), Qt::AlignCenter, "@madgek");
}

ProjectButton::ProjectButton(QWidget *parent) : QPushButton(parent)
{
    setObjectName("projectName");
    setAutoDefault(false);
    setCursor(Qt::PointingHandCursor);
    setToolTip("Изменить название и титульный лист");
    setAccessibleDescription(toolTip());
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    hover.setEasingCurve(QEasingCurve::OutCubic);
    connect(&hover, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        amount = v.toReal();
        update();
    });
}

void ProjectButton::setMotion(bool enabled)
{
    animated = enabled;
    transition();
}

QSize ProjectButton::minimumSizeHint() const
{
    return {40, qMax(36, fontMetrics().height() + 14)};
}

QSize ProjectButton::sizeHint() const
{
    const QFontMetrics metrics(projectFont(font()));
    return {qMax(56, metrics.horizontalAdvance(text()) + 56), minimumSizeHint().height()};
}

bool ProjectButton::event(QEvent *e)
{
    const bool handled = QPushButton::event(e);
    switch (e->type()) {
    case QEvent::Enter:
    case QEvent::Leave:
        inside = e->type() == QEvent::Enter;
        transition();
        break;
    case QEvent::FocusIn:
    case QEvent::FocusOut:
    case QEvent::EnabledChange:
        transition();
        break;
    default:
        break;
    }
    return handled;
}

void ProjectButton::transition()
{
    hover.stop();
    const qreal goal = isEnabled() && (inside || hasFocus()) ? 1. : 0.;
    if (!animated || qFuzzyCompare(amount, goal)) {
        amount = goal;
        update();
        return;
    }
    hover.setDuration(goal ? 230 : 160);
    hover.setStartValue(amount);
    hover.setEndValue(goal);
    hover.start();
}

void ProjectButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto accent = QColor(ink.accent);
    const auto surface = QColor(ink.surface);
    const QRectF frame(.5, .5, width() - 1, height() - 1);
    p.setPen(hasFocus() ? QPen(accent, 1) : QPen(Qt::NoPen));
    p.setBrush(blend(surface, QColor(ink.select), isDown() ? 1. : .64 * amount));
    p.drawRoundedRect(frame, 4, 4);

    p.translate(0, isDown() ? 1 : 0);
    p.setFont(projectFont(font()));
    const QFontMetrics metrics = p.fontMetrics();
    const QString title = metrics.elidedText(text(), Qt::ElideMiddle, qMax(0, width() - 50));
    const int textWidth = metrics.horizontalAdvance(title);
    const qreal gap = title.isEmpty() ? 0 : 7;
    const qreal left = qRound((width() - textWidth - gap - 18) * .5);
    const qreal middle = height() * .5;
    p.setPen(QColor(isEnabled() ? ink.fg : ink.muted));
    p.drawText(QRectF(left, 0, textWidth + 1, height()), Qt::AlignLeft | Qt::AlignVCenter, title);

    // The short rules move outwards, like the two halves of a book opening.
    const qreal extent = (width() * .5 - 10) * amount;
    if (extent > 0) {
        const qreal x = width() * .5;
        const qreal y = height() - 4.5;
        p.setPen(QPen(accent, 1, Qt::SolidLine, Qt::RoundCap));
        for (int direction : {-1, 1})
            p.drawLine(QPointF(x + direction * extent * .42, y), QPointF(x + direction * extent, y));
    }

    // Pencil with a separate nib, cap and a moving stroke in a 24 px grid.
    p.translate(left + textWidth + gap, middle - 9);
    p.scale(.75, .75);
    p.setPen(
        QPen(isEnabled() ? accent : QColor(ink.muted), 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(11 - 5 * amount, 21), QPointF(21, 21));
    p.translate(2 * amount, -1.5 * amount);
    QPainterPath pencil;
    pencil.moveTo(3, 19);
    pencil.lineTo(4, 14);
    pencil.lineTo(15, 3);
    pencil.quadTo(16.5, 1.5, 18, 3);
    pencil.lineTo(19, 4);
    pencil.quadTo(20.5, 5.5, 19, 7);
    pencil.lineTo(8, 18);
    pencil.closeSubpath();
    pencil.moveTo(4, 14);
    pencil.lineTo(8, 18);
    pencil.moveTo(12, 6);
    pencil.lineTo(16, 10);
    p.setBrush(Qt::NoBrush);
    p.drawPath(pencil);
}

BuildButton::BuildButton(QWidget *parent) : QPushButton("Собрать PDF", parent)
{
    setObjectName("build");
    setProperty("glyph", "pdf");
    setProperty("role", "primary");
    setAutoDefault(false);
    setCursor(Qt::PointingHandCursor);
    setToolTip("Собрать отчёт · Ctrl+Enter");
    setAccessibleDescription(toolTip());
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    hover.setEasingCurve(QEasingCurve::OutCubic);
    pulse.setDuration(340);
    pulse.setStartValue(0.);
    pulse.setEndValue(1.);
    for (auto *animation : {&hover, &pulse})
        connect(animation, &QVariantAnimation::valueChanged, this, [this] { update(); });
    connect(this, &QPushButton::pressed, this, [this] {
        if (animated) {
            pulse.stop();
            pulse.start();
        }
    });
}

void BuildButton::setMotion(bool enabled)
{
    animated = enabled;
    if (!animated)
        pulse.stop();
    transition();
}

QSize BuildButton::sizeHint() const
{
    const QFontMetrics metrics(projectFont(font()));
    return {metrics.horizontalAdvance(text()) + 54, qMax(36, metrics.height() + 14)};
}

bool BuildButton::event(QEvent *e)
{
    const bool handled = QPushButton::event(e);
    switch (e->type()) {
    case QEvent::Enter:
    case QEvent::Leave:
        inside = e->type() == QEvent::Enter;
        transition();
        break;
    case QEvent::FocusIn:
    case QEvent::FocusOut:
    case QEvent::EnabledChange:
        transition();
        break;
    default:
        break;
    }
    return handled;
}

void BuildButton::transition()
{
    const qreal target = isEnabled() && (inside || hasFocus()) ? 1. : 0.;
    const qreal current = hover.currentValue().toReal();
    hover.stop();
    hover.setDuration(animated ? 210 : 0);
    hover.setStartValue(current);
    hover.setEndValue(target);
    hover.start();
}

void BuildButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal amount = hover.currentValue().toReal();
    const qreal press = pulse.state() == QAbstractAnimation::Running
                            ? std::sin(tau * .5 * pulse.currentValue().toReal())
                            : 0.;
    const QColor textColor(isEnabled() ? ink.on : ink.muted);
    const QColor base(isEnabled() ? ink.accent : ink.line);
    const QRectF frame(.5, .5, width() - 1, height() - 1);
    p.setPen(hasFocus() ? QPen(QColor(ink.fg), 1) : QPen(Qt::NoPen));
    p.setBrush(blend(base, QColor(ink.fg), .17 * amount + .12 * press));
    p.drawRoundedRect(frame, 4, 4);

    p.translate(0, isDown() ? 1 : 0);
    p.setPen(textColor);
    p.setFont(projectFont(font()));
    p.drawText(frame.adjusted(40, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, text());

    // Three sheets lift away from one another, then snap back into one stack.
    p.translate(22, height() * .5);
    p.setPen(QPen(textColor, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal spread = amount * (1. - press);
    const qreal spacing = 4. + 2. * spread - 2.5 * press;
    for (int i = 1; i >= -1; --i) {
        p.save();
        p.translate(1.5 * i * spread, i * spacing);
        p.rotate(i * 9 * spread);
        const QPointF edge[] = {{-8, 0}, {0, 4}, {8, 0}, {0, -4}};
        if (i == -1) {
            p.setBrush(textColor);
            p.drawPolygon(edge, 4);
        } else {
            p.drawPolyline(edge, 3);
        }
        p.restore();
    }
}

namespace
{
// Orthographic projection. As each block lands, the top and side faces
// disappear edge-on and the front face fits its slot in the progress rule.
void drawBlock(QPainter &p, QPointF at, qreal slot, qreal phase, qreal lock, QColor color)
{
    const qreal free = 1. - lock;
    const auto turn = QQuaternion::fromEulerAngles((-31. + 15. * std::sin(phase)) * free,
                                                   (36. + 21. * std::cos(phase) + 180. * lock) * free,
                                                   12. * std::sin(phase * .7) * free);
    const QVector3D axes[] = {turn.rotatedVector({1, 0, 0}), turn.rotatedVector({0, 1, 0}),
                              turn.rotatedVector({0, 0, 1})};
    const qreal radius = slot * .30;
    auto project = [&](QVector3D v) {
        return at + QPointF(v.x() * (radius * free + slot * .5 * lock), v.y() * (radius * free + 5 * lock));
    };
    for (int i = 0; i < 3; ++i) {
        const auto n = axes[i].z() > 0 ? axes[i] : -axes[i];
        const auto a = axes[(i + 1) % 3], b = axes[(i + 2) % 3];
        const qreal light = (-.56 * n.y() - .22 * n.x() - .17) * free;
        const QColor face = blend(color, light > 0 ? Qt::white : Qt::black, std::abs(light));
        p.setPen(QPen(face, .6));
        p.setBrush(face);
        const QPointF corners[] = {project(n + a + b), project(n - a + b), project(n - a - b),
                                   project(n + a - b)};
        p.drawPolygon(corners, 4);
    }
}
} // namespace

BuildProgress::BuildProgress(QWidget *parent) : QProgressBar(parent)
{
    setObjectName("buildProgress");
    setAccessibleName("Выполнение сборки");
    setRange(0, 100);
    setTextVisible(false);
    setStyleSheet("QProgressBar { max-height: 640px; min-height: 76px; }");
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    frame.setInterval(25);
    connect(&frame, &QTimer::timeout, this, [this] { update(); });
    connect(this, &QProgressBar::valueChanged, this, [this] {
        from = displayed;
        startFold = folded;
        changed = clock.isValid() ? clock.elapsed() : 0;
        update();
    });
}

void BuildProgress::start(bool motion)
{
    frame.stop();
    clock.start();
    displayed = from = folded = startFold = 0;
    setValue(0);
    if (motion)
        frame.start();
}

void BuildProgress::stop()
{
    frame.stop();
    update();
}

void BuildProgress::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    // Time only controls the rotation and interpolation between two confirmed
    // milestones. A stalled compiler can never advance the progress indicator.
    const qreal now = frame.isActive() ? clock.elapsed() : 0;
    const qreal step = frame.isActive() ? ramp(0, 260, now - changed) : 1.;
    constexpr int count = 18;
    const auto fraction = qMax(0, value()) / 100.;
    // Each block represents a whole segment. Keep uncompleted blocks aloft
    // instead of freezing a partially folded block halfway down its arc.
    displayed = from + (fraction - from) * step;
    folded = startFold + (std::floor(fraction * count) - startFold) * step;
    const QColor accent(ink.accent);
    const qreal total = qMin(648., width() * .82);
    const qreal slot = total / count;
    const qreal left = (width() - total) * .5;
    const qreal baseline = height() * .82;
    const qreal lift = qMin(height() * .54, 100.);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(ink.line));
    p.drawRect(QRectF(left, baseline - 1, total, 2));
    p.setBrush(accent);
    p.drawRect(QRectF(left, baseline - 5, total * displayed, 10));
    for (int i = 0; i < count; ++i) {
        const qreal lock = ramp(0, 1., folded - i);
        if (lock >= 1.)
            continue;
        const qreal phase = i * .45 + now * .0024;
        const qreal rise = lift * (.73 + .24 * std::sin(phase));
        const QPointF point(left + (i + .5) * slot, baseline - rise * (1. - lock));
        const qreal distance = qBound(0., (i - folded) / count, 1.);
        const auto color = blend(accent, QColor(ink.surface), distance * .6);
        drawBlock(p, point, slot, phase, lock, color);
    }
}
