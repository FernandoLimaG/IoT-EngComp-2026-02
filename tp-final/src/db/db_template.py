import paho.mqtt.client as mqtt
import psycopg

con = psycopg.connect(
        host='localhost',
        port=5432,
        dbname='iot',
        user='postgres',
        password='fernando2106'
)

if not con.closed:
    db_info = con.info.server_version
    print("Conectado com sucesso ao Servidor ", db_info)

    cursor = con.cursor()

    cursor.execute("SELECT current_database();")
    linha = cursor.fetchone()
    print("Conectado ao DB", linha)
    createTable = """
                CREATE TABLE dadosIoT (id INT GENERATED ALWAYS AS IDENTITY,
                                       mensagem VARCHAR(512),
                                       PRIMARY KEY (id));
            """

    try:
        cursor.execute(createTable)
        con.commit()
    except psycopg.errors.DuplicateTable:
        con.rollback()
        print("Tabela dadosIoT já existe.")
        pass

def on_connect(client, userdata, flags, rc):
    print("Connectado com codigo " + str(rc))

    client.subscribe("topico_sensor_temperatura")

def on_message(client, userdata, msg):
    print("Mensagem recebida no tópico: " + msg.topic)
    print("Mensagem: "+ str(msg.payload.decode()) + "º")

    cursor = con.cursor()
    cursor.execute("INSERT INTO dadosIoT (mensagem) VALUES ('{}')".format(str(msg.payload.decode())))
    con.commit()
    cursor.execute("SELECT * FROM dadosIoT")
    myresult = cursor.fetchall()
    print(myresult)

    if str(msg.payload.decode().strip()) == "termina":
        print("Recebeu comando termina.")
        if not con.closed:
            cursor.close()
            con.close()
            print("Fim da conexão com o Banco dadosIoT")

    if str(msg.payload.decode().strip()) == "delete":
        cursor.execute("TRUNCATE TABLE dadosIoT")
        con.commit()


if __name__ == '__main__':
    client = mqtt.Client()
    client.on_connect = on_connect
    client.on_message = on_message

    #client.connect("test.mosquitto.org", 1883, 60)
    client.connect("broker.emqx.io", 1883, 60)
    client.loop_forever()
