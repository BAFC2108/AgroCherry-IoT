package com.agrocherry.iot

import android.os.Bundle
import android.widget.Button
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import org.eclipse.paho.client.mqttv3.IMqttDeliveryToken
import org.eclipse.paho.client.mqttv3.MqttCallback
import org.eclipse.paho.client.mqttv3.MqttClient
import org.eclipse.paho.client.mqttv3.MqttConnectOptions
import org.eclipse.paho.client.mqttv3.MqttMessage
import org.eclipse.paho.client.mqttv3.persist.MemoryPersistence
import org.json.JSONObject

class MainActivity : AppCompatActivity() {

    private val brokerUrl = "tcp://broker.hivemq.com:1883"
    private val topicTelemetria = "agrocherry/benjamin/telemetria"
    private val topicControl = "agrocherry/benjamin/control"

    private lateinit var tvEstadoConexion: TextView
    private lateinit var tvTelemetria: TextView
    private lateinit var tvActuadores: TextView

    private var mqttClient: MqttClient? = null
    private var isActivityActive = true

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        tvEstadoConexion = findViewById(R.id.tvEstadoConexion)
        tvTelemetria = findViewById(R.id.tvTelemetria)
        tvActuadores = findViewById(R.id.tvActuadores)

        findViewById<Button>(R.id.btnRiegoOn).setOnClickListener { enviarComando("RIEGO_ON") }
        findViewById<Button>(R.id.btnRiegoOff).setOnClickListener { enviarComando("RIEGO_OFF") }
        findViewById<Button>(R.id.btnVentOn).setOnClickListener { enviarComando("VENT_ON") }
        findViewById<Button>(R.id.btnVentOff).setOnClickListener { enviarComando("VENT_OFF") }
        findViewById<Button>(R.id.btnModoAuto).setOnClickListener { enviarComando("MODO_AUTO") }

        conectarMqtt()
    }

    @android.annotation.SuppressLint("SetTextI18n")
    private fun conectarMqtt() {
        Thread {
            try {
                val clientId = "Android-AgroCherry-${System.currentTimeMillis()}"
                val client = MqttClient(brokerUrl, clientId, MemoryPersistence())

                client.setCallback(object : MqttCallback {
                    @Suppress("SetTextI18n")
                    override fun connectionLost(cause: Throwable?) {
                        runOnUiThread {
                            if (isActivityActive) {
                                tvEstadoConexion.text = "📡 Estado MQTT: Conexión perdida, reintentando..."
                            }
                        }
                        programarReintentoMqtt()
                    }

                    override fun messageArrived(topic: String?, message: MqttMessage?) {
                        val payload = message?.toString() ?: return
                        runOnUiThread {
                            actualizarTelemetria(payload)
                        }
                    }

                    override fun deliveryComplete(token: IMqttDeliveryToken?) {
                        // Comando publicado en el broker
                    }
                })

                val options = MqttConnectOptions().apply {
                    isCleanSession = true
                    connectionTimeout = 10
                    keepAliveInterval = 20
                }

                client.connect(options)
                client.subscribe(topicTelemetria, 0)
                mqttClient = client

                runOnUiThread {
                    if (isActivityActive) {
                        tvEstadoConexion.text = "📡 Estado MQTT: Conectado ($topicTelemetria)"
                    }
                }
            } catch (e: Exception) {
                runOnUiThread {
                    if (isActivityActive) {
                        tvEstadoConexion.text = "📡 Estado MQTT: Error (${e.message}), reintentando..."
                    }
                }
                programarReintentoMqtt()
            }
        }.start()
    }

    @android.annotation.SuppressLint("SetTextI18n")
    private fun enviarComando(comando: String) {
        Thread {
            try {
                val client = mqttClient
                if (client != null && client.isConnected) {
                    val msg = MqttMessage(comando.toByteArray(Charsets.UTF_8)).apply {
                        qos = 0
                    }
                    client.publish(topicControl, msg)
                    runOnUiThread {
                        if (isActivityActive) tvEstadoConexion.text = "📡 Estado MQTT: Enviado '$comando'"
                    }
                } else {
                    runOnUiThread {
                        if (isActivityActive) tvEstadoConexion.text = "📡 Estado MQTT: No conectado al broker"
                    }
                }
            } catch (e: Exception) {
                runOnUiThread {
                    if (isActivityActive) tvEstadoConexion.text = "📡 Error al enviar: ${e.message}"
                }
            }
        }.start()
    }

    @android.annotation.SuppressLint("SetTextI18n")
    private fun actualizarTelemetria(jsonTexto: String) {
        if (!isActivityActive) return
        try {
            val json = JSONObject(jsonTexto)
            val temp = json.optDouble("temp", Double.NaN)
            val humAire = json.optDouble("humAire", Double.NaN)
            val humSuelo = json.optInt("humSuelo", -1)
            val estado = json.optString("estado", "--")
            val aspersor = if (json.optBoolean("aspersor", false)) "ON" else "OFF"
            val ventilador = if (json.optBoolean("ventilador", false)) "ON" else "OFF"
            val sirena = if (json.optBoolean("sirena", false)) "ON" else "OFF"

            val tempTexto = if (temp.isNaN()) "-- °C" else "$temp °C"
            val aireTexto = if (humAire.isNaN()) "-- %" else "$humAire %"
            val sueloTexto = if (humSuelo < 0) "-- %" else "$humSuelo %"

            if (mqttClient?.isConnected == true) {
                tvEstadoConexion.text = "📡 Estado MQTT: Conectado ($topicTelemetria)"
            }

            tvTelemetria.text =
                "🌡️ Temp: $tempTexto\n💧 Hum. Aire: $aireTexto\n🌱 Hum. Suelo: $sueloTexto\n⚙️ Estado: $estado"
            tvActuadores.text =
                "💦 Aspersor: $aspersor | 💨 Ventilador: $ventilador | 🚨 Sirena: $sirena"
        } catch (_: Exception) {
            tvTelemetria.text = "Payload recibido:\n$jsonTexto"
        }
    }

    override fun onDestroy() {
        isActivityActive = false
        super.onDestroy()
        Thread {
            try {
                mqttClient?.disconnect()
                mqttClient?.close()
            } catch (_: Exception) {
            }
        }.start()
    }

    private fun programarReintentoMqtt() {
        if (!isActivityActive) return
        Thread {
            try {
                Thread.sleep(3000)
                if (isActivityActive && (mqttClient == null || !mqttClient!!.isConnected)) {
                    conectarMqtt()
                }
            } catch (_: InterruptedException) {
                // Ignorar
            }
        }.start()
    }
}