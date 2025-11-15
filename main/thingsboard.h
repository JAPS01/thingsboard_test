#ifndef THINGSBOARD_H
#define THINGSBOARD_H

#include "esp_err.h"
#include "stdbool.h"

// Tipos de datos soportados
typedef enum {
    TB_TYPE_BOOL,
    TB_TYPE_INT,
    TB_TYPE_FLOAT,
    TB_TYPE_STRING,
    TB_TYPE_JSON
} tb_data_type_t;

// Estructura para recibir datos
typedef struct {
    char key[64];
    tb_data_type_t type;
    union {
        bool bool_val;
        int int_val;
        float float_val;
        char string_val[256];
    } value;
} tb_received_data_t;

// Callback para datos recibidos de atributos compartidos o RPC
typedef void (*tb_data_callback_t)(tb_received_data_t *data);

/**
 * @brief Inicializa la conexión MQTT con ThingsBoard
 * @return ESP_OK si se inicializa correctamente
 */
esp_err_t thingsboard_init(void);

/**
 * @brief Registra callback para recibir datos de atributos compartidos
 * @param callback Función callback
 */
void thingsboard_register_shared_attributes_callback(tb_data_callback_t callback);

/**
 * @brief Registra callback para recibir comandos RPC
 * @param callback Función callback
 */
void thingsboard_register_rpc_callback(tb_data_callback_t callback);

// ============= FUNCIONES DE ENVÍO =============

/**
 * @brief Envía un valor booleano como telemetría
 * @param key Nombre del campo
 * @param value Valor booleano
 * @return ESP_OK si se envía correctamente
 */
esp_err_t thingsboard_send_bool(const char *key, bool value);

/**
 * @brief Envía un valor entero como telemetría
 * @param key Nombre del campo
 * @param value Valor entero
 * @return ESP_OK si se envía correctamente
 */
esp_err_t thingsboard_send_int(const char *key, int value);

/**
 * @brief Envía un valor flotante como telemetría
 * @param key Nombre del campo
 * @param value Valor flotante
 * @return ESP_OK si se envía correctamente
 */
esp_err_t thingsboard_send_float(const char *key, float value);

/**
 * @brief Envía un string como telemetría
 * @param key Nombre del campo
 * @param value String
 * @return ESP_OK si se envía correctamente
 */
esp_err_t thingsboard_send_string(const char *key, const char *value);

/**
 * @brief Envía múltiples valores como telemetría en formato JSON
 * @param json_payload JSON string con formato: {"key1":value1,"key2":value2}
 * @return ESP_OK si se envía correctamente
 */
esp_err_t thingsboard_send_telemetry_json(const char *json_payload);

/**
 * @brief Envía atributos del cliente
 * @param json_payload JSON string con atributos
 * @return ESP_OK si se envía correctamente
 */
esp_err_t thingsboard_send_attributes(const char *json_payload);

// ============= FUNCIONES DE RECEPCIÓN =============

/**
 * @brief Solicita atributos compartidos del servidor
 * @param keys Lista de claves separadas por comas (ej: "attr1,attr2,attr3")
 * @return ESP_OK si se envía la solicitud correctamente
 */
esp_err_t thingsboard_request_shared_attributes(const char *keys);

/**
 * @brief Solicita atributos del cliente del servidor
 * @param keys Lista de claves separadas por comas
 * @return ESP_OK si se envía la solicitud correctamente
 */
esp_err_t thingsboard_request_client_attributes(const char *keys);

/**
 * @brief Responde a una solicitud RPC
 * @param request_id ID de la solicitud RPC
 * @param response_json Respuesta en formato JSON
 * @return ESP_OK si se envía correctamente
 */
esp_err_t thingsboard_send_rpc_response(int request_id, const char *response_json);

/**
 * @brief Verifica si está conectado a ThingsBoard
 * @return true si está conectado
 */
bool thingsboard_is_connected(void);

/**
 * @brief Desconecta y libera recursos de ThingsBoard
 */
void thingsboard_deinit(void);

#endif // THINGSBOARD_H