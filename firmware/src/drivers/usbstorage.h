#ifndef _GAME_TIGER_USBSTORAGE_H
#define _GAME_TIGER_USBSTORAGE_H

// Lets a computer use the microSD card over USB, like a card reader. The console
// must not use the card itself while this is active.

enum UsbStorageState {
    USB_STORAGE_WAITING, // No computer has found the card yet
    USB_STORAGE_IN_USE,
    USB_STORAGE_EJECTED, // On the computer, so it is safe to stop
    USB_STORAGE_FAILED,  // The card was taken out or does not work
};

// Both reconnect the USB of the console, which takes a moment
bool startUsbStorage(); // False if there is no card
void stopUsbStorage();
UsbStorageState getUsbStorageState();

#endif
