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
    QPointF aim;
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

// Noelle's Snowgrave: ice pillars rise around a point while snow drifts down.
struct Snowgrave {
    struct Pillar {
        QPointF offset;
        int delay;
    };
    struct Flake {
        double x, phase, speed, size;
        int start;
    };

    static constexpr int kLength = 110;

    QPointF center;
    double scale;
    int age = 0;
    std::vector<Pillar> pillars;
    std::vector<Flake> flakes;

    Snowgrave(QPointF at, double sc) : center(at), scale(sc) {
        pillars = {{{0, 0}, 0},   {{-34, 7}, 4},   {{34, 7}, 4},  {{-17, -9}, 7},
                   {{17, -9}, 7}, {{-54, -1}, 10}, {{54, -1}, 10}};
        std::sort(pillars.begin(), pillars.end(),
                  [](const Pillar &a, const Pillar &b) { return a.offset.y() < b.offset.y(); });
        auto *rng = QRandomGenerator::global();
        auto between = [rng](double low, double high) {
            return low + (high - low) * rng->generateDouble();
        };
        for (int i = 0; i < 30; i++)
            flakes.push_back({between(-80, 80), between(0, 6.28), between(2.2, 3.6),
                              between(.25, .45), rng->bounded(24)});
    }

    bool finished() const { return age >= kLength; }

    QRectF bounds() const {
        return QRectF(center.x() - 110 * scale, center.y() - 190 * scale, 220 * scale, 250 * scale);
    }

    void draw(QPainter &p, const Assets &a) const {
        double fade = std::min(1.0, (kLength - age) / 30.0);
        double rise = std::min(1.0, age / 10.0);
        QRadialGradient glow(QPointF(0, 0), 70 * scale);
        glow.setColorAt(0, QColor(170, 220, 255, int(150 * rise * fade)));
        glow.setColorAt(.6, QColor(120, 180, 255, int(60 * rise * fade)));
        glow.setColorAt(1, QColor(120, 180, 255, 0));
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(center);
        p.scale(1, .4);
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(QPointF(0, 0), 70 * scale, 70 * scale);
        p.restore();

        for (const Pillar &pillar : pillars) {
            int t = age - pillar.delay;
            if (t < 0)
                continue;
            int frame = std::min(4, t / 3);
            double alpha = t < 50 ? 1.0 : std::max(0.0, 1 - (t - 50) / 30.0);
            a.draw(p, "noelle_ice", frame, center + pillar.offset * scale, scale, false, alpha);
        }
        for (const Flake &f : flakes) {
            int t = age - f.start;
            if (t < 0)
                continue;
            double y = center.y() - 160 * scale + t * f.speed * scale;
            if (y > center.y() + 20 * scale)
                continue;
            double x = center.x() + f.x * scale + std::sin(t * .12 + f.phase) * 8 * scale;
            a.draw(p, "noelle_flake", 0, QPointF(x, y), scale * f.size, false,
                   std::min({1.0, t / 8.0, fade}));
        }
    }
};
