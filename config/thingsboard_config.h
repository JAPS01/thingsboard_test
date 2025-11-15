#ifndef THINGSBOARD_CONFIG_H
#define THINGSBOARD_CONFIG_H

// Configuración de ThingsBoard
#define TB_SERVER "mqtt.thingsboard.cloud"  // o tu servidor
#define TB_PORT 1883
#define TB_ACCESS_TOKEN "thkmmok4z44pyfip6ljo"

// Topics MQTT
#define TB_TELEMETRY_TOPIC "v1/devices/me/telemetry"
#define TB_ATTRIBUTES_TOPIC "v1/devices/me/attributes"

// Configuración de reconexión
#define TB_RECONNECT_TIMEOUT_MS 5000

#endif // THINGSBOARD_CONFIG_H