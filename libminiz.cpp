#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cmath>
#include <ctime>
#include <map>
#include <memory>
#include <utility>
#include <vector>
#include <stdexcept>
#include <string>

#include "miniz.h"
#include "sol/sol.hpp"

namespace {

std::runtime_error make_zip_error(const std::string &message,
                                  mz_zip_archive *archive) {
  return std::runtime_error(
      message + ": " +
      std::string(mz_zip_get_error_string(mz_zip_get_last_error(archive))));
}

struct ZipOptions {
  mz_uint level = MZ_BEST_COMPRESSION;
  std::vector<std::string> stored_extensions;
};

ZipOptions parse_zip_options(sol::optional<sol::table> options) {
  ZipOptions parsed;
  if (!options) {
    return parsed;
  }

  for (const auto &pair : *options) {
    if (pair.first.get_type() != sol::type::string) {
      throw std::invalid_argument("miniz.createZip options keys must be strings");
    }
    const std::string key = pair.first.as<std::string>();
    if (key == "level") {
      if (pair.second.get_type() != sol::type::number) {
        throw std::invalid_argument("miniz.createZip option 'level' must be an integer 0..10");
      }
      const double level = pair.second.as<double>();
      if (!(level >= 0.0 && level <= 10.0) || std::floor(level) != level) {
        throw std::invalid_argument("miniz.createZip option 'level' must be an integer 0..10");
      }
      parsed.level = static_cast<mz_uint>(level);
    } else if (key == "store") {
      if (pair.second.get_type() != sol::type::table) {
        throw std::invalid_argument("miniz.createZip option 'store' must be an array of extensions");
      }
      sol::table store = pair.second.as<sol::table>();
      const std::size_t count = store.size();
      std::size_t seen = 0;
      for (const auto &entry : store) {
        ++seen;
        if (entry.first.get_type() != sol::type::number ||
            entry.second.get_type() != sol::type::string) {
          throw std::invalid_argument("miniz.createZip option 'store' must be an array of extension strings");
        }
        std::string extension = entry.second.as<std::string>();
        for (char &character : extension) {
          character = static_cast<char>(
              std::tolower(static_cast<unsigned char>(character)));
        }
        if (extension.empty()) {
          throw std::invalid_argument("miniz.createZip option 'store' contains an empty extension");
        }
        parsed.stored_extensions.push_back(std::move(extension));
      }
      if (seen != count) {
        throw std::invalid_argument("miniz.createZip option 'store' must be an array of extension strings");
      }
    } else {
      throw std::invalid_argument("miniz.createZip unknown option '" + key + "'");
    }
  }
  return parsed;
}

bool has_stored_extension(const std::string &name, const ZipOptions &options) {
  std::string lowered = name;
  for (char &character : lowered) {
    character =
        static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
  }
  for (const std::string &extension : options.stored_extensions) {
    if (lowered.size() >= extension.size() &&
        lowered.compare(lowered.size() - extension.size(), extension.size(),
                        extension) == 0) {
      return true;
    }
  }
  return false;
}

std::string create_zip_archive(sol::table files,
                               sol::optional<sol::table> options_table) {
  const ZipOptions options = parse_zip_options(options_table);

  // Entries reference the Lua string data in place; `files` keeps those
  // strings alive for the duration of this call, so contents are not copied.
  struct Entry {
    std::string name;
    const char *data;
    size_t size;
  };
  std::vector<Entry> entries;
  {
    lua_State *L = files.lua_state();
    const int top = lua_gettop(L);
    files.push();
    const int table_index = lua_gettop(L);
    try {
      lua_pushnil(L);
      while (lua_next(L, table_index) != 0) {
        if (lua_type(L, -1) != LUA_TSTRING) {
          throw std::invalid_argument(
              "miniz.createZip file contents must be strings");
        }
        size_t data_size = 0;
        const char *data = lua_tolstring(L, -1, &data_size);
        // lua_tolstring converts numeric keys in place, which would confuse
        // lua_next, so convert a copy of the key.
        lua_pushvalue(L, -2);
        size_t name_size = 0;
        const char *name = lua_tolstring(L, -1, &name_size);
        if (name == nullptr) {
          throw std::invalid_argument(
              "miniz.createZip file names must be strings");
        }
        entries.push_back({std::string(name, name_size), data, data_size});
        lua_pop(L, 2);
      }
    } catch (...) {
      lua_settop(L, top);
      throw;
    }
    lua_settop(L, top);
  }
  // Lua table order is unspecified; sort by name so identical inputs always
  // produce byte-identical archives.
  std::sort(entries.begin(), entries.end(),
            [](const Entry &a, const Entry &b) { return a.name < b.name; });

  // Fixed DOS timestamp 1980-01-01 00:00:00 for reproducible output. miniz
  // converts last_modified with localtime(), so build it with mktime() from the
  // same local fields to be independent of the server's timezone.
  struct tm epoch{};
  epoch.tm_year = 80;
  epoch.tm_mon = 0;
  epoch.tm_mday = 1;
  epoch.tm_isdst = -1;
  MZ_TIME_T fixed_time = mktime(&epoch);
  if (fixed_time == static_cast<MZ_TIME_T>(-1)) {
    throw std::runtime_error("failed to build fixed ZIP timestamp");
  }

  mz_zip_archive archive{};
  if (!mz_zip_writer_init_heap(&archive, 0, 0)) {
    throw make_zip_error("mz_zip_writer_init_heap failed", &archive);
  }

  try {
    for (const auto &entry : entries) {
      const mz_uint level =
          has_stored_extension(entry.name, options) ? 0U : options.level;
      if (!mz_zip_writer_add_mem_ex_v2(
              &archive, entry.name.c_str(), entry.data,
              entry.size, nullptr, 0, level, 0, 0, &fixed_time,
              nullptr, 0, nullptr, 0)) {
        throw make_zip_error("mz_zip_writer_add_mem_ex_v2 failed", &archive);
      }
    }

    void *output_ptr = nullptr;
    size_t output_size = 0;
    if (!mz_zip_writer_finalize_heap_archive(&archive, &output_ptr,
                                             &output_size)) {
      throw make_zip_error("mz_zip_writer_finalize_heap_archive failed",
                           &archive);
    }

    std::unique_ptr<void, decltype(&mz_free)> output_holder(output_ptr,
                                                            &mz_free);
    std::string output(static_cast<const char *>(output_ptr), output_size);
    mz_zip_writer_end(&archive);
    return output;
  } catch (...) {
    mz_zip_writer_end(&archive);
    throw;
  }
}

sol::table extract_zip_archive(sol::this_state state,
                               const std::string &archive_data,
                               sol::optional<double> max_total_size) {
  if (max_total_size && !(*max_total_size >= 0.0 &&
                          std::floor(*max_total_size) == *max_total_size &&
                          *max_total_size <= 9007199254740992.0)) {
    throw std::invalid_argument(
        "miniz.extractZip limit must be a non-negative integer");
  }
  const bool limited = max_total_size.has_value();
  const auto limit =
      limited ? static_cast<std::uint64_t>(*max_total_size) : std::uint64_t{0};
  std::uint64_t total_size = 0;

  sol::state_view lua(state);
  mz_zip_archive archive{};
  if (!mz_zip_reader_init_mem(&archive, archive_data.data(),
                              archive_data.size(), 0)) {
    throw make_zip_error("mz_zip_reader_init_mem failed", &archive);
  }

  sol::table files = lua.create_table();

  try {
    const mz_uint count = mz_zip_reader_get_num_files(&archive);

    for (mz_uint i = 0; i < count; ++i) {
      mz_zip_archive_file_stat stat{};
      if (!mz_zip_reader_file_stat(&archive, i, &stat)) {
        throw make_zip_error("mz_zip_reader_file_stat failed", &archive);
      }

      if (mz_zip_reader_is_file_a_directory(&archive, i)) {
        continue;
      }

      // Declared sizes are checked before extraction so an oversized archive
      // is rejected without allocating its contents.
      total_size += stat.m_uncomp_size;
      if (limited && total_size > limit) {
        throw std::runtime_error(
            "miniz.extractZip total uncompressed size exceeds limit");
      }

      size_t extracted_size = 0;
      void *extracted =
          mz_zip_reader_extract_to_heap(&archive, i, &extracted_size, 0);
      if (extracted == nullptr) {
        throw make_zip_error("mz_zip_reader_extract_to_heap failed", &archive);
      }

      std::unique_ptr<void, decltype(&mz_free)> extracted_holder(extracted,
                                                                 &mz_free);
      files[stat.m_filename] =
          std::string(static_cast<const char *>(extracted), extracted_size);
    }

    mz_zip_reader_end(&archive);
    return files;
  } catch (...) {
    mz_zip_reader_end(&archive);
    throw;
  }
}

sol::table open_library(sol::this_state state) {
  sol::state_view lua(state);
  sol::table library = lua.create_table();
  library["createZip"] = &create_zip_archive;
  library["extractZip"] = &extract_zip_archive;

  lua["_G"]["miniz"] = library;
  return library;
}

} // namespace

extern "C" __attribute__((visibility("default"))) int
luaopen_libminiz(lua_State *state) {
  return sol::stack::call_lua(state, 1, open_library);
}
