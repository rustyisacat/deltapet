#pragma once

#include <QSoundEffect>
#include <QUrl>
#include <algorithm>
#include <vector>

#include "Assets.h"

struct Audio {
    const Assets &assets;
    std::vector<QSoundEffect *> playing;
    QSoundEffect *fire = nullptr;
    bool muted = false, fireMuted = false;
    QObject *parent;
    Audio(const Assets &a, QObject *par) : assets(a), parent(par) {}
    void play(const QString &name) {
        if (muted)
            return;
        auto it = assets.sounds.find(name);
        if (it == assets.sounds.end())
            return;
        auto *s = new QSoundEffect(parent);
        s->setSource(QUrl::fromLocalFile(it->second));
        s->setVolume(.65);
        playing.push_back(s);
        QObject::connect(s, &QSoundEffect::playingChanged, s, [this, s] {
            if (!s->isPlaying()) {
                playing.erase(std::remove(playing.begin(), playing.end(), s), playing.end());
                s->deleteLater();
            }
        });
        s->play();
    }
    void setFire(bool enabled) {
        if (!enabled || muted || fireMuted) {
            if (fire) {
                fire->stop();
                fire->deleteLater();
                fire = nullptr;
            }
            return;
        }
        if (fire)
            return;
        fire = new QSoundEffect(parent);
        fire->setSource(QUrl::fromLocalFile(assets.sounds.at("fire")));
        fire->setVolume(.45);
        fire->setLoopCount(QSoundEffect::Infinite);
        fire->play();
    }
    void stopOneShots() {
        auto copy = playing;
        playing.clear();
        for (auto *s : copy) {
            s->stop();
            s->deleteLater();
        }
    }
    void setMuted(bool m) {
        muted = m;
        if (m) {
            stopOneShots();
            setFire(false);
        }
    }
};
