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

static const char *TAG = "EVENT";

static bool alarme_ativo = false;

#define TEMPO_RELE_MS (5ULL * 60ULL * 1000ULL)

static int64_t tempo_rele_inicio_us = 0;
static bool evento_em_processamento = false;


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

/* ============================================================
 * PESSOA DETECTADA
 * ============================================================ */

void event_manager_pessoa_detectada(void)
{

if (evento_em_processamento)
{
    ESP_LOGW(TAG, "Evento ja esta sendo processado");
    return;
}

evento_em_processamento = true;

    ESP_LOGW(
        TAG,
        "========================================"
    );

    ESP_LOGW(
        TAG,
        "        PESSOA DETECTADA!"
    );

    ESP_LOGW(
        TAG,
        "========================================"
    );





    time_t event_timestamp;

    time(&event_timestamp);


ESP_LOGI(
    TAG,
    "TIMESTAMP DO EVENTO: %lld",
    (long long)event_timestamp
);

ESP_LOGI(
    TAG,
    "STATUS DO RELOGIO: %s",
    event_timestamp > 1760000000 ? "SINCRONIZADO" : "NAO SINCRONIZADO"
);

   event_manager_acionar();

    /* --------------------------------------------------------
     * Envia alerta MQTT pelo modem Y7080E
     * -------------------------------------------------------- */

    if (modem_y7080e_is_connected())
    {
        const char *topic =
            "unimec/camera/MP06260735B9127/alert";

        const char *message =
            "Alerta, pessoa identificada, UNIMEC Security Camera";

        esp_err_t mqtt_err =
            modem_y7080e_mqtt_publish(topic, message);

        if (mqtt_err == ESP_OK)
        {
            ESP_LOGI(TAG, "Alerta enviado pelo MQTT do Y7080E");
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
    else
    {
        ESP_LOGW(TAG, "Y7080E desconectado. Alerta nao enviado.");
    }


    /* --------------------------------------------------------
     * Captura evento
     * -------------------------------------------------------- */

    unsigned int event_id = 0;


    bool captura_ok =
        event_camera_capture_event(
            &event_id,
            event_timestamp
        );


if (!captura_ok)
{
    ESP_LOGE(TAG, "Falha durante a captura das fotos");

    detector_reset();
    evento_em_processamento = false;

    return;
}


    ESP_LOGI(
        TAG,
        "Captura das 10 fotos concluida com sucesso"
    );


    ESP_LOGI(
        TAG,
        "Evento capturado: %06u",
        event_id
    );


    /* --------------------------------------------------------
     * Inicia upload em task separada
     * -------------------------------------------------------- */

    ESP_LOGI(
        TAG,
        "Iniciando task de upload do evento %06u...",
        event_id
    );


cloud_upload_start_event(event_id);

detector_reset();
evento_em_processamento = false;

ESP_LOGI(TAG, "Detector rearmado para nova deteccao");


    ESP_LOGI(
        TAG,
        "Task de upload iniciada para o evento %06u",
        event_id
    );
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