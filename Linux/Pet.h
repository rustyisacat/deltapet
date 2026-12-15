#pragma once

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPointF>
#include <QPolygonF>
#include <QRadialGradient>
#include <QRandomGenerator>
#include <QRectF>
#include <QString>
#include <algorithm>
#include <cmath>
#include <vector>

#include "Assets.h"

struct Pet {
    QString id;
    QPointF feet, home, before;
    QString direction = "down";
    int tick = 0, wait = 50, action = -1, side = 1;
    double walkLeft = 0;
    QPointF aim, target;
    bool hasTarget = false;
    bool enabled = true, held = false;
    Pet(QString i, QPointF p) : id(i), feet(p), home(p) {}
};

struct Bolt {
    // Rude Buster: launched toward the pointer, then steers toward wherever the pointer is *now*
    // every tick until it hits it, leaves the screen, or times out.
    std::vector<std::pair<QPointF, double>> path;
    int age = 0, hitIdx = -1, flightTicks = 0;
    double scale, angle;
    int arrival() const { return hitIdx >= 0 ? hitIdx : (1 << 28); }
    bool finished() const { return hitIdx >= 0 && age >= hitIdx + 18; }
    static double len(QPointF v) { return std::hypot(v.x(), v.y()); }

    Bolt(QPointF start, QPointF target, double sc, int side) : scale(sc) {
        QPointF d = target - start;
        angle = std::atan2(d.y(), d.x()) + side * kPi / 9;
        path.push_back({start, angle});
    }

    void advance(QPointF target, QRectF bounds) {
        QPointF pos = path.back().first;
        double desired = std::atan2(target.y() - pos.y(), target.x() - pos.x());
        double diff = std::atan2(std::sin(desired - angle), std::cos(desired - angle));
        angle += clamp(diff / 3, -.3, .3);
        double sp = std::min(12 + 1.2 * flightTicks, 44.0) * scale / 2;
        flightTicks++;
        auto finish = [&](QPointF at) {
            path.push_back({at, angle});
            hitIdx = int(path.size()) - 1;
        };
        if (len(target - pos) <= std::max(sp, 14 * scale)) {
            finish(target);
            return;
        }
        pos += QPointF(std::cos(angle), std::sin(angle)) * sp;
        QRectF inner = bounds.adjusted(0, 0, -1, -1);
        if (!inner.contains(pos)) {
            finish(QPointF(clamp(pos.x(), inner.left(), inner.right()),
                           clamp(pos.y(), inner.top(), inner.bottom())));
            return;
        }
        if (flightTicks > 240) {
            finish(pos);
            return;
        } // never lets one orbit forever
        path.push_back({pos, angle});
    }

    void draw(QPainter &p, const Assets &a) const {
        int hit = std::max(0, age - arrival());
        for (int i = std::max(0, age - 17); i <= std::min(age, arrival()); i++) {
            int ag = age - i;
            double alpha = std::min(1.0, .25 * (i + 1)) - .2 - .04 * ag - .07 * hit;
            double height = (1.7 - .1 * ag) * std::pow(.9, hit);
            if (alpha > 0 && height > 0)
                a.draw(p, "beam", 4 + ag / 2, path[i].first, scale, false, alpha, path[i].second,
                       height / 2);
        }
        if (age < arrival())
            a.draw(p, "beam", age, path[age].first, scale, false, std::min(1.0, .25 * (age + 1)),
                   path[age].second);
        else
            for (double damping : {.75, .8}) {
                double radius = 12.5 * scale * (1 - std::pow(damping, hit)) / (1 - damping);
                for (int i = 0; i < 4; i++) {
                    double angle = kPi / 4 + kPi / 2 * i;
                    QPointF pt =
                        path.back().first + QPointF(std::cos(angle), std::sin(angle)) * radius;
                    p.save();
                    p.translate(pt);
                    p.rotate(angle * 180 / kPi);
                    p.scale(std::pow(.8, hit), 1);
                    a.draw(p, "beam", arrival() + hit / 2, QPointF(), scale, false, 1 - .04 * hit);
                    p.restore();
                }
            }
    }
};

// Noelle's Snowgrave, after the in-game spell: the screen fills with snow over a cold gradient,
// a column of ice streams down onto the target and a crystal forms there.
struct Snowgrave {
    static constexpr int kLength = 240;
    static constexpr int kBeamStart = 95, kBeamEnd = 175, kCrystal = 150, kFadeStart = 185;

    QRectF screen;
    QPointF target;
    double scale;
    int age = 0;

    Snowgrave(QPointF at, double sc, QRectF area) : screen(area), target(at), scale(sc) {}

    bool finished() const { return age >= kLength; }
    QRectF bounds() const { return screen; }

    static double smooth(double t) {
        t = std::clamp(t, 0.0, 1.0);
        return t * t * (3 - 2 * t);
    }

    void draw(QPainter &p, const Assets &a) const {
        double k =
            smooth(age / 14.0) * (1 - smooth((age - kFadeStart) / double(kLength - kFadeStart)));
        drawSky(p, k);
        drawSnow(p, a, k);
        drawBeam(p);
        drawCrystal(p);
    }

  private:
    void drawSky(QPainter &p, double k) const {
        QLinearGradient sky(screen.topLeft(), screen.bottomLeft());
        sky.setColorAt(0, QColor(175, 175, 190, int(140 * k)));
        sky.setColorAt(.55, QColor(45, 55, 175, int(205 * k)));
        sky.setColorAt(1, QColor(12, 12, 125, int(235 * k)));
        p.fillRect(screen, sky);
        double dark = smooth((age - 165) / 40.0) * k;
        p.fillRect(screen, QColor(0, 0, 20, int(110 * dark)));
        if (age < 8)
            p.fillRect(screen, QColor(255, 255, 255, int(140 * (8 - age) / 8.0)));
    }

    void drawSnow(QPainter &p, const Assets &a, double k) const {
        struct Layer {
            const char *key;
            double dx, dy;
        };
        for (const Layer &layer :
             {Layer{"noelle_snow_small", -.7, 2.0}, Layer{"noelle_snow_big", -1.1, 3.2}}) {
            const QPixmap &tile = a.sprites.at(layer.key)[0].img;
            p.save();
            p.setOpacity(.95 * k);
            p.scale(scale, scale);
            QRectF view(screen.left() / scale, screen.top() / scale, screen.width() / scale,
                        screen.height() / scale);
            double sx = std::fmod(-age * layer.dx, double(tile.width()));
            double sy = std::fmod(-age * layer.dy, double(tile.height()));
            p.drawTiledPixmap(view, tile, QPointF(sx, sy));
            p.restore();
        }
    }

    void drawBeam(QPainter &p) const {
        if (age < kBeamStart || age > kBeamEnd + 20)
            return;
        double alpha = smooth((age - kBeamStart) / 6.0) * (1 - smooth((age - kBeamEnd) / 20.0));
        double head = screen.top() +
                      (target.y() + 30 * scale - screen.top()) * smooth((age - kBeamStart) / 24.0);
        double half = 75 * scale;
        QPolygonF column;
        column << QPointF(target.x() - half, screen.top())
               << QPointF(target.x() + half, screen.top()) << QPointF(target.x() + half * .35, head)
               << QPointF(target.x() - half * .35, head);
        QLinearGradient fill(target.x() - half, 0, target.x() + half, 0);
        fill.setColorAt(0, QColor(40, 110, 255, int(190 * alpha)));
        fill.setColorAt(.5, QColor(170, 225, 255, int(240 * alpha)));
        fill.setColorAt(1, QColor(40, 110, 255, int(190 * alpha)));
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawPolygon(column);
        p.setClipPath([&] {
            QPainterPath path;
            path.addPolygon(column);
            return path;
        }());
        double length = std::max(1.0, head - screen.top());
        for (int i = 0; i < 90; i++) {
            double lane = ((i * 7919) % 1000) / 1000.0;
            double x = target.x() - half + lane * 2 * half;
            double y = screen.top() + std::fmod(i * 131.0 + age * (12 + i % 5) * scale / 2, length);
            double size = (1 + i % 3) * scale;
            p.fillRect(QRectF(x, y, size, size * 2), QColor(255, 255, 255, int(220 * alpha)));
        }
        p.restore();
    }

    void drawCrystal(QPainter &p) const {
        if (age < kCrystal)
            return;
        double grow = smooth((age - kCrystal) / 7.0);
        double alpha = 1 - smooth((age - 215) / 25.0);
        double h = 74 * scale * grow, w = 56 * scale * grow;
        if (h < 1)
            return;
        QPointF c = target;
        auto hexagon = [&](double sw, double sh) {
            return QPolygonF(
                {QPointF(c.x(), c.y() - sh / 2), QPointF(c.x() + sw / 2, c.y() - sh / 4),
                 QPointF(c.x() + sw / 2, c.y() + sh / 4), QPointF(c.x(), c.y() + sh / 2),
                 QPointF(c.x() - sw / 2, c.y() + sh / 4), QPointF(c.x() - sw / 2, c.y() - sh / 4)});
        };
        p.save();
        p.setOpacity(alpha);
        QLinearGradient body(c.x(), c.y() - h / 2, c.x(), c.y() + h / 2);
        body.setColorAt(0, QColor(170, 235, 255));
        body.setColorAt(1, QColor(80, 175, 240));
        p.setPen(QPen(QColor(25, 60, 150), 2 * scale, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setBrush(body);
        p.drawPolygon(hexagon(w, h));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(215, 245, 255, 190));
        p.drawPolygon(hexagon(w * .55, h * .55));
        p.setPen(QPen(QColor(255, 255, 255, 160), scale));
        for (const QPointF &corner : hexagon(w, h))
            p.drawLine(c, corner);
        p.restore();
    }
};
