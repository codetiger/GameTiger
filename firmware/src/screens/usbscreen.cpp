#include "screens/usbscreen.h"

#include "drivers/keyboard.h"
#include "drivers/usbstorage.h"
#include "engine/common.h"
#include "engine/theme.h"

UsbScreen::UsbScreen() : hasCard(startUsbStorage()) {}

UsbScreen::~UsbScreen() {
    if(this->hasCard)
        stopUsbStorage();
}

void UsbScreen::draw(Display *display) {
    drawTitle(display, "USB storage");
    const char *lines[] = {"", ""};
    UsbStorageState state = getUsbStorageState();
    if(state != USB_STORAGE_IN_USE)
        this->isLeaving = false;

    if(!this->hasCard)
        lines[0] = "No SD card found";
    else if(state == USB_STORAGE_WAITING) {
        lines[0] = "Connect the console to a computer";
        lines[1] = "with a USB cable";
    } else if(state == USB_STORAGE_EJECTED)
        lines[0] = "The SD card was ejected";
    else if(state == USB_STORAGE_FAILED)
        lines[0] = "Cannot use the SD card";
    else if(this->isLeaving) {
        lines[0] = "The SD card is not ejected yet";
        lines[1] = "Leaving now can damage its files";
    } else {
        lines[0] = "The computer shows the SD card";
        lines[1] = "Eject it there when you are done";
    }
    drawPanel(display, Rect2(8, 76, DISPLAY_WIDTH - 16, 92), 10, false);
    const int middle = DISPLAY_WIDTH / 2, y = lines[1][0] != 0 ? 98 : 110;
    drawText(display, normalFont, lines[0], middle, y, THEME_TEXT, Align::CENTER);
    drawText(display, normalFont, lines[1], middle, y + 24, THEME_TEXT, Align::CENTER);
    if(this->isLeaving)
        drawKeyHints(display, {{"A", "Stay"}, {"Start", "Leave anyway"}});
    else
        drawKeyHints(display, {{"B", "Back"}});
}

bool UsbScreen::keyPressed(uint8_t key) {
    if(this->isLeaving && this->hasCard && getUsbStorageState() == USB_STORAGE_IN_USE) {
        if(key == KEY_START)
            return true;
        this->isLeaving = key == KEY_SELECT;
        return false;
    }
    if(key != KEY_SELECT && key != KEY_B)
        return false;
    this->isLeaving = this->hasCard && getUsbStorageState() == USB_STORAGE_IN_USE;
    return !this->isLeaving;
}
