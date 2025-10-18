#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "FreeRTOSConfig.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "driver/gpio.h"

#define UART_TX_PIN GPIO_NUM_17
#define UART_RX_PIN GPIO_NUM_18
#define UART_BAUDRATE 115200

static const char *TAG = "UART_AT";
const uart_port_t uart_num = UART_NUM_1;

void uart_listen_task(void *arg)
{
    uint8_t byte;
    char line_buf[256];
    int index = 0;
    bool started = false;
    TickType_t last_rx_time = 0;
    const int timeout_ms = 100; // Nếu 100ms không có byte mới -> coi là hết gói
    const char TAG[] = "UART";

    while (1)
    {
        int len = uart_read_bytes(uart_num, &byte, 1, pdMS_TO_TICKS(10)); // đọc mỗi 10ms
        TickType_t now = xTaskGetTickCount();

        if (len > 0)
        {
            // phát hiện bắt đầu bằng \r\n
            static uint8_t prev = 0;
            if (!started)
            {
                if (prev == '\r' && byte == '\n')
                {
                    started = true;
                    index = 0;
                    memset(line_buf, 0, sizeof(line_buf));
                }
                prev = byte;
                last_rx_time = now;
                continue;
            }

            // đang nhận dữ liệu
            if (index < sizeof(line_buf) - 1)
            {
                line_buf[index++] = byte;
            }

            last_rx_time = now; // cập nhật thời điểm nhận byte cuối
        }
        else
        {
            // nếu đã bắt đầu và quá timeout mà không nhận thêm gì => xử lý gói
            if (started && (pdTICKS_TO_MS(now - last_rx_time) > timeout_ms) && index > 0)
            {
                line_buf[index] = '\0';
                ESP_LOGI(TAG, "Received packet: %s", line_buf);

                started = false;
                index = 0;
                memset(line_buf, 0, sizeof(line_buf));
            }

            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
}

void uart_tx_task(void *arg)
{
    const char *commands[] = {
        "AT+RST\r\n",
        "AT+anchor_tag=0\r\n",
        "AT+interval=20\r\n",
        "AT+switchdis=1\r\n"};
    const int num_cmds = sizeof(commands) / sizeof(commands[0]);

    for (int i = 0; i < num_cmds; i++)
    {
        ESP_LOGI(TAG, "Sending command: %s", commands[i]);
        uart_flush(uart_num); // clear old RX data
        uart_write_bytes(uart_num, commands[i], strlen(commands[i]));
        uart_wait_tx_done(uart_num, pdMS_TO_TICKS(100));

        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    ESP_LOGI(TAG, "All commands sent, entering listening mode...");

    vTaskDelete(NULL);
}

void app_main(void)
{
    const uart_config_t uart_config = {
        .baud_rate = UART_BAUDRATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    };

    uart_driver_install(uart_num, 2048, 0, 0, NULL, 0);
    uart_param_config(uart_num, &uart_config);
    uart_set_pin(uart_num, UART_TX_PIN, UART_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);

    ESP_LOGI(TAG, "UART initialized.");
    vTaskDelay(pdMS_TO_TICKS(1000));
    // Start TX task first
    xTaskCreate(uart_tx_task, "uart_tx_task", 4096, NULL, 9, NULL);
    xTaskCreate(uart_listen_task, "uart_listen_task", 4096, NULL, 10, NULL);
}
