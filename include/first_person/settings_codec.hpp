#pragma once

// INI text helpers and key-name parsing shared by settings and tests.
// Pure C++20, no platform or VISE dependencies.

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fp::ini {

[[nodiscard]] inline bool iequals(std::string_view a, std::string_view b) noexcept
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        auto ca = static_cast<unsigned char>(a[i]);
        auto cb = static_cast<unsigned char>(b[i]);
        if (ca >= 'A' && ca <= 'Z')
            ca = static_cast<unsigned char>(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z')
            cb = static_cast<unsigned char>(cb + ('a' - 'A'));
        if (ca != cb)
            return false;
    }
    return true;
}

[[nodiscard]] inline std::string_view trim(std::string_view text) noexcept
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r' ||
                             text.front() == '\n')) {
        text.remove_prefix(1);
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' ||
                             text.back() == '\n')) {
        text.remove_suffix(1);
    }
    return text;
}

// The first `name=value` line that is not a comment.
[[nodiscard]] inline std::optional<std::string_view> find_value(std::string_view text,
                                                                std::string_view name) noexcept
{
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos)
            end = text.size();
        std::string_view line = trim(text.substr(pos, end - pos));
        if (!line.empty() && line.front() != ';' && line.front() != '#') {
            const std::size_t eq = line.find('=');
            if (eq != std::string_view::npos) {
                if (iequals(trim(line.substr(0, eq)), name))
                    return trim(line.substr(eq + 1));
            }
        }
        if (end == text.size())
            break;
        pos = end + 1;
    }
    return std::nullopt;
}

[[nodiscard]] inline std::optional<bool> parse_bool(std::string_view value) noexcept
{
    const std::string_view t = trim(value);
    if (iequals(t, "on") || iequals(t, "yes") || iequals(t, "true") || t == "1")
        return true;
    if (iequals(t, "off") || iequals(t, "no") || iequals(t, "false") || t == "0")
        return false;
    return std::nullopt;
}

[[nodiscard]] inline std::optional<float> parse_float(std::string_view value) noexcept
{
    const std::string_view t = trim(value);
    if (t.empty())
        return std::nullopt;
    float result = 0.0f;
    const char* begin = t.data();
    const char* end = t.data() + t.size();
    const auto parsed = std::from_chars(begin, end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(result))
        return std::nullopt;
    return result;
}

// Old files may hold a percentage (e.g. 150) or a multiplier (1.50).
[[nodiscard]] inline std::optional<float> parse_fov(std::string_view value) noexcept
{
    const auto parsed = parse_float(value);
    if (!parsed)
        return std::nullopt;
    return *parsed > 10.0f ? *parsed / 100.0f : *parsed;
}

struct KeySpec {
    std::uint16_t vk = 0;
    std::string name;
};

[[nodiscard]] inline std::optional<KeySpec> parse_key(std::string_view raw_value)
{
    const std::string_view raw = trim(raw_value);
    if (raw.empty())
        return std::nullopt;
    std::string upper;
    upper.reserve(raw.size());
    for (char c : raw) {
        unsigned char u = static_cast<unsigned char>(c);
        if (u >= 'a' && u <= 'z')
            u = static_cast<unsigned char>(u - ('a' - 'A'));
        upper.push_back(static_cast<char>(u));
    }
    std::string_view name = upper;
    if (name.size() > 3 && name.substr(0, 3) == "VK_")
        name.remove_prefix(3);

    auto parse_f = [&]() -> std::optional<KeySpec> {
        if (name.size() < 2 || name.front() != 'F')
            return std::nullopt;
        unsigned number = 0;
        for (std::size_t i = 1; i < name.size(); ++i) {
            if (name[i] < '0' || name[i] > '9')
                return std::nullopt;
            number = number * 10u + static_cast<unsigned>(name[i] - '0');
            if (number > 99u)
                return std::nullopt;
        }
        if (number >= 1u && number <= 24u)
            return KeySpec{static_cast<std::uint16_t>(0x70u + number - 1u), "F" + std::to_string(number)};
        return std::nullopt;
    };
    if (auto f = parse_f())
        return f;

    if (name.size() == 1) {
        const char c = name.front();
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
            return KeySpec{static_cast<std::uint16_t>(static_cast<unsigned char>(c)), std::string(1, c)};
    }

    struct Named {
        std::string_view key;
        std::uint16_t vk;
        std::string_view label;
    };
    static constexpr Named named[] = {
        {"SPACE", 0x20, "Space"},
        {"TAB", 0x09, "Tab"},
        {"BACKSPACE", 0x08, "Backspace"},
        {"BACK", 0x08, "Backspace"},
        {"ENTER", 0x0D, "Enter"},
        {"RETURN", 0x0D, "Enter"},
        {"ESC", 0x1B, "Esc"},
        {"ESCAPE", 0x1B, "Esc"},
        {"INSERT", 0x2D, "Insert"},
        {"INS", 0x2D, "Insert"},
        {"DELETE", 0x2E, "Delete"},
        {"DEL", 0x2E, "Delete"},
        {"HOME", 0x24, "Home"},
        {"END", 0x23, "End"},
        {"PAGEUP", 0x21, "PgUp"},
        {"PGUP", 0x21, "PgUp"},
        {"PAGEDOWN", 0x22, "PgDn"},
        {"PGDN", 0x22, "PgDn"},
        {"LEFT", 0x25, "Left"},
        {"UP", 0x26, "Up"},
        {"RIGHT", 0x27, "Right"},
        {"DOWN", 0x28, "Down"},
        {"CAPSLOCK", 0x14, "CapsLock"},
        {"CAPS", 0x14, "CapsLock"},
        {"NUMLOCK", 0x90, "NumLock"},
        {"SCROLLLOCK", 0x91, "ScrollLock"},
        {"PAUSE", 0x13, "Pause"},
        {"PRINTSCREEN", 0x2C, "PrintScreen"},
        {"PRTSC", 0x2C, "PrintScreen"},
        {"LEFTMOUSE", 0x01, "Mouse1"},
        {"MOUSE1", 0x01, "Mouse1"},
        {"RIGHTMOUSE", 0x02, "Mouse2"},
        {"MOUSE2", 0x02, "Mouse2"},
        {"MIDDLEMOUSE", 0x04, "Mouse3"},
        {"MOUSE3", 0x04, "Mouse3"},
    };
    for (const auto& entry : named) {
        if (name == entry.key)
            return KeySpec{entry.vk, std::string(entry.label)};
    }

    if (name.size() >= 3 && name[0] == '0' && name[1] == 'X') {
        unsigned value = 0;
        for (std::size_t i = 2; i < name.size(); ++i) {
            const char c = name[i];
            unsigned digit = 0;
            if (c >= '0' && c <= '9')
                digit = static_cast<unsigned>(c - '0');
            else if (c >= 'A' && c <= 'F')
                digit = static_cast<unsigned>(c - 'A' + 10);
            else
                return std::nullopt;
            value = value * 16u + digit;
            if (value > 0xFFFFu)
                return std::nullopt;
        }
        if (value >= 1u && value <= 0xFEu) {
            char label[8];
            std::snprintf(label, sizeof(label), "0x%02X", value);
            return KeySpec{static_cast<std::uint16_t>(value), label};
        }
    }
    return std::nullopt;
}

// The menu owns these keys; using one as the toggle would make it unusable.
[[nodiscard]] constexpr bool reserved_key(std::uint16_t vk) noexcept
{
    return (vk >= 0x25 && vk <= 0x28) || vk == 0x0D || vk == 0x1B;
}

// Replaces each non-comment `name=` line with `option_line`, or appends the option when the
// file has none. Other lines, including a custom key, are left as they are.
[[nodiscard]] inline std::string replace_or_append(std::string_view text,
                                                    std::string_view name,
                                                    std::string_view option_line,
                                                    bool* out_replaced = nullptr)
{
    std::string out;
    out.reserve(text.size() + option_line.size() + 8);
    bool replaced = false;
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos)
            end = text.size();
        std::string_view line = text.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        const std::string_view trimmed = trim(line);
        bool is_option = false;
        if (!trimmed.empty() && trimmed.front() != ';' && trimmed.front() != '#') {
            const std::size_t eq = trimmed.find('=');
            if (eq != std::string_view::npos)
                is_option = iequals(trim(trimmed.substr(0, eq)), name);
        }
        if (is_option) {
            out.append(option_line);
            out.push_back('\n');
            replaced = true;
        } else {
            out.append(line);
            out.push_back('\n');
        }
        if (end == text.size())
            break;
        pos = end + 1;
    }
    if (!replaced) {
        if (!out.empty() && out.back() != '\n')
            out.push_back('\n');
        if (!out.empty() && out.back() == '\n')
            out.push_back('\n');
        out.append(option_line);
        out.push_back('\n');
    }
    if (out_replaced != nullptr)
        *out_replaced = replaced;
    return out;
}

[[nodiscard]] inline std::string option_float(std::string_view name, float value)
{
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "%.*s=%.2f", static_cast<int>(name.size()), name.data(),
                  static_cast<double>(value));
    return buffer;
}

[[nodiscard]] inline std::string option_bool(std::string_view name, bool on)
{
    std::string out(name);
    out.push_back('=');
    out.append(on ? "on" : "off");
    return out;
}

// The full file written on first start.
[[nodiscard]] inline std::string_view template_text() noexcept
{
    return
        "; First Person Camera Control - settings. Written by the mod; safe to edit while the title is closed.\n"
        "; key: the key that toggles the first-person view (tap) and opens the camera menu (hold).\n"
        ";      Default F3. F1..F24, A..Z, 0..9, Insert, Delete, Home, End, PgUp, PgDn, Space,\n"
        ";      or a virtual-key code like 0x78. Change it if another mod wants the same key.\n"
        "key=F3\n"
        "\n"
        "; fov: first-person field-of-view multiplier, 1.00 to 2.00.\n"
        "fov=1.00\n"
        "\n"
        "; probe: a compact head/camera line in the log, for reporting a problem (read-only).\n"
        ";        off by default; on, off. The menu's Head probe row writes this.\n"
        "probe=off\n"
        "\n"
        "; head_follow: anchor the first-person camera position to the head every frame.\n"
        ";              off, on. Off by default; the menu can toggle it.\n"
        "head_follow=off\n"
        "\n"
        "; head_forward: metres in front of the head the corrected camera sits.\n"
        "head_forward=0.18\n"
        "\n"
        "; head_up: metres above the head the corrected camera sits.\n"
        "head_up=0.09\n"
        "\n"
        "; head_rate: how quickly the correction reaches its offset, per second.\n"
        "head_rate=8.0\n"
        "\n"
        "; look_foot_down / look_foot_up: the wanted on-foot look limits, in degrees. The title's\n"
        ";                  own limits are 80 and 85; changing these scales the whole range so\n"
        ";                  straight ahead stays straight ahead.\n"
        "look_foot_down=80.0\n"
        "look_foot_up=85.0\n"
        "\n"
        "; look_vehicle_down / look_vehicle_up: the same for a vehicle (the title's own limits are\n"
        ";                  28.6 down and 45.8 up).\n"
        "look_vehicle_down=28.6\n"
        "look_vehicle_up=45.8\n"
        "\n"
        "; look_vehicle_fov: the raw-FOV fallback used only if the ped's vehicle component cannot\n"
        ";                  be read, in degrees. The title's vehicle view is near 43 and on foot near 54.\n"
        "look_vehicle_fov=50.0\n"
        "\n"
        "; Per-view deltas, added to the base values above. Zero uses the base. The menu edits\n"
        "; these on the Camera modes pages.\n"
        "fov_foot_delta=0.00\n"
        "fov_vehicle_delta=0.00\n"
        "head_forward_foot_delta=0.00\n"
        "head_forward_vehicle_delta=0.00\n"
        "head_up_foot_delta=0.00\n"
        "head_up_vehicle_delta=0.00\n"
        "\n"
        "; head_leniency_foot / head_leniency_vehicle: 0 to 1. Near the horizon, this much of\n"
        ";                  the title's own camera position is kept instead of the strict head\n"
        ";                  anchor; it fades to strict as the view pitches away. 0 is strict.\n"
        "head_leniency_foot=0.0\n"
        "head_leniency_vehicle=0.0\n"
        "\n"
        "; head_swing_foot / head_swing_vehicle: metres in front of the neck the eye sits. Head\n"
        ";                  follow swings this point around the neck as the view turns away from the\n"
        ";                  body, so a look over the shoulder moves the eye sideways instead of only\n"
        ";                  up. 0 keeps the plain head anchor.\n"
        "head_swing_foot=0.0\n"
        "head_swing_vehicle=0.0\n";
}

} // namespace fp::ini
