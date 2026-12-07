#include "MQTTTransport.h"
#include "../../config.h"
#include "../diagnostics/SerialLock.h"
#include "IsrgRootX1.h"

MQTTTransport* MQTTTransport::instance_ = nullptr;

// PubSubClient::connect() only ever returns true/false — state() holds the
// actual reason (protocol/network/broker-side rejection) but nothing here
// used to log it, so a failed connect gave zero clue whether the device even
// reached a broker at all vs. reached one and got rejected. See connect()/
// update() below.
static const char* mqttStateToString(int state) {
    switch (state) {
        case -4: return "MQTT_CONNECTION_TIMEOUT (broker didn't respond to CONNECT in time)";
        case -3: return "MQTT_CONNECTION_LOST (network dropped after connecting)";
        case -2: return "MQTT_CONNECT_FAILED (TCP connect to broker host:port failed)";
        case -1: return "MQTT_DISCONNECTED";
        case 0:  return "MQTT_CONNECTED";
        case 1:  return "MQTT_CONNECT_BAD_PROTOCOL";
        case 2:  return "MQTT_CONNECT_BAD_CLIENT_ID";
        case 3:  return "MQTT_CONNECT_UNAVAILABLE (broker rejected: server unavailable)";
        case 4:  return "MQTT_CONNECT_BAD_CREDENTIALS (broker rejected: bad username/password)";
        case 5:  return "MQTT_CONNECT_UNAUTHORIZED (broker rejected: not authorized)";
        default: return "UNKNOWN";
    }
}

MQTTTransport::MQTTTransport()
    : mqttClient_(wifiClient_)
    , useTls_(false)
    , port_(MQTT_DEFAULT_PORT)
    , status_(MQTTStatus::DISCONNECTED)
    , lastReconnectAttempt_(0)
    , reconnectInterval_(5000)
    , consecutiveFailures_(0)
    , offlineMode_(false)
    , offlineModeStart_(0) {
    instance_ = this;
    mqttClient_.setCallback(staticCallback);
    mqttClient_.setBufferSize(MQTT_BUFFER_SIZE);
}

MQTTTransport::~MQTTTransport() {
    disconnect();
    instance_ = nullptr;
}

void MQTTTransport::configure(const String& server, int port,
                               const String& username, const String& password,
                               const String& clientId, bool useTls) {
    server_   = server;
    port_     = port;
    username_ = username;
    password_ = password;
    clientId_ = clientId.length() > 0 ? clientId : ("LeafEdge_" + String(random(1000, 9999)));
    useTls_   = useTls;

    // Security-Hardening (Analyse-Session 2026-09-28): setClient() bindet
    // PubSubClient an das jeweils passende Client-Objekt — wifiClientSecure_
    // bekommt zusätzlich den CA-Root, damit das Server-Zertifikat beim
    // Handshake ECHT geprüft wird (kein setInsecure(), anders als
    // OTAModule.cpp, siehe IsrgRootX1.h für den Grund).
    if (useTls_) {
        wifiClientSecure_.setCACert(ISRG_ROOT_X1_PEM);
        mqttClient_.setClient(wifiClientSecure_);
    } else {
        mqttClient_.setClient(wifiClient_);
    }
    mqttClient_.setServer(server_.c_str(), port_);

    // Nie geloggt worden, obwohl es die erste Frage bei "verbindet nicht" ist:
    // GEGEN WELCHEN Host/Port/ClientId versucht das Gerät es überhaupt?
    // Passwort bewusst nicht im Klartext, nur ob eins gesetzt ist.
    serialPrintf("[MQTT] Configured: server=%s port=%d clientId=%s username=%s password=%s tls=%s\n",
                 server_.c_str(), port_, clientId_.c_str(),
                 username_.length() > 0 ? username_.c_str() : "(none)",
                 password_.length() > 0 ? "(set)" : "(none)",
                 useTls_ ? "yes" : "no");
}

bool MQTTTransport::connect() {
    // Beide waren zuvor stille Abbrüche — sahen im Log identisch zu einem
    // hängenden/langsamen Verbindungsversuch aus, obwohl gar nicht erst
    // versucht wurde.
    if (!hasValidConfig()) {
        serialPrintf("[MQTT] connect() aborted: no valid config (server=%s port=%d clientId=%s)\n",
                     server_.c_str(), port_, clientId_.c_str());
        return false;
    }
    if (isConnected()) return true;
    if (WiFi.status() != WL_CONNECTED) {
        serialPrintln("[MQTT] connect() aborted: WiFi not connected");
        return false;
    }

    setStatus(MQTTStatus::CONNECTING);

    for (int i = 0; i < 3; i++) {
        if (attemptConnection()) {
            setStatus(MQTTStatus::CONNECTED);
            if (onConnected_) onConnected_();
            return true;
        }
        // state() ist der eigentliche Grund (TCP-Fehler vs. Broker hat aktiv
        // abgelehnt, z.B. falsche Credentials) — vorher komplett unsichtbar.
        serialPrintf("[MQTT] connect attempt %d/3 failed: %s (state=%d)\n",
                     i + 1, mqttStateToString(mqttClient_.state()), mqttClient_.state());
        if (i < 2) delay(2000);
    }

    setStatus(MQTTStatus::FAILED);
    return false;
}

void MQTTTransport::disconnect() {
    if (isConnected() && onDisconnected_) onDisconnected_();
    mqttClient_.disconnect();
    setStatus(MQTTStatus::DISCONNECTED);
}

bool MQTTTransport::isConnected() const {
    return const_cast<PubSubClient&>(mqttClient_).connected()
           && status_ == MQTTStatus::CONNECTED;
}

void MQTTTransport::update() {
    if (mqttClient_.connected()) {
        mqttClient_.loop();
        if (status_ != MQTTStatus::CONNECTED) setStatus(MQTTStatus::CONNECTED);
        return;
    }

    if (status_ == MQTTStatus::CONNECTED) {
        setStatus(MQTTStatus::DISCONNECTED);
        if (onDisconnected_) onDisconnected_();
    }

    if (!hasValidConfig() || WiFi.status() != WL_CONNECTED) return;

    unsigned long now = millis();
    if (now - lastReconnectAttempt_ < reconnectInterval_) return;

    lastReconnectAttempt_ = now;
    setStatus(MQTTStatus::RECONNECTING);
    cleanupSocket();

    if (!offlineMode_) {
        serialPrintf("[MQTT] Reconnect attempt #%d\n", consecutiveFailures_ + 1);
    }

    if (attemptConnection()) {
        if (offlineMode_) {
            serialPrintf("[MQTT] Reconnected after %lus offline\n",
                          (millis() - offlineModeStart_) / 1000);
        }
        consecutiveFailures_ = 0;
        reconnectInterval_   = MQTT_RECONNECT_DELAY;
        offlineMode_         = false;
        setStatus(MQTTStatus::CONNECTED);
        if (onConnected_) onConnected_();
    } else {
        // Bisher komplett unsichtbar: der Background-Reconnect (der Pfad, der
        // fast immer läuft, da connect() nur einmal beim Boot passiert) hat
        // nie geloggt, WARUM ein Versuch fehlschlägt.
        if (!offlineMode_) {
            serialPrintf("[MQTT] Reconnect attempt #%d failed: %s (state=%d)\n",
                         consecutiveFailures_ + 1, mqttStateToString(mqttClient_.state()), mqttClient_.state());
        }
        consecutiveFailures_++;
        reconnectInterval_ = calcReconnectInterval();
    }
}

bool MQTTTransport::publish(const String& topic, const String& payload) {
    if (!isConnected()) return false;
    return mqttClient_.publish(topic.c_str(), payload.c_str(), false);
}

void MQTTTransport::setupDeviceChannel(const String& deviceId) {
    subscribe(String(MQTT_TOPIC_PREFIX) + deviceId + String(MQTT_TOPIC_COMMAND));
}

bool MQTTTransport::subscribe(const String& topic) {
    if (!isConnected()) return false;
    return mqttClient_.subscribe(topic.c_str());
}

bool MQTTTransport::hasValidConfig() const {
    return server_.length() > 0 && port_ > 0 && clientId_.length() > 0;
}

bool MQTTTransport::attemptConnection() {
    if (username_.length() > 0 && password_.length() > 0) {
        return mqttClient_.connect(clientId_.c_str(), username_.c_str(), password_.c_str());
    }
    return mqttClient_.connect(clientId_.c_str());
}

void MQTTTransport::setStatus(MQTTStatus s) {
    status_ = s;
}

void MQTTTransport::cleanupSocket() {
    if (mqttClient_.connected()) mqttClient_.disconnect();
    if (useTls_) wifiClientSecure_.stop();
    else         wifiClient_.stop();
    delay(100);
}

uint32_t MQTTTransport::calcReconnectInterval() {
    if (consecutiveFailures_ <= 5)  return 5000;
    if (consecutiveFailures_ <= 15) {
        uint32_t iv = 5000u * (1u << (consecutiveFailures_ - 5));
        return iv > 300000 ? 300000 : iv;
    }
    if (!offlineMode_) {
        offlineMode_      = true;
        offlineModeStart_ = millis();
        serialPrintln("[MQTT] Entering offline mode (retrying every 5 min)");
    }
    return 300000;
}

void MQTTTransport::staticCallback(char* topic, byte* payload, unsigned int length) {
    if (!instance_ || !instance_->onMessage_) return;
    String payloadStr;
    payloadStr.reserve(length);
    for (unsigned int i = 0; i < length; i++) payloadStr += (char)payload[i];
    instance_->onMessage_(String(topic), payloadStr);
}
