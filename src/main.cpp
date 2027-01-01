#include "userdata.hpp"
#include <json-c/json.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view kExtensionID = "vnt";
constexpr std::string_view kDefaultServer = "101.35.230.139:6660";

struct Settings {
  bool service_enabled = true;
  std::string network_code;
  std::string password;
  std::string server = std::string(kDefaultServer);
  std::vector<std::string> servers;
  std::string device_name = "onekvm";
  std::string device_mode = "tun";
  std::string ip;
};

std::string EnvironmentPath(const char *name, std::string_view fallback) {
  const char *value = std::getenv(name);
  return value != nullptr && *value != '\0' ? value : std::string(fallback);
}

std::string ConfigPath() {
  return EnvironmentPath("ONEKVM_EXTENSION_CONFIG",
                         "/run/onekvm/extensions/vnt") +
         "/config.json";
}

std::string DataPath() {
  return EnvironmentPath("ONEKVM_EXTENSION_DATA",
                         "/data/onekvm/extensions/vnt");
}

std::string GeneratedConfigDirectory() {
  const auto sockets = EnvironmentPath("ONEKVM_EXTENSION_SOCKET", "");
  if (!sockets.empty())
    return sockets + "/generated";
  return DataPath();
}

bool ReadFile(const std::string &path, bool allow_missing, std::string &data,
              std::string &error) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    if (allow_missing && errno == ENOENT)
      return true;
    error = "open " + path + ": " + std::strerror(errno);
    return false;
  }
  data.assign(std::istreambuf_iterator<char>(input),
              std::istreambuf_iterator<char>());
  if (data.size() > (1U << 20)) {
    error = path + " exceeds 1 MiB";
    return false;
  }
  return true;
}

json_object *ParseJSON(std::string_view input, std::string &error) {
  json_tokener *tokener = json_tokener_new_ex(32);
  if (tokener == nullptr) {
    error = "allocate JSON parser";
    return nullptr;
  }
  json_tokener_set_flags(tokener, JSON_TOKENER_STRICT);
  json_object *value = json_tokener_parse_ex(
      tokener, input.data(), static_cast<int>(input.size()));
  const auto status = json_tokener_get_error(tokener);
  std::size_t end = json_tokener_get_parse_end(tokener);
  json_tokener_free(tokener);
  while (end < input.size() &&
         std::isspace(static_cast<unsigned char>(input[end])))
    ++end;
  if (status != json_tokener_success || value == nullptr ||
      end != input.size()) {
    if (value != nullptr)
      json_object_put(value);
    error = "invalid JSON";
    return nullptr;
  }
  return value;
}

json_object *ReadCinJSON(std::string &error) {
  json_tokener *tokener = json_tokener_new_ex(32);
  if (tokener == nullptr) {
    error = "allocate JSON parser";
    return nullptr;
  }
  json_tokener_set_flags(tokener, JSON_TOKENER_STRICT);
  char buf[4096];
  json_object *value = nullptr;
  json_tokener_error status = json_tokener_continue;
  while (status == json_tokener_continue) {
    std::cin.read(buf, sizeof(buf));
    const std::streamsize n = std::cin.gcount();
    if (n <= 0)
      break;
    value = json_tokener_parse_ex(tokener, buf, static_cast<int>(n));
    status = json_tokener_get_error(tokener);
  }
  json_tokener_free(tokener);
  if (status != json_tokener_success || value == nullptr) {
    if (value != nullptr)
      json_object_put(value);
    error = "invalid JSON";
    return nullptr;
  }
  return value;
}

bool OptionalString(json_object *root, const char *name, std::string &output) {
  json_object *value = nullptr;
  if (!json_object_object_get_ex(root, name, &value))
    return true;
  if (!json_object_is_type(value, json_type_string))
    return false;
  output = json_object_get_string(value);
  return true;
}

bool OptionalBool(json_object *root, const char *name, bool &output) {
  json_object *value = nullptr;
  if (!json_object_object_get_ex(root, name, &value))
    return true;
  if (!json_object_is_type(value, json_type_boolean))
    return false;
  output = json_object_get_boolean(value) != 0;
  return true;
}

bool ValidName(std::string_view name, std::size_t max_length) {
  if (name.empty() || name.size() > max_length)
    return false;
  if (!std::isalnum(static_cast<unsigned char>(name.front())))
    return false;
  for (unsigned char character : name) {
    if (!std::isalnum(character) && character != '-' && character != '_' &&
        character != '.')
      return false;
  }
  return true;
}

bool ValidIPv4(std::string_view value) {
  if (value.empty() || value.size() > 15)
    return false;
  int octets[4] = {0, 0, 0, 0};
  const int matched = std::sscanf(std::string(value).c_str(), "%d.%d.%d.%d",
                                  &octets[0], &octets[1], &octets[2],
                                  &octets[3]);
  if (matched != 4)
    return false;
  for (int octet : octets) {
    if (octet < 0 || octet > 255)
      return false;
  }
  return true;
}

bool ValidPort(std::string_view port) {
  if (port.empty() || port.size() > 5)
    return false;
  int value = 0;
  for (unsigned char character : port) {
    if (!std::isdigit(character))
      return false;
    value = value * 10 + (character - '0');
    if (value > 65535)
      return false;
  }
  return value >= 1;
}

bool ValidServer(std::string_view uri) {
  if (uri.size() < 3 || uri.size() > 256)
    return false;
  if (uri.find(' ') != std::string_view::npos)
    return false;
  std::string_view rest = uri;
  const auto scheme_end = uri.find("://");
  if (scheme_end != std::string_view::npos) {
    if (scheme_end == 0)
      return false;
    const std::string_view scheme = uri.substr(0, scheme_end);
    if (scheme != "tcp" && scheme != "quic" && scheme != "wss" &&
        scheme != "dynamic")
      return false;
    rest = uri.substr(scheme_end + 3);
  }
  if (rest.empty())
    return false;
  const auto colon = rest.rfind(':');
  if (colon == std::string_view::npos || colon == 0 || colon + 1 == rest.size())
    return false;
  return ValidPort(rest.substr(colon + 1));
}

bool ParseServers(const std::string &input, std::vector<std::string> &servers,
                  std::string &error) {
  servers.clear();
  std::string current;
  auto flush = [&]() {
    if (current.empty())
      return true;
    if (!ValidServer(current)) {
      error = "invalid VNT server address";
      return false;
    }
    if (servers.size() >= 8) {
      error = "at most 8 servers are allowed";
      return false;
    }
    servers.push_back(current);
    current.clear();
    return true;
  };
  for (unsigned char character : input) {
    if (character == ',' || character == ';' ||
        std::isspace(character) != 0) {
      if (!flush())
        return false;
      continue;
    }
    current.push_back(static_cast<char>(character));
  }
  return flush();
}

bool LoadSettings(bool allow_missing, Settings &settings, std::string &error) {
  std::string input;
  if (!ReadFile(ConfigPath(), allow_missing, input, error))
    return false;
  if (input.empty())
    return ParseServers(settings.server, settings.servers, error);
  json_object *root = ParseJSON(input, error);
  if (root == nullptr)
    return false;
  const bool valid =
      json_object_is_type(root, json_type_object) &&
      OptionalBool(root, "service_enabled", settings.service_enabled) &&
      OptionalString(root, "network_code", settings.network_code) &&
      OptionalString(root, "password", settings.password) &&
      OptionalString(root, "server", settings.server) &&
      OptionalString(root, "device_name", settings.device_name) &&
      OptionalString(root, "device_mode", settings.device_mode) &&
      OptionalString(root, "ip", settings.ip);
  json_object_put(root);
  if (!valid || settings.network_code.size() > 32 ||
      settings.password.size() > 4096 || settings.server.size() > 1024 ||
      settings.device_name.size() > 128 || settings.ip.size() > 15 ||
      (settings.device_mode != "tun" && settings.device_mode != "tap" &&
       settings.device_mode != "no") ||
      (!settings.device_name.empty() &&
       !ValidName(settings.device_name, 128)) ||
      (!settings.ip.empty() && !ValidIPv4(settings.ip))) {
    error = "invalid VNT settings";
    return false;
  }
  return ParseServers(settings.server, settings.servers, error);
}

bool Ready(const Settings &settings) {
  return settings.service_enabled && !settings.network_code.empty() &&
         !settings.servers.empty() && !settings.device_name.empty();
}

std::string Executable(std::string_view name) {
  if (name == "vnt2_cli")
    return EnvironmentPath("ONEKVM_VNT2_CLI", "/usr/bin/vnt2_cli");
  if (name == "vnt2_ctrl")
    return EnvironmentPath("ONEKVM_VNT2_CTRL", "/usr/bin/vnt2_ctrl");
  return std::string(name);
}

[[noreturn]] void Exec(std::vector<std::string> arguments) {
  std::vector<char *> values;
  values.reserve(arguments.size() + 1);
  for (std::string &argument : arguments)
    values.push_back(argument.data());
  values.push_back(nullptr);
  execv(values.front(), values.data());
  std::cerr << "onekvm-vnt-controller: exec " << arguments.front() << ": "
            << std::strerror(errno) << '\n';
  std::_Exit(127);
}

std::string EscapeTOML(std::string_view input) {
  std::string output = "\"";
  for (unsigned char character : input) {
    switch (character) {
    case '\\':
      output += "\\\\";
      break;
    case '"':
      output += "\\\"";
      break;
    case '\n':
      output += "\\n";
      break;
    case '\r':
      output += "\\r";
      break;
    case '\t':
      output += "\\t";
      break;
    default:
      if (character < 0x20) {
        char encoded[8];
        std::snprintf(encoded, sizeof(encoded), "\\u%04x", character);
        output += encoded;
      } else {
        output.push_back(static_cast<char>(character));
      }
      break;
    }
  }
  output += '"';
  return output;
}

bool PrepareDirectory(const std::string &path, mode_t mode, std::string &error) {
  std::error_code filesystem_error;
  std::filesystem::create_directories(path, filesystem_error);
  if (filesystem_error) {
    error = "create directory " + path + ": " + filesystem_error.message();
    return false;
  }
  const int fd = open(path.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) {
    error = "open directory " + path + ": " + std::strerror(errno);
    return false;
  }
  struct stat status {};
  const bool ready = fstat(fd, &status) == 0 &&
                     ((status.st_mode & 07777) == mode || fchmod(fd, mode) == 0);
  if (!ready)
    error = "set directory permissions " + path + ": " + std::strerror(errno);
  close(fd);
  return ready;
}

bool WriteSecret(const std::string &path, const std::string &data,
                 std::string &error) {
  struct stat status {};
  if (lstat(path.c_str(), &status) == 0) {
    if (!S_ISREG(status.st_mode)) {
      error = "not a regular file: " + path;
      return false;
    }
    if ((status.st_mode & 07777) == 0600 &&
        status.st_size == static_cast<off_t>(data.size())) {
      std::string existing;
      if (!ReadFile(path, false, existing, error))
        return false;
      if (existing == data)
        return true;
    }
  } else if (errno != ENOENT) {
    error = "inspect " + path + ": " + std::strerror(errno);
    return false;
  }

  std::string temporary = path + ".XXXXXX";
  const int fd = mkostemp(temporary.data(), O_CLOEXEC);
  if (fd < 0) {
    error = "create temporary file for " + path + ": " + std::strerror(errno);
    return false;
  }
  std::string_view remaining(data);
  while (!remaining.empty()) {
    const ssize_t written = write(fd, remaining.data(), remaining.size());
    if (written < 0 && errno == EINTR)
      continue;
    if (written <= 0) {
      error = "write " + path + ": " + std::strerror(errno);
      break;
    }
    remaining.remove_prefix(static_cast<std::size_t>(written));
  }
  const int closed = close(fd);
  if (remaining.empty()) {
    if (closed == 0 && rename(temporary.c_str(), path.c_str()) == 0)
      return true;
    error = "replace " + path + ": " + std::strerror(errno);
  }
  unlink(temporary.c_str());
  return false;
}

bool StoreDeviceID(const std::string &path, const std::string &id,
                   std::string &error) {
  onekvm::UserdataWrite lease;
  return lease.begin(error) && WriteSecret(path, id + "\n", error) &&
         lease.finish(error);
}

bool LoadOrCreateDeviceID(const std::string &data, std::string &device_id,
                          std::string &error) {
  const std::string path = data + "/device-id";
  struct stat status {};
  if (lstat(path.c_str(), &status) == 0 && !S_ISREG(status.st_mode)) {
    error = "not a regular file: " + path;
    return false;
  }
  std::string existing;
  if (ReadFile(path, true, existing, error)) {
    while (!existing.empty() &&
           std::isspace(static_cast<unsigned char>(existing.back())))
      existing.pop_back();
    if (!existing.empty() && ValidName(existing, 64)) {
      device_id = existing;
      return (status.st_mode & 07777) == 0600 ||
             StoreDeviceID(path, existing, error);
    }
  } else {
    return false;
  }
  if (!ReadFile("/proc/sys/kernel/random/uuid", false, existing, error))
    return false;
  while (!existing.empty() &&
         std::isspace(static_cast<unsigned char>(existing.back())))
    existing.pop_back();
  if (existing.empty()) {
    error = "kernel UUID is empty";
    return false;
  }
  if (!StoreDeviceID(path, existing, error))
    return false;
  device_id = existing;
  return true;
}

std::string RenderConfig(const Settings &settings,
                         const std::string &device_id) {
  std::string output;
  output += "network_code = " + EscapeTOML(settings.network_code) + "\n";
  output += "server = [";
  for (std::size_t index = 0; index < settings.servers.size(); ++index) {
    if (index != 0)
      output += ", ";
    output += EscapeTOML(settings.servers[index]);
  }
  output += "]\n";
  output += "device_name = " + EscapeTOML(settings.device_name) + "\n";
  output += "device_id = " + EscapeTOML(device_id) + "\n";
  output += "device_mode = " + EscapeTOML(settings.device_mode) + "\n";
  if (!settings.password.empty())
    output += "password = " + EscapeTOML(settings.password) + "\n";
  if (!settings.ip.empty())
    output += "ip = " + EscapeTOML(settings.ip) + "\n";
  return output;
}

void PrintPlan(json_object *response, bool start) {
  json_object *plan = json_object_new_object();
  json_object *actions = json_object_new_array();
  if (start) {
    json_object *ensure = json_object_new_object();
    json_object_object_add(ensure, "type", json_object_new_string("ensure"));
    json_object_object_add(ensure, "name", json_object_new_string("vnt_cli"));
    json_object *command = json_object_new_array();
    json_object_array_add(command,
                          json_object_new_string("bin/onekvm-vnt-controller"));
    json_object_array_add(command, json_object_new_string("--run"));
    json_object_object_add(ensure, "command", command);
    json_object_object_add(ensure, "restart",
                           json_object_new_string("on-failure"));
    json_object_array_add(actions, ensure);
  } else {
    json_object *remove = json_object_new_object();
    json_object_object_add(remove, "type",
                           json_object_new_string("remove_all"));
    json_object_array_add(actions, remove);
  }
  json_object_object_add(plan, "actions", actions);
  if (response != nullptr)
    json_object_object_add(plan, "response", response);
  std::cout << json_object_to_json_string_ext(plan, JSON_C_TO_STRING_PLAIN)
            << '\n'
            << std::flush;
  json_object_put(plan);
}

void PrintReplacePlan() {
  json_object *plan = json_object_new_object();
  json_object *actions = json_object_new_array();
  json_object *remove = json_object_new_object();
  json_object_object_add(remove, "type", json_object_new_string("remove_all"));
  json_object_array_add(actions, remove);
  json_object *ensure = json_object_new_object();
  json_object_object_add(ensure, "type", json_object_new_string("ensure"));
  json_object_object_add(ensure, "name", json_object_new_string("vnt_cli"));
  json_object *command = json_object_new_array();
  json_object_array_add(command,
                        json_object_new_string("bin/onekvm-vnt-controller"));
  json_object_array_add(command, json_object_new_string("--run"));
  json_object_object_add(ensure, "command", command);
  json_object_object_add(ensure, "restart",
                         json_object_new_string("on-failure"));
  json_object_array_add(actions, ensure);
  json_object_object_add(plan, "actions", actions);
  std::cout << json_object_to_json_string_ext(plan, JSON_C_TO_STRING_PLAIN)
            << '\n'
            << std::flush;
  json_object_put(plan);
}

bool ServiceRunning() {
  // The helper puts its command processes and each supervised service in
  // separate cgroups. Check the executable as well as cgroup membership:
  // the controller may still be preparing files or about to exit.
  constexpr auto service = "vnt_cli";
  const auto executable = Executable("vnt2_cli");
  std::ifstream groups("/proc/self/cgroup");
  std::string line;
  if (!std::getline(groups, line) || line.compare(0, 4, "0::/") != 0)
    return false;
  const std::filesystem::path supervisor = line.substr(4);
  if (supervisor.filename() != "supervisor")
    return false;
  const auto group = "/sys/fs/cgroup" / supervisor.parent_path();
  std::ifstream processes(group / "instances" / service / "cgroup.procs");
  unsigned pid;
  while (processes >> pid) {
    std::error_code error;
    if (std::filesystem::equivalent("/proc/" + std::to_string(pid) + "/exe",
                                    executable, error))
      return true;
  }
  return false;
}

void PrintStatus(const Settings &settings) {
  json_object *response = json_object_new_object();
  json_object_object_add(response, "ready",
                         json_object_new_boolean(Ready(settings)));
  json_object_object_add(response, "running",
                         json_object_new_boolean(Ready(settings) && ServiceRunning()));
  json_object_object_add(response, "serviceEnabled",
                         json_object_new_boolean(settings.service_enabled));
  json_object_object_add(response, "networkCode",
                         json_object_new_string(settings.network_code.c_str()));
  json_object_object_add(response, "deviceName",
                         json_object_new_string(settings.device_name.c_str()));
  json_object_object_add(response, "deviceMode",
                         json_object_new_string(settings.device_mode.c_str()));
  json_object_object_add(response, "ip",
                         json_object_new_string(settings.ip.c_str()));
  json_object *servers = json_object_new_array();
  for (const std::string &server : settings.servers)
    json_object_array_add(servers, json_object_new_string(server.c_str()));
  json_object_object_add(response, "servers", servers);
  json_object *plan = json_object_new_object();
  json_object_object_add(plan, "actions", json_object_new_array());
  json_object_object_add(plan, "response", response);
  std::cout << json_object_to_json_string_ext(plan, JSON_C_TO_STRING_PLAIN)
            << '\n'
            << std::flush;
  json_object_put(plan);
}

bool PrepareConfig(const Settings &settings, const std::string &data,
                   std::string &error) {
  std::string device_id;
  if (!LoadOrCreateDeviceID(DataPath(), device_id, error))
    return false;
  return WriteSecret(data + "/vnt.toml", RenderConfig(settings, device_id), error);
}

bool Controller(std::string &error) {
  json_object *root = ReadCinJSON(error);
  if (root == nullptr || !json_object_is_type(root, json_type_object)) {
    if (root != nullptr)
      json_object_put(root);
    return false;
  }
  json_object *event_value = nullptr;
  json_object *id_value = nullptr;
  json_object *enabled_value = nullptr;
  const bool valid =
      json_object_object_get_ex(root, "event", &event_value) &&
      json_object_is_type(event_value, json_type_string) &&
      json_object_object_get_ex(root, "extension_id", &id_value) &&
      json_object_is_type(id_value, json_type_string) &&
      json_object_object_get_ex(root, "enabled", &enabled_value) &&
      json_object_is_type(enabled_value, json_type_boolean);
  if (!valid || std::string_view(json_object_get_string(id_value)) !=
                    kExtensionID) {
    json_object_put(root);
    error = "unsupported controller event";
    return false;
  }
  const std::string event = json_object_get_string(event_value);
  const bool enabled = json_object_get_boolean(enabled_value) != 0;
  if (event == "invoke") {
    json_object *method_value = nullptr;
    const bool method_valid =
        json_object_object_get_ex(root, "method", &method_value) &&
        json_object_is_type(method_value, json_type_string);
    const std::string method =
        method_valid ? json_object_get_string(method_value) : "";
    json_object_put(root);
    if (method != "status") {
      error = "unknown public method " + method;
      return false;
    }
    Settings settings;
    if (!LoadSettings(true, settings, error))
      return false;
    PrintStatus(settings);
    return true;
  }
  json_object_put(root);
  if (event != "enable" && event != "disable" && event != "reconcile" &&
      event != "config_changed") {
    error = "unsupported controller lifecycle event " + event;
    return false;
  }
  Settings settings;
  if (!LoadSettings(true, settings, error))
    return false;
  if (!enabled || event == "disable" || !Ready(settings)) {
    PrintPlan(nullptr, false);
    return true;
  }
  if (event == "enable" || event == "config_changed") {
    const auto data = GeneratedConfigDirectory();
    if (!PrepareDirectory(data, 0750, error) ||
        !PrepareConfig(settings, data, error))
      return false;
  }
  if (event == "config_changed")
    PrintReplacePlan();
  else
    PrintPlan(nullptr, true);
  return true;
}

int Run(std::string &error) {
  Settings settings;
  if (!LoadSettings(false, settings, error))
    return 1;
  if (!Ready(settings)) {
    error = "VNT client is not configured";
    return 1;
  }
  const std::string data = GeneratedConfigDirectory();
  if (!PrepareDirectory(data, 0750, error))
    return 1;
  if (!PrepareConfig(settings, data, error))
    return 1;
  const std::string config_path = data + "/vnt.toml";
  Exec({Executable("vnt2_cli"), "--conf", config_path});
}

} // namespace

int main(int argc, char **argv) {
  std::string error;
  int result = 1;
  if (argc == 2 && std::string_view(argv[1]) == "--controller") {
    result = Controller(error) ? 0 : 1;
  } else if (argc == 2 && std::string_view(argv[1]) == "--health") {
    Settings settings;
    if (LoadSettings(true, settings, error)) {
      if (!Ready(settings) || ServiceRunning())
        result = 0;
      else
        error = "vnt2_cli is not running";
    }
  } else if (argc == 2 && std::string_view(argv[1]) == "--run") {
    result = Run(error);
  } else {
    error = "usage: onekvm-vnt-controller [--controller|--health|--run]";
  }
  if (result != 0)
    std::cerr << "onekvm-vnt-controller: " << error << '\n';
  return result;
}
