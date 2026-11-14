#include "rosa_hook.hpp"

#include <stdexcept>
#include <string>

namespace rosa_hook {

// sol2 binds a plain c++ function as a c closure with upvalues (nil, pointer)
void *find_free_function(const sol::object &function, const char *description) {
  lua_State *state = function.lua_state();
  function.push(state);
  void *target = nullptr;
  if (lua_iscfunction(state, -1) && lua_getupvalue(state, -1, 1) != nullptr) {
    const bool first_is_nil = lua_isnil(state, -1);
    lua_pop(state, 1);
    if (first_is_nil && lua_getupvalue(state, -1, 2) != nullptr) {
      if (lua_islightuserdata(state, -1)) {
        target = lua_touserdata(state, -1);
      }
      lua_pop(state, 1);
    }
  }
  lua_pop(state, 1);
  if (target == nullptr) {
    throw std::runtime_error(std::string(description) +
                             " is not a sol2 free-function closure");
  }
  return target;
}

// rosaserver's original is never called again, so no trampoline is needed
void redirect(subhook::Hook &hook, void *target, void *replacement,
              const char *description) {
  if (!hook.Install(target, replacement, subhook::HookFlag64BitOffset)) {
    throw std::runtime_error(std::string("cannot hook ") + description);
  }
}

} // namespace rosa_hook
