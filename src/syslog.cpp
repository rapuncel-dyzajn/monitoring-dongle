#include <stdio.h>
#include <inttypes.h>
#include <string.h>
#include <assert.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/message_buffer.h"
#include "lwip/sockets.h"

#include "syslog.h"

#define SYSLOG_TASK_NAME "syslog_udp"

MessageBufferHandle_t xMessageBufferUDP = NULL;

void syslog_udp_client_task(void *pvParameters) {
    PARAMETER_t param;
    memcpy((char *)&param, pvParameters, sizeof(PARAMETER_t));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(param.port);
    addr.sin_addr.s_addr = inet_addr(param.ipv4);

    int fd;
    int ret;
    fd = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    LWIP_ASSERT("fd >= 0", fd >= 0);

    // Send ready to receive notify
    xTaskNotifyGive(param.taskHandle);

    char buffer[xItemSize];

    while (1) {
        size_t received = xMessageBufferReceive(xMessageBufferUDP, buffer, sizeof(buffer), portMAX_DELAY);
        if (received == 0) {
            break;
        }

        ret = lwip_sendto(fd, buffer, received, 0, (struct sockaddr *)&addr, sizeof(addr));
        LWIP_ASSERT("ret == received", ret == received);
    }

    // Close socket
    ret = lwip_close(fd);
    LWIP_ASSERT("ret == 0", ret == 0);
    vTaskDelete(NULL);
}

int syslog_vprintf(const char *fmt, va_list l) {
    char buffer[xItemSize];

    int buffer_len = vsnprintf(buffer, xItemSize, fmt, l);
    if (buffer_len > 0) {
        BaseType_t xHigherPriorityTaskWoken = pdFALSE;
        size_t sended;

        if (xMessageBufferUDP != NULL) {
            sended = xMessageBufferSendFromISR(xMessageBufferUDP, &buffer, strlen(buffer), &xHigherPriorityTaskWoken);
            assert(sended == strlen(buffer));
        }
    }

    return 0;
}

esp_err_t syslog_udp_init(const char *ipaddr, unsigned long port) {
    // Check if the task already exists.
    TaskHandle_t syslog_task_hdl = xTaskGetHandle(SYSLOG_TASK_NAME);
    if (syslog_task_hdl != NULL) {
        return ESP_OK;
    }

    xMessageBufferUDP = xMessageBufferCreate(xBufferSizeBytes);
    configASSERT(xMessageBufferUDP);

    PARAMETER_t param;
    param.port = port;
    strcpy(param.ipv4, ipaddr);
    param.taskHandle = xTaskGetCurrentTaskHandle();
    xTaskCreate(syslog_udp_client_task, SYSLOG_TASK_NAME, 1024 * 6, (void *)&param, 2, NULL);

    // Wait for ready to receive notify
    uint32_t value = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
    if (value == 0) {
        vMessageBufferDelete(xMessageBufferUDP);
        xMessageBufferUDP = NULL;
    }

    // Set function used to output log entries.
    esp_log_set_vprintf(syslog_vprintf);

    return ESP_OK;
}
