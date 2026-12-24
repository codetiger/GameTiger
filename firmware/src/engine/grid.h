#ifndef _GAME_TIGER_GRID_H
#define _GAME_TIGER_GRID_H

#include <algorithm>

// A game board of W x H cells. Positions outside of the board are safe to use:
// reading gives a value of your choice, and writing does nothing.
template <class T, int W, int H>
class Grid {
private:
    T cells[W * H];
public:
    static constexpr int WIDTH = W, HEIGHT = H;

    Grid(T value = T()) { this->fill(value); }

    void fill(T value) { std::fill(this->cells, this->cells + W * H, value); }
    static bool isInside(int x, int y) { return x >= 0 && x < W && y >= 0 && y < H; }
    T get(int x, int y, T outside = T()) const {
        return isInside(x, y) ? this->cells[y * W + x] : outside;
    }
    void set(int x, int y, T value) {
        if(isInside(x, y))
            this->cells[y * W + x] = value;
    }
    int count(T value) const { return std::count(this->cells, this->cells + W * H, value); }
};

#endif
