#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <tuple>

#include "console_capture.hpp"
#include "game_layout.hpp"
#include "item_types.hpp"
#include "sol/sol.hpp"
#include "udp.hpp"
#include "vehicle_types.hpp"

namespace {

void require_supported_game_version(sol::state_view lua) {
  sol::object server_object = lua["server"];
  if (!server_object.is<sol::userdata>()) {
    throw std::runtime_error("server version is unavailable");
  }

  sol::userdata server = server_object.as<sol::userdata>();
  const unsigned int version_major = server["versionMajor"];
  const unsigned int version_minor = server["versionMinor"];
  if (version_major != game_layout::supported_version_major ||
      version_minor != game_layout::supported_version_minor) {
    throw std::runtime_error(
        "unsupported game version " + std::to_string(version_major) + "." +
        std::to_string(version_minor) + "; expected " +
        std::to_string(game_layout::supported_version_major) + "." +
        std::to_string(game_layout::supported_version_minor));
  }
}

// text and dropped byte count; text is nil while capture is unavailable, so
// rs_integration can fall back to print
std::tuple<sol::object, std::size_t> drain_console_output(sol::this_state state) {
  sol::state_view lua(state);
  if (!console_capture::active()) {
    return {sol::make_object(lua, sol::lua_nil), 0};
  }
  std::string text;
  std::size_t dropped = 0;
  console_capture::drain(text, dropped);
  return {sol::make_object(lua, text), dropped};
}

std::uintptr_t get_game_base_address(sol::state_view lua) {
  const std::uintptr_t game_base_address = lua["memory"]["getBaseAddress"]();
  if (game_base_address == 0) {
    throw std::runtime_error("game base address is unavailable");
  }
  return game_base_address;
}

sol::table open_library(sol::this_state state) {
  sol::state_view lua(state);
  require_supported_game_version(lua);

  const std::uintptr_t game_base_address = get_game_base_address(lua);
  item_types::locate(game_base_address);
  vehicle_types::locate(game_base_address);
  udp::locate(game_base_address);

  if (const std::string error = console_capture::start(); !error.empty()) {
    std::fprintf(stderr, "[rs_utils] console capture unavailable: %s\n", error.c_str());
  }

  item_types::install_lua_overrides(lua);
  vehicle_types::install_lua_overrides(lua);

  sol::table library = lua.create_table();
  library["loadITM"] = &item_types::load_itm;
  library["loadIT3"] = &item_types::load_it3;
  library["clearCustomItemTypeSlots"] = &item_types::clear_custom_slots;
  library["loadSBV"] = &vehicle_types::load_sbv;
  library["clearCustomVehicleTypeSlots"] = &vehicle_types::clear_custom_slots;
  library["setupVehicleTypeNew"] = &vehicle_types::setup_new;
  library["setupObjectTypeWeight"] = &vehicle_types::setup_object_weight;
  library["randomToken"] = &udp::random_token;
  library["sendPacket"] = &udp::send_packet;
  library["drainSrcPackets"] = &udp::drain_src_packets;
  library["udpStats"] = &udp::udp_stats;
  library["currentPacketEndpoint"] = &udp::current_packet_endpoint;
  library["drainConsoleOutput"] = &drain_console_output;

  lua["srcIntegrationNative"] = library;
  return library;
}

} // namespace

extern "C" __attribute__((visibility("default"))) int
luaopen_librosaserver_src_integration(lua_State *state) {
  return sol::stack::call_lua(state, 1, open_library);
}
