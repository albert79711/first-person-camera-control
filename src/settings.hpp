#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace fp {

inline constexpr const char* kSettingsFolderName = "first-person-camera-control";
inline constexpr const char* kSettingsFileName = "first-person-camera-control.ini";

// Creates <module_dir>/first-person-camera-control/ and returns the config path. If the new
// config does not exist yet, a legacy first-person.ini beside the plugin is copied there once.
[[nodiscard]] std::filesystem::path prepare_settings_path(
    const std::filesystem::path& module_dir) noexcept;

// Runtime settings backed by first-person-camera-control/first-person-camera-control.ini under
// the plugin directory. Values are atomics because the camera worker, the overlay draw callback
// and the window key callback all read them.
class Settings {
public:
    static constexpr float kDeltaMin = -0.5f;
    static constexpr float kDeltaMax = 0.5f;
    static constexpr float kLookFootBaseDown = 80.0f;
    static constexpr float kLookFootBaseUp = 85.0f;
    static constexpr float kLookVehicleBaseDown = 28.6f;
    static constexpr float kLookVehicleBaseUp = 45.8f;
    static constexpr float kLookVehicleFovMin = 30.0f;
    static constexpr float kLookVehicleFovMax = 52.0f;
    static constexpr float kLookStep = 5.0f;
    static constexpr float kLookFovStep = 1.0f;

    Settings();

    void set_path(const std::filesystem::path& path);
    [[nodiscard]] bool load();

    [[nodiscard]] float initial_fov() const noexcept;
    [[nodiscard]] std::uint16_t toggle_key() const noexcept;
    [[nodiscard]] const std::string& key_name() const noexcept;

    [[nodiscard]] bool probe() const noexcept;
    [[nodiscard]] bool head_follow() const noexcept;
    [[nodiscard]] float head_forward() const noexcept;
    [[nodiscard]] float head_up() const noexcept;
    [[nodiscard]] float head_rate() const noexcept;

    [[nodiscard]] float fov_delta(bool vehicle) const noexcept;
    [[nodiscard]] float fov_delta_for(std::optional<bool> vehicle) const noexcept;
    [[nodiscard]] float head_forward_for(bool vehicle) const noexcept;
    [[nodiscard]] float head_up_for(bool vehicle) const noexcept;
    [[nodiscard]] float head_forward_delta(bool vehicle) const noexcept;
    [[nodiscard]] float head_up_delta(bool vehicle) const noexcept;
    [[nodiscard]] float head_leniency(bool vehicle) const noexcept;
    [[nodiscard]] float head_swing(bool vehicle) const noexcept;

    [[nodiscard]] float look_foot_down() const noexcept;
    [[nodiscard]] float look_foot_up() const noexcept;
    [[nodiscard]] float look_vehicle_down() const noexcept;
    [[nodiscard]] float look_vehicle_up() const noexcept;
    [[nodiscard]] float look_vehicle_fov() const noexcept;

    void save_fov_line(float scale) noexcept;
    void save_probe(bool on) noexcept;
    void save_head_follow(bool on) noexcept;
    float add_head_forward(float delta) noexcept;
    float reset_head_forward() noexcept;
    float add_head_up(float delta) noexcept;
    float reset_head_up() noexcept;
    float add_head_leniency(bool vehicle, float delta) noexcept;
    float reset_head_leniency(bool vehicle) noexcept;
    float add_head_swing(bool vehicle, float delta) noexcept;
    float reset_head_swing(bool vehicle) noexcept;
    float add_fov_delta(bool vehicle, float delta) noexcept;
    float reset_fov_delta(bool vehicle) noexcept;
    float add_head_forward_delta(bool vehicle, float delta) noexcept;
    float reset_head_forward_delta(bool vehicle) noexcept;
    float add_head_up_delta(bool vehicle, float delta) noexcept;
    float reset_head_up_delta(bool vehicle) noexcept;
    void reset_mode_deltas(bool vehicle) noexcept;
    float add_look_foot_down(float delta) noexcept;
    float reset_look_foot_down() noexcept;
    float add_look_foot_up(float delta) noexcept;
    float reset_look_foot_up() noexcept;
    float add_look_vehicle_down(float delta) noexcept;
    float reset_look_vehicle_down() noexcept;
    float add_look_vehicle_up(float delta) noexcept;
    float reset_look_vehicle_up() noexcept;
    float add_look_vehicle_fov(float delta) noexcept;
    float reset_look_vehicle_fov() noexcept;

private:
    static constexpr std::size_t kModes = 2;
    static std::size_t mode_index(bool vehicle) noexcept { return vehicle ? 1u : 0u; }

    [[nodiscard]] std::string read_ini_or_template() const;
    void write_ini(const std::string& text) const noexcept;
    void write_option(std::string_view name, const std::string& option_line) noexcept;
    void write_float(std::string_view name, float value) noexcept;
    void write_bool(std::string_view name, bool on) noexcept;

    std::filesystem::path path_;
    mutable std::mutex io_mutex_;
    std::atomic<std::uint16_t> key_{0x72};
    std::string key_name_{"F3"};
    std::atomic<float> initial_fov_{1.0f};
    std::atomic<bool> probe_{false};
    std::atomic<bool> head_follow_{false};
    std::atomic<float> head_forward_{0.18f};
    std::atomic<float> head_up_{0.09f};
    std::atomic<float> head_rate_{8.0f};
    std::array<std::atomic<float>, kModes> fov_delta_{};
    std::array<std::atomic<float>, kModes> head_forward_delta_{};
    std::array<std::atomic<float>, kModes> head_up_delta_{};
    std::array<std::atomic<float>, kModes> head_leniency_{};
    std::array<std::atomic<float>, kModes> head_swing_{};
    std::atomic<float> look_foot_down_{kLookFootBaseDown};
    std::atomic<float> look_foot_up_{kLookFootBaseUp};
    std::atomic<float> look_vehicle_down_{kLookVehicleBaseDown};
    std::atomic<float> look_vehicle_up_{kLookVehicleBaseUp};
    std::atomic<float> look_vehicle_fov_{50.0f};
};

} // namespace fp
