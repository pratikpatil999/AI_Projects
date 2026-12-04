/*
 * AT581X 5.8 GHz radar on the ESP32-S3-BOX-3-SENSOR dock.
 * - Configuration: I2C (address 0x28) on the dock bus, SDA GPIO41 / SCL GPIO40.
 * - Detection: digital OUT pin on GPIO21, high while motion is detected.
 */
#include "radar.h"

#include "at581x.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "i2c_bus.h"

static const char *TAG = "radar";

#define RADAR_I2C_PORT  I2C_NUM_1   /* port 0 is the BOX-3 internal codec/touch bus */
#define RADAR_I2C_HZ    100000

static QueueHandle_t s_evt_queue;
static i2c_bus_handle_t s_bus;
static at581x_dev_handle_t s_radar;

static void IRAM_ATTR radar_out_isr(void *arg)
{
    radar_event_t ev = {
        .present = gpio_get_level(CONFIG_RADAR_OUT_GPIO),
        .timestamp_us = esp_timer_get_time(),
    };
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(s_evt_queue, &ev, &woken);
    if (woken) {
        portYIELD_FROM_ISR();
    }
}

esp_err_t radar_init(void)
{
    const i2c_config_t bus_conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = CONFIG_RADAR_I2C_SDA_GPIO,
        .scl_io_num = CONFIG_RADAR_I2C_SCL_GPIO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = RADAR_I2C_HZ,
    };
    s_bus = i2c_bus_create(RADAR_I2C_PORT, &bus_conf);
    ESP_RETURN_ON_FALSE(s_bus, ESP_FAIL, TAG, "I2C bus create failed");

    /* Is the sensor dock attached? */
    uint8_t found[8] = {0};
    uint8_t n = i2c_bus_scan(s_bus, found, sizeof(found));
    bool have_radar = false;
    for (int i = 0; i < n && i < (int)sizeof(found); i++) {
        ESP_LOGI(TAG, "I2C device at 0x%02x", found[i]);
        if (found[i] == AT581X_ADDRRES_0) {
            have_radar = true;
        }
    }
    ESP_RETURN_ON_FALSE(have_radar, ESP_ERR_NOT_FOUND, TAG,
                        "AT581X not found at 0x%02x - is the BOX-3-SENSOR dock attached?", AT581X_ADDRRES_0);

    const at581x_default_cfg_t cfg = {
        .self_check_tm_cfg = 2000,
        .protect_tm_cfg = CONFIG_RADAR_PROTECT_MS,
        .trig_base_tm_cfg = 500,
        .trig_keep_tm_cfg = CONFIG_RADAR_KEEP_MS,
        .delta_cfg = CONFIG_RADAR_DELTA,
        .gain_cfg = CONFIG_RADAR_GAIN,
        .power_cfg = AT581X_POWER_70uA,
    };
    const at581x_i2c_config_t dev_conf = {
        .bus_inst = s_bus,
        .i2c_addr = AT581X_ADDRRES_0,
        .int_gpio_num = GPIO_NUM_NC,   /* OUT pin is handled below */
        .def_conf = &cfg,
    };
    ESP_RETURN_ON_ERROR(at581x_new_sensor(&dev_conf, &s_radar), TAG, "AT581X init failed");
    ESP_LOGI(TAG, "AT581X configured: delta=%d gain=%d keep=%d ms protect=%d ms",
             CONFIG_RADAR_DELTA, CONFIG_RADAR_GAIN, CONFIG_RADAR_KEEP_MS, CONFIG_RADAR_PROTECT_MS);

    s_evt_queue = xQueueCreate(16, sizeof(radar_event_t));
    ESP_RETURN_ON_FALSE(s_evt_queue, ESP_ERR_NO_MEM, TAG, "queue alloc failed");

    const gpio_config_t io = {
        .pin_bit_mask = 1ULL << CONFIG_RADAR_OUT_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,   /* read low (no motion) if the dock is unplugged */
        .intr_type = GPIO_INTR_ANYEDGE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&io), TAG, "OUT gpio config failed");
    esp_err_t err = gpio_install_isr_service(0);
    if (err != ESP_ERR_INVALID_STATE) {   /* already installed by the BSP touch driver: fine */
        ESP_RETURN_ON_ERROR(err, TAG, "isr service failed");
    }
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(CONFIG_RADAR_OUT_GPIO, radar_out_isr, NULL), TAG, "isr add failed");
    return ESP_OK;
}

bool radar_wait_event(radar_event_t *ev, uint32_t timeout_ms)
{
    return xQueueReceive(s_evt_queue, ev, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

bool radar_is_present(void)
{
    return gpio_get_level(CONFIG_RADAR_OUT_GPIO);
}
