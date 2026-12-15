#pragma once

#include <QPainter>
#include <QPointF>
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

// Noelle's Snowgrave: ice erupts across the whole screen in a wave from the target point,
// the screen cools to blue, and snow falls over everything.
struct Snowgrave {
    struct Pillar {
        QPointF base;
        int delay;
        double size;
    };
    struct Flake {
        double x, phase, speed, size;
        int start;
    };

    static constexpr int kLength = 230;

    QRectF screen;
    QPointF center;
    double scale;
    int age = 0;
    std::vector<Pillar> pillars;
    std::vector<Flake> flakes;

    Snowgrave(QPointF at, double sc, QRectF area) : screen(area), center(at), scale(sc) {
        auto *rng = QRandomGenerator::global();
        auto between = [rng](double low, double high) {
            return low + (high - low) * rng->generateDouble();
        };
        const double columnStep = 150 * scale, rowStep = 85 * scale;
        for (double y = area.top() + 70 * scale; y < area.bottom() + 40 * scale; y += rowStep) {
            for (double x = area.left() - 20 * scale; x < area.right() + 40 * scale;
                 x += columnStep) {
                QPointF base(x + between(-.35, .35) * columnStep, y + between(-.3, .3) * rowStep);
                double distance = std::hypot(base.x() - at.x(), base.y() - at.y());
                pillars.push_back({base, int(distance / (22 * scale / 2)) + int(between(0, 6)),
                                   between(1.0, 1.5)});
            }
        }
        std::sort(pillars.begin(), pillars.end(),
                  [](const Pillar &a, const Pillar &b) { return a.base.y() < b.base.y(); });
        const int count = int(area.width() * area.height() / (16000 * scale));
        for (int i = 0; i < count; i++)
            flakes.push_back({between(0, area.width()), between(0, 6.28), between(2.5, 5.5),
                              between(.15, .32), rng->bounded(90)});
    }

    bool finished() const { return age >= kLength; }
    QRectF bounds() const { return screen; }

    void draw(QPainter &p, const Assets &a) const {
        double fade = std::min(1.0, (kLength - age) / 40.0);
        double rise = std::min(1.0, age / 25.0);

        p.fillRect(screen, QColor(15, 35, 85, int(95 * rise * fade)));
        if (age < 10)
            p.fillRect(screen, QColor(255, 255, 255, int(150 * (10 - age) / 10.0)));

        for (const Pillar &pillar : pillars) {
            int t = age - pillar.delay;
            if (t < 0)
                continue;
            int frame = std::min(4, t / 3);
            double alpha = t < 120 ? 1.0 : std::max(0.0, 1 - (t - 120) / 45.0);
            a.draw(p, "noelle_ice", frame, pillar.base, scale * pillar.size, false, alpha);
        }
        for (const Flake &f : flakes) {
            int t = age - f.start;
            if (t < 0)
                continue;
            double span = screen.height() + 80;
            double y = screen.top() - 40 + std::fmod(t * f.speed * scale, span);
            double x = screen.left() + f.x + std::sin(t * .1 + f.phase) * 10 * scale;
            a.draw(p, "noelle_flake", 0, QPointF(x, y), scale * f.size, false, fade);
        }
    }
};
