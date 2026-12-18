import json
import paho.mqtt.client as mqtt
import psycopg

from secrets import DB_NAME, DB_USER, DB_PASSWORD

# Configurações MQTT
BROKER_MQTT = "test.mosquitto.org"
BROKER_PORT = 1883
ID_MQTT = "estacionamento_iot_26_python"

TOPICO_VAGAS = "estacionamento_iot_26/vagas"
TOPICO_ALERTAS = "estacionamento_iot_26/alertas"

# Conexão PostgreSQL
con = psycopg.connect(
    host="localhost",
    port=5432,
    dbname=DB_NAME,
    user=DB_USER,
    password=DB_PASSWORD,
    autocommit=True
)

print("Conectado ao PostgreSQL:", con.info.dbname)


# Atualização e histórico das vagas
def registrar_vaga(dados):
    id_vaga = dados["id_vaga"]
    ocupada = dados["ocupada"]

    if type(id_vaga) is not int or id_vaga not in (1,2,3):
        raise ValueError("Identificador de vaga inválido")

    if not isinstance(ocupada, bool):
        raise ValueError("Estado de ocupação inválido")

    with con.transaction():
        with con.cursor() as cursor:

            # Inserir ou atualizar o estado da vaga
            cursor.execute("""
                INSERT INTO vaga
                    (id_vaga, ocupada, ultima_atualizacao)
                VALUES (%s, %s, CURRENT_TIMESTAMP)

                ON CONFLICT (id_vaga) DO UPDATE SET
                    ocupada = EXCLUDED.ocupada,
                    ultima_atualizacao = CURRENT_TIMESTAMP

                WHERE vaga.ocupada IS DISTINCT FROM EXCLUDED.ocupada

                RETURNING ultima_atualizacao;
            """, (id_vaga, ocupada))

            resultado = cursor.fetchone()

            # Registrar no histórico somente se houver
            # inserção inicial ou mudança de estado
            if resultado is not None:
                cursor.execute("""
                    INSERT INTO historico_vaga
                        (id_vaga, ocupada, data_hora)
                    VALUES (%s, %s, %s);
                """, (id_vaga, ocupada, resultado[0]))

    if resultado is not None:
        estado = "OCUPADA" if ocupada else "LIVRE"
        print(f"Vaga {id_vaga}: {estado}")


# Registro de alertas
def registrar_alerta(dados):
    tipo_alerta = dados["tipo_alerta"]

    if tipo_alerta != "Fumaça detectada":
        raise ValueError("Tipo de alerta inválido")

    with con.transaction():
        with con.cursor() as cursor:
            cursor.execute("""
                INSERT INTO alerta (tipo_alerta, data_hora)
                VALUES (%s, CURRENT_TIMESTAMP);
            """, (tipo_alerta,))

    print(f"ALERTA: {tipo_alerta}")


# Conexão com o broker
def on_connect(client, userdata, flags, reason_code, properties):
    if reason_code == 0:
        print("Conectado ao broker MQTT")

        client.subscribe(TOPICO_VAGAS)
        client.subscribe(TOPICO_ALERTAS)

    else:
        print(f"Falha na conexão MQTT: {reason_code}")


# Recebimento das mensagens
def on_message(client, userdata, msg):
    try:
        dados = json.loads(msg.payload.decode("utf-8"))

        if not isinstance(dados, dict):
            raise ValueError("Formato de mensagem inválido")

        if msg.topic == TOPICO_VAGAS:
            registrar_vaga(dados)

        elif msg.topic == TOPICO_ALERTAS:
            registrar_alerta(dados)

    except (ValueError, KeyError, TypeError) as erro:
        print(f"Erro na mensagem recebida: {erro}")

    except psycopg.Error as erro:
        print(f"Erro PostgreSQL: {erro}")


# Execução principal
if __name__ == "__main__":
    client = mqtt.Client(
        mqtt.CallbackAPIVersion.VERSION2,
        client_id=ID_MQTT
    )

    client.on_connect = on_connect
    client.on_message = on_message

    try:
        client.connect(BROKER_MQTT, BROKER_PORT, 60)
        client.loop_forever()

    except KeyboardInterrupt:
        print("\nEncerrando sistema...")

    finally:
        client.disconnect()
        con.close()
