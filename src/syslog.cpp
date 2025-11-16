#include <stdio.h>
#include <inttypes.h>
#include <string.h>
#include <assert.h>
#include <regex.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/message_buffer.h"
#include "lwip/sockets.h"

#include "syslog.h"

#define SYSLOG_TASK_NAME "syslog_udp"
#define ARRAY_SIZE(arr) (sizeof((arr)) / sizeof((arr)[0]))

MessageBufferHandle_t xMessageBufferUDP = NULL;

void syslog_udp_client_task(void *pvParameters) {
    syslog_parameters_t param;
    regex_t regexMsg;
    regmatch_t pmatchMsg[4];
    int retiMsg;
    int priority;
    int sock;
    int retlwip;

    memcpy((char *)&param, pvParameters, sizeof(syslog_parameters_t));
    ((syslog_parameters_t *)pvParameters)->taskParams = &param;

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(param.port);
    addr.sin_addr.s_addr = inet_addr(param.ipv4);

    sock = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    LWIP_ASSERT("sock >= 0", sock >= 0);

    // Send ready to receive notify
    xTaskNotifyGive(param.taskHandle);
    param.taskHandle = xTaskGetCurrentTaskHandle();

    char buffer[xMsgSize + 1];
    char message[xMsgSize + xHeaderSize + 1];
    int msgLen;

    retiMsg = regcomp(&regexMsg, "^[VDIWE] \\([0-9]+\\) ([A-Za-z0-9\\./_-]+): (.*)$", REG_EXTENDED);
    if (retiMsg) {
        return;
    }

    while (1) {
        size_t received = xMessageBufferReceive(xMessageBufferUDP, buffer, xMsgSize, portMAX_DELAY);
        if (received == 0) {
            break;
        }

        buffer[received] = 0;

        if (!regexec(&regexMsg, (const char*)buffer, ARRAY_SIZE(pmatchMsg), pmatchMsg, 0)) {
            switch (buffer[0]) {
                case 'V':   // Verbose
                    priority = (static_cast<int>(param.facility) << 3) | static_cast<int>(Severity::debug);
                    break;
                case 'D':   // Debug
                    priority = (static_cast<int>(param.facility) << 3) | static_cast<int>(Severity::debug);
                    break;
                case 'I':   // Info
                    priority = (static_cast<int>(param.facility) << 3) | static_cast<int>(Severity::information);
                    break;
                case 'W':   // Warning
                    priority = (static_cast<int>(param.facility) << 3) | static_cast<int>(Severity::warning);
                    break;
                case 'E':   // Error
                    priority = (static_cast<int>(param.facility)  << 3) | static_cast<int>(Severity::error);
                    break;
                default:
                    priority = (static_cast<int>(param.facility)  << 3) | static_cast<int>(Severity::notification);
                    break;
            }

            msgLen = sprintf(message, "<%d>1 - %s %.*s - - - %s",
                priority,
                param.hostname,
                (int)(pmatchMsg[1].rm_eo - pmatchMsg[1].rm_so), buffer + pmatchMsg[1].rm_so,
                buffer + pmatchMsg[2].rm_so);
        } else {
            priority = (static_cast<int>(param.facility)  << 3) | static_cast<int>(Severity::notification);

            msgLen = sprintf(message, "<%d>1 - %s %s - - - %.*s",
                priority,
                param.hostname,
                "dongle-exception",
                received, buffer);
        }

        retlwip = lwip_sendto(sock, message, msgLen, 0, (struct sockaddr *)&addr, sizeof(addr));
        if (retlwip == ENOMEM) {
            // See https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/lwip.html#limitations
            vTaskDelay(pdMS_TO_TICKS(100));
            retlwip = lwip_sendto(sock, message, msgLen, 0, (struct sockaddr *)&addr, sizeof(addr));
        }
        LWIP_ASSERT("retlwip == msgLen", retlwip == msgLen);
    }

    // Close socket
    retlwip = lwip_close(sock);
    LWIP_ASSERT("retlwip == 0", retlwip == 0);
    vTaskDelete(NULL);
}

int syslog_vprintf(const char *fmt, va_list l) {
    char buffer[xMsgSize];

    int buffer_len = vsnprintf(buffer, xMsgSize, fmt, l);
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

void syslog_set_hostname(syslog_parameters_t *params, const char *hostname) {
    if (params == NULL || params->taskParams == NULL) {
        return;
    }

    // FIXIT: Add mutex
    strcpy(params->taskParams->hostname, hostname);
}

syslog_parameters_t *syslog_init(Facility facility, const char *hostname, const char *ipaddr, unsigned long port) {
    // Check if the task already exists.
    TaskHandle_t syslog_task_hdl = xTaskGetHandle(SYSLOG_TASK_NAME);
    if (syslog_task_hdl != NULL) {
        return NULL;
    }

    syslog_parameters_t *pxParam = NULL;
    TaskHandle_t xHandle = NULL;

    xMessageBufferUDP = xMessageBufferCreate(xBufferSizeBytes);
    configASSERT(xMessageBufferUDP);

    pxParam = (syslog_parameters_t *) pvPortMalloc(sizeof(syslog_parameters_t));

    pxParam->facility = facility;
    strcpy(pxParam->hostname, hostname);
    pxParam->port = port;
    strcpy(pxParam->ipv4, ipaddr);
    pxParam->taskHandle = xTaskGetCurrentTaskHandle();
    pxParam->taskParams = NULL;
    xTaskCreate(syslog_udp_client_task, SYSLOG_TASK_NAME, 1024 * 6, (void *)pxParam, 2, &xHandle);

    // Wait for ready to receive notify
    uint32_t value = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
    if (value == 0) {
        vMessageBufferDelete(xMessageBufferUDP);
        xMessageBufferUDP = NULL;

        return NULL;
    }

    // Set function used to output log entries.
    pxParam->vprintfHandle = esp_log_set_vprintf(syslog_vprintf);

    return pxParam;
}

void syslog_close(syslog_parameters_t *params) {
    if (params == NULL) {
        return;
    }

    esp_log_set_vprintf(params->vprintfHandle);

    if (params->taskParams != NULL && params->taskParams->taskHandle != NULL) {
        vTaskDelete(params->taskParams->taskHandle);
    }

    vMessageBufferDelete(xMessageBufferUDP);
    xMessageBufferUDP = NULL;

    vPortFree(params);
}
