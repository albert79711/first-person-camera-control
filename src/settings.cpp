#include "settings.hpp"

#include "logging.hpp"

#include <first_person/settings_codec.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace fp {
namespace {

constexpr std::uint16_t kDefaultKey = 0x72u; // F3

float clamp_f(float value, float low, float high) noexcept
{
    return std::fmin(std::fmax(value, low), high);
}

} // namespace

std::filesystem::path prepare_settings_path(const std::filesystem::path& module_dir) noexcept
{
    if (module_dir.empty())
        return {};
    std::error_code ec;
    const auto dir = module_dir / kSettingsFolderName;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        logging::writef(VISE_LOG_WARN, "settings: could not create %s: %s", dir.string().c_str(),
                        ec.message().c_str());
    }
    const auto target = dir / kSettingsFileName;
    if (!std::filesystem::exists(target, ec)) {
        const std::array<std::filesystem::path, 3> legacy = {
            module_dir / "first-person.ini",
            module_dir / "first-person-camera-control.ini",
            dir / "first-person.ini",
        };
        for (const auto& old_path : legacy) {
            std::error_code exists_ec;
            if (!std::filesystem::is_regular_file(old_path, exists_ec) || exists_ec)
                continue;
            std::error_code copy_ec;
            std::filesystem::copy_file(old_path, target,
                                       std::filesystem::copy_options::overwrite_existing, copy_ec);
            if (!copy_ec) {
                logging::writef(VISE_LOG_INFO, "settings: migrated %s to %s",
                                old_path.string().c_str(), target.string().c_str());
            } else {
                logging::writef(VISE_LOG_WARN, "settings: could not migrate %s: %s",
                                old_path.string().c_str(), copy_ec.message().c_str());
            }
            break;
        }
    }
    return target;
}

Settings::Settings()
{
    for (std::size_t i = 0; i < kModes; ++i) {
        fov_delta_[i].store(0.0f, std::memory_order_relaxed);
        head_forward_delta_[i].store(0.0f, std::memory_order_relaxed);
        head_up_delta_[i].store(0.0f, std::memory_order_relaxed);
        head_leniency_[i].store(0.0f, std::memory_order_relaxed);
        head_swing_[i].store(0.0f, std::memory_order_relaxed);
    }
}

void Settings::set_path(const std::filesystem::path& path)
{
    path_ = path;
}

bool Settings::load()
{
    if (path_.empty())
        return false;

    std::lock_guard<std::mutex> lock(io_mutex_);
    if (!path_.parent_path().empty()) {
        std::error_code ec;
        std::filesystem::create_directories(path_.parent_path(), ec);
    }
    std::string text;
    {
        std::ifstream file(path_, std::ios::in | std::ios::binary);
        if (file) {
            std::ostringstream stream;
            stream << file.rdbuf();
            text = stream.str();
        }
    }
    const bool fresh = ini::trim(text).empty();
    const std::string_view original = text;

    std::uint16_t key = kDefaultKey;
    std::string key_name = "F3";
    std::string note;
    if (const auto value = ini::find_value(original, "key"); value && !value->empty()) {
        const auto parsed = ini::parse_key(*value);
        if (parsed && !ini::reserved_key(parsed->vk)) {
            key = parsed->vk;
            key_name = parsed->name;
        } else if (parsed) {
            note = "settings: key=" + std::string(*value) + " (" + parsed->name +
                   ") is used by the camera menu; using F3";
        } else {
            note = "settings: key=" + std::string(*value) + " is not a key name; using F3";
        }
    }
    key_.store(key, std::memory_order_relaxed);
    key_name_ = key_name;

    struct MissingOption {
        std::string_view name;
        std::string_view line;
    };
    // Each option's default line, used only when an older file lacks it.
    static constexpr MissingOption kMissing[] = {
        {"key", "key=F3"},
        {"fov", "fov=1.00"},
        {"probe", "probe=off"},
        {"head_follow", "head_follow=off"},
        {"head_forward", "head_forward=0.18"},
        {"head_up", "head_up=0.09"},
        {"head_rate", "head_rate=8.0"},
        {"look_foot_down", "look_foot_down=80.0"},
        {"look_foot_up", "look_foot_up=85.0"},
        {"look_vehicle_down", "look_vehicle_down=28.6"},
        {"look_vehicle_up", "look_vehicle_up=45.8"},
        {"look_vehicle_fov", "look_vehicle_fov=50.0"},
        {"fov_foot_delta", "fov_foot_delta=0.00"},
        {"fov_vehicle_delta", "fov_vehicle_delta=0.00"},
        {"head_forward_foot_delta", "head_forward_foot_delta=0.00"},
        {"head_forward_vehicle_delta", "head_forward_vehicle_delta=0.00"},
        {"head_up_foot_delta", "head_up_foot_delta=0.00"},
        {"head_up_vehicle_delta", "head_up_vehicle_delta=0.00"},
        {"head_leniency_foot", "head_leniency_foot=0.0"},
        {"head_leniency_vehicle", "head_leniency_vehicle=0.0"},
        {"head_swing_foot", "head_swing_foot=0.0"},
        {"head_swing_vehicle", "head_swing_vehicle=0.0"},
    };

    bool changed = false;
    if (fresh) {
        text = std::string(ini::template_text());
        changed = true;
    } else {
        for (const auto& option : kMissing) {
            if (!ini::find_value(text, option.name)) {
                if (!text.empty() && text.back() != '\n')
                    text.push_back('\n');
                text.push_back('\n');
                text.append(option.line);
                text.push_back('\n');
                changed = true;
            }
        }
    }
    if (changed) {
        std::ofstream file(path_, std::ios::out | std::ios::trunc | std::ios::binary);
        if (file) {
            file.write(text.data(), static_cast<std::streamsize>(text.size()));
            logging::info("settings: first-person-camera-control.ini written with the options");
        } else {
            logging::error("settings: could not write first-person-camera-control.ini");
        }
    }
    if (!note.empty())
        logging::info(note);

    logging::writef(VISE_LOG_INFO, "settings: toggle key is %s (0x%02x)", key_name_.c_str(),
                    static_cast<unsigned>(key));

    float initial_fov = 1.0f;
    if (const auto value = ini::find_value(text, "fov")) {
        if (const auto parsed = ini::parse_fov(*value)) {
            initial_fov = clamp_f(*parsed, 1.0f, 2.0f);
            logging::writef(VISE_LOG_INFO, "settings: FOV multiplier x%.2f from first-person-camera-control.ini",
                            static_cast<double>(initial_fov));
        }
    }
    initial_fov_.store(initial_fov, std::memory_order_relaxed);

    if (const auto value = ini::find_value(text, "probe")) {
        if (const auto parsed = ini::parse_bool(*value)) {
            probe_.store(*parsed, std::memory_order_relaxed);
            logging::writef(VISE_LOG_INFO, "settings: head/camera probe %s from first-person-camera-control.ini",
                            *parsed ? "on" : "off");
        }
    }
    if (const auto value = ini::find_value(text, "head_follow")) {
        if (const auto parsed = ini::parse_bool(*value))
            head_follow_.store(*parsed, std::memory_order_relaxed);
    }
    if (const auto value = ini::find_value(text, "head_forward")) {
        if (const auto parsed = ini::parse_float(*value))
            head_forward_.store(clamp_f(*parsed, 0.0f, 0.5f), std::memory_order_relaxed);
    }
    if (const auto value = ini::find_value(text, "head_up")) {
        if (const auto parsed = ini::parse_float(*value))
            head_up_.store(clamp_f(*parsed, -0.2f, 0.5f), std::memory_order_relaxed);
    }
    if (const auto value = ini::find_value(text, "head_rate")) {
        if (const auto parsed = ini::parse_float(*value))
            head_rate_.store(clamp_f(*parsed, 0.5f, 40.0f), std::memory_order_relaxed);
    }
    struct DeltaTarget {
        std::string_view base;
        std::array<std::atomic<float>, kModes>* values;
    };
    DeltaTarget deltas[] = {
        {"fov", &fov_delta_},
        {"head_forward", &head_forward_delta_},
        {"head_up", &head_up_delta_},
    };
    for (const auto& target : deltas) {
        for (std::size_t index = 0; index < kModes; ++index) {
            const char* suffix = index == 0 ? "foot" : "vehicle";
            const std::string name = std::string(target.base) + "_" + suffix + "_delta";
            if (const auto value = ini::find_value(text, name)) {
                if (const auto parsed = ini::parse_float(*value))
                    (*target.values)[index].store(clamp_f(*parsed, kDeltaMin, kDeltaMax),
                                                  std::memory_order_relaxed);
            }
        }
    }
    for (std::size_t index = 0; index < kModes; ++index) {
        const char* suffix = index == 0 ? "foot" : "vehicle";
        if (const auto value = ini::find_value(text, std::string("head_leniency_") + suffix)) {
            if (const auto parsed = ini::parse_float(*value))
                head_leniency_[index].store(clamp_f(*parsed, 0.0f, 1.0f), std::memory_order_relaxed);
        }
        if (const auto value = ini::find_value(text, std::string("head_swing_") + suffix)) {
            if (const auto parsed = ini::parse_float(*value))
                head_swing_[index].store(clamp_f(*parsed, 0.0f, 0.5f), std::memory_order_relaxed);
        }
    }
    auto read_look = [&](const char* name, std::atomic<float>& out, float low, float high) {
        if (const auto value = ini::find_value(text, name)) {
            if (const auto parsed = ini::parse_float(*value))
                out.store(clamp_f(*parsed, low, high), std::memory_order_relaxed);
        }
    };
    read_look("look_foot_down", look_foot_down_, 5.0f, 89.0f);
    read_look("look_foot_up", look_foot_up_, 5.0f, 89.0f);
    read_look("look_vehicle_down", look_vehicle_down_, 5.0f, 89.0f);
    read_look("look_vehicle_up", look_vehicle_up_, 5.0f, 89.0f);
    read_look("look_vehicle_fov", look_vehicle_fov_, kLookVehicleFovMin, kLookVehicleFovMax);

    logging::writef(
        VISE_LOG_INFO,
        "settings: head follow %s (forward %.2f m, up %.2f m, rate %.1f/s; leniency foot %.0f%%, vehicle %.0f%%; swing foot %.2f m, vehicle %.2f m)",
        head_follow() ? "on" : "off", static_cast<double>(head_forward()),
        static_cast<double>(head_up()), static_cast<double>(head_rate()),
        static_cast<double>(head_leniency(false) * 100.0f),
        static_cast<double>(head_leniency(true) * 100.0f),
        static_cast<double>(head_swing(false)), static_cast<double>(head_swing(true)));
    logging::writef(
        VISE_LOG_INFO,
        "settings: per-view deltas on foot fov %+.2f fwd %+.2f up %+.2f; vehicle fov %+.2f fwd %+.2f up %+.2f",
        static_cast<double>(fov_delta(false)), static_cast<double>(head_forward_delta(false)),
        static_cast<double>(head_up_delta(false)), static_cast<double>(fov_delta(true)),
        static_cast<double>(head_forward_delta(true)), static_cast<double>(head_up_delta(true)));
    logging::writef(
        VISE_LOG_INFO,
        "settings: look limits on foot %.1f/%.1f deg, vehicle %.1f/%.1f deg (FOV fallback %.1f)",
        static_cast<double>(look_foot_down()), static_cast<double>(look_foot_up()),
        static_cast<double>(look_vehicle_down()), static_cast<double>(look_vehicle_up()),
        static_cast<double>(look_vehicle_fov()));
    return true;
}

std::string Settings::read_ini_or_template() const
{
    std::ifstream file(path_, std::ios::in | std::ios::binary);
    if (!file)
        return std::string(ini::template_text());
    std::ostringstream stream;
    stream << file.rdbuf();
    return stream.str();
}

void Settings::write_ini(const std::string& text) const noexcept
{
    std::ofstream file(path_, std::ios::out | std::ios::trunc | std::ios::binary);
    if (!file) {
        logging::error("settings: could not write first-person-camera-control.ini");
        return;
    }
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void Settings::write_option(std::string_view name, const std::string& option_line) noexcept
{
    if (path_.empty())
        return;
    std::lock_guard<std::mutex> lock(io_mutex_);
    const std::string text = read_ini_or_template();
    std::string out = ini::replace_or_append(text, name, option_line);
    if (out.empty() || out.back() != '\n')
        out.push_back('\n');
    write_ini(out);
}

void Settings::write_float(std::string_view name, float value) noexcept
{
    write_option(name, ini::option_float(name, value));
}

void Settings::write_bool(std::string_view name, bool on) noexcept
{
    write_option(name, ini::option_bool(name, on));
}

float Settings::initial_fov() const noexcept { return initial_fov_.load(std::memory_order_relaxed); }
std::uint16_t Settings::toggle_key() const noexcept { return key_.load(std::memory_order_relaxed); }
const std::string& Settings::key_name() const noexcept { return key_name_; }
bool Settings::probe() const noexcept { return probe_.load(std::memory_order_relaxed); }
bool Settings::head_follow() const noexcept { return head_follow_.load(std::memory_order_relaxed); }
float Settings::head_forward() const noexcept { return head_forward_.load(std::memory_order_relaxed); }
float Settings::head_up() const noexcept { return head_up_.load(std::memory_order_relaxed); }
float Settings::head_rate() const noexcept { return head_rate_.load(std::memory_order_relaxed); }

float Settings::fov_delta(bool vehicle) const noexcept
{
    return fov_delta_[mode_index(vehicle)].load(std::memory_order_relaxed);
}

float Settings::fov_delta_for(std::optional<bool> vehicle) const noexcept
{
    return vehicle ? fov_delta(*vehicle) : 0.0f;
}

float Settings::head_forward_delta(bool vehicle) const noexcept
{
    return head_forward_delta_[mode_index(vehicle)].load(std::memory_order_relaxed);
}

float Settings::head_up_delta(bool vehicle) const noexcept
{
    return head_up_delta_[mode_index(vehicle)].load(std::memory_order_relaxed);
}

float Settings::head_forward_for(bool vehicle) const noexcept
{
    return clamp_f(head_forward() + head_forward_delta(vehicle), 0.0f, 0.5f);
}

float Settings::head_up_for(bool vehicle) const noexcept
{
    return clamp_f(head_up() + head_up_delta(vehicle), -0.2f, 0.5f);
}

float Settings::head_leniency(bool vehicle) const noexcept
{
    return clamp_f(head_leniency_[mode_index(vehicle)].load(std::memory_order_relaxed), 0.0f, 1.0f);
}

float Settings::head_swing(bool vehicle) const noexcept
{
    return clamp_f(head_swing_[mode_index(vehicle)].load(std::memory_order_relaxed), 0.0f, 0.5f);
}

float Settings::look_foot_down() const noexcept { return look_foot_down_.load(std::memory_order_relaxed); }
float Settings::look_foot_up() const noexcept { return look_foot_up_.load(std::memory_order_relaxed); }
float Settings::look_vehicle_down() const noexcept { return look_vehicle_down_.load(std::memory_order_relaxed); }
float Settings::look_vehicle_up() const noexcept { return look_vehicle_up_.load(std::memory_order_relaxed); }
float Settings::look_vehicle_fov() const noexcept { return look_vehicle_fov_.load(std::memory_order_relaxed); }

void Settings::save_fov_line(float scale) noexcept
{
    write_float("fov", scale);
}

void Settings::save_probe(bool on) noexcept
{
    probe_.store(on, std::memory_order_relaxed);
    write_bool("probe", on);
}

void Settings::save_head_follow(bool on) noexcept
{
    head_follow_.store(on, std::memory_order_relaxed);
    write_bool("head_follow", on);
}

float Settings::add_head_forward(float delta) noexcept
{
    const float value = clamp_f(head_forward() + delta, 0.0f, 0.5f);
    head_forward_.store(value, std::memory_order_relaxed);
    write_float("head_forward", value);
    return value;
}

float Settings::reset_head_forward() noexcept
{
    head_forward_.store(0.18f, std::memory_order_relaxed);
    write_float("head_forward", 0.18f);
    return 0.18f;
}

float Settings::add_head_up(float delta) noexcept
{
    const float value = clamp_f(head_up() + delta, -0.2f, 0.5f);
    head_up_.store(value, std::memory_order_relaxed);
    write_float("head_up", value);
    return value;
}

float Settings::reset_head_up() noexcept
{
    head_up_.store(0.09f, std::memory_order_relaxed);
    write_float("head_up", 0.09f);
    return 0.09f;
}

float Settings::add_head_leniency(bool vehicle, float delta) noexcept
{
    const std::size_t index = mode_index(vehicle);
    const float value = clamp_f(head_leniency_[index].load(std::memory_order_relaxed) + delta, 0.0f, 1.0f);
    head_leniency_[index].store(value, std::memory_order_relaxed);
    write_float(vehicle ? "head_leniency_vehicle" : "head_leniency_foot", value);
    return value;
}

float Settings::reset_head_leniency(bool vehicle) noexcept
{
    head_leniency_[mode_index(vehicle)].store(0.0f, std::memory_order_relaxed);
    write_float(vehicle ? "head_leniency_vehicle" : "head_leniency_foot", 0.0f);
    return 0.0f;
}

float Settings::add_head_swing(bool vehicle, float delta) noexcept
{
    const std::size_t index = mode_index(vehicle);
    const float value = clamp_f(head_swing_[index].load(std::memory_order_relaxed) + delta, 0.0f, 0.5f);
    head_swing_[index].store(value, std::memory_order_relaxed);
    write_float(vehicle ? "head_swing_vehicle" : "head_swing_foot", value);
    return value;
}

float Settings::reset_head_swing(bool vehicle) noexcept
{
    head_swing_[mode_index(vehicle)].store(0.0f, std::memory_order_relaxed);
    write_float(vehicle ? "head_swing_vehicle" : "head_swing_foot", 0.0f);
    return 0.0f;
}

float Settings::add_fov_delta(bool vehicle, float delta) noexcept
{
    const std::size_t index = mode_index(vehicle);
    const float value = clamp_f(fov_delta_[index].load(std::memory_order_relaxed) + delta, kDeltaMin, kDeltaMax);
    fov_delta_[index].store(value, std::memory_order_relaxed);
    write_float(vehicle ? "fov_vehicle_delta" : "fov_foot_delta", value);
    return value;
}

float Settings::reset_fov_delta(bool vehicle) noexcept
{
    fov_delta_[mode_index(vehicle)].store(0.0f, std::memory_order_relaxed);
    write_float(vehicle ? "fov_vehicle_delta" : "fov_foot_delta", 0.0f);
    return 0.0f;
}

float Settings::add_head_forward_delta(bool vehicle, float delta) noexcept
{
    const std::size_t index = mode_index(vehicle);
    const float value = clamp_f(head_forward_delta_[index].load(std::memory_order_relaxed) + delta,
                                kDeltaMin, kDeltaMax);
    head_forward_delta_[index].store(value, std::memory_order_relaxed);
    write_float(vehicle ? "head_forward_vehicle_delta" : "head_forward_foot_delta", value);
    return value;
}

float Settings::reset_head_forward_delta(bool vehicle) noexcept
{
    head_forward_delta_[mode_index(vehicle)].store(0.0f, std::memory_order_relaxed);
    write_float(vehicle ? "head_forward_vehicle_delta" : "head_forward_foot_delta", 0.0f);
    return 0.0f;
}

float Settings::add_head_up_delta(bool vehicle, float delta) noexcept
{
    const std::size_t index = mode_index(vehicle);
    const float value =
        clamp_f(head_up_delta_[index].load(std::memory_order_relaxed) + delta, kDeltaMin, kDeltaMax);
    head_up_delta_[index].store(value, std::memory_order_relaxed);
    write_float(vehicle ? "head_up_vehicle_delta" : "head_up_foot_delta", value);
    return value;
}

float Settings::reset_head_up_delta(bool vehicle) noexcept
{
    head_up_delta_[mode_index(vehicle)].store(0.0f, std::memory_order_relaxed);
    write_float(vehicle ? "head_up_vehicle_delta" : "head_up_foot_delta", 0.0f);
    return 0.0f;
}

void Settings::reset_mode_deltas(bool vehicle) noexcept
{
    reset_fov_delta(vehicle);
    reset_head_forward_delta(vehicle);
    reset_head_up_delta(vehicle);
    reset_head_leniency(vehicle);
    reset_head_swing(vehicle);
}

float Settings::add_look_foot_down(float delta) noexcept
{
    const float value = clamp_f(look_foot_down() + delta, 5.0f, 89.0f);
    look_foot_down_.store(value, std::memory_order_relaxed);
    write_float("look_foot_down", value);
    return value;
}

float Settings::reset_look_foot_down() noexcept
{
    look_foot_down_.store(kLookFootBaseDown, std::memory_order_relaxed);
    write_float("look_foot_down", kLookFootBaseDown);
    return kLookFootBaseDown;
}

float Settings::add_look_foot_up(float delta) noexcept
{
    const float value = clamp_f(look_foot_up() + delta, 5.0f, 89.0f);
    look_foot_up_.store(value, std::memory_order_relaxed);
    write_float("look_foot_up", value);
    return value;
}

float Settings::reset_look_foot_up() noexcept
{
    look_foot_up_.store(kLookFootBaseUp, std::memory_order_relaxed);
    write_float("look_foot_up", kLookFootBaseUp);
    return kLookFootBaseUp;
}

float Settings::add_look_vehicle_down(float delta) noexcept
{
    const float value = clamp_f(look_vehicle_down() + delta, 5.0f, 89.0f);
    look_vehicle_down_.store(value, std::memory_order_relaxed);
    write_float("look_vehicle_down", value);
    return value;
}

float Settings::reset_look_vehicle_down() noexcept
{
    look_vehicle_down_.store(kLookVehicleBaseDown, std::memory_order_relaxed);
    write_float("look_vehicle_down", kLookVehicleBaseDown);
    return kLookVehicleBaseDown;
}

float Settings::add_look_vehicle_up(float delta) noexcept
{
    const float value = clamp_f(look_vehicle_up() + delta, 5.0f, 89.0f);
    look_vehicle_up_.store(value, std::memory_order_relaxed);
    write_float("look_vehicle_up", value);
    return value;
}

float Settings::reset_look_vehicle_up() noexcept
{
    look_vehicle_up_.store(kLookVehicleBaseUp, std::memory_order_relaxed);
    write_float("look_vehicle_up", kLookVehicleBaseUp);
    return kLookVehicleBaseUp;
}

float Settings::add_look_vehicle_fov(float delta) noexcept
{
    const float value =
        clamp_f(look_vehicle_fov() + delta, kLookVehicleFovMin, kLookVehicleFovMax);
    look_vehicle_fov_.store(value, std::memory_order_relaxed);
    write_float("look_vehicle_fov", value);
    return value;
}

float Settings::reset_look_vehicle_fov() noexcept
{
    look_vehicle_fov_.store(50.0f, std::memory_order_relaxed);
    write_float("look_vehicle_fov", 50.0f);
    return 50.0f;
}

} // namespace fp
