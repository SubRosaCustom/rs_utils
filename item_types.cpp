#include "item_types.hpp"

#include <cstring>
#include <stdexcept>

#include "game_layout.hpp"
#include "rosa_hook.hpp"
#include "structs.h"

namespace item_types {
namespace {

using LoadItemModelFunction = void (*)(int, char *);

ItemType *item_types = nullptr;
LoadItemModelFunction load_itm_function = nullptr;
LoadItemModelFunction load_it3_function = nullptr;

bool is_valid(const ItemType &item_type) { return item_type.mass > 0.0f; }

int get_count() {
  int count = static_cast<int>(game_layout::stock_item_type_count);
  for (std::size_t index = game_layout::stock_item_type_count;
       index <= game_layout::maximum_item_type_index; ++index) {
    if (is_valid(item_types[index])) {
      ++count;
    }
  }
  return count;
}

subhook::Hook get_by_index_hook;

bool is_listed(std::size_t index) {
  return index < game_layout::stock_item_type_count ||
         is_valid(item_types[index]);
}

// replaces rosaserver's Lua::itemTypes::getByIndex; self is the sol::table
// rosaserver passes by hidden reference, which it owns and we never touch
ItemType *get_by_index(void *, unsigned int index) {
  if (index > game_layout::maximum_item_type_index || !is_listed(index)) {
    throw std::invalid_argument("Index out of range");
  }
  return &item_types[index];
}

// lookups go back through itemTypes[i] so rosaserver pushes each object
sol::table get_all(sol::this_state state) {
  sol::state_view lua(state);
  sol::table lua_types = lua["itemTypes"];
  sol::table result = lua.create_table();
  for (std::size_t index = 0; index <= game_layout::maximum_item_type_index;
       ++index) {
    if (is_listed(index)) {
      result.add(lua_types.get<sol::object>(index));
    }
  }
  return result;
}

sol::object get_by_name(const char *name, sol::this_state state) {
  if (name == nullptr) {
    return sol::lua_nil;
  }
  for (std::size_t index = 0; index <= game_layout::maximum_item_type_index;
       ++index) {
    if (is_listed(index) && std::strcmp(item_types[index].name, name) == 0) {
      sol::state_view lua(state);
      return lua["itemTypes"].get<sol::table>().get<sol::object>(index);
    }
  }
  return sol::lua_nil;
}

} // namespace

void locate(std::uintptr_t game_base_address) {
  item_types = reinterpret_cast<ItemType *>(game_base_address +
                                            game_layout::item_types_offset);
  load_itm_function = reinterpret_cast<LoadItemModelFunction>(
      game_base_address + game_layout::load_itm_offset);
  load_it3_function = reinterpret_cast<LoadItemModelFunction>(
      game_base_address + game_layout::load_it3_offset);
}

void install_lua_overrides(sol::state_view lua) {
  sol::table lua_item_types = lua["itemTypes"];
  if (!lua_item_types.valid()) {
    throw std::runtime_error("itemTypes table is unavailable");
  }
  sol::table metatable = lua_item_types[sol::metatable_key];
  if (!metatable.valid()) {
    throw std::runtime_error("itemTypes metatable is unavailable");
  }

  rosa_hook::redirect(
      get_by_index_hook,
      rosa_hook::find_free_function(metatable["__index"], "itemTypes.__index"),
      reinterpret_cast<void *>(&get_by_index), "itemTypes.__index");

  lua_item_types["getCount"] = &get_count;
  lua_item_types["getAll"] = &get_all;
  lua_item_types["getByName"] = &get_by_name;
  metatable["__len"] = &get_count;
}

void clear_custom_slots() {
  for (std::size_t index = game_layout::stock_item_type_count;
       index <= game_layout::maximum_item_type_index; ++index) {
    std::memset(&item_types[index], 0, sizeof(ItemType));
  }
}

void load_itm(int item_type_index, const char *model_path) {
  if (item_type_index < 0 ||
      item_type_index >
          static_cast<int>(game_layout::maximum_item_type_index)) {
    throw std::invalid_argument("item type index out of range");
  }
  if (model_path == nullptr || *model_path == '\0') {
    throw std::invalid_argument("ITM path must be non-empty");
  }

  load_itm_function(item_type_index, const_cast<char *>(model_path));
}

void load_it3(int item_type_index, const char *model_path) {
  if (item_type_index < 0 ||
      item_type_index >
          static_cast<int>(game_layout::maximum_item_type_index)) {
    throw std::invalid_argument("item type index out of range");
  }
  if (model_path == nullptr || *model_path == '\0') {
    throw std::invalid_argument("IT3 path must be non-empty");
  }

  load_it3_function(item_type_index, const_cast<char *>(model_path));
}

} // namespace item_types
