#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include "esp_err.h"
#include "esp_event.h"

/**
 * @brief Inicializa y conecta a la red WiFi
 * @return ESP_OK si se conecta exitosamente
 */
esp_err_t wifi_init_sta(void);

/**
 * @brief Verifica si está conectado a WiFi
 * @return true si está conectado
 */
bool wifi_is_connected(void);

/**
 * @brief Espera hasta que se conecte a WiFi
 */
void wifi_wait_connection(void);

#endif // WIFI_MANAGER_H