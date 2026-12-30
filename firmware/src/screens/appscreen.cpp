#include "screens/appscreen.h"

#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <string_view>

#include "drivers/checksum.h"
#include "drivers/keyboard.h"
#include "drivers/program.h"
#include "engine/romstore.h"
#include "engine/sound.h"
#include "engine/theme.h"

#define LINE_HEIGHT 21
#define MAX_LINES 8

AppScreen::AppScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(APPSCREEN, rcb, hscb, option), header((const AppHeader*)RomCopy::getRom()) {
    // A damaged program could do anything, also to the saves
    const uint32_t size = RomCopy::getRomSize();
    this->isIntact = this->header->magic == APP_MAGIC && this->header->version == APP_VERSION && size == this->header->size &&
        size >= APP_HEADER_SIZE && fastCrc32(RomCopy::getRom() + APP_HEADER_SIZE, size - APP_HEADER_SIZE) == this->header->checksum;
    snprintf(this->title, sizeof(this->title), "%.*s", this->isIntact ? (int)strnlen(this->header->name, sizeof(this->header->name)) : 0, this->header->name);
}

void AppScreen::draw(Display *display) {
    const int middle = DISPLAY_WIDTH / 2;
    drawTitle(display, this->title);
    if(!this->isIntact) {
        drawPanel(display, Rect2(20, 82, DISPLAY_WIDTH - 40, 80), 10, false);
        drawText(display, normalFont, "The file is damaged.", middle, 98, THEME_TEXT, Align::CENTER);
        drawText(display, normalFont, "Copy it or the firmware again.", middle, 122, THEME_TEXT, Align::CENTER);
        drawKeyHints(display, {{"B", "Back"}});
        return;
    }
    drawPanel(display, Rect2(8, CONTENT_TOP + 4, DISPLAY_WIDTH - 16, CONTENT_BOTTOM - CONTENT_TOP - 8), 10, false);
    std::string_view text(this->header->keys, strnlen(this->header->keys, sizeof(this->header->keys)));
    for (int y = CONTENT_TOP + 11, i = 0; i < MAX_LINES && !text.empty(); i++, y += LINE_HEIGHT) {
        const std::string_view line = text.substr(0, text.find('\n'));
        text.remove_prefix(std::min(line.size() + 1, text.size()));
        const size_t split = std::min(line.find('\t'), line.size());
        drawText(display, normalFont, line.substr(0, split), 20, y, THEME_HIGHLIGHT);
        drawText(display, normalFont, line.substr(std::min(split + 1, line.size())), 148, y, THEME_TEXT);
    }
    drawKeyHints(display, {{"A", "Start"}, {"B", "Back"}});
}

void AppScreen::update(uint16_t deltaTimeMS) {
    if(this->isIntact && (this->option == APP_OPTION_CONTINUE || this->header->keys[0] == 0))
        startProgram(getGain(), this->option == APP_OPTION_CONTINUE ? APP_CONTINUE : 0);
}

void AppScreen::keyPressed(uint8_t key) {
    if(key == KEY_B || key == KEY_SELECT)
        this->returnCallBack(this->screenId, this->option);
    else if((key == KEY_A || key == KEY_START) && this->isIntact)
        startProgram(getGain(), 0);
}
