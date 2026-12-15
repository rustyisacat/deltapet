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
#include <array>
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
        drawBeam(p, a);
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

    // The large snow tile, laid over the screen twice at different offsets and speeds.
    void drawSnow(QPainter &p, const Assets &a, double k) const {
        const QPixmap &tile = a.sprites.at("noelle_snow")[0].img;
        struct Layer {
            double offsetX, offsetY, dx, dy;
        };
        for (const Layer &layer : {Layer{0, 0, -.8, 2.4}, Layer{31, 17, -1.4, 3.6}}) {
            p.save();
            p.setOpacity(.95 * k);
            p.scale(scale, scale);
            QRectF view(screen.left() / scale, screen.top() / scale, screen.width() / scale,
                        screen.height() / scale);
            double sx = std::fmod(layer.offsetX - age * layer.dx, double(tile.width()));
            double sy = std::fmod(layer.offsetY - age * layer.dy, double(tile.height()));
            p.drawTiledPixmap(view, tile, QPointF(sx, sy));
            p.restore();
        }
    }

    // The pillar is many copies of the game's cloud and snowflake sprites, in layers that slide
    // down at different speeds and offsets.
    void drawBeam(QPainter &p, const Assets &a) const {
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
        QPainterPath clip;
        clip.addPolygon(column);
        p.save();
        p.setClipPath(clip);
        double length = std::max(1.0, head - screen.top());
        double span = length + 80 * scale;
        for (int layer = 0; layer < 3; layer++) {
            double speed = (9 + layer * 5) * scale / 2;
            for (int lane = 0; lane < 6; lane++) {
                double x =
                    target.x() - half + (lane + .5) / 6 * 2 * half + ((layer * 13) % 7 - 3) * scale;
                for (int row = 0; row < 8; row++) {
                    double y = screen.top() +
                               std::fmod(age * speed + row * span / 8 +
                                             (lane * 29 + layer * 53) % 40 * scale,
                                         span) -
                               40 * scale;
                    a.draw(p, "noelle_cloud", 0, QPointF(x, y), scale * (1.3 + layer * .25), false,
                           alpha * .9);
                }
            }
        }
        for (int i = 0; i < 70; i++) {
            double lane = ((i * 7919) % 1000) / 1000.0;
            double x = target.x() - half + lane * 2 * half;
            double y = screen.top() + std::fmod(i * 131.0 + age * (8 + i % 6) * scale / 2, span);
            double size = scale * (.35 + (i % 4) * .15);
            a.draw(p, "noelle_flake", 0, QPointF(x, y), size, false, alpha);
        }
        p.restore();
    }

    // The frozen target: a beveled ice block with the pointer caught inside.
    void drawCrystal(QPainter &p) const {
        if (age < kCrystal)
            return;
        double grow = smooth((age - kCrystal) / 7.0);
        double alpha = 1 - smooth((age - 215) / 25.0);
        double h = 100 * scale * grow, w = 76 * scale * grow;
        if (h < 1)
            return;
        auto hexagon = [&](double sw, double sh) {
            return std::array<QPointF, 6>{QPointF(target.x(), target.y() - sh / 2),
                                          QPointF(target.x() + sw / 2, target.y() - sh / 4),
                                          QPointF(target.x() + sw / 2, target.y() + sh / 4),
                                          QPointF(target.x(), target.y() + sh / 2),
                                          QPointF(target.x() - sw / 2, target.y() + sh / 4),
                                          QPointF(target.x() - sw / 2, target.y() - sh / 4)};
        };
        const auto outer = hexagon(w, h);
        const auto inner = hexagon(w * .68, h * .68);
        // Bevel colors go around the block starting with the top-right edge.
        const QColor bevel[6] = {QColor(228, 247, 255), QColor(120, 205, 245),
                                 QColor(170, 226, 252), QColor(95, 190, 240),
                                 QColor(110, 200, 245), QColor(200, 238, 255)};
        p.save();
        p.setOpacity(alpha);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(150, 215, 250));
        p.drawPolygon(outer.data(), 6);
        for (int i = 0; i < 6; i++) {
            int next = (i + 1) % 6;
            p.setBrush(bevel[i]);
            p.drawPolygon(QPolygonF({outer[i], outer[next], inner[next], inner[i]}));
        }
        QLinearGradient face(inner[5], inner[2]);
        face.setColorAt(0, QColor(175, 228, 252));
        face.setColorAt(1, QColor(125, 200, 245));
        p.setBrush(face);
        p.drawPolygon(inner.data(), 6);

        // The pointer, frozen in place.
        double u = h * .36;
        QPointF origin(target.x() - u * .3, target.y() - u * .5);
        QPolygonF arrow({{0, 0}, {0, .85}, {.2, .67}, {.34, 1.0}, {.5, .93}, {.37, .6}, {.62, .6}});
        for (QPointF &point : arrow)
            point = origin + point * u;
        p.setBrush(QColor(70, 160, 225, 210));
        p.drawPolygon(arrow);
        p.restore();
    }
};
