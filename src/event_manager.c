#include "event_manager.h"

#include "esp_log.h"
#include "esp_timer.h"

#include <stdbool.h>
#include <time.h>

#include "relay.h"
#include "event_camera.h"
#include "modem_y7080e.h"
#include "cloud_upload.h"
#include "detector.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdlib.h>
#include <stdio.h>

static const char *TAG = "EVENT";

static bool alarme_ativo = false;

static TaskHandle_t capture_task_handle = NULL;



#define TEMPO_RELE_MS (5ULL * 60ULL * 1000ULL)

static int64_t tempo_rele_inicio_us = 0;
static bool evento_em_processamento = false;

typedef struct
{
    time_t timestamp;
} capture_task_args_t;
/* ============================================================
 * INICIALIZACAO
 * ============================================================ */

void event_manager_init(void)
{
    alarme_ativo = false;
    tempo_rele_inicio_us = 0;
    evento_em_processamento = false;

    ESP_LOGI(TAG, "Event Manager inicializado");
}

/* ============================================================
 * ACIONAMENTO 
 * ============================================================ */

void event_manager_acionar(void)
{
    if (alarme_ativo)
    {
        ESP_LOGW(TAG, "Rele ja esta ativo. Mantendo temporizador.");
        return;
    }

    ESP_LOGW(TAG, "ALARME ACIONADO");

    alarme_ativo = true;

    tempo_rele_inicio_us = esp_timer_get_time();

    relay_on();

    ESP_LOGI(TAG, "Temporizador de 1 hora iniciado");
}


static void event_capture_task(void *arg)
{
    capture_task_args_t *args = (capture_task_args_t *)arg;

    time_t event_timestamp = args->timestamp;

    free(args);

    unsigned int event_id = 0;

    ESP_LOGI(TAG, "Iniciando captura em task independente");

    bool captura_ok = event_camera_capture_event(
        &event_id,
        event_timestamp
    );

    if (captura_ok)
    {
        ESP_LOGI(TAG, "Evento %06u capturado", event_id);
        cloud_upload_start_event(event_id);
    }
    else
    {
        ESP_LOGE(TAG, "Falha durante a captura");
    }

    detector_reset();

    evento_em_processamento = false;
    capture_task_handle = NULL;

    ESP_LOGI(TAG, "Captura finalizada");

    vTaskDelete(NULL);
}

void event_manager_start_capture(void)
{
    if (evento_em_processamento)
    {
        ESP_LOGW(TAG, "Captura ja em andamento");
        return;
    }

    capture_task_args_t *args = malloc(sizeof(capture_task_args_t));

    if (args == NULL)
    {
        ESP_LOGE(TAG, "Falha ao alocar memoria");
        return;
    }

    time(&args->timestamp);

    evento_em_processamento = true;

    BaseType_t result = xTaskCreate(
        event_capture_task,
        "event_capture",
        8192,
        args,
        4,
        &capture_task_handle
    );

    if (result != pdPASS)
    {
        ESP_LOGE(TAG, "Falha ao criar task de captura");

        free(args);

        capture_task_handle = NULL;
        evento_em_processamento = false;

        detector_reset();
    }
}
void event_manager_pessoa_detectada(void)
{
    if (evento_em_processamento)
    {
        ESP_LOGW(TAG, "Evento ja esta sendo processado");
        return;
    }

    ESP_LOGW(TAG, "========================================");
    ESP_LOGW(TAG, "        PESSOA DETECTADA!");
    ESP_LOGW(TAG, "========================================");

    event_manager_acionar();

    /*
     * Envia alerta MQTT.
     */
    if (modem_y7080e_is_connected())
    {
            const char *imei = modem_y7080e_get_imei();

            char topic[128];

            snprintf(
                topic,
                sizeof(topic),
                "unimec/camera/%s/alert",
                imei
            );

time_t agora;
struct tm data_hora;

time(&agora);
localtime_r(&agora, &data_hora);

char timestamp[24];

strftime(
    timestamp,
    sizeof(timestamp),
    "%Y-%m-%d %H:%M:%S",
    &data_hora
);

char message[160];

snprintf(
    message,
    sizeof(message),
    "{\"evento\":\"pessoa_detectada\",\"data_hora\":\"%s\",\"mensagem\":\"Pessoa identificada\"}",
    timestamp
);

        esp_err_t mqtt_err =
            modem_y7080e_mqtt_publish(topic, message);

        if (mqtt_err == ESP_OK)
        {
            ESP_LOGI(TAG, "Alerta enviado pelo MQTT");
        }
        else
        {
            ESP_LOGW(
                TAG,
                "Falha ao enviar alerta MQTT: %s",
                esp_err_to_name(mqtt_err)
            );
        }
    }

    /*
     * Inicia captura sem bloquear o loop principal.
     */
    event_manager_start_capture();
}

/* ============================================================
 * PROCESSAMENTO
 * ============================================================ */

void event_manager_process(void)
{
    if (!alarme_ativo)
    {
        return;
    }

    int64_t agora_us = esp_timer_get_time();

    int64_t tempo_decorrido_us =
        agora_us - tempo_rele_inicio_us;

    if (tempo_decorrido_us >=
        ((int64_t)TEMPO_RELE_MS * 1000LL))
    {
        ESP_LOGW(TAG, "Uma hora completa. Desligando rele.");

        relay_off();

        alarme_ativo = false;

        tempo_rele_inicio_us = 0;

        detector_reset();
    }
}

/* ============================================================
 * DESARMAR
 * ============================================================ */

void event_manager_desarmar(void)
{
    if (!alarme_ativo)
    {
        ESP_LOGW(
            TAG,
            "Desarmar solicitado, mas alarme ja esta desligado"
        );

        relay_off();

        detector_reset();

        return;
    }


    ESP_LOGW(
        TAG,
        "========================================"
    );

    ESP_LOGW(
        TAG,
        "          ALARME DESARMADO"
    );

    ESP_LOGW(
        TAG,
        "========================================"
    );


    relay_off();

    alarme_ativo = false;

    tempo_rele_inicio_us = 0;

    /*
     * Libera o detector para uma nova deteccao.
     */
    detector_reset();
}