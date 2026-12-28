// Minimal MiLightRemoteConfig for host tests: only the fields used by GroupState/GroupStateStore.
#pragma once

#include <MiLightRemoteType.h>

class MiLightRemoteConfig {
public:
  MiLightRemoteConfig(const MiLightRemoteType type, const char* name, const size_t numGroups)
    : type(type), name(name), numGroups(numGroups) {}

  const MiLightRemoteType type;
  const char* const name;
  const size_t numGroups;

  static const MiLightRemoteConfig* fromType(MiLightRemoteType type);
};
