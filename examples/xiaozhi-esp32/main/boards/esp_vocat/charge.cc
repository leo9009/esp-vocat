#include "charge.h"
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <driver/temperature_sensor.h>

extern temperature_sensor_handle_t temp_sensor;

Charge::Charge(i2c_master_bus_handle_t i2c_bus, uint8_t addr) : I2cDevice(i2c_bus, addr)
{
    read_buffer_ = new uint8_t[8];
}

Charge::~Charge()
{
    delete[] read_buffer_;
}

void Charge::Printcharge()
{
    ReadRegs(0x08, read_buffer_, 2);
    ReadRegs(0x0c, read_buffer_ + 2, 2);

    voltage_ = static_cast<uint16_t>(read_buffer_[1] << 8 | read_buffer_[0]);
    current_ = static_cast<int16_t>(read_buffer_[3] << 8 | read_buffer_[2]);

    ESP_LOGD("charge", "voltage=%d mV, current=%d mA, battery=%d%%",
             voltage_, current_, GetBatteryLevel());
}

int Charge::GetBatteryLevel() const
{
    int v = voltage_;
    if (v <= 3200) return 0;
    if (v >= 4100) return 100;
    return (v - 3200) * 100 / (4100 - 3200);
}

void Charge::TaskFunction(void *pvParameters)
{
    Charge* charge = static_cast<Charge*>(pvParameters);
    while (true) {
        charge->Printcharge();
        vTaskDelay(pdMS_TO_TICKS(300));
    }
}
