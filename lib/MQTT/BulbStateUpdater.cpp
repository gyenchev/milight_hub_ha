#include <BulbStateUpdater.h>

BulbStateUpdater::BulbStateUpdater(Settings& settings, MqttClient& mqttClient, GroupStateStore& stateStore)
  : settings(settings),
    mqttClient(mqttClient),
    stateStore(stateStore),
    lastFlush(0),
    lastQueue(0),
    enabled(true)
{ }

void BulbStateUpdater::enable() {
  this->enabled = true;
}

void BulbStateUpdater::disable() {
  this->enabled = false;
}

void BulbStateUpdater::enqueueUpdate(BulbId bulbId, GroupState& groupState) {
  // State is read from the store on flush, so one queued entry per bulb is enough
  for (uint8_t i = 0; i < staleGroups.size(); i++) {
    if (staleGroups[i] == bulbId) {
      return;
    }
  }

  staleGroups.push(bulbId);
  //Remember time, when queue was added for debounce delay
  lastQueue = millis();

}

void BulbStateUpdater::loop() {
  if (!canFlush()) {
    return;
  }

  // Flush the whole batch at once so fanned-out groups publish together
  bool flushedAny = false;
  while (staleGroups.size() > 0) {
    BulbId bulbId = staleGroups.shift();
    GroupState* groupState = stateStore.get(bulbId);

    if (groupState != NULL && groupState->isMqttDirty()) {
      flushGroup(bulbId, *groupState);
      groupState->clearMqttDirty();
      flushedAny = true;
    }
  }

  if (flushedAny) {
    lastFlush = millis();
  }
}

inline void BulbStateUpdater::flushGroup(BulbId bulbId, GroupState& state) {
  StaticJsonDocument<MILIGHT_MQTT_JSON_BUFFER_SIZE> json;
  JsonObject message = json.to<JsonObject>();
  state.applyState(message, bulbId, settings.groupStateFields);

  if (json.overflowed()) {
    Serial.println(F("ERROR: State is too large for MQTT buffer, continuing anyway. Consider increasing MILIGHT_MQTT_JSON_BUFFER_SIZE."));
  }

  size_t documentSize = measureJson(message);
  char buffer[documentSize + 1];
  serializeJson(json, buffer, sizeof(buffer));

  mqttClient.sendState(
    *MiLightRemoteConfig::fromType(bulbId.deviceType),
    bulbId.deviceId,
    bulbId.groupId,
    buffer
  );
}

inline bool BulbStateUpdater::canFlush() const {
  return enabled && (millis() > (lastFlush + settings.mqttStateRateLimit) && millis() > (lastQueue + settings.mqttDebounceDelay));
}
