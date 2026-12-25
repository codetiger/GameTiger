#include "engine/batteryicon.h"

#include "board_config.h"
#include "drivers/battery.h"
#include "engine/common.h"
#include "engine/text.h"
#include "engine/theme.h"

#ifdef ENABLE_BATTERY_MONITOR
// A white bolt. The digits are how much of a pixel it covers, from 0 to 9.
static void drawBolt(Display *display, Vec2 pos) {
    static const char *rows[] = {"00005940", "00049800", "00399200", "02999996", "06999992", "00029930", "00089400", "00495000"};
    for (uint8_t y = 0; y < 8; y++)
        for (uint8_t x = 0; x < 8; x++)
            display->setPixel(Vec2(pos.x + x, pos.y + y), WHITECOLOR, (rows[y][x] - '0') * 28);
}
#endif

void drawBatteryIcon(Display *display) {
#ifdef ENABLE_BATTERY_MONITOR
    // Visible on dark and on bright screens
    int brightness = 0;
    for (int y = 6; y < 22; y++) { // Next to the icon
        const Color behind = display->getRow(y)[DISPLAY_WIDTH - 3];
        brightness += 6 * behind.Colors.red + 6 * behind.Colors.green + 2 * behind.Colors.blue;
    }
    const bool isDark = brightness / 16 < 250; // White is 626
    const Color line = isDark ? WHITECOLOR : BLACKCOLOR;

    Battery &battery = Battery::instance();
    if(!battery.isAttached()) {
        drawText(display, smallFont, "USB", DISPLAY_WIDTH - 10, 6, line, Align::RIGHT);
        return;
    }

    const Color inside = isDark ? THEME_BAR : WHITECOLOR;
    uint8_t level = battery.getLevel();
    Color color = line;
    if(battery.isCharging())
        color = Color(76, 200, 90);
    else if(level < 20)
        color = Color(240, 84, 74);
    else if(level < 50)
        color = THEME_HIGHLIGHT;
    fillRoundRect(display, Rect2(308, 10, 5, 7), 2, line);
    fillRoundRect(display, Rect2(282, 6, 28, 15), 4, line);
    fillRoundRect(display, Rect2(283, 7, 26, 13), 3, inside);
    fillRoundRect(display, Rect2(285, 9, 5 + 17 * level / 100, 9), 2, color);
    if(battery.isCharging())
        drawBolt(display, Vec2(292, 9));
#endif
}
