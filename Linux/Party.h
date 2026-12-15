#pragma once

#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QElapsedTimer>
#include <QMenu>
#include <QMouseEvent>
#include <QRadialGradient>
#include <QRandomGenerator>
#include <QScreen>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QWidget>
#include <QWindow>
#ifdef HAVE_LAYERSHELL
#include <LayerShellQt/Shell>
#include <LayerShellQt/Window>
#endif

#include "Assets.h"
#include "Audio.h"
#include "Hyprland.h"
#include "Pet.h"

class Party : public QWidget {
  public:
    Assets assets;
    Audio audio;
    std::vector<Pet> pets;
    std::vector<Bolt> bolts;
    std::vector<Snowgrave> storms;
    QScreen *screen;
    QString resourcesDir;
    QRectF area;
    QPointF fireCenter;
    bool rest = false, hidden = false, paused = false, chooser = false, onTop = true,
         layered = false;
    QPointF chooserPos;
    double scale = 2;
    int clock = 0;
    QTimer timer;
    QSystemTrayIcon *tray = nullptr;
    QRegion lastDirty, lastMask;
    QPointF cursorCache;
    bool pointerHeld = false;
    QPoint heldAt;
    QTimer pointerTimer;
    int warpStyle = 0; // 0 unknown, 1 Lua dispatcher, 2 legacy movecursor
    Pet *dragPet = nullptr;
    QPointF dragStart, dragOriginal;
    bool dragMoving = false;
    QElapsedTimer dragClock;
    int hover = -1;

    QString prefsPath() const {
        return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
               "/deltapet/preferences.json";
    }

    Party(QScreen *scr, const QString &resources, bool layerShell)
        : audio(assets, this), screen(scr), resourcesDir(resources) {
        if (!assets.load(resources)) {
            qCritical("Could not load resources from %s", qPrintable(resources));
            ::exit(1);
        }
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_NoSystemBackground);
        setWindowFlag(Qt::FramelessWindowHint);
        setWindowTitle("DeltaPet");
        layered = layerShell && QGuiApplication::platformName() == "wayland";
        {
            QFile f(prefsPath());
            if (f.open(QIODevice::ReadOnly))
                onTop = QJsonDocument::fromJson(f.readAll()).object()["OnTop"].toBool(true);
        }
        applyLayer(true);
        if (layered)
            resize(screen->geometry().size());
        else {
            setGeometry(screen->geometry());
        }
        updateArea();
        std::vector<QString> ids = {"kris", "susie", "ralsei"};
        if (assets.sprites.count("noelle_down"))
            ids.push_back("noelle");
        for (size_t i = 0; i < ids.size(); i++) {
            double slot = double(i) - (ids.size() - 1) / 2.0;
            pets.emplace_back(
                ids[i], QPointF(area.left() + area.width() / 2 + slot * 90, area.bottom() - 80));
        }
        load();
        applyLayer();
        for (auto &p : pets)
            p.feet = p.home = clampPt(p.home);
        show();
        setupTray();
        connect(&timer, &QTimer::timeout, this, [this] { step(); });
        pointerTimer.setTimerType(Qt::PreciseTimer);
        connect(&pointerTimer, &QTimer::timeout, this, [this] { pullPointerBack(); });
        timer.start(1000 / 30);
        updateMask();
    }

    // Layer-shell compositors switch layers live; elsewhere the window manager hints are used.
    void applyLayer(bool first = false) {
        if (!layered) {
            bool wasVisible = isVisible();
            setWindowFlag(Qt::WindowStaysOnTopHint, onTop);
            setWindowFlag(Qt::WindowStaysOnBottomHint, !onTop);
            setWindowFlag(Qt::WindowDoesNotAcceptFocus, true);
            setWindowFlag(Qt::Tool, true);
            if (!first && wasVisible) {
                QWidget::show();
                lastMask = QRegion();
                updateMask();
            }
            return;
        }
#ifdef HAVE_LAYERSHELL
        if (first) {
            create();
            windowHandle()->setScreen(screen);
        }
        if (auto *lw = LayerShellQt::Window::get(windowHandle())) {
            lw->setLayer(onTop ? LayerShellQt::Window::LayerTop
                               : LayerShellQt::Window::LayerBottom);
            if (first) {
                lw->setAnchors(LayerShellQt::Window::Anchors(
                    LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom |
                    LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight));
                lw->setExclusiveZone(-1);
                lw->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
                lw->setScope("deltapet");
            }
        }
#endif
    }
    void toggleLayer() {
        if (chooser)
            closeChooser();
        onTop = !onTop;
        applyLayer();
        save();
        if (tray)
            syncTray();
    }

    void updateArea() {
        QRect g = screen->geometry(), a = screen->availableGeometry();
        area = QRectF(a.translated(-g.topLeft()));
    }

    // cursor (screen local)
    QPointF cursor(bool fresh = true) {
        if (fresh) {
            QString r = hyprRequest("cursorpos").trimmed();
            auto parts = r.split(',');
            if (parts.size() == 2) {
                bool a, b;
                double x = parts[0].trimmed().toDouble(&a), y = parts[1].trimmed().toDouble(&b);
                if (a && b)
                    cursorCache = QPointF(x, y) - QPointF(screen->geometry().topLeft());
            } else
                cursorCache = QPointF(QCursor::pos() - screen->geometry().topLeft());
        }
        return cursorCache;
    }

    // While Snowgrave has the pointer frozen it is hidden and kept on the ice block. Hiding works
    // by covering the screen so our blank cursor shows. Keeping it still means putting it back
    // every few milliseconds, which is often enough that a moving hand barely gets anywhere.
    void holdPointer(bool hold, QPointF at = {}) {
        if (hold == pointerHeld)
            return;
        pointerHeld = hold;
        if (hold) {
            heldAt = (at + QPointF(screen->geometry().topLeft())).toPoint();
            setCursor(Qt::BlankCursor);
            pullPointerBack();
            pointerTimer.start(8);
        } else {
            pointerTimer.stop();
            unsetCursor();
        }
        updateMask();
    }

    void pullPointerBack() {
        if (qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
            QCursor::setPos(heldAt);
        else
            warpHyprlandCursor(heldAt);
    }

    // Hyprland's Lua configuration dropped the plain "movecursor" dispatcher, so try its
    // replacement first and remember which spelling the running version accepts.
    void warpHyprlandCursor(QPoint to) {
        const QString lua =
            QString("dispatch hl.dsp.cursor.move({x=%1,y=%2})").arg(to.x()).arg(to.y());
        const QString legacy = QString("dispatch movecursor %1 %2").arg(to.x()).arg(to.y());
        if (warpStyle == 0) {
            // The first warp waits for the answer to learn which spelling works.
            warpStyle = hyprRequest(lua).trimmed() == "ok" ? 1 : 2;
            if (warpStyle == 2)
                hyprRequest(legacy);
            return;
        }
        hyprSend(warpStyle == 1 ? lua : legacy);
    }

    QPointF clampPt(QPointF p) const {
        return QPointF(clamp(p.x(), area.left() + 35 * scale, area.right() - 35 * scale),
                       clamp(p.y(), area.top() + 70 * scale, area.bottom() - 8));
    }

    QRectF body(const Pet &p) const {
        double w = (p.id == "susie" ? 30 : p.id == "noelle" ? 26 : 24) * scale;
        double h = (p.id == "susie" ? 43 : p.id == "noelle" ? 48 : 41) * scale;
        return QRectF(p.feet.x() - w / 2, p.feet.y() - h, w, h);
    }

    // A small soul stays on screen while hidden so there is always something to click.
    QRectF soulRect() const {
        double sz = 16 * 2;
        return QRectF(area.right() - sz - 14, area.bottom() - sz - 14, sz, sz)
            .adjusted(-6, -6, 6, 6);
    }

    // input region
    QRectF chooserRect() const {
        QRectF r(chooserPos, QSizeF(300, 184));
        return r;
    }
    void updateMask() {
        QRegion m;
        if (hidden)
            m = QRegion(soulRect().toAlignedRect());
        else if (chooser || pointerHeld)
            m = QRegion(rect());
        else {
            for (auto &p : pets)
                if (p.enabled)
                    m |= body(p).toAlignedRect();
        }
        if (m.isEmpty())
            m = QRegion(0, 0, 1, 1);
        if (m != lastMask) {
            windowHandle()->setMask(m);
            lastMask = m;
        }
    }

    // actions
    void beginDrag(Pet &p) {
        if (rest)
            return;
        if (p.action >= 0)
            audio.stopOneShots();
        p.action = -1;
        p.direction = "down";
        p.walkLeft = 0;
        p.wait = 90;
    }

    void attack(Pet &p) {
        if (rest) {
            audio.play("move");
            return;
        }
        if (p.action >= 0)
            return;
        p.action = 0;
        p.walkLeft = 0;
        p.direction = "down";
        // Noelle's Snowgrave sound starts with the spell itself.
        if (p.id != "noelle")
            audio.play(p.id == "susie" ? "charge" : p.id == "ralsei" ? "voice" : "select");
    }

    void showParty() {
        hidden = false;
        QWidget::show();
        updateMask();
        audio.setFire(rest);
        update();
    }

    void toggleVisible() {
        hidden = !hidden;
        if (hidden) {
            audio.stopOneShots();
            chooser = false;
            audio.setFire(false);
            bolts.clear();
            storms.clear();
            holdPointer(false);
            lastDirty = QRegion();
            updateMask();
            update();
        } else
            showParty();
    }

    void gather() {
        showParty();
        QPointF c = clampPt(cursor());
        if (rest) {
            fireCenter = c;
            seat();
        } else {
            int i = 0;
            for (auto &p : pets) {
                double slot = i++ - (pets.size() - 1) / 2.0;
                p.feet = p.home = clampPt(c + QPointF(slot * 45 * scale, 0));
                p.action = -1;
            }
        }
        updateMask();
        save();
        update();
    }

    void restoreAll() {
        for (auto &p : pets)
            p.enabled = true;
        audio.stopOneShots();
        if (rest)
            seat();
        else {
            int i = 0;
            QPointF c = pets[0].feet;
            for (auto &p : pets)
                if (!p.held) {
                    p.feet = p.home = clampPt(c + QPointF(i++ * 45 * scale, 0));
                }
        }
        updateMask();
        save();
        update();
    }

    void setScale(int s) {
        scale = s;
        if (rest)
            seat();
        for (auto &p : pets)
            p.feet = clampPt(p.feet);
        updateMask();
        save();
        update();
    }

    void toggleRest() {
        rest = !rest;
        audio.stopOneShots();
        bolts.clear();
        storms.clear();
        holdPointer(false);
        for (auto &p : pets)
            p.action = -1;
        if (rest) {
            for (auto &p : pets)
                if (p.enabled) {
                    fireCenter = clampPt(p.feet + QPointF(0, 10 * scale));
                    break;
                }
            for (auto &p : pets)
                p.before = p.feet;
            seat();
        } else
            for (auto &p : pets)
                p.feet = clampPt(p.before);
        updateMask();
        audio.setFire(rest && !hidden);
        save();
        update();
    }

    void seat() {
        std::vector<Pet *> en;
        for (auto &p : pets)
            if (p.enabled)
                en.push_back(&p);
        auto order = [](Pet *p) {
            return p->id == "kris" ? 0 : p->id == "ralsei" ? 1 : p->id == "noelle" ? 2 : 3;
        };
        std::sort(en.begin(), en.end(), [&](Pet *a, Pet *b) { return order(a) < order(b); });
        static const std::vector<std::vector<double>> columns = {
            {0}, {-33, 33}, {-33, 0, 33}, {-42, -14, 14, 42}};
        for (size_t i = 0; i < en.size(); i++) {
            double x = columns[en.size() - 1][i];
            bool back = x == 0 || (en.size() == 4 && (i == 1 || i == 2));
            en[i]->feet = fireCenter + QPointF(x * scale, back ? -25 * scale : -8 * scale);
        }
        QRectF b = campBounds();
        double dx = b.width() > area.width()
                        ? area.left() + (area.width() - b.width()) / 2 - b.left()
                        : clamp(b.left(), area.left(), area.right() - b.width()) - b.left();
        double dy = b.height() > area.height()
                        ? area.top() + (area.height() - b.height()) / 2 - b.top()
                        : clamp(b.top(), area.top(), area.bottom() - b.height()) - b.top();
        fireCenter += QPointF(dx, dy);
        for (auto *p : en)
            p->feet += QPointF(dx, dy);
    }

    QRectF campBounds() const {
        QRectF bounds(fireCenter.x() - 55 * scale, fireCenter.y() - 50 * scale, 110 * scale,
                      76 * scale);
        for (auto &pet : pets) {
            if (!pet.enabled)
                continue;
            double halfWidth = pet.id == "susie" ? 15 : 12, height = pet.id == "susie" ? 43 : 41;
            for (auto key : {pet.id + "_sit", pet.id + "_glance"}) {
                auto it = assets.sprites.find(key);
                if (it == assets.sprites.end())
                    continue;
                for (auto &f : it->second) {
                    halfWidth = std::max(halfWidth, std::max(f.x, f.img.width() - f.x));
                    height = std::max(height, f.y);
                }
            }
            bounds = bounds.united(QRectF(pet.feet.x() - halfWidth * scale,
                                          pet.feet.y() - height * scale, halfWidth * 2 * scale,
                                          (height + 2) * scale));
        }
        return bounds;
    }

    // simulation
    void step() {
        clock++;
        if (clock % 90 == 0) {
            updateArea();
            if (rest)
                seat();
            else
                for (auto &p : pets)
                    if (!p.held)
                        p.feet = clampPt(p.feet);
        }
        if (hidden || chooser)
            return;
        auto *rng = QRandomGenerator::global();
        for (auto &p : pets) {
            if (!p.enabled || p.held)
                continue;
            p.tick++;
            if (p.action >= 0) {
                p.action++;
                int t = p.action;
                if (p.id == "kris") {
                    if (t == 3)
                        audio.play("sword");
                    if (t >= 20)
                        p.action = -1;
                } else if (p.id == "susie") {
                    if (t < 45 && t % 3 == 1)
                        p.side = cursor().x() >= p.feet.x() ? 1 : -1;
                    if (t == 45) {
                        p.side = cursor().x() >= p.feet.x() ? 1 : -1;
                        bolts.emplace_back(p.feet + QPointF(3 * p.side * scale, -29 * scale),
                                           cursor(false), scale, p.side);
                        audio.play("swing");
                    }
                    if (t >= 63)
                        p.action = -1;
                } else if (p.id == "ralsei") {
                    for (int v : {2, 4, 6, 10, 12, 14})
                        if (t == v)
                            audio.play("voice");
                    if (t == 28)
                        audio.play("cast");
                    if (t == 44)
                        audio.play("heal");
                    if (t >= 65)
                        p.action = -1;
                } else {
                    snowgraveStep(p, t);
                }
            } else if (!rest && !paused) {
                if (p.wait-- > 0)
                    continue;
                if (p.walkLeft <= 0)
                    startLeg(p);
                const double speed = 1.1 * scale;
                QPointF d = p.direction == "left"    ? QPointF(-1, 0)
                            : p.direction == "right" ? QPointF(1, 0)
                            : p.direction == "up"    ? QPointF(0, -1)
                                                     : QPointF(0, 1);
                QPointF next = clampPt(p.feet + d * speed);
                bool blocked = false;
                for (auto &o : pets)
                    if (&o != &p && o.enabled && std::abs(o.feet.x() - next.x()) < 23 * scale &&
                        std::abs(o.feet.y() - next.y()) < 16 * scale)
                        blocked = true;
                if (blocked) {
                    p.walkLeft = 0;
                    p.hasTarget = false;
                } else {
                    p.feet = next;
                    p.walkLeft -= speed;
                }
                if (p.walkLeft <= 0) {
                    bool arrived = !p.hasTarget || distance(p.feet, p.target) < 12 * scale;
                    p.wait = arrived ? rng->bounded(40, 110) : rng->bounded(6, 30);
                    p.direction = "down";
                }
            }
        }
        for (auto &st : storms)
            st.age++;
        storms.erase(std::remove_if(storms.begin(), storms.end(),
                                    [](const Snowgrave &st) { return st.finished(); }),
                     storms.end());
        auto frozen = std::find_if(storms.begin(), storms.end(),
                                   [](const Snowgrave &st) { return st.holdsPointer(); });
        if (frozen != storms.end())
            holdPointer(true, frozen->target);
        else
            holdPointer(false);
        if (!bolts.empty()) {
            QPointF target = cursor();
            for (auto &b : bolts) {
                b.age++;
                if (b.hitIdx < 0)
                    b.advance(target, QRectF(rect()));
                if (b.age == b.arrival())
                    audio.play("hit");
            }
        }
        bolts.erase(
            std::remove_if(bolts.begin(), bolts.end(), [](const Bolt &b) { return b.finished(); }),
            bolts.end());
        updateMask();
        invalidate();
    }

    QRegion dirtyRegion() const {
        QRegion r;
        if (hidden)
            return QRegion(soulRect().toAlignedRect().adjusted(-4, -4, 4, 4));
        if (rest)
            r |= QRectF(fireCenter.x() - 75 * scale, fireCenter.y() - 80 * scale, 150 * scale,
                        110 * scale)
                     .toAlignedRect();
        for (auto &p : pets)
            if (p.enabled)
                r |= QRectF(p.feet.x() - 60 * scale, p.feet.y() - 90 * scale, 120 * scale,
                            110 * scale)
                         .toAlignedRect();
        for (auto &b : bolts) {
            QRectF br;
            for (int i = std::max(0, b.age - 18); i <= std::min<int>(b.age + 1, b.path.size() - 1);
                 i++)
                br = br.united(QRectF(b.path[i].first - QPointF(30 * scale, 30 * scale),
                                      QSizeF(60 * scale, 60 * scale)));
            br = br.united(QRectF(b.path.back().first - QPointF(60 * scale, 60 * scale),
                                  QSizeF(120 * scale, 120 * scale)));
            r |= br.toAlignedRect();
        }
        for (auto &st : storms)
            r |= st.bounds().toAlignedRect();
        if (chooser)
            r |= chooserRect().toAlignedRect().adjusted(-4, -4, 4, 4);
        return r;
    }
    static double distance(QPointF a, QPointF b) {
        return std::hypot(a.x() - b.x(), a.y() - b.y());
    }

    // Pets roam the whole screen: each picks a destination, then walks there in straight legs.
    void startLeg(Pet &p) {
        auto *rng = QRandomGenerator::global();
        if (!p.hasTarget || distance(p.feet, p.target) < 12 * scale) {
            p.target = QPointF(
                area.left() + 35 * scale + rng->generateDouble() * (area.width() - 70 * scale),
                area.top() + 70 * scale + rng->generateDouble() * (area.height() - 70 * scale - 8));
            p.hasTarget = true;
        }
        double dx = p.target.x() - p.feet.x(), dy = p.target.y() - p.feet.y();
        bool horizontal = std::abs(dx) > std::abs(dy) ? rng->bounded(10) < 7 : rng->bounded(10) < 3;
        if (horizontal) {
            p.direction = dx < 0 ? "left" : "right";
            p.walkLeft = std::min(std::abs(dx), 320 * scale);
        } else {
            p.direction = dy < 0 ? "up" : "down";
            p.walkLeft = std::min(std::abs(dy), 220 * scale);
        }
        p.walkLeft = std::max(p.walkLeft, 8 * scale);
    }

    // Noelle: ready pose, arms out, then pillars of ice at the pointer.
    void snowgraveStep(Pet &p, int t) {
        if (t == 1)
            audio.play("snowgrave");
        if (t < 30 && t % 3 == 1)
            p.aim = cursor();
        if (t == 30) {
            p.aim = cursor();
            storms.emplace_back(p.aim, scale, QRectF(rect()));
        }
        if (t >= 75)
            p.action = -1;
    }

    void invalidate() {
        QRegion now = dirtyRegion();
        update(now | lastDirty);
        lastDirty = now;
    }

    // painting
    void paintEvent(QPaintEvent *e) override {
        QPainter p(this);
        p.setClipRegion(e->region());
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(e->rect(), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        if (hidden) {
            QRectF sr = soulRect();
            assets.draw(p, "soul", 0, sr.center(), 2, false, .75);
            return;
        }
        if (rest)
            drawFire(p);
        std::vector<Pet *> order;
        for (auto &pt : pets)
            if (pt.enabled)
                order.push_back(&pt);
        std::stable_sort(order.begin(), order.end(),
                         [](Pet *a, Pet *b) { return a->feet.y() < b->feet.y(); });
        for (auto *pt : order)
            drawPet(p, *pt);
        for (auto &st : storms)
            st.draw(p, assets);
        for (auto &b : bolts)
            b.draw(p, assets);
        if (chooser)
            drawChooser(p);
    }

    // White crosses and plus signs drifting off Noelle while she gathers the spell.
    void drawCastSparkles(QPainter &p, QPointF feet, int t) {
        for (int i = 0; i < 9; i++) {
            int age = (t + i * 5) % 30;
            double x = ((i * 7919) % 61 - 30) * scale;
            double y = (-20 - (i * 104729) % 41 - age * .6) * scale;
            QPointF at = feet + QPointF(x, y);
            double u = scale;
            QColor color(255, 255, 255, int(255 * (1 - age / 30.0)));
            auto dot = [&](double dx, double dy) {
                p.fillRect(QRectF(at.x() + dx * u, at.y() + dy * u, u, u), color);
            };
            dot(0, 0);
            if (i % 2) {
                dot(-1, -1);
                dot(1, -1);
                dot(-1, 1);
                dot(1, 1);
            } else {
                dot(-1, 0);
                dot(1, 0);
                dot(0, -1);
                dot(0, 1);
            }
        }
    }

    void drawPet(QPainter &p, Pet &pet) {
        QString key = pet.id + "_" + pet.direction;
        int f = pet.walkLeft > 0 ? pet.tick / 5 % 4 : 0;
        bool flip = false;
        int t = pet.action;
        QPointF feet = pet.feet;
        if (rest) {
            key = pet.id + "_sit";
            f = 0;
            flip = pet.feet.x() > fireCenter.x();
            if (pet.id == "susie") {
                double time = clock / 30.0;
                double phase = std::fmod(time + 1.64, 4.35);
                f = phase < .83 ? 0 : phase < 1.48 ? 1 : phase < 2.41 ? 2 : phase < 3.16 ? 1 : 0;
                if (std::fmod(time + 7, 12.8) < 1.14)
                    key = "susie_glance";
            }
        } else if (t >= 0) {
            if (pet.id == "kris") {
                key = t < 3 ? "kris_ready" : "kris_swing";
                f = t < 3 ? 0 : std::min(6, (t - 3) / 2);
            } else if (pet.id == "susie") {
                key = (t < 35 || t >= 63) ? "susie_ready" : "susie_cast";
                f = t < 35 ? t / 5 % 4 : t >= 63 ? 0 : (t - 35) / 2;
                flip = pet.side < 0;
            } else if (pet.id == "ralsei") {
                key = t < 28 ? "ralsei_blush" : t < 36 ? "ralsei_ready" : "ralsei_cast";
                f = t < 28 ? 0 : t < 36 ? (t - 28) / 2 : std::min(10, (t - 36) / 2);
            } else {
                bool casting = t >= 14 && t < 60;
                key = casting ? "noelle_cast" : "noelle_ready";
                f = casting ? std::min(3, (t - 14) / 5) : 0;
                flip = pet.aim.x() < pet.feet.x();
            }
        }
        assets.draw(p, key, f, feet, scale, flip);
        if (pet.id == "susie" && t >= 0 && t < 35)
            for (int i = 0; i < 6; i++) {
                int age = (t + 3 * i) % 18;
                if (t + 1 < 3 * i)
                    continue;
                double angle = i * 2.4 + age * .035, r = (18 - age) * 1.12 * scale;
                assets.draw(p, "star", age / 3,
                            feet + QPointF(19 * pet.side * scale + std::cos(angle) * r,
                                           -46 * scale + std::sin(angle) * r),
                            scale, false, .85);
            }
        if (pet.id == "noelle" && t >= 14 && t < 66)
            drawCastSparkles(p, feet, t);
        if (pet.id == "ralsei" && t >= 44 && t < 64)
            for (int i = 0; i < 10; i++) {
                int age = t - 44 - i / 2;
                if (age < 0 || age > 15)
                    continue;
                double x = (i % 2 == 0 ? 1 : -1) * (4 + i * 7 % 13 + age * .55);
                double y = -(2 + i * 13 % 29 + age * (3.5 + i % 3 * .4) - .1 * age * age);
                assets.draw(p, "sparkle", age / 4, feet + QPointF(x * scale, y * scale), scale * .6,
                            false, std::min(1.0, (16 - age) / 9.0),
                            i * 2.4 - std::max(0, age - 5) * .175);
            }
    }

    static QColor ink(int rgb, double alpha = 1) {
        return QColor((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255,
                      int(clamp(alpha * 255, 0.0, 255.0)));
    }

    void drawFire(QPainter &p) {
        p.save();
        p.translate(fireCenter);
        p.scale(scale, scale);
        double t = clock / 3; // integer division on purpose (10 fps flicker)
        double heat = .90 + .08 * std::sin(t * 1.8) + .06 * std::sin(t * .71);
        auto box = [&](int x, int y, int w, int h, int rgb, double alpha = 1) {
            p.fillRect(QRectF(x, -y - h, w, h), ink(rgb, alpha));
        };
        auto glow = [&](double y, double radius, double alpha, double squash = 1) {
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.translate(0, -y);
            p.scale(1, squash);
            QRadialGradient g(QPointF(0, 0), radius);
            g.setColorAt(0, ink(0xff941f, alpha * heat));
            g.setColorAt(.5, ink(0xff400a, alpha * heat * .38));
            g.setColorAt(1, ink(0xff3b0a, 0));
            p.setBrush(g);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(0, 0), radius, radius);
            p.restore();
        };
        auto round = [](double v) { return int(std::round(v)); };
        for (auto &pet : pets) {
            if (!pet.enabled)
                continue;
            int x = int((pet.feet.x() - fireCenter.x()) / scale),
                y = int((fireCenter.y() - pet.feet.y()) / scale);
            box(x - 12, y - 1, 24, 3, 0x1c1024, .25);
            box(x - 9, y - 2, 18, 1, 0x1c1024, .16);
        }
        box(-15, -3, 30, 5, 0x211329, .34);
        box(-11, -4, 22, 1, 0x211329, .22);
        glow(9, 55, .17, .46);
        glow(0, 46, .35, .42);
        glow(10, 32, .38);
        auto stone = [&](int x, int y, int w) {
            box(x, y, w, 3, 0x27192c);
            box(x + 1, y + 3, w - 2, 1, 0x27192c);
            box(x + 1, y + 1, w - 2, 2, 0x685060);
            box(x + 1, y + 2, w - 3, 1, 0xab7462);
            box(x + 2, y + 3, w - 4, 1, 0xf29553);
        };
        for (int x : {-12, -6, 0, 6})
            stone(x, 3, 6);
        for (int x = -10; x <= 10; x++) {
            int y = 2 + round(x * .19);
            box(x, y - 2, 1, 6, 0x361727);
            box(x, y, 1, 3, 0x934328);
            box(x, y + 2, 1, 1, 0xff8940);
            box(x, 2 - y, 1, 5, 0x381623);
            box(x, 3 - y, 1, 3, 0x713120);
            box(x, 5 - y, 1, 1, 0xce5a25);
        }
        auto tongue = [&](int x, int height, double width, double phase, int color) {
            for (int row = 0; row < height; row++) {
                double u = double(row) / height;
                double drift =
                    (1.8 * std::sin(phase + u * 5 - t * .84) + 1.2 * std::sin(phase + t * .43)) * u;
                int radius =
                    round(width * std::pow(1 - u, .83) * (.8 + .2 * std::sin(u * 7 + phase + t)));
                box(x + round(drift) - radius, 3 + row, 2 * radius + 1, 1, color);
            }
        };
        int height = int(17 * heat + 2 * std::sin(t * .88));
        tongue(-5, 10 + int(3 * std::sin(t)), 4, 0, 0xe53d20);
        tongue(5, 12 + int(3 * std::cos(t * .65)), 4, 1, 0xf24718);
        tongue(0, height + 2, 7, 1.7, 0xff5716);
        tongue(-4, 10 + int(2 * std::sin(t)), 3, .3, 0xff9e16);
        tongue(4, 9 + int(2 * std::cos(t)), 3, 1, 0xffac24);
        tongue(0, height, 6, 1.7, 0xffa419);
        tongue(-1, int(10 * heat), 5, 1.2, 0xffec55);
        tongue(2, 6 + int(2 * std::sin(t)), 3, .4, 0xffec55);
        tongue(0, int(6 * heat), 3, 2, 0xfffed1);
        struct S {
            int x, y, w;
        };
        for (S s :
             {S{-16, 0, 6}, S{-12, -3, 7}, S{-6, -5, 6}, S{0, -5, 7}, S{7, -3, 6}, S{11, 0, 5}})
            stone(s.x, s.y, s.w);
        for (int i = 0; i < 5; i++) {
            double duration = 19 + i * 7 % 17;
            double progress = std::fmod(t + i * 7, duration) / duration;
            double y = 10 + progress * (19 + i * 13 % 17);
            double x =
                5 * std::sin(i * 13) + std::sin(t * .32 + i) * 3 + progress * (i % 2 == 0 ? 8 : -8);
            box(int(x), int(y), 1, i % 3 == 0 ? 2 : 1, i % 2 == 0 ? 0xffde63 : 0xff8430,
                std::sin(kPi * progress) * .95);
        }
        p.restore();
    }

    // chooser (drawn inside the overlay)
    void openChooser(Pet &pet) {
        audio.play("open");
        chooser = true;
        double x = clamp(pet.feet.x() + 30 * scale, area.left(), area.right() - 300);
        double y = clamp(pet.feet.y() - 190, area.top(), area.bottom() - 184);
        chooserPos = QPointF(x, y);
        updateMask();
        invalidate();
        update();
    }
    void closeChooser() {
        chooser = false;
        hover = -1;
        updateMask();
        update();
        lastDirty = QRegion();
    }

    QRectF colRect(int i) const {
        double width = 288.0 / pets.size();
        return QRectF(chooserPos + QPointF(9 + i * width, 3), QSizeF(width, 100));
    }
    QRectF checkRect(int i) const {
        return QRectF(colRect(i).center().x() - 7, chooserPos.y() + 108, 14, 14);
    }
    QRectF footRect(int i) const {
        return QRectF(chooserPos + QPointF(9 + i * 57.6, 132), QSizeF(57.6, 45));
    }

    void drawChooser(QPainter &p) {
        QRectF box = chooserRect();
        p.fillRect(box, Qt::black);
        p.setPen(QPen(Qt::white, 3));
        p.setBrush(Qt::NoBrush);
        p.drawRect(box.adjusted(1.5, 1.5, -1.5, -1.5));
        for (size_t i = 0; i < pets.size(); i++) {
            Pet &pt = pets[i];
            QRectF c = colRect(i);
            if (hover == i) {
                p.setPen(QPen(QColor(255, 255, 255, 90), 2));
                p.drawRect(c.adjusted(2, 2, -2, -2));
            }
            // Full portraits (Noelle's) are drawn at their own size, small icons at double size.
            bool portrait = assets.sprites.at(pt.id + "_face")[0].img.width() > 40;
            assets.draw(p, pt.id + "_face", 0, QPointF(c.center().x(), c.top() + 71),
                        portrait ? 1 : 2);
            assets.draw(p, pt.id + "_name", 0, QPointF(c.center().x(), c.top() + 89), 1);
            QRectF cb = checkRect(i);
            p.setPen(QPen(Qt::white, 2));
            p.setBrush(Qt::black);
            p.drawRect(cb.adjusted(1, 1, -1, -1));
            if (pt.enabled)
                p.fillRect(cb.adjusted(4, 4, -4, -4), Qt::white);
        }
        for (int i = 0; i < 5; i++) {
            QRectF r = footRect(i);
            p.setPen(QPen(hover == 10 + i ? Qt::white : QColor(120, 120, 120), 2));
            p.setBrush(Qt::black);
            p.drawRect(r.adjusted(1, 1, -1, -1));
            QPointF o = r.center() - QPointF(17.5, 17);
            p.save();
            p.translate(o);
            p.setPen(Qt::NoPen);
            auto R = [&](QColor c, double x, double y, double w, double h) {
                p.fillRect(QRectF(x, y, w, h), c);
            };
            if (i == 0) {
                R(QColor(139, 69, 19), 5, 27, 26, 4);
                R(QColor(255, 69, 0), 8, 14, 21, 13);
                R(QColor(255, 69, 0), 14, 5, 7, 15);
                R(QColor(255, 165, 0), 12, 17, 13, 10);
                R(QColor(250, 250, 210), 16, 21, 6, 6);
            } else if (i == 2) { // whole party
                for (int k = 0; k < 3; k++) {
                    R(Qt::white, 4 + k * 10, 12, 7, 7);
                    R(Qt::white, 5 + k * 10, 20, 5, 9);
                }
            } else if (i == 4) { // hide (closed eye)
                R(Qt::white, 3, 15, 29, 4);
                for (int k = 0; k < 5; k++)
                    R(Qt::white, 5 + k * 6, 19, 2, 5);
            } else if (i == 3) { // on top / behind
                R(onTop ? QColor(120, 120, 120) : Qt::white, 4, 5, 20, 16);
                R(onTop ? Qt::white : QColor(120, 120, 120), 12, 14, 20, 16);
            } else {
                R(Qt::white, 5, 13, 6, 10);
                R(Qt::white, 11, 9, 4, 18);
                R(Qt::white, 15, 6, 4, 24);
                if (audio.fireMuted) {
                    p.setPen(QPen(Qt::red, 3));
                    p.drawLine(QPointF(23, 12), QPointF(32, 23));
                    p.drawLine(QPointF(32, 12), QPointF(23, 23));
                } else {
                    R(Qt::white, 23, 12, 3, 12);
                    R(Qt::white, 29, 7, 3, 22);
                }
            }
            p.restore();
        }
    }

    int chooserHit(QPointF pt) const {
        for (int i = 0; i < int(pets.size()); i++) {
            if (checkRect(i).adjusted(-4, -4, 4, 4).contains(pt))
                return 20 + i;
            if (colRect(i).contains(pt))
                return i;
        }
        for (int i = 0; i < 5; i++)
            if (footRect(i).contains(pt))
                return 10 + i;
        return -1;
    }

    void chooserClick(QPointF pt) {
        if (!chooserRect().contains(pt)) {
            closeChooser();
            return;
        }
        int h = chooserHit(pt);
        if (h >= 0 && h < 10) {
            for (auto &o : pets)
                o.enabled = (&o == &pets[h]);
            audio.stopOneShots();
            audio.play("select");
            if (rest)
                seat();
            updateMask();
            save();
            closeChooser();
        } else if (h >= 20) {
            Pet &pt2 = pets[h - 20];
            int count =
                std::count_if(pets.begin(), pets.end(), [](const Pet &x) { return x.enabled; });
            if (pt2.enabled && count == 1)
                return;
            pt2.enabled = !pt2.enabled;
            if (!pt2.enabled) {
                pt2.action = -1;
                audio.stopOneShots();
            }
            audio.play("select");
            if (rest)
                seat();
            save();
            update();
        } else if (h == 10) {
            closeChooser();
            toggleRest();
        } else if (h == 14) {
            closeChooser();
            toggleVisible();
        } else if (h == 12) {
            restoreAll();
            closeChooser();
        } else if (h == 13) {
            toggleLayer();
        } else if (h == 11) {
            audio.fireMuted = !audio.fireMuted;
            audio.setFire(rest && !hidden);
            save();
            update();
        }
    }

    // mouse
    Pet *petAt(QPointF pt) {
        Pet *best = nullptr;
        for (auto &p : pets)
            if (p.enabled && body(p).contains(pt) && (!best || p.feet.y() >= best->feet.y()))
                best = &p;
        return best;
    }

    void mousePressEvent(QMouseEvent *e) override {
        QPointF pt = e->position();
        if (hidden) {
            if (soulRect().contains(pt))
                toggleVisible();
            return;
        }
        if (chooser) {
            chooserClick(pt);
            return;
        }
        Pet *p = petAt(pt);
        if (!p)
            return;
        if (e->button() == Qt::LeftButton) {
            dragPet = p;
            dragStart = pt;
            dragOriginal = p->feet;
            dragMoving = false;
            p->held = true;
            dragClock.start();
            cursorCache = pt;
        } else if (e->button() == Qt::RightButton) {
            openChooser(*p);
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        QPointF pt = e->position();
        if (chooser) {
            int h = chooserHit(pt);
            if (h >= 20)
                h = -1;
            if (h != hover) {
                hover = h;
                update(chooserRect().toAlignedRect());
            }
            return;
        }
        if (!dragPet)
            return;
        QPointF delta = pt - dragStart;
        if (!dragMoving && std::hypot(delta.x(), delta.y()) >= 4) {
            beginDrag(*dragPet);
            dragMoving = true;
        }
        if (dragMoving) {
            if (rest) {
                fireCenter = fireCenter + (dragOriginal + delta - dragPet->feet);
                seat();
            } else
                dragPet->feet = clampPt(dragOriginal + delta);
            dragPet->home = dragPet->feet;
            updateMask();
            invalidate();
        }
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton || !dragPet)
            return;
        Pet *p = dragPet;
        dragPet = nullptr;
        p->held = false;
        if (!dragMoving && dragClock.elapsed() < 330)
            attack(*p);
        save();
    }

    // tray & persistence
    void setupTray() {
        if (!QSystemTrayIcon::isSystemTrayAvailable())
            return;
        tray = new QSystemTrayIcon(QIcon(resourcesDir + "/Tray.png"), this);
        tray->setToolTip("DeltaPet");
        auto *m = new QMenu();
        m->addAction("Gather friends", [this] { gather(); });
        m->addAction("Campfire", [this] { toggleRest(); });
        m->addAction("Bring back whole party", [this] { restoreAll(); });
        layerAct = m->addAction("Show on top of windows", [this] { toggleLayer(); });
        layerAct->setCheckable(true);
        layerAct->setChecked(onTop);
        m->addAction("Show / hide", [this] { toggleVisible(); });
        m->addAction("Pause / resume walking", [this] {
            paused = !paused;
            save();
        });
        m->addAction("Sound on / off", [this] {
            audio.setMuted(!audio.muted);
            audio.setFire(rest && !hidden);
            save();
        });
        for (int s : {1, 2, 3})
            m->addAction(QString("Size ×%1").arg(s), [this, s] { setScale(s); });
        m->addAction("Quit", [] { QApplication::quit(); });
        tray->setContextMenu(m);
        connect(tray, &QSystemTrayIcon::activated, this, [this](auto reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                toggleVisible();
        });
        tray->show();
    }
    QAction *layerAct = nullptr;
    void syncTray() {
        if (layerAct)
            layerAct->setChecked(onTop);
    }

    void save() {
        QDir().mkpath(QFileInfo(prefsPath()).absolutePath());
        QJsonArray arr;
        for (auto &p : pets)
            arr.append(QJsonObject{
                {"Id", p.id}, {"X", p.home.x()}, {"Y", p.home.y()}, {"Enabled", p.enabled}});
        QJsonObject o{{"Scale", scale},
                      {"OnTop", onTop},
                      {"Paused", paused},
                      {"Muted", audio.muted},
                      {"FireMuted", audio.fireMuted},
                      {"Pets", arr}};
        QFile f(prefsPath());
        if (f.open(QIODevice::WriteOnly))
            f.write(QJsonDocument(o).toJson());
    }
    void load() {
        QFile f(prefsPath());
        if (!f.open(QIODevice::ReadOnly))
            return;
        auto o = QJsonDocument::fromJson(f.readAll()).object();
        if (o.isEmpty())
            return;
        scale = clamp(o["Scale"].toDouble(2), 1.0, 3.0);
        paused = o["Paused"].toBool();
        onTop = o["OnTop"].toBool(true);
        audio.muted = o["Muted"].toBool();
        audio.fireMuted = o["FireMuted"].toBool();
        for (auto v : o["Pets"].toArray()) {
            auto s = v.toObject();
            for (auto &p : pets)
                if (p.id == s["Id"].toString()) {
                    p.home = QPointF(s["X"].toDouble(), s["Y"].toDouble());
                    p.enabled = s["Enabled"].toBool(true);
                }
        }
        if (std::none_of(pets.begin(), pets.end(), [](const Pet &p) { return p.enabled; }))
            pets[0].enabled = true;
    }

    void command(const QString &c) {
        if (c == "show")
            showParty();
        else if (c == "toggle")
            toggleVisible();
        else if (c == "gather")
            gather();
        else if (c == "campfire")
            toggleRest();
        else if (c == "layer")
            toggleLayer();
        else if (c == "top") {
            if (chooser)
                closeChooser();
            onTop = true;
            applyLayer();
            save();
            if (tray)
                syncTray();
        } else if (c == "bottom") {
            if (chooser)
                closeChooser();
            onTop = false;
            applyLayer();
            save();
            if (tray)
                syncTray();
        } else if (c == "all")
            restoreAll();
        else if (c == "snowgrave") {
            for (auto &p : pets)
                if (p.id == "noelle" && p.enabled)
                    attack(p);
        } else if (c == "buster") {
            for (auto &p : pets)
                if (p.id == "susie" && p.enabled)
                    attack(p);
        } else if (c == "quit")
            QApplication::quit();
    }
};
