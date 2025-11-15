#include "thingsboard.h"
#include "thingsboard_config.h"
#include "mqtt_client.h"
#include "esp_log.h"
#include "esp_err.h"
#include <string.h>
#include "cJSON.h"


static const char *TAG = "THINGSBOARD";
static esp_mqtt_client_handle_t mqtt_client = NULL;
static bool is_connected = false;

// Callbacks para recibir datos
static tb_data_callback_t shared_attributes_callback = NULL;
static tb_data_callback_t rpc_callback = NULL;

// Topics adicionales
#define TB_ATTRIBUTES_REQUEST_TOPIC "v1/devices/me/attributes/request/%d"
#define TB_ATTRIBUTES_RESPONSE_TOPIC "v1/devices/me/attributes/response/+"
#define TB_ATTRIBUTES_SUBSCRIBE_TOPIC "v1/devices/me/attributes"
#define TB_RPC_REQUEST_TOPIC "v1/devices/me/rpc/request/+"
#define TB_RPC_RESPONSE_TOPIC "v1/devices/me/rpc/response/%d"

static int request_id = 0;

// Función auxiliar para parsear datos JSON y llamar callbacks
static void parse_and_callback(const char *data, int data_len, tb_data_callback_t callback)
{
    if (callback == NULL) return;

    cJSON *root = cJSON_ParseWithLength(data, data_len);
    if (root == NULL) {
        ESP_LOGE(TAG, "Error parseando JSON");
        return;
    }

    // Iterar sobre todos los campos del JSON
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, root) {
        tb_received_data_t received_data;
        strncpy(received_data.key, item->string, sizeof(received_data.key) - 1);

        if (cJSON_IsBool(item)) {
            received_data.type = TB_TYPE_BOOL;
            received_data.value.bool_val = cJSON_IsTrue(item);
            callback(&received_data);
        } else if (cJSON_IsNumber(item)) {
            // Determinar si es entero o flotante
            if (item->valuedouble == (int)item->valuedouble) {
                received_data.type = TB_TYPE_INT;
                received_data.value.int_val = item->valueint;
            } else {
                received_data.type = TB_TYPE_FLOAT;
                received_data.value.float_val = (float)item->valuedouble;
            }
            callback(&received_data);
        } else if (cJSON_IsString(item)) {
            received_data.type = TB_TYPE_STRING;
            strncpy(received_data.value.string_val, item->valuestring,
                    sizeof(received_data.value.string_val) - 1);
            callback(&received_data);
        } else if (cJSON_IsObject(item) || cJSON_IsArray(item)) {
            received_data.type = TB_TYPE_JSON;
            char *json_str = cJSON_PrintUnformatted(item);
            if (json_str) {
                strncpy(received_data.value.string_val, json_str,
                        sizeof(received_data.value.string_val) - 1);
                free(json_str);
                callback(&received_data);
            }
        }
    }

    cJSON_Delete(root);
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base,
                               int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;

    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "Conectado a ThingsBoard");
            is_connected = true;

            // Suscribirse a topics de atributos compartidos y RPC
            if (shared_attributes_callback != NULL) {
                esp_mqtt_client_subscribe(mqtt_client, TB_ATTRIBUTES_SUBSCRIBE_TOPIC, 1);
                esp_mqtt_client_subscribe(mqtt_client, TB_ATTRIBUTES_RESPONSE_TOPIC, 1);
                ESP_LOGI(TAG, "Suscrito a atributos compartidos");
            }
            if (rpc_callback != NULL) {
                esp_mqtt_client_subscribe(mqtt_client, TB_RPC_REQUEST_TOPIC, 1);
                ESP_LOGI(TAG, "Suscrito a comandos RPC");
            }
            break;

        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "Desconectado de ThingsBoard");
            is_connected = false;
            break;

        case MQTT_EVENT_PUBLISHED:
            ESP_LOGD(TAG, "Mensaje publicado, msg_id=%d", event->msg_id);
            break;

        case MQTT_EVENT_DATA:
            ESP_LOGI(TAG, "Datos recibidos del topic: %.*s", event->topic_len, event->topic);
            ESP_LOGD(TAG, "Datos: %.*s", event->data_len, event->data);

            // Verificar si es un atributo compartido
            if (strncmp(event->topic, "v1/devices/me/attributes", 24) == 0) {
                parse_and_callback(event->data, event->data_len, shared_attributes_callback);
            }
            // Verificar si es un comando RPC
            else if (strncmp(event->topic, "v1/devices/me/rpc/request/", 26) == 0) {
                parse_and_callback(event->data, event->data_len, rpc_callback);
            }
            break;

        case MQTT_EVENT_ERROR:
            ESP_LOGE(TAG, "Error MQTT");
            if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
                ESP_LOGE(TAG, "Error de transporte: 0x%x",
                        event->error_handle->esp_transport_sock_errno);
            }
            break;

        default:
            break;
    }
}

esp_err_t thingsboard_init(void)
{
    char mqtt_uri[128];
    snprintf(mqtt_uri, sizeof(mqtt_uri), "mqtt://%s:%d", TB_SERVER, TB_PORT);
    
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = mqtt_uri,
        .credentials.username = TB_ACCESS_TOKEN,
        .session.keepalive = 60,
        .network.reconnect_timeout_ms = TB_RECONNECT_TIMEOUT_MS,
    };

    mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    if (mqtt_client == NULL) {
        ESP_LOGE(TAG, "Error al inicializar cliente MQTT");
        return ESP_FAIL;
    }

    esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID, 
                                   mqtt_event_handler, NULL);
    
    esp_err_t ret = esp_mqtt_client_start(mqtt_client);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error al iniciar cliente MQTT");
        return ret;
    }

    ESP_LOGI(TAG, "Cliente MQTT iniciado");
    return ESP_OK;
}

esp_err_t thingsboard_send_bool(const char *key, bool value)
{
    if (!is_connected || mqtt_client == NULL) {
        ESP_LOGW(TAG, "No conectado a ThingsBoard");
        return ESP_ERR_INVALID_STATE;
    }

    char payload[128];
    snprintf(payload, sizeof(payload), "{\"%s\":%s}", key, value ? "true" : "false");

    int msg_id = esp_mqtt_client_publish(mqtt_client, TB_TELEMETRY_TOPIC,
                                         payload, 0, 1, 0);

    if (msg_id < 0) {
        ESP_LOGE(TAG, "Error al publicar mensaje");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Telemetría enviada: %s", payload);
    return ESP_OK;
}

esp_err_t thingsboard_send_int(const char *key, int value)
{
    if (!is_connected || mqtt_client == NULL) {
        ESP_LOGW(TAG, "No conectado a ThingsBoard");
        return ESP_ERR_INVALID_STATE;
    }

    char payload[128];
    snprintf(payload, sizeof(payload), "{\"%s\":%d}", key, value);

    int msg_id = esp_mqtt_client_publish(mqtt_client, TB_TELEMETRY_TOPIC,
                                         payload, 0, 1, 0);

    if (msg_id < 0) {
        ESP_LOGE(TAG, "Error al publicar mensaje");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Telemetría enviada: %s", payload);
    return ESP_OK;
}

esp_err_t thingsboard_send_float(const char *key, float value)
{
    if (!is_connected || mqtt_client == NULL) {
        ESP_LOGW(TAG, "No conectado a ThingsBoard");
        return ESP_ERR_INVALID_STATE;
    }

    char payload[128];
    snprintf(payload, sizeof(payload), "{\"%s\":%.2f}", key, value);

    int msg_id = esp_mqtt_client_publish(mqtt_client, TB_TELEMETRY_TOPIC,
                                         payload, 0, 1, 0);

    if (msg_id < 0) {
        ESP_LOGE(TAG, "Error al publicar mensaje");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Telemetría enviada: %s", payload);
    return ESP_OK;
}

esp_err_t thingsboard_send_string(const char *key, const char *value)
{
    if (!is_connected || mqtt_client == NULL) {
        ESP_LOGW(TAG, "No conectado a ThingsBoard");
        return ESP_ERR_INVALID_STATE;
    }

    char payload[256];
    snprintf(payload, sizeof(payload), "{\"%s\":\"%s\"}", key, value);

    int msg_id = esp_mqtt_client_publish(mqtt_client, TB_TELEMETRY_TOPIC,
                                         payload, 0, 1, 0);

    if (msg_id < 0) {
        ESP_LOGE(TAG, "Error al publicar mensaje");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Telemetría enviada: %s", payload);
    return ESP_OK;
}

esp_err_t thingsboard_send_telemetry_json(const char *json_payload)
{
    if (!is_connected || mqtt_client == NULL) {
        ESP_LOGW(TAG, "No conectado a ThingsBoard");
        return ESP_ERR_INVALID_STATE;
    }

    int msg_id = esp_mqtt_client_publish(mqtt_client, TB_TELEMETRY_TOPIC,
                                         json_payload, 0, 1, 0);

    if (msg_id < 0) {
        ESP_LOGE(TAG, "Error al publicar mensaje");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Telemetría JSON enviada: %s", json_payload);
    return ESP_OK;
}

esp_err_t thingsboard_send_attributes(const char *json_payload)
{
    if (!is_connected || mqtt_client == NULL) {
        ESP_LOGW(TAG, "No conectado a ThingsBoard");
        return ESP_ERR_INVALID_STATE;
    }

    int msg_id = esp_mqtt_client_publish(mqtt_client, TB_ATTRIBUTES_TOPIC,
                                         json_payload, 0, 1, 0);

    if (msg_id < 0) {
        ESP_LOGE(TAG, "Error al publicar mensaje");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Atributos enviados: %s", json_payload);
    return ESP_OK;
}

void thingsboard_register_shared_attributes_callback(tb_data_callback_t callback)
{
    shared_attributes_callback = callback;
    ESP_LOGI(TAG, "Callback de atributos compartidos registrado");

    // Si ya está conectado, suscribirse ahora
    if (is_connected && mqtt_client != NULL) {
        esp_mqtt_client_subscribe(mqtt_client, TB_ATTRIBUTES_SUBSCRIBE_TOPIC, 1);
        esp_mqtt_client_subscribe(mqtt_client, TB_ATTRIBUTES_RESPONSE_TOPIC, 1);
    }
}

void thingsboard_register_rpc_callback(tb_data_callback_t callback)
{
    rpc_callback = callback;
    ESP_LOGI(TAG, "Callback de RPC registrado");

    // Si ya está conectado, suscribirse ahora
    if (is_connected && mqtt_client != NULL) {
        esp_mqtt_client_subscribe(mqtt_client, TB_RPC_REQUEST_TOPIC, 1);
    }
}

esp_err_t thingsboard_request_shared_attributes(const char *keys)
{
    if (!is_connected || mqtt_client == NULL) {
        ESP_LOGW(TAG, "No conectado a ThingsBoard");
        return ESP_ERR_INVALID_STATE;
    }

    char topic[64];
    snprintf(topic, sizeof(topic), TB_ATTRIBUTES_REQUEST_TOPIC, ++request_id);

    char payload[256];
    snprintf(payload, sizeof(payload), "{\"sharedKeys\":\"%s\"}", keys);

    int msg_id = esp_mqtt_client_publish(mqtt_client, topic, payload, 0, 1, 0);

    if (msg_id < 0) {
        ESP_LOGE(TAG, "Error al solicitar atributos");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Solicitando atributos compartidos: %s", keys);
    return ESP_OK;
}

esp_err_t thingsboard_request_client_attributes(const char *keys)
{
    if (!is_connected || mqtt_client == NULL) {
        ESP_LOGW(TAG, "No conectado a ThingsBoard");
        return ESP_ERR_INVALID_STATE;
    }

    char topic[64];
    snprintf(topic, sizeof(topic), TB_ATTRIBUTES_REQUEST_TOPIC, ++request_id);

    char payload[256];
    snprintf(payload, sizeof(payload), "{\"clientKeys\":\"%s\"}", keys);

    int msg_id = esp_mqtt_client_publish(mqtt_client, topic, payload, 0, 1, 0);

    if (msg_id < 0) {
        ESP_LOGE(TAG, "Error al solicitar atributos");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Solicitando atributos del cliente: %s", keys);
    return ESP_OK;
}

esp_err_t thingsboard_send_rpc_response(int request_id, const char *response_json)
{
    if (!is_connected || mqtt_client == NULL) {
        ESP_LOGW(TAG, "No conectado a ThingsBoard");
        return ESP_ERR_INVALID_STATE;
    }

    char topic[64];
    snprintf(topic, sizeof(topic), TB_RPC_RESPONSE_TOPIC, request_id);

    int msg_id = esp_mqtt_client_publish(mqtt_client, topic, response_json, 0, 1, 0);

    if (msg_id < 0) {
        ESP_LOGE(TAG, "Error al enviar respuesta RPC");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Respuesta RPC enviada: %s", response_json);
    return ESP_OK;
}

bool thingsboard_is_connected(void)
{
    return is_connected;
}

void thingsboard_deinit(void)
{
    if (mqtt_client != NULL) {
        esp_mqtt_client_stop(mqtt_client);
        esp_mqtt_client_destroy(mqtt_client);
        mqtt_client = NULL;
        is_connected = false;
        shared_attributes_callback = NULL;
        rpc_callback = NULL;
        ESP_LOGI(TAG, "Cliente ThingsBoard desconectado");
    }
}