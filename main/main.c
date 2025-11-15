#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "wifi_manager.h"
#include "thingsboard.h"
#include <string.h>
#include <stdlib.h>
#include "esp_timer.h"
static const char *TAG = "MAIN";

// ============= CALLBACKS PARA RECIBIR DATOS =============

void shared_attributes_callback(tb_received_data_t *data)
{
    ESP_LOGI(TAG, "=== ATRIBUTO COMPARTIDO RECIBIDO ===");
    ESP_LOGI(TAG, "Key: %s", data->key);
    
    switch(data->type) {
        case TB_TYPE_BOOL:
            ESP_LOGI(TAG, "Tipo: BOOL, Valor: %s", data->value.bool_val ? "true" : "false");
            
            // Ejemplo: si recibimos el atributo "relay_state", actuamos en consecuencia
            if (strcmp(data->key, "relay_state") == 0) {
                if (data->value.bool_val) {
                    ESP_LOGI(TAG, ">>> Activando relay");
                    // Aquí activarías un GPIO, por ejemplo
                } else {
                    ESP_LOGI(TAG, ">>> Desactivando relay");
                    // Aquí desactivarías un GPIO
                }
            }
            break;
            
        case TB_TYPE_INT:
            ESP_LOGI(TAG, "Tipo: INT, Valor: %d", data->value.int_val);
            
            // Ejemplo: configuración de intervalo
            if (strcmp(data->key, "telemetry_interval") == 0) {
                ESP_LOGI(TAG, ">>> Nuevo intervalo de telemetría: %d segundos", 
                         data->value.int_val);
            }
            break;
            
        case TB_TYPE_FLOAT:
            ESP_LOGI(TAG, "Tipo: FLOAT, Valor: %.2f", data->value.float_val);
            
            // Ejemplo: threshold de temperatura
            if (strcmp(data->key, "temp_threshold") == 0) {
                ESP_LOGI(TAG, ">>> Nuevo umbral de temperatura: %.2f°C", 
                         data->value.float_val);
            }
            break;
            
        case TB_TYPE_STRING:
            ESP_LOGI(TAG, "Tipo: STRING, Valor: %s", data->value.string_val);
            
            // Ejemplo: mensaje de configuración
            if (strcmp(data->key, "device_mode") == 0) {
                ESP_LOGI(TAG, ">>> Cambiando modo a: %s", data->value.string_val);
            }
            break;
            
        case TB_TYPE_JSON:
            ESP_LOGI(TAG, "Tipo: JSON, Valor: %s", data->value.string_val);
            break;
    }
    ESP_LOGI(TAG, "====================================");
}

void rpc_callback(tb_received_data_t *data)
{
    ESP_LOGI(TAG, "=== COMANDO RPC RECIBIDO ===");
    ESP_LOGI(TAG, "Método: %s", data->key);
    
    // Ejemplo: comando para obtener estado
    if (strcmp(data->key, "getStatus") == 0) {
        ESP_LOGI(TAG, ">>> Ejecutando getStatus");
        
        // Enviar respuesta
        char response[256];
        snprintf(response, sizeof(response), 
                "{\"status\":\"online\",\"uptime\":%llu}", 
                esp_timer_get_time() / 1000000);
        
        // Nota: necesitarías el request_id del topic para responder
        // thingsboard_send_rpc_response(request_id, response);
    }
    // Ejemplo: comando con parámetros
    else if (strcmp(data->key, "setValue") == 0 && data->type == TB_TYPE_INT) {
        ESP_LOGI(TAG, ">>> Configurando valor a: %d", data->value.int_val);
        
        char response[128];
        snprintf(response, sizeof(response), "{\"result\":\"success\",\"value\":%d}", 
                data->value.int_val);
        // thingsboard_send_rpc_response(request_id, response);
    }
    
    ESP_LOGI(TAG, "============================");
}

// ============= TAREA PRINCIPAL =============

void app_main(void)
{
    // Inicializar NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "=================================================");
    ESP_LOGI(TAG, "  ESP32-S3 ThingsBoard - Ejemplo Completo");
    ESP_LOGI(TAG, "=================================================");

    // Conectar a WiFi
    ESP_LOGI(TAG, "Conectando a WiFi...");
    if (wifi_init_sta() != ESP_OK) {
        ESP_LOGE(TAG, "Error al conectar WiFi");
        return;
    }

    vTaskDelay(pdMS_TO_TICKS(2000));

    // Conectar a ThingsBoard
    ESP_LOGI(TAG, "Conectando a ThingsBoard...");
    if (thingsboard_init() != ESP_OK) {
        ESP_LOGE(TAG, "Error al inicializar ThingsBoard");
        return;
    }

    // Registrar callbacks para recibir datos
    thingsboard_register_shared_attributes_callback(shared_attributes_callback);
    thingsboard_register_rpc_callback(rpc_callback);

    // Esperar conexión MQTT
    vTaskDelay(pdMS_TO_TICKS(3000));

    // Solicitar atributos compartidos al inicio
    ESP_LOGI(TAG, "Solicitando atributos compartidos...");
    thingsboard_request_shared_attributes("relay_state,telemetry_interval,temp_threshold");

    // ============= LOOP PRINCIPAL - ENVÍO DE TELEMETRÍA =============
    
    int counter = 0;
    bool sensor_state = false;
    float temperature = 25.0;
    int humidity = 60;
    
    while (1) {
        if (wifi_is_connected() && thingsboard_is_connected()) {
            
            ESP_LOGI(TAG, "\n>>> Ciclo de telemetría #%d <<<", counter);
            
            // Ejemplo 1: Enviar dato booleano
            sensor_state = !sensor_state;
            if (thingsboard_send_bool("sensor_state", sensor_state) == ESP_OK) {
                ESP_LOGI(TAG, "✓ Bool enviado: sensor_state = %s", 
                         sensor_state ? "true" : "false");
            }
            
            // Ejemplo 2: Enviar entero
            if (thingsboard_send_int("counter", counter) == ESP_OK) {
                ESP_LOGI(TAG, "✓ Int enviado: counter = %d", counter);
            }
            
            // Ejemplo 3: Enviar flotante (simular temperatura)
            temperature += (float)(rand() % 20 - 10) / 10.0; // Variación aleatoria
            if (temperature < 20.0) temperature = 20.0;
            if (temperature > 30.0) temperature = 30.0;
            
            if (thingsboard_send_float("temperature", temperature) == ESP_OK) {
                ESP_LOGI(TAG, "✓ Float enviado: temperature = %.2f°C", temperature);
            }
            
            // Ejemplo 4: Enviar string
            char status_msg[64];
            snprintf(status_msg, sizeof(status_msg), "Funcionando OK - Ciclo %d", counter);
            if (thingsboard_send_string("status", status_msg) == ESP_OK) {
                ESP_LOGI(TAG, "✓ String enviado: status = %s", status_msg);
            }
            
            // Ejemplo 5: Enviar múltiples valores en un solo JSON
            char telemetry_json[512];
            snprintf(telemetry_json, sizeof(telemetry_json),
                    "{\"humidity\":%d,\"pressure\":%.1f,\"rssi\":%d,\"free_heap\":%lu}",
                    humidity, 1013.25, -45, esp_get_free_heap_size());
            
            if (thingsboard_send_telemetry_json(telemetry_json) == ESP_OK) {
                ESP_LOGI(TAG, "✓ JSON enviado: %s", telemetry_json);
            }
            
            // Ejemplo 6: Enviar atributos del cliente (menos frecuente)
            if (counter % 5 == 0) {
                char attributes_json[256];
                snprintf(attributes_json, sizeof(attributes_json),
                        "{\"firmware_version\":\"1.0.0\",\"sdk_version\":\"%s\"}", 
                        esp_get_idf_version());
                
                if (thingsboard_send_attributes(attributes_json) == ESP_OK) {
                    ESP_LOGI(TAG, "✓ Atributos enviados: %s", attributes_json);
                }
            }
            
            counter++;
            humidity = 60 + (rand() % 20);
            
        } else {
            ESP_LOGW(TAG, "Esperando conexión...");
        }

        // Enviar cada 10 segundos
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}