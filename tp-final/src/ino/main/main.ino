#include "secret.h"
#include <WiFi.h>
#include <PubSubClient.h>

// Definições do MQTT
#define TOPICO_VAGAS "estacionamento_iot_26/vagas"
#define ID_MQTT "estacionamento_iot_26_teste_1A"

const char* BROKER_MQTT = "test.mosquitto.org";
const int BROKER_PORT = 1883;

// Definições da vaga
#define PIN_TRIG 5
#define PIN_ECHO 18
#define DISTANCIA_LIMITE 10.0

const char* ID_VAGA = "1A";

WiFiClient espClient;
PubSubClient MQTT(espClient);

bool ocupada = false;
bool inicializada = false;

// Conexão Wi-Fi
void reconnectWiFi() {
    if (WiFi.status() == WL_CONNECTED)
        return;

    WiFi.begin(SSID, PASSWORD);

    while (WiFi.status() != WL_CONNECTED) {
        delay(100);
        Serial.print(".");
    }

    Serial.println("\nWi-Fi conectado");
    Serial.println(WiFi.localIP());
}

void initWiFi() {
    Serial.println("Conectando ao Wi-Fi...");
    reconnectWiFi();
}

// Conexão MQTT
void initMQTT() {
    MQTT.setServer(BROKER_MQTT, BROKER_PORT);
}

void reconnectMQTT() {
    while (!MQTT.connected()) {
        if (MQTT.connect(ID_MQTT)) {
            Serial.println("MQTT conectado");
        } else {
            Serial.println("Falha na conexao MQTT");
            delay(2000);
        }
    }
}

void VerificaConexoesWiFIEMQTT() {
    reconnectWiFi();

    if (!MQTT.connected())
        reconnectMQTT();
}

// Leitura do sensor ultrassônico
float medirDistancia() {
    digitalWrite(PIN_TRIG, LOW);
    delayMicroseconds(2);

    digitalWrite(PIN_TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(PIN_TRIG, LOW);

    unsigned long duracao = pulseIn(PIN_ECHO, HIGH, 30000);

    return duracao == 0 ? -1.0 : duracao * 0.0343 / 2.0;
}

// Publicação JSON
bool publicarVaga(bool estado) {
    char mensagem[100];

    snprintf(
        mensagem,
        sizeof(mensagem),
        "{\"id_vaga\":\"%s\",\"ocupada\":%s}",
        ID_VAGA,
        estado ? "true" : "false"
    );

    bool enviada = MQTT.publish(TOPICO_VAGAS, mensagem);

    if (enviada)
        Serial.println(mensagem);

    return enviada;
}

// Controle de ocupação
void verificarVaga() {
    float distancia = medirDistancia();

    if (distancia >= 2.0 && distancia <= 400.0) {
        bool estadoAtual = distancia <= DISTANCIA_LIMITE;

        if (!inicializada || estadoAtual != ocupada) {
            if (publicarVaga(estadoAtual)) {
                ocupada = estadoAtual;
                inicializada = true;
            }
        }
    }
}

void setup() {
    Serial.begin(115200);

    pinMode(PIN_TRIG, OUTPUT);
    pinMode(PIN_ECHO, INPUT);

    initWiFi();
    initMQTT();
}

void loop() {
    VerificaConexoesWiFIEMQTT();

    verificarVaga();

    MQTT.loop();

    delay(200);
}