// Headless replica of the original engine.cpp mainloop (AI mode), for benchmarking v1 weights.
// Faithful to the original: one key per loop iteration, gravity every 2nd iteration,
// same scoring, hold rules, spawn positions and game-over check. Only SFML/rendering removed,
// and the piece RNG is a seeded mt19937 so games are reproducible.
#include <vector>
#include <map>
#include <random>
#include <thread>
#include <atomic>
#include <mutex>
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <cmath>
#include "../../src/tetris_movement.h"
#include "ai_switchable.h"

void remove_piece(const std::vector<std::pair<int, int> >& loc, std::vector<std::vector<char> >& g) { for (auto p : loc) g[p.first][p.second] = '.'; }
void add_piece(const std::vector<std::pair<int, int> >& loc, std::vector<std::vector<char> >& g, const char& c) { for (auto p : loc) g[p.first][p.second] = c; }

struct Result { long long score = 0, lines = 0, pieces = 0; bool capped = false; };

Result play(const std::vector<std::vector<double>>& w1, const std::vector<double>& w2, uint32_t seed, long long line_cap) {
    std::mt19937 rng(seed);
    const std::vector<char> piece_types = {'O', 'T', 'J', 'L', 'Z', 'S', 'I'};
    std::map<char, std::vector<std::pair<int, int> > > sp;
    sp['O'] = {{0,4},{0,5},{1,4},{1,5}};
    sp['T'] = {{1,4},{0,4},{1,3},{1,5}};
    sp['J'] = {{1,4},{1,5},{1,3},{0,3}};
    sp['L'] = {{1,4},{1,3},{1,5},{0,5}};
    sp['Z'] = {{1,4},{0,4},{0,3},{1,5}};
    sp['S'] = {{1,4},{0,4},{1,3},{0,5}};
    sp['I'] = {{0,4},{0,5},{0,3},{0,6}};
    auto draw = [&]() { return piece_types[rng() % 7]; };

    std::vector<std::vector<char> > pieces(24, std::vector<char>(10, '.'));
    char current_piece = '.';
    std::vector<std::pair<int, int> > loc(4, {-1, -1});
    char next_piece = draw(), hold_piece = '.';
    bool recent_switch = false, last_tet = false, next_on_board = false;
    char key = '.';
    std::vector<char> moves;
    Result r;
    long long iterator = 0;

    while (true) {
        if (iterator++ % 2 == 0) {                       // gravity tick
            if (current_piece == '.') {
                if (line_cap && r.lines >= line_cap) { r.capped = true; return r; }
                next_on_board = true;
                current_piece = next_piece;
                next_piece = draw();
                loc = sp[current_piece];
                for (auto p : loc) {
                    if (pieces[p.first][p.second] != '.') return r;   // game over
                    pieces[p.first][p.second] = current_piece;
                }
                recent_switch = false;
            } else if (bottom(loc, pieces)) {
                r.pieces++; r.score += 1;
                int i = 0; while (clear_line(pieces)) i++;
                if (i == 1) r.score += 100; else if (i == 2) r.score += 300; else if (i == 3) r.score += 500;
                else if (i == 4) { r.score += 800 * (last_tet ? 1.5 : 1); last_tet = true; }
                if (i != 4 && i != 0) last_tet = false;
                r.lines += i;
                current_piece = '.';
            } else {
                remove_piece(loc, pieces); for (auto& p : loc) p.first += 1; add_piece(loc, pieces, current_piece);
            }
        }
        // key handling (AI mode: every iteration)
        if (!moves.empty()) { next_on_board = false; key = moves[0]; moves.erase(moves.begin()); }
        else if (next_on_board) { moves = ai(pieces, loc, current_piece, false, false, hold_piece, next_piece, sp, w1, w2); }

        if (key == 'L') {
            key = '.'; bool edge = false;
            for (auto& p : loc) { if (p.second == 0) edge = true;
                if (pieces[p.first][p.second - 1] != '.') {
                    if ((loc[0].first != p.first || loc[0].second != p.second - 1) && (loc[1].first != p.first || loc[1].second != p.second - 1) &&
                        (loc[2].first != p.first || loc[2].second != p.second - 1) && (loc[3].first != p.first || loc[3].second != p.second - 1)) edge = true; } }
            if (!edge) { remove_piece(loc, pieces); for (auto& p : loc) p.second -= 1; add_piece(loc, pieces, current_piece); }
        } else if (key == 'R') {
            key = '.'; bool edge = false;
            for (auto& p : loc) { if (p.second == 9) edge = true;
                if (pieces[p.first][p.second + 1] != '.') {
                    if ((loc[0].first != p.first || loc[0].second != p.second + 1) && (loc[1].first != p.first || loc[1].second != p.second + 1) &&
                        (loc[2].first != p.first || loc[2].second != p.second + 1) && (loc[3].first != p.first || loc[3].second != p.second + 1)) edge = true; } }
            if (!edge) { remove_piece(loc, pieces); for (auto& p : loc) p.second += 1; add_piece(loc, pieces, current_piece); }
        } else if (key == 'U') {
            key = '.'; remove_piece(loc, pieces); loc = rotate(loc, pieces, current_piece); add_piece(loc, pieces, current_piece);
        } else if (key == 'D') {
            key = '.'; if (!bottom(loc, pieces)) { remove_piece(loc, pieces); for (auto& p : loc) p.first += 1; add_piece(loc, pieces, current_piece); }
        } else if (key == ' ') {
            key = '.'; while (!bottom(loc, pieces)) { remove_piece(loc, pieces); for (auto& p : loc) p.first += 1; add_piece(loc, pieces, current_piece); }
        } else if (key == 'S' && !recent_switch) {
            key = '.'; recent_switch = true; remove_piece(loc, pieces);
            if (hold_piece == '.') { hold_piece = current_piece; current_piece = '.'; }
            else {
                std::swap(current_piece, hold_piece);
                loc = sp[current_piece];
                for (auto p : loc) { if (pieces[p.first][p.second] != '.') return r; pieces[p.first][p.second] = current_piece; }
            }
        }
    }
}

// weights: 30 numbers (25 for W1 row-major, 5 for W2)
bool parse(const std::string& line, std::vector<std::vector<double>>& w1, std::vector<double>& w2) {
    std::istringstream ss(line); std::vector<double> v; double x; while (ss >> x) v.push_back(x);
    if (v.size() != 30) return false;
    w1.assign(5, std::vector<double>(5)); w2.assign(5, 0);
    for (int i = 0; i < 25; i++) w1[i / 5][i % 5] = v[i];
    for (int i = 0; i < 5; i++) w2[i] = v[25 + i];
    return true;
}

// usage: bench <tanh 0|1> <games> <line_cap> <weights-line...>   (reads candidates "label\tweights" from stdin)
int main(int argc, char** argv) {
    g_use_tanh = std::stoi(argv[1]);
    int games = std::stoi(argv[2]); long long cap = std::stoll(argv[3]);
    std::string row;
    while (std::getline(std::cin, row)) {
        auto tab = row.find('\t'); std::string label = row.substr(0, tab), ws = row.substr(tab + 1);
        std::vector<std::vector<double>> w1; std::vector<double> w2;
        if (!parse(ws, w1, w2)) { std::cerr << "bad weights: " << label << "\n"; continue; }
        std::vector<Result> res(games); std::vector<std::thread> th;
        std::atomic<int> next{0};
        unsigned nt = std::max(1u, std::thread::hardware_concurrency());
        for (unsigned t = 0; t < nt; t++) th.emplace_back([&]() { int g; while ((g = next++) < games) res[g] = play(w1, w2, 1000 + g, cap); });
        for (auto& t : th) t.join();
        std::vector<long long> lines; long long capped = 0; double mean = 0;
        for (auto& r : res) { lines.push_back(r.lines); mean += r.lines; capped += r.capped; }
        std::sort(lines.begin(), lines.end()); mean /= games;
        std::cout << label << "\tmean_lines=" << (long long)mean << "\tmedian=" << lines[games / 2]
                  << "\tmin=" << lines.front() << "\tmax=" << lines.back() << "\tcapped=" << capped << "/" << games << std::endl;
    }
}
