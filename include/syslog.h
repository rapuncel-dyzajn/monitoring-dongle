#pragma once

#include "esp_system.h"
#include "esp_log.h"

/*
 * https://www.rfc-editor.org/rfc/rfc5424
 *
 * SYSLOG-MSG      = HEADER SP STRUCTURED-DATA [SP MSG]
 *
 * HEADER          = PRI VERSION SP TIMESTAMP SP HOSTNAME SP APP-NAME SP PROCID SP MSGID
 *
 * PRI             = "<" PRIVAL ">"
 * PRIVAL          = 1*3DIGIT ; range 0 .. 191
 * VERSION         = NONZERO-DIGIT 0*2DIGIT
 * HOSTNAME        = NILVALUE / 1*255PRINTUSASCII
 *
 * APP-NAME        = NILVALUE / 1*48PRINTUSASCII
 * PROCID          = NILVALUE / 1*128PRINTUSASCII
 * MSGID           = NILVALUE / 1*32PRINTUSASCII
 *
 * TIMESTAMP       = NILVALUE / FULL-DATE "T" FULL-TIME
 * FULL-DATE       = DATE-FULLYEAR "-" DATE-MONTH "-" DATE-MDAY
 * DATE-FULLYEAR   = 4DIGIT
 * DATE-MONTH      = 2DIGIT  ; 01-12
 * DATE-MDAY       = 2DIGIT  ; 01-28, 01-29, 01-30, 01-31 based on
 *                           ; month/year
 * FULL-TIME       = PARTIAL-TIME TIME-OFFSET
 * PARTIAL-TIME    = TIME-HOUR ":" TIME-MINUTE ":" TIME-SECOND
 *                   [TIME-SECFRAC]
 * TIME-HOUR       = 2DIGIT  ; 00-23
 * TIME-MINUTE     = 2DIGIT  ; 00-59
 * TIME-SECOND     = 2DIGIT  ; 00-59
 * TIME-SECFRAC    = "." 1*6DIGIT
 * TIME-OFFSET     = "Z" / TIME-NUMOFFSET
 * TIME-NUMOFFSET  = ("+" / "-") TIME-HOUR ":" TIME-MINUTE
 *
 * STRUCTURED-DATA = NILVALUE / 1*SD-ELEMENT
 * SD-ELEMENT      = "[" SD-ID *(SP SD-PARAM) "]"
 * SD-PARAM        = PARAM-NAME "=" %d34 PARAM-VALUE %d34
 * SD-ID           = SD-NAME
 * PARAM-NAME      = SD-NAME
 * PARAM-VALUE     = UTF-8-STRING ; characters '"', '\' and
 *                                ; ']' MUST be escaped.
 * SD-NAME         = 1*32PRINTUSASCII
 *                   ; except '=', SP, ']', %d34 (")
 *
 * MSG             = MSG-ANY / MSG-UTF8
 * MSG-ANY         = *OCTET ; not starting with BOM
 * MSG-UTF8        = BOM UTF-8-STRING
 * BOM             = %xEF.BB.BF
 *
 * UTF-8-STRING    = *OCTET ; UTF-8 string as specified
 *                   ; in RFC 3629
 * 
 * OCTET           = %d00-255
 * SP              = %d32
 * PRINTUSASCII    = %d33-126
 * NONZERO-DIGIT   = %d49-57
 * DIGIT           = %d48 / NONZERO-DIGIT
 * NILVALUE        = "-"
 */

enum class Facility {
    kern = 0,       // kernel messages
    user,           // user-level messages
    mail,           // mail system
    daemon,         // system daemons
    auth,           // security/authorization messages
    syslog,         // messages generated internally by syslogd
    lpr,            // line printer subsystem
    news,           // network news subsystem
    uucp,           // UUCP subsystem
    cron,           // clock daemon
    authpriv,       // security/authorization messages
    ftp,            // FTP daemon
    ntp,            // NTP subsystem
    audit,          // log audit
    alert,          // log alert
    clock,          // clock daemon (note 2)
    local0,         // local use 0  (local0)
    local1,         // local use 1  (local1)
    local2,         // local use 2  (local2)
    local3,         // local use 3  (local3)
    local4,         // local use 4  (local4)
    local5,         // local use 5  (local5)
    local6,         // local use 6  (local6)
    local7,         // local use 7  (local7)
};

enum class Severity {
    emergency = 0,  // Emergency: system is unusable
    alert,          // Alert: action must be taken immediately
    critical,       // Critical: critical conditions
    error,          // Error: error conditions
    warning,        // Warning: warning conditions
    notification,   // Notice: normal but significant condition
    information,    // Informational: informational messages
    debug,          // Debug: debug-level messages
};

typedef struct syslog_parameters_ {
    uint16_t port;
    char ipv4[20];
    char hostname[256];
    Facility facility;
    TaskHandle_t taskHandle;
    vprintf_like_t vprintfHandle;
    struct syslog_parameters_ *taskParams;
} syslog_parameters_t;

#define xMsgSize 1023
#define xHeaderSize 321
#define xBufferSizeBytes xMsgSize * 128

int syslog_vprintf(const char *fmt, va_list l);
void syslog_udp_client_task(void *pvParameters);
syslog_parameters_t *syslog_init(Facility facility, const char *hostname, const char *ipaddr, unsigned long port);
void syslog_set_hostname(syslog_parameters_t *params, const char *hostname);
void syslog_close(syslog_parameters_t *params);
