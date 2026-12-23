#ifndef _GAME_TIGER_LORA_H
#define _GAME_TIGER_LORA_H

#include "sx126x.h"
#include "sx126x_hal.h"

#ifdef RP2040
#include <stdio.h>
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"
#endif

class Lora
{
private:
	sx126x_hal_t context;
    void receiveData();
public:

    Lora();
    ~Lora();

	void SendData(int8_t power, char* data, uint8_t length);
    void ProcessIrq();
    void SetToReceiveMode();

    void SetTxEnable();
    void SetRxEnable();

    void CheckDeviceErrors();
    void CheckDeviceStatus();
};

#endif
