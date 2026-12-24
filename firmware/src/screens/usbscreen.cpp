#include "screens/usbscreen.h"

#include "drivers/keyboard.h"
#include "drivers/usbstorage.h"
#include "engine/text.h"

UsbScreen::UsbScreen() : hasCard(startUsbStorage()) {}

UsbScreen::~UsbScreen() {
    if(this->hasCard)
        stopUsbStorage();
}

void UsbScreen::draw(Display *display) {
    drawTextCentered(display, "USB storage", 14, 2);
    const char *lines[] = {"", "", "Press Select to go back"};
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
        lines[2] = "Press A to stay or Start to leave";
    } else {
        lines[0] = "The computer now shows the SD card";
        lines[1] = "Eject it there when you are done";
    }
    drawTextCentered(display, lines[0], 88);
    drawTextCentered(display, lines[1], 112);
    drawTextCentered(display, lines[2], 160);
}

bool UsbScreen::keyPressed(uint8_t key) {
    if(this->isLeaving && this->hasCard && getUsbStorageState() == USB_STORAGE_IN_USE) {
        if(key == KEY_START)
            return true;
        this->isLeaving = key == KEY_SELECT;
        return false;
    }
    if(key != KEY_SELECT)
        return false;
    this->isLeaving = this->hasCard && getUsbStorageState() == USB_STORAGE_IN_USE;
    return !this->isLeaving;
}
