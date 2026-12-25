#pragma once

// Finds out what the frog can reach in the stages of python/ninja_frog.py, by trying all
// keys from all places. Uses the rules of the functions move and jump there, but without
// wall jumps, trampolines and enemies, so that no stage needs them.

#include <algorithm>
#include <cmath>
#include <deque>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "python/physics.h"

struct Stage {
    std::string name;
    std::vector<std::string> rows;
    int columns = 0;
};

static std::vector<Stage> readStages(const std::string &script) {
    std::vector<Stage> stages;
    size_t position = script.find("\nSTAGES = (");
    const size_t end = script.find("\n)\n", position);
    while((position = script.find("    (\"", position)) < end) {
        Stage stage;
        const size_t nameEnd = script.find('"', position + 6);
        stage.name = script.substr(position + 6, nameEnd - position - 6);
        position = script.find('\n', nameEnd) + 1;
        const size_t textEnd = script.find("\"\"\"", position);
        for (bool isLast = false; !isLast;) {
            size_t lineEnd = script.find('\n', position);
            isLast = lineEnd > textEnd;
            stage.rows.push_back(script.substr(position, (isLast ? textEnd : lineEnd) - position));
            stage.columns = std::max(stage.columns, (int)stage.rows.back().size());
            position = lineEnd + 1;
        }
        position = textEnd;
        stages.push_back(stage);
    }
    return stages;
}

// Returns the things that are out of reach, as "letter column,row"
static std::vector<std::string> findUnreachable(const Stage &stage) {
    const int STEP_MS = 16, STEPS = 6; // Keys change every 0.1 seconds
    std::vector<uint8_t> cells(stage.columns * stage.rows.size());
    std::set<std::tuple<char, int, int>> missing;
    float x = 0, y = 0;
    for (size_t row = 0; row < stage.rows.size(); row++)
        for (size_t column = 0; column < stage.rows[row].size(); column++) {
            const char letter = stage.rows[row][column];
            if(letter == '#' || letter == 'B' || letter == '=')
                cells[row * stage.columns + column] = letter == '=' ? 2 : 1;
            else if(letter == '@')
                x = column * 16, y = (int)row * 16 - 8;
            else if(strchr("fCG", letter) != NULL)
                missing.insert({letter, column, row});
        }
    GtMap map = {cells.data(), stage.columns, (int)stage.rows.size(), 16, {}, {1 << 2}};
    struct State { GtBody body; int ground; bool canDouble; };
    GtBody start = {};
    start.x = x, start.y = y, start.width = 18, start.height = 24, start.gravity = 900;
    std::deque<State> open = {{start, 0, true}};
    std::set<std::tuple<int, int, int, int, bool, bool>> seen;
    while(!open.empty() && !missing.empty()) {
        const State from = open.front();
        open.pop_front();
        for (int keys = 0; keys < 6; keys++) {
            State state = from;
            GtBody &body = state.body;
            const float wanted = (keys % 3 - 1) * 125.0f;
            bool jump = keys >= 3, isAlive = true;
            for (int i = 0; i < STEPS && isAlive; i++) {
                const float change = STEP_MS * (body.onGround ? 0.9f : 0.6f);
                body.vx = body.vx < wanted ? std::min(body.vx + change, wanted) : std::max(body.vx - change, wanted);
                state.ground = body.onGround ? 100 : std::max(state.ground - STEP_MS, 0);
                state.canDouble = state.canDouble || body.onGround;
                if(jump && (state.ground > 0 || state.canDouble)) {
                    state.canDouble = state.ground > 0;
                    body.vy = state.ground > 0 ? -300 : -270;
                    state.ground = 0;
                }
                jump = false;
                body.vy = std::min(body.vy, 380.0f);
                gtMove(&map, &body, STEP_MS);
                isAlive = body.y < stage.rows.size() * 16;
                const int column = (int)body.x / 16, row = (int)floorf(body.y / 16);
                for (int r = std::max(row - 1, 0); r <= row + 2 && r < (int)stage.rows.size(); r++)
                    for (int c = std::max(column - 1, 0); c <= column + 2; c++) {
                        if(c >= (int)stage.rows[r].size())
                            continue;
                        const char letter = stage.rows[r][c];
                        const int left = c * 16, top = r * 16;
                        if(!(left - 14 < body.x && body.x < left + 12 && top - 20 < body.y && body.y < top + 14))
                            continue;
                        if(letter == '^' && body.y > top - 14)
                            isAlive = false;
                        else if(letter != 'G' || body.onGround)
                            missing.erase({letter, c, r});
                    }
            }
            if(isAlive && seen.insert({(int)body.x / 4, (int)body.y / 4, (int)lroundf(body.vx / 60), (int)lroundf(body.vy / 60), state.canDouble, state.ground > 0}).second)
                open.push_back(state);
        }
    }
    std::vector<std::string> result;
    for (auto &[letter, column, row] : missing)
        result.push_back(std::string(1, letter) + " " + std::to_string(column) + "," + std::to_string(row));
    return result;
}
