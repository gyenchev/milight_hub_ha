// Host (native) unit tests for GroupState / GroupStateStore / group fan-out.
#include "Arduino.h"
#include "MiLightRemoteConfig.h"
#include <ArduinoJson.h>
#include <unity.h>
#include <vector>

// Production sources under test (compiled into this translation unit).
#include "../../lib/Types/BulbId.cpp"
#include "../../lib/Types/GroupStateField.cpp"
#include "../../lib/Types/MiLightRemoteType.cpp"
#include "../../lib/MiLightState/GroupState.cpp"
#include "../../lib/MiLightState/GroupStateCache.cpp"
#include "../../lib/MiLightState/GroupStateStore.cpp"

HardwareSerial Serial;

unsigned long millis() {
  static unsigned long now = 0;
  now += 1000;
  return now;
}

// --- Test doubles -----------------------------------------------------------

static const MiLightRemoteConfig FUT089_CONFIG(REMOTE_TYPE_FUT089, "fut089", 8);
static const MiLightRemoteConfig RGBW_CONFIG(REMOTE_TYPE_RGBW, "rgbw", 4);
static const MiLightRemoteConfig RGB_CONFIG(REMOTE_TYPE_RGB, "rgb", 0);

const MiLightRemoteConfig* MiLightRemoteConfig::fromType(MiLightRemoteType type) {
  switch (type) {
    case REMOTE_TYPE_FUT089: return &FUT089_CONFIG;
    case REMOTE_TYPE_RGBW: return &RGBW_CONFIG;
    case REMOTE_TYPE_RGB: return &RGB_CONFIG;
    default: return NULL;
  }
}

// In-memory persistence stub: state lives only in GroupStateStore's cache.
static int persistenceWrites = 0;
void GroupStatePersistence::get(const BulbId&, GroupState&) {}
void GroupStatePersistence::set(const BulbId&, const GroupState&) { persistenceWrites++; }
void GroupStatePersistence::clear(const BulbId&) {}

// --- Helpers ----------------------------------------------------------------

static const std::vector<GroupStateField> STATE_FIELDS({
  GroupStateField::STATE,
  GroupStateField::BRIGHTNESS,
  GroupStateField::COMPUTED_COLOR,
  GroupStateField::COLOR_TEMP,
  GroupStateField::COLOR_MODE
});

static void assertColorMode(const GroupState& state, const BulbId& id, const char* expected) {
  StaticJsonDocument<512> doc;
  JsonObject json = doc.to<JsonObject>();
  state.applyState(json, id, STATE_FIELDS);
  TEST_ASSERT_TRUE_MESSAGE(json.containsKey("color_mode"), "state must contain color_mode");
  TEST_ASSERT_EQUAL_STRING(expected, json["color_mode"].as<const char*>());
}

static void assertPayloadHasColor(const GroupState& state, const BulbId& id) {
  StaticJsonDocument<512> doc;
  JsonObject json = doc.to<JsonObject>();
  state.applyState(json, id, STATE_FIELDS);
  TEST_ASSERT_TRUE_MESSAGE(json.containsKey("color"), "rgb color_mode must be accompanied by color");
}

static void assertPayloadHasColorTemp(const GroupState& state, const BulbId& id) {
  StaticJsonDocument<512> doc;
  JsonObject json = doc.to<JsonObject>();
  state.applyState(json, id, STATE_FIELDS);
  TEST_ASSERT_TRUE_MESSAGE(json.containsKey("color_temp"), "color_temp color_mode must be accompanied by color_temp");
}

// --- Tests ------------------------------------------------------------------

void test_group0_color_mode_after_mode_clear() {
  BulbId group0Id(1, 0, REMOTE_TYPE_FUT089);
  BulbId id1(1, 1, REMOTE_TYPE_FUT089);
  GroupStateStore store(10, 0);

  GroupState group0Color;
  group0Color.setState(ON);
  group0Color.setBulbMode(BULB_MODE_COLOR);
  group0Color.setHue(120);
  group0Color.setBrightness(50);
  store.set(group0Id, group0Color);

  GroupState whiteState;
  whiteState.setBulbMode(BULB_MODE_WHITE);
  whiteState.setMireds(200);
  store.set(id1, whiteState);

  GroupState group0Brightness;
  group0Brightness.setBrightness(75);
  store.set(group0Id, group0Brightness);

  GroupState* stored = store.get(group0Id);
  TEST_ASSERT_FALSE_MESSAGE(stored->isSetBulbMode(), "Group 0 bulb mode should be cleared");
  TEST_ASSERT_EQUAL_UINT8_MESSAGE(75, stored->getBrightness(), "Brightness should read the white-mode value");

  StaticJsonDocument<512> doc;
  JsonObject json = doc.to<JsonObject>();
  stored->applyState(json, group0Id, STATE_FIELDS);
  TEST_ASSERT_TRUE_MESSAGE(json.containsKey("color_mode"), "Group 0 state must contain color_mode");
  TEST_ASSERT_EQUAL_STRING("rgb", json["color_mode"].as<const char*>());
  TEST_ASSERT_TRUE_MESSAGE(json.containsKey("color"), "rgb color_mode must be accompanied by color");
  TEST_ASSERT_EQUAL_UINT8_MESSAGE(191, json["brightness"].as<uint8_t>(), "75 should rescale to 191");
}

void test_rgbw_white_mode_reports_rgb() {
  BulbId id(0x1234, 1, REMOTE_TYPE_RGBW);
  GroupState state;
  state.setState(ON);
  state.setBulbMode(BULB_MODE_WHITE);
  state.setBrightness(100);

  assertColorMode(state, id, "rgb");
  assertPayloadHasColor(state, id);
}

void test_color_temp_mode_has_companion_field() {
  BulbId id(0x1234, 1, REMOTE_TYPE_FUT089);
  GroupState state;
  state.setState(ON);
  state.setBulbMode(BULB_MODE_WHITE);
  state.setMireds(200);
  state.setBrightness(100);

  assertColorMode(state, id, "color_temp");
  assertPayloadHasColorTemp(state, id);
}

void test_group0_fanout_updates_every_group() {
  BulbId group0Id(0x323, 0, REMOTE_TYPE_FUT089);
  GroupStateStore store(20, 0);

  GroupState update;
  update.setState(ON);
  update.setBulbMode(BULB_MODE_WHITE);
  update.setMireds(200);
  update.setBrightness(75);
  store.set(group0Id, update);

  for (uint8_t groupId = 1; groupId <= FUT089_CONFIG.numGroups; groupId++) {
    BulbId id(0x323, groupId, REMOTE_TYPE_FUT089);
    GroupState* state = store.get(id);
    TEST_ASSERT_TRUE_MESSAGE(state->isOn(), "group should be ON after group all ON");
    TEST_ASSERT_TRUE_MESSAGE(state->isSetBulbMode(), "group mode should be set");
    TEST_ASSERT_EQUAL(BULB_MODE_WHITE, state->getBulbMode());
    TEST_ASSERT_EQUAL_UINT8(75, state->getBrightness());
    TEST_ASSERT_EQUAL_UINT8(update.getKelvin(), state->getKelvin());
    assertColorMode(*state, id, "color_temp");
    assertPayloadHasColorTemp(*state, id);
  }

  GroupState off;
  off.setState(OFF);
  store.set(group0Id, off);
  for (uint8_t groupId = 1; groupId <= FUT089_CONFIG.numGroups; groupId++) {
    BulbId id(0x323, groupId, REMOTE_TYPE_FUT089);
    TEST_ASSERT_EQUAL(OFF, store.get(id)->getState());
  }
}

void test_group0_fanout_skips_devices_without_groups() {
  BulbId group0Id(0x323, 0, REMOTE_TYPE_RGB);
  GroupStateStore store(10, 0);

  GroupState update;
  update.setState(ON);
  update.setBrightness(75);
  store.set(group0Id, update);

  GroupState* state = store.get(group0Id);
  TEST_ASSERT_TRUE(state->isOn());
  TEST_ASSERT_EQUAL_UINT8(75, state->getBrightness());
}

void test_group0_follows_member_states() {
  BulbId group0Id(0x323, 0, REMOTE_TYPE_FUT089);
  GroupStateStore store(20, 0);
  GroupState on;
  on.setState(ON);
  GroupState off;
  off.setState(OFF);
  std::vector<uint8_t> members;
  for (uint8_t i = 1; i <= FUT089_CONFIG.numGroups; i++) {
    members.push_back(i);
  }

  store.set(group0Id, on);
  GroupState* group0 = store.get(group0Id);
  TEST_ASSERT_TRUE(group0->isSetState());
  TEST_ASSERT_EQUAL(ON, group0->getState());

  // Turning off individual groups keeps "all" ON while any member is ON
  for (uint8_t groupId = 1; groupId < FUT089_CONFIG.numGroups; groupId++) {
    BulbId id(0x323, groupId, REMOTE_TYPE_FUT089);
    store.set(id, off);
    store.syncGroup0(id, members);
    group0 = store.get(group0Id);
    TEST_ASSERT_TRUE_MESSAGE(group0->isSetState(), "all group state should stay set");
    TEST_ASSERT_EQUAL_MESSAGE(ON, group0->getState(), "all group should stay ON while a member is ON");
  }

  // Last member OFF -> "all" turns OFF and is marked for MQTT publish
  BulbId lastId(0x323, FUT089_CONFIG.numGroups, REMOTE_TYPE_FUT089);
  store.get(group0Id)->clearMqttDirty();
  store.set(lastId, off);
  TEST_ASSERT_TRUE_MESSAGE(store.syncGroup0(lastId, members), "all should change to OFF");
  group0 = store.get(group0Id);
  TEST_ASSERT_TRUE(group0->isSetState());
  TEST_ASSERT_EQUAL(OFF, group0->getState());
  TEST_ASSERT_TRUE_MESSAGE(group0->isMqttDirty(), "all group should be queued for publish when it turns OFF");

  // Turning a single member back ON turns "all" back ON
  BulbId id3(0x323, 3, REMOTE_TYPE_FUT089);
  store.set(id3, on);
  TEST_ASSERT_TRUE_MESSAGE(store.syncGroup0(id3, members), "all should change to ON");
  group0 = store.get(group0Id);
  TEST_ASSERT_EQUAL(ON, group0->getState());

  // And off again
  store.set(id3, off);
  TEST_ASSERT_TRUE_MESSAGE(store.syncGroup0(id3, members), "all should change to OFF");
  group0 = store.get(group0Id);
  TEST_ASSERT_EQUAL(OFF, group0->getState());
}

void test_group0_ignores_unconfigured_member_groups() {
  // Real hub config: FUT089 tracks 8 groups, but only 1..4 are aliased/exposed in HA
  BulbId group0Id(0x323, 0, REMOTE_TYPE_FUT089);
  GroupStateStore store(20, 0);
  GroupState on;
  on.setState(ON);
  GroupState off;
  off.setState(OFF);
  std::vector<uint8_t> configured({ 1, 2, 3, 4 });

  store.set(group0Id, on);
  for (uint8_t groupId = 1; groupId <= 4; groupId++) {
    BulbId id(0x323, groupId, REMOTE_TYPE_FUT089);
    store.set(id, off);
    bool changed = store.syncGroup0(id, configured);
    GroupState* group0 = store.get(group0Id);
    if (groupId < 4) {
      TEST_ASSERT_EQUAL_MESSAGE(ON, group0->getState(), "all should stay ON until every configured group is OFF");
    } else {
      TEST_ASSERT_TRUE_MESSAGE(changed, "all should change to OFF when every configured group is OFF");
      TEST_ASSERT_EQUAL(OFF, group0->getState());
    }
  }

  GroupState* group0 = store.get(group0Id);
  TEST_ASSERT_TRUE(group0->isSetState());
  TEST_ASSERT_EQUAL(OFF, group0->getState());
  // Unconfigured groups 5..8 are still ON in the store, but must not block "all" turning OFF
  GroupState* group8 = store.get(0x323, 8, REMOTE_TYPE_FUT089);
  TEST_ASSERT_EQUAL(ON, group8->getState());
}

void test_group0_not_off_until_all_members_off() {
  BulbId group0Id(0x323, 0, REMOTE_TYPE_FUT089);
  BulbId id1(0x323, 1, REMOTE_TYPE_FUT089);
  GroupStateStore store(20, 0);
  std::vector<uint8_t> members;
  for (uint8_t i = 1; i <= FUT089_CONFIG.numGroups; i++) {
    members.push_back(i);
  }

  GroupState off;
  off.setState(OFF);
  store.set(id1, off);
  store.syncGroup0(id1, members);

  GroupState* group0 = store.get(group0Id);
  TEST_ASSERT_FALSE_MESSAGE(group0->isSetState() && group0->getState() == OFF,
    "all group must not turn OFF while other members are not OFF");
}

void test_flush_persists_all_dirty_states() {
  BulbId id1(0x323, 1, REMOTE_TYPE_FUT089);
  BulbId id2(0x323, 2, REMOTE_TYPE_FUT089);
  GroupStateStore store(20, 0);
  GroupState on;
  on.setState(ON);

  store.set(id1, on);
  store.set(id2, on); // id2 is cache head; id1 and default group 0 are also dirty

  persistenceWrites = 0;
  TEST_ASSERT_TRUE(store.flush());
  TEST_ASSERT_EQUAL_MESSAGE(3, persistenceWrites, "one flush should persist every dirty group");
  TEST_ASSERT_FALSE_MESSAGE(store.flush(), "nothing should be dirty after flushing the whole cache");
}

void setUp() {}
void tearDown() {}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_group0_color_mode_after_mode_clear);
  RUN_TEST(test_rgbw_white_mode_reports_rgb);
  RUN_TEST(test_color_temp_mode_has_companion_field);
  RUN_TEST(test_group0_fanout_updates_every_group);
  RUN_TEST(test_group0_fanout_skips_devices_without_groups);
  RUN_TEST(test_group0_follows_member_states);
  RUN_TEST(test_group0_ignores_unconfigured_member_groups);
  RUN_TEST(test_group0_not_off_until_all_members_off);
  RUN_TEST(test_flush_persists_all_dirty_states);
  return UNITY_END();
}
