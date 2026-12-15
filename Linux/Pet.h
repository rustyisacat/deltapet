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
// Noelle's Snowgrave, following the game's spell: a pale-to-blue wash, two layers of the snow
// tile racing across the screen, snowflakes that spin up from below, and the target frozen in ice.
struct Snowgrave {
    static constexpr int kLength = 200;
    static constexpr int kFlakeStart = 20, kFlakeEnd = 75, kFlakeLife = 30;
    static constexpr int kFreeze = 70, kFadeStart = 120;

    QRectF screen;
    QPointF target;
    double scale;
    int age = 0;

    Snowgrave(QPointF at, double sc, QRectF area) : screen(area), target(at), scale(sc) {}

    bool finished() const { return age >= kLength; }
    QRectF bounds() const { return screen; }
    // The pointer is caught the moment the storm starts, well before the ice forms, and is held
    // where it was caught until the spell ends.
    bool holdsPointer() const { return age < kLength; }

    void draw(QPainter &p, const Assets &a) const {
        double wash = washAlpha();
        drawSky(p, wash);
        drawSnow(p, a, wash);
        drawFlakes(p, a);
        drawIce(p, a);
    }

  private:
    // The game's coordinates are for a 640x480 view with everything drawn at 2x, so one game
    // pixel is half a pet pixel.
    double unit() const { return scale / 2; }

    // Rises by 0.05 a tick up to 0.5, then falls away at 0.005 a tick once the ice has formed.
    double washAlpha() const {
        double rise = std::min(.55, age * .05);
        double fall = std::max(0, age - kFadeStart) * .01;
        return std::clamp(rise - fall, 0.0, .5);
    }

    void drawSky(QPainter &p, double alpha) const {
        QLinearGradient sky(screen.topLeft(), screen.bottomLeft());
        sky.setColorAt(0, QColor(255, 255, 255, int(255 * alpha)));
        sky.setColorAt(1, QColor(0, 0, 255, int(255 * alpha)));
        p.fillRect(screen, sky);
    }

    // The snow tile twice at 2x, the second layer faster and twice as opaque.
    void drawSnow(QPainter &p, const Assets &a, double alpha) const {
        const QPixmap &tile = a.sprites.at("noelle_snow")[0].img;
        double speed = 20 * age + age * age / 10.0;
        struct Layer {
            double dx, dy, opacity;
        };
        const Layer layers[] = {{speed / 1.5, age * 6.0, alpha}, {speed, age * 8.0, alpha * 2}};
        p.save();
        p.scale(scale, scale);
        QRectF view(screen.left() / scale, screen.top() / scale, screen.width() / scale,
                    screen.height() / scale);
        for (const Layer &layer : layers) {
            p.setOpacity(std::min(1.0, layer.opacity));
            // Tile offsets are in tile pixels, and the game draws the tile at 2x.
            double ox = std::fmod(-layer.dx / 2, double(tile.width()));
            double oy = std::fmod(-layer.dy / 2, double(tile.height()));
            if (ox < 0)
                ox += tile.width();
            if (oy < 0)
                oy += tile.height();
            p.drawTiledPixmap(view, tile, QPointF(ox, oy));
        }
        p.restore();
    }

    // Three snowflakes a tick are released below the screen and accelerate upward while spinning.
    // Each is drawn three times, the extra pair swinging out to either side.
    void drawFlakes(QPainter &p, const Assets &a) const {
        const double u = unit();
        const QPointF origins[] = {{-45, 80}, {0, 120}, {45, 40}};
        for (int born = kFlakeStart; born <= kFlakeEnd; born++) {
            int t = age - born;
            if (t < 0 || t >= kFlakeLife)
                continue;
            double siner = born / 2.0 + t;
            double rise = std::sin(born / 2.0) * .5 * t - t * (t + 1.0);
            for (const QPointF &o : origins) {
                QPointF at(target.x() + o.x() * u, screen.bottom() + (o.y() - rise) * u);
                double swing = std::sin(siner / 3) * 30 * u;
                auto flake = [&](double dx, double spin) {
                    double width = std::abs(spin);
                    if (width < .03)
                        return;
                    a.draw(p, "noelle_flake", 0, QPointF(at.x() + dx, at.y()), 2 * u * width, false,
                           1, 0, 1 / width);
                };
                flake(0, std::sin(siner));
                flake(swing, std::sin(siner / 3));
                flake(-swing, std::sin(siner / 3));
            }
        }
    }

    // The ice block pops in over the target and fades out with the storm.
    void drawIce(QPainter &p, const Assets &a) const {
        if (age < kFreeze)
            return;
        double pop = std::min(1.0, (age - kFreeze) / 4.0);
        double fade = 1 - std::clamp((age - 150) / 40.0, 0.0, 1.0);
        a.draw(p, "noelle_ice", 0, target, scale * (.7 + .3 * pop), false, fade * pop);
        if (age - kFreeze < 4) {
            p.fillRect(screen, QColor(255, 255, 255, int(70 * (4 - (age - kFreeze)) / 4.0)));
        }
    }
};
