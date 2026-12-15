#pragma once

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPixmap>
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

using std::clamp;

constexpr double kPi = M_PI;

struct Frame {
    QPixmap img;
    double x, y;
};

struct Assets {
    std::map<QString, std::vector<Frame>> sprites;
    std::map<QString, QString> sounds;
    bool load(const QString &root) {
        QFile f(root + "/manifest.json");
        if (!f.open(QIODevice::ReadOnly))
            return false;
        auto doc = QJsonDocument::fromJson(f.readAll()).object();
        auto sp = doc["sprites"].toObject();
        for (auto it = sp.begin(); it != sp.end(); ++it) {
            std::vector<Frame> v;
            for (auto fv : it.value().toArray()) {
                auto o = fv.toObject();
                QPixmap pm(root + "/" + o["file"].toString());
                if (pm.isNull())
                    return false;
                v.push_back({pm, o["x"].toDouble(), o["y"].toDouble()});
            }
            sprites[it.key()] = v;
        }
        auto so = doc["sounds"].toObject();
        for (auto it = so.begin(); it != so.end(); ++it)
            sounds[it.key()] = root + "/" + it.value().toString();
        return !sprites.empty();
    }
    void draw(QPainter &p, const QString &key, int frame, QPointF feet, double scale,
              bool flip = false, double alpha = 1, double angle = 0, double stretch = 1) const {
        auto &frames = sprites.at(key);
        auto &f = frames[std::abs(frame) % frames.size()];
        p.save();
        p.setOpacity(clamp(alpha, 0.0, 1.0));
        p.translate(feet);
        p.rotate(angle * 180 / kPi);
        p.scale(flip ? -scale : scale, scale * stretch);
        p.drawPixmap(QPointF(-f.x, -f.y), f.img);
        p.restore();
    }
};
