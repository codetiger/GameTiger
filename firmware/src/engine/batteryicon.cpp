#include "engine/batteryicon.h"

#include "board_config.h"
#include "drivers/battery.h"
#include "engine/common.h"
#include "engine/text.h"

#ifdef ENABLE_BATTERY_MONITOR
// White lightning bolt with a black outline
static void drawBolt(Display *display, Vec2 pos) {
    static const char *rows[] = {
        "....###.",
        "...#oo#.",
        "..#oo#..",
        ".#oo###.",
        "#oooooo#",
        ".###oo#.",
        "..#oo#..",
        ".#oo#...",
        ".###....",
    };
    for (uint8_t y = 0; y < 9; y++)
        for (uint8_t x = 0; x < 8; x++)
            if(rows[y][x] != '.')
                display->setPixel(Vec2(pos.x + x, pos.y + y), rows[y][x] == 'o' ? WHITECOLOR : BLACKCOLOR, 255);
}
#endif

void drawBatteryIcon(Display *display) {
#ifdef ENABLE_BATTERY_MONITOR
    Battery &battery = Battery::instance();
    if(!battery.isAttached()) {
        drawText(display, "USB", DISPLAY_WIDTH - 8, 6, Align::RIGHT);
        return;
    }

    display->fillRect(Rect2(310, 11, 4, 6), BLACKCOLOR);
    display->rect(Rect2(280, 8, 31, 13), BLACKCOLOR);
    uint8_t level = battery.getLevel();
    Color color = BLACKCOLOR;
    if(battery.isCharging())
        color = Color(30, 195, 6);
    else if(level < 20)
        color = Color(180, 0, 8);
    else if(level < 50)
        color = Color(220, 116, 8);

    display->fillRect(Rect2(282, 10, 27 * level / 100, 9), color);
    if(battery.isCharging())
        drawBolt(display, Vec2(291, 10));
#endif
}
