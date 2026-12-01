#include "Explorer.h"

#include <android/log.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <unordered_set>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

namespace {

struct Sim {
    Player p;
    int bounceCd = 0;
};

bool inAny(const std::vector<Box>& v, const Vec2& c) {
    const Box pb = {c.x - Player::kWidth / 2, c.y - Player::kHeight / 2, c.x + Player::kWidth / 2, c.y + Player::kHeight / 2};
    for (const auto& b : v) if (pb.l < b.r && pb.r > b.l && pb.b < b.t && pb.t > b.b) return true;
    return false;
}

long long keyOf(const Vec2& p) {
    return (static_cast<long long>(std::lround(p.x / 8.0f)) << 24) ^ static_cast<long long>(std::lround(p.y / 8.0f) + 100000);
}

}  // namespace

ExploreResult exploreLevel(const LevelDef& level, const CollisionWorld& world, const Player& proto, const Vec2& spawn,
                           const std::vector<Box>& fallBoxes, const std::vector<Box>& exitBoxes, const std::string& outPath) {
    ExploreResult res;
    const auto t0 = std::chrono::steady_clock::now();
    auto elapsed = [&]() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    const float floorY = -300.0f;                       // por debajo de esto, caida al vacio
    const float ceilY = level.size.height + 600.0f;
    const float maxXLvl = level.size.width + 600.0f;
    const float dt = 1.0f / 60.0f;

    struct Node { Vec2 pos; };
    std::vector<Node> nodes;
    std::deque<size_t> queue;
    std::unordered_set<long long> seen;
    std::vector<Vec2> landings;                         // para la salida a archivo
    bool exitHit = false;

    auto stepSim = [&](Sim& s, bool l, bool r, bool jumpPressed, bool jumpHeld) {
        PlayerInput in;
        in.left = l; in.right = r; in.jumpPressed = jumpPressed; in.jumpHeld = jumpHeld;
        s.p.step(dt, in, world);
        // rebote de setas (igual que LevelScene)
        if (s.bounceCd > 0) --s.bounceCd;
        Vec2 bv;
        const Vec2 pp = s.p.position();
        if (s.bounceCd <= 0 && world.bounceAt({pp.x - Player::kWidth / 2, pp.y - Player::kHeight / 2, pp.x + Player::kWidth / 2, pp.y + Player::kHeight / 2}, &bv)) {
            s.p.propel(bv.x, bv.y);
            s.bounceCd = 18;
        }
    };
    // 0 = sigue, 1 = aterrizo, 2 = murio / fuera
    auto status = [&](const Sim& s) {
        const Vec2 pp = s.p.position();
        if (pp.y < floorY || pp.y > ceilY || pp.x < -600 || pp.x > maxXLvl) return 2;
        if (inAny(fallBoxes, pp)) return 2;
        return s.p.onGround() ? 1 : 0;
    };
    auto addNode = [&](const Vec2& p) {
        if (nodes.size() >= 120000) return;
        if (!seen.insert(keyOf(p)).second) return;
        nodes.push_back({p});
        queue.push_back(nodes.size() - 1);
        res.maxX = std::max(res.maxX, p.x);
    };
    auto checkExit = [&](const Sim& s) { if (!exitHit && inAny(exitBoxes, s.p.position())) exitHit = true; };

    // ---- nodo inicial: dejar caer al jugador desde el punto de inicio
    {
        Sim s; s.p = proto; s.p.detachSprite(); s.p.respawn(spawn);
        for (int i = 0; i < 600 && status(s) == 0; ++i) { stepSim(s, false, false, false, false); checkExit(s); }
        if (status(s) == 1) addNode(s.p.position());
        else { LOGI("EXPLORA aviso: el punto de inicio no llega a un suelo"); }
    }

    while (!queue.empty()) {
        if (elapsed() > 40.0) { res.timedOut = true; break; }
        const Node n = nodes[queue.front()];
        queue.pop_front();
        // ---- caminar a izquierda/derecha (nodos cada 6 fotogramas); si se cae de un borde, se sigue simulando hasta aterrizar
        for (int dir = -1; dir <= 1; dir += 2) {
            Sim s; s.p = proto; s.p.detachSprite(); s.p.respawn(n.pos);
            // asentar en el suelo
            for (int i = 0; i < 3; ++i) stepSim(s, false, false, false, false);
            bool wasAir = false;
            for (int f = 1; f <= 240; ++f) {
                stepSim(s, dir < 0, dir > 0, false, false);
                checkExit(s);
                const int st = status(s);
                if (st == 2) { ++res.fallsInto; break; }
                if (st == 0) wasAir = true;
                if (st == 1 && (wasAir || f % 6 == 0)) { addNode(s.p.position()); wasAir = false; }
                if (st == 1 && std::fabs(s.p.vx()) < 0.01f && f > 6) break;     // bloqueado por una pared
            }
        }
        // ---- saltar: 3 alturas de salto x 3 direcciones en el aire (se mantiene la direccion durante el vuelo)
        static const int holds[3] = {3, 7, 12};
        for (int h = 0; h < 3; ++h) {
            for (int dir = -1; dir <= 1; ++dir) {
                Sim s; s.p = proto; s.p.detachSprite(); s.p.respawn(n.pos);
                for (int i = 0; i < 3; ++i) stepSim(s, false, false, false, false);
                for (int f = 0; f < 260; ++f) {
                    stepSim(s, dir < 0, dir > 0, f == 0, f < holds[h]);
                    checkExit(s);
                    const int st = status(s);
                    if (st == 2) { ++res.fallsInto; break; }
                    if (st == 1 && f > 2) { addNode(s.p.position()); break; }
                }
            }
        }
    }
    res.nodes = nodes.size();
    res.exitReached = exitHit;
    res.seconds = elapsed();
    for (const auto& n : nodes) { res.minY = std::min(res.minY, n.pos.y); res.points.push_back(n.pos); }
    // archivo con los puntos alcanzados (para dibujarlos fuera)
    if (FILE* f = fopen(outPath.c_str(), "w")) {
        fprintf(f, "{\"level\":\"%s\",\"size\":[%.0f,%.0f],\"nodes\":[", level.name.c_str(), level.size.width, level.size.height);
        for (size_t i = 0; i < nodes.size(); ++i) fprintf(f, "%s[%.0f,%.0f]", i ? "," : "", nodes[i].pos.x, nodes[i].pos.y);
        fprintf(f, "],\"exit\":[");
        for (size_t i = 0; i < exitBoxes.size(); ++i) fprintf(f, "%s[%.0f,%.0f,%.0f,%.0f]", i ? "," : "", exitBoxes[i].l, exitBoxes[i].b, exitBoxes[i].r, exitBoxes[i].t);
        fprintf(f, "],\"fall\":[");
        for (size_t i = 0; i < fallBoxes.size(); ++i) fprintf(f, "%s[%.0f,%.0f,%.0f,%.0f]", i ? "," : "", fallBoxes[i].l, fallBoxes[i].b, fallBoxes[i].r, fallBoxes[i].t);
        fprintf(f, "]}\n");
        fclose(f);
    }
    return res;
}

}  // namespace fl
