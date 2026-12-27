#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_ip_addr.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

#include "lwip/inet.h"
#include "lwip/sockets.h"

#define WIFI_CONNECTED_BIT BIT0
#define CONNECT_TIMEOUT_MS 5000
#define SEND_INTERVAL_MS 5000
#define RECONNECT_DELAY_MS 2000

static const char *TAG = "wt_link";
static EventGroupHandle_t s_wifi_event_group;

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    (void)arg;

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "WiFi started, connecting...");
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *event =
            (wifi_event_sta_disconnected_t *)event_data;
        ESP_LOGW(TAG, "WiFi disconnected (reason=%d), retrying...", event->reason);
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

static void wifi_init_sta(void)
{
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL));

    wifi_config_t wifi_config = {0};
    snprintf((char *)wifi_config.sta.ssid, sizeof(wifi_config.sta.ssid),
             "%s", CONFIG_WT_WIFI_SSID);
    snprintf((char *)wifi_config.sta.password, sizeof(wifi_config.sta.password),
             "%s", CONFIG_WT_WIFI_PASSWORD);
    wifi_config.sta.threshold.authmode =
        (wifi_config.sta.password[0] != '\0') ? WIFI_AUTH_WPA2_PSK
                                              : WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Waiting for WiFi to connect to SSID '%s'...",
             CONFIG_WT_WIFI_SSID);

    /* Wait until DHCP gives us an IP address. */
    xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE, pdTRUE,
                        portMAX_DELAY);
}

static esp_err_t connect_with_timeout(int sock, const struct sockaddr *addr,
                                      socklen_t addrlen, int timeout_ms)
{
    int flags = fcntl(sock, F_GETFL, 0);
    if (flags < 0) {
        return ESP_FAIL;
    }
    if (fcntl(sock, F_SETFL, flags | O_NONBLOCK) < 0) {
        return ESP_FAIL;
    }

    int rc = connect(sock, addr, addrlen);
    if (rc == 0) {
        fcntl(sock, F_SETFL, flags);
        return ESP_OK;
    }
    if (errno != EINPROGRESS) {
        return ESP_FAIL;
    }

    /* The connect is in progress; wait until the socket is writable. */
    fd_set write_fds;
    FD_ZERO(&write_fds);
    FD_SET(sock, &write_fds);

    struct timeval timeout = {
        .tv_sec = timeout_ms / 1000,
        .tv_usec = (timeout_ms % 1000) * 1000,
    };

    rc = select(sock + 1, NULL, &write_fds, NULL, &timeout);
    if (rc == 0) {
        errno = ETIMEDOUT;
        return ESP_FAIL;
    }
    if (rc < 0) {
        return ESP_FAIL;
    }

    int socket_error = 0;
    socklen_t error_len = sizeof(socket_error);
    if (getsockopt(sock, SOL_SOCKET, SO_ERROR, &socket_error, &error_len) < 0) {
        return ESP_FAIL;
    }
    if (socket_error != 0) {
        errno = socket_error;
        return ESP_FAIL;
    }

    if (fcntl(sock, F_SETFL, flags) < 0) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

static int connect_to_server(void)
{
    struct sockaddr_in destination = {0};
    destination.sin_family = AF_INET;
    destination.sin_port = htons(CONFIG_WT_SERVER_PORT);
    if (inet_pton(AF_INET, CONFIG_WT_SERVER_IP, &destination.sin_addr) != 1) {
        ESP_LOGE(TAG, "Invalid server IP: %s", CONFIG_WT_SERVER_IP);
        return -1;
    }

    int sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (sock < 0) {
        ESP_LOGE(TAG, "socket() failed: %s", strerror(errno));
        return -1;
    }

    ESP_LOGI(TAG, "Connecting to %s:%d ...", CONFIG_WT_SERVER_IP,
             CONFIG_WT_SERVER_PORT);
    if (connect_with_timeout(sock, (struct sockaddr *)&destination,
                             sizeof(destination), CONNECT_TIMEOUT_MS) != ESP_OK) {
        ESP_LOGE(TAG, "TCP connect failed: %s", strerror(errno));
        close(sock);
        return -1;
    }

    int nodelay = 1;
    if (setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &nodelay,
                   sizeof(nodelay)) != 0) {
        ESP_LOGW(TAG, "Could not enable TCP_NODELAY: %s", strerror(errno));
    }

    ESP_LOGI(TAG, "TCP connected. Keeping the connection open.");
    return sock;
}

static esp_err_t send_all(int sock, const char *data, size_t len)
{
    size_t sent_total = 0;
    while (sent_total < len) {
        int sent = send(sock, data + sent_total, len - sent_total, 0);
        if (sent <= 0) {
            ESP_LOGE(TAG, "send() failed: %s", strerror(errno));
            return ESP_FAIL;
        }
        sent_total += (size_t)sent;
    }
    return ESP_OK;
}

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    if (strlen(CONFIG_WT_WIFI_SSID) == 0) {
        ESP_LOGE(TAG, "WiFi SSID is empty. Set it with 'idf.py menuconfig' under "
                      "'Wind Tunnel hello demo'.");
        return;
    }

    ESP_LOGI(TAG, "Boot: alternating hello/world every %d ms over TCP",
             SEND_INTERVAL_MS);
    wifi_init_sta();

    for (;;) {
        int sock = connect_to_server();
        if (sock < 0) {
            ESP_LOGW(TAG, "Connection failed; retrying in %d ms...",
                     RECONNECT_DELAY_MS);
            vTaskDelay(pdMS_TO_TICKS(RECONNECT_DELAY_MS));
            continue;
        }

        bool send_hello = true;
        for (;;) {
            const char *message = send_hello ? "hello" : "world";
            if (send_all(sock, message, strlen(message)) != ESP_OK) {
                ESP_LOGW(TAG, "Connection lost; reconnecting...");
                break;
            }

            ESP_LOGI(TAG, "Sent: %s", message);
            send_hello = !send_hello;
            vTaskDelay(pdMS_TO_TICKS(SEND_INTERVAL_MS));
        }

        close(sock);
        vTaskDelay(pdMS_TO_TICKS(RECONNECT_DELAY_MS));
    }
}
