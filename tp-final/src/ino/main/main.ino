#include "secret.h"
#include <WiFi.h>
#include <PubSubClient.h>

// ================= CONFIGURACOES MQTT =================

#define TOPICO_VAGAS "estacionamento_iot_26/vagas"
#define TOPICO_ALERTAS "estacionamento_iot_26/alertas"
#define ID_MQTT "estacionamento_iot_26_esp32"

const char* BROKER_MQTT = "test.mosquitto.org";
const int BROKER_PORT = 1883;

// ================= CONFIGURACOES GERAIS =================

#define NUM_VAGAS 3
#define LEITURAS_MINIMAS 3
#define ANODO_COMUM false
#define DEBUG_LEITURAS false

// Sensor de fumaca
#define PIN_FUMACA 36
#define NIVEL_FUMACA LOW
#define INTERVALO_ALERTA 500

WiFiClient espClient;
PubSubClient MQTT(espClient);

const float DISTANCIAS_LIMITE[NUM_VAGAS] = {
    14.0, 20.0, 14.0
};

// ================= ESTRUTURAS =================

struct Vaga {
    int id;
    int trig;
    int echo;
    int red;
    int green;
    bool ocupada;
    bool inicializada;
    bool estadoCandidato;
    int leiturasConsecutivas;
    bool estadoVisual;
    bool visualInicializado;
};

Vaga vagas[NUM_VAGAS] = {
    {1,  5, 18, 25, 26, false, false, false, 0, false, false},
    {2, 23, 34, 27, 14, false, false, false, 0, false, false},
    {3, 22, 35, 32, 33, false, false, false, 0, false, false}
};

// ================= ESTADO DE EMERGENCIA =================

bool fumacaAtiva = false;
bool alertaEnviado = false;
bool ledAlertaLigado = false;

unsigned long ultimoPiscar = 0;

// ================= WIFI =================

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

// ================= MQTT =================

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

// ================= SENSORES ULTRASSONICOS =================

float medirDistancia(const Vaga& vaga) {
    digitalWrite(vaga.trig, LOW);
    delayMicroseconds(2);

    digitalWrite(vaga.trig, HIGH);
    delayMicroseconds(10);
    digitalWrite(vaga.trig, LOW);

    unsigned long duracao = pulseIn(
        vaga.echo, HIGH, 30000
    );

    return duracao == 0 ? -1.0 : duracao * 0.0343 / 2.0;
}

// ================= LEDS =================

void controlarLED(int pin, bool ligado) {
    digitalWrite(
        pin,
        (ligado != ANODO_COMUM) ? HIGH : LOW
    );
}

void atualizarLED(Vaga& vaga, bool ocupada) {
    vaga.estadoVisual = ocupada;
    vaga.visualInicializado = true;

    if (!fumacaAtiva) {
        controlarLED(vaga.red, ocupada);
        controlarLED(vaga.green, !ocupada);
    }
}

void exibirAlerta(bool ligado) {
    for (int i = 0; i < NUM_VAGAS; i++) {
        controlarLED(vagas[i].red, ligado);
        controlarLED(vagas[i].green, false);
    }
}

void restaurarLEDs() {
    for (int i = 0; i < NUM_VAGAS; i++) {
        if (vagas[i].visualInicializado) {
            atualizarLED(vagas[i], vagas[i].estadoVisual);
        } else {
            controlarLED(vagas[i].red, false);
            controlarLED(vagas[i].green, false);
        }
    }
}

// ================= PUBLICACAO MQTT =================

bool publicarVaga(const Vaga& vaga, bool estado) {
    char mensagem[100];

    snprintf(
        mensagem,
        sizeof(mensagem),
        "{\"id_vaga\":%d,\"ocupada\":%s}",
        vaga.id,
        estado ? "true" : "false"
    );

    bool enviada = MQTT.publish(TOPICO_VAGAS, mensagem);

    if (enviada)
        Serial.println(mensagem);
    else
        Serial.printf("Falha MQTT | Vaga %d\n", vaga.id);

    return enviada;
}

bool publicarAlerta() {
    const char* mensagem =
        "{\"tipo_alerta\":\"Fumaça detectada\"}";

    bool enviada = MQTT.publish(TOPICO_ALERTAS, mensagem);

    if (enviada)
        Serial.println(mensagem);
    else
        Serial.println("Falha MQTT | Alerta");

    return enviada;
}

// ================= SENSOR DE FUMACA =================

void verificarFumaca() {
    bool detectada = digitalRead(PIN_FUMACA) == NIVEL_FUMACA;

    if (detectada != fumacaAtiva) {

        fumacaAtiva = detectada;
        alertaEnviado = false;

        if (fumacaAtiva) {
            Serial.println("EMERGENCIA: Fumaca detectada");

            ultimoPiscar = millis();
            ledAlertaLigado = true;

            exibirAlerta(true);
        } else {
            Serial.println("Sistema normalizado");

            ledAlertaLigado = false;
            restaurarLEDs();
        }
    }

    if (fumacaAtiva) {

        // Uma publicacao por ocorrencia
        if (!alertaEnviado)
            alertaEnviado = publicarAlerta();

        // Piscar LEDs sem bloquear o sistema
        if (millis() - ultimoPiscar >= INTERVALO_ALERTA) {
            ultimoPiscar = millis();
            ledAlertaLigado = !ledAlertaLigado;

            exibirAlerta(ledAlertaLigado);
        }
    }
}

// ================= CONTROLE DAS VAGAS =================

void verificarVaga(Vaga& vaga) {
    float distancia = medirDistancia(vaga);

    if (DEBUG_LEITURAS) {
        Serial.printf(
            "Vaga %d | Distancia: %.2f cm\n",
            vaga.id, distancia
        );
    }

    if (distancia >= 2.0 && distancia <= 400.0) {
        bool estadoAtual =
            distancia <= DISTANCIAS_LIMITE[vaga.id - 1];

        // Filtragem de leituras
        if (estadoAtual != vaga.estadoCandidato) {
            vaga.estadoCandidato = estadoAtual;
            vaga.leiturasConsecutivas = 1;
        } else if (vaga.leiturasConsecutivas < LEITURAS_MINIMAS) {
            vaga.leiturasConsecutivas++;
        }

        // Confirmacao do estado
        if (vaga.leiturasConsecutivas >= LEITURAS_MINIMAS) {

            atualizarLED(vaga, estadoAtual);

            // Publicacao de mudancas de estado
            if (!vaga.inicializada || estadoAtual != vaga.ocupada) {
                if (publicarVaga(vaga, estadoAtual)) {
                    vaga.ocupada = estadoAtual;
                    vaga.inicializada = true;
                }
            }
        }
    } else {
        vaga.leiturasConsecutivas = 0;
    }
}

// ================= INICIALIZACAO DAS VAGAS =================

void initVagas() {
    for (int i = 0; i < NUM_VAGAS; i++) {
        pinMode(vagas[i].trig, OUTPUT);
        pinMode(vagas[i].echo, INPUT);

        pinMode(vagas[i].red, OUTPUT);
        pinMode(vagas[i].green, OUTPUT);

        digitalWrite(vagas[i].trig, LOW);

        controlarLED(vagas[i].red, false);
        controlarLED(vagas[i].green, false);
    }
}

// ================= SETUP =================

void setup() {
    Serial.begin(115200);

    pinMode(PIN_FUMACA, INPUT);

    initVagas();
    initWiFi();
    initMQTT();
}

// ================= LOOP =================

void loop() {
    VerificaConexoesWiFIEMQTT();

    for (int i = 0; i < NUM_VAGAS; i++) {
        verificarFumaca();
        verificarVaga(vagas[i]);

        MQTT.loop();
        delay(150);
    }
}