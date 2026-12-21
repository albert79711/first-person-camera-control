#include "menu.hpp"

#include "logging.hpp"

#include <first_person/math.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

namespace fp {
namespace {

constexpr std::uint32_t kVkLeft = 0x25;
constexpr std::uint32_t kVkUp = 0x26;
constexpr std::uint32_t kVkRight = 0x27;
constexpr std::uint32_t kVkDown = 0x28;
constexpr std::uint32_t kVkReturn = 0x0D;
constexpr std::uint32_t kVkEscape = 0x1B;
constexpr std::uint32_t kVkBack = 0x08;
constexpr std::uint32_t kVkPrior = 0x21;
constexpr std::uint32_t kVkNext = 0x22;

constexpr std::size_t kMainRows = 8;
constexpr std::size_t kRowFirst = 0;
constexpr std::size_t kRowFov = 1;
constexpr std::size_t kRowHead = 2;
constexpr std::size_t kRowForward = 3;
constexpr std::size_t kRowUp = 4;
constexpr std::size_t kRowCamera = 5;
constexpr std::size_t kRowProbe = 6;
constexpr std::size_t kRowDump = 7;

constexpr float kHeadStep = 0.02f;
constexpr float kFovDeltaStep = 0.05f;
constexpr float kLeniencyStep = 0.10f;
constexpr float kSwingStep = 0.02f;

constexpr float kWidth = 600.0f;
constexpr float kHeadH = 44.0f;
constexpr float kEdge = 20.0f;
constexpr float kRowH = 32.0f;
constexpr std::size_t kLayoutRows = 10;
constexpr float kDiagT = kHeadH + 8.0f + static_cast<float>(kLayoutRows) * kRowH + 8.0f;
constexpr float kDiagH = 136.0f;
constexpr float kFootH = 40.0f;
constexpr float kHeight = kDiagT + kDiagH + kFootH;

constexpr float kPadX = 12.0f;

struct Color {
    float r, g, b, a;
};

constexpr Color rgb(unsigned value, float alpha = 1.0f) noexcept
{
    return {static_cast<float>((value >> 0) & 0xFFu) / 255.0f,
            static_cast<float>((value >> 8) & 0xFFu) / 255.0f,
            static_cast<float>((value >> 16) & 0xFFu) / 255.0f, alpha};
}

constexpr Color kPage = rgb(0x141415u);
constexpr Color kCard = rgb(0x19191Bu);
constexpr Color kRaised = rgb(0x232325u);
constexpr Color kHair = rgb(0x252526u);
constexpr Color kDots = rgb(0x373739u);
constexpr Color kText = rgb(0xEDEDEDu);
constexpr Color kSecond = rgb(0xA1A1A6u);
constexpr Color kMuted = rgb(0x85858Bu);
constexpr Color kAccent = rgb(0xE0387Fu);

const char* phase_name(std::uint8_t phase) noexcept
{
    switch (phase) {
    case 1: return "requesting";
    case 2: return "held";
    case 3: return "releasing";
    default: return "off";
    }
}

} // namespace

bool Menu::is_open() const noexcept
{
    return open_.load(std::memory_order_relaxed);
}

void Menu::open() noexcept
{
    screen_.store(0u, std::memory_order_relaxed);
    row_.store(0u, std::memory_order_relaxed);
    open_.store(true, std::memory_order_relaxed);
}

void Menu::close() noexcept
{
    screen_.store(0u, std::memory_order_relaxed);
    open_.store(false, std::memory_order_relaxed);
}

bool Menu::on_camera_page() const noexcept
{
    return screen_.load(std::memory_order_relaxed) == 1u;
}

bool Menu::vehicle_page() const noexcept
{
    return mode_.load(std::memory_order_relaxed) == 1u;
}

const char* Menu::screen_mode_name(bool vehicle) noexcept
{
    return vehicle ? "Vehicle" : "On foot";
}

std::size_t Menu::camera_row_count(bool vehicle) noexcept
{
    // Mode + (vehicle: 3 rows, foot: 2 rows) + five deltas + Reset.
    return 1u + (vehicle ? 3u : 2u) + 5u + 1u;
}

Menu::CameraRow Menu::camera_row_at(bool vehicle, std::size_t index) noexcept
{
    if (index == 0u)
        return CameraRow::Mode;
    std::size_t at = 1u;
    if (vehicle) {
        if (index == at++) return CameraRow::VehicleDown;
        if (index == at++) return CameraRow::VehicleUp;
        if (index == at++) return CameraRow::VehicleFov;
    } else {
        if (index == at++) return CameraRow::FootDown;
        if (index == at++) return CameraRow::FootUp;
    }
    if (index == at++) return CameraRow::FovDelta;
    if (index == at++) return CameraRow::ForwardDelta;
    if (index == at++) return CameraRow::UpDelta;
    if (index == at++) return CameraRow::Leniency;
    if (index == at++) return CameraRow::Swing;
    return CameraRow::Reset;
}

std::size_t Menu::row_count() const noexcept
{
    if (!on_camera_page())
        return kMainRows;
    return camera_row_count(vehicle_page());
}

void Menu::switch_mode(std::int32_t delta) noexcept
{
    const std::int32_t current = static_cast<std::int32_t>(mode_.load(std::memory_order_relaxed));
    const std::int32_t next = ((current + delta) % 2 + 2) % 2;
    mode_.store(static_cast<std::uint32_t>(next), std::memory_order_relaxed);
    row_.store(0u, std::memory_order_relaxed);
    logging::writef(VISE_LOG_INFO, "menu: camera modes page %s", screen_mode_name(next != 0));
}

void Menu::process_key(std::uint32_t vk, bool down, bool repeat, Settings& settings, Fov& fov,
                       std::atomic<bool>& first_person, DumpCallback dump,
                       void* dump_user) noexcept
{
    if (!is_open() || !down || repeat)
        return;
    if (vk == kVkEscape) {
        close();
        return;
    }
    if (on_camera_page() && vk == kVkBack) {
        screen_.store(0u, std::memory_order_relaxed);
        row_.store(kRowCamera, std::memory_order_relaxed);
        logging::info("menu: camera modes closed (back to the main rows)");
        return;
    }
    if (on_camera_page() && (vk == kVkPrior || vk == kVkNext)) {
        switch_mode(vk == kVkNext ? 1 : -1);
        return;
    }
    const std::size_t count = row_count();
    const std::size_t at = std::min<std::size_t>(row_.load(std::memory_order_relaxed), count - 1u);
    if (vk == kVkUp) {
        row_.store(static_cast<std::uint32_t>((at + count - 1u) % count), std::memory_order_relaxed);
    } else if (vk == kVkDown) {
        row_.store(static_cast<std::uint32_t>((at + 1u) % count), std::memory_order_relaxed);
    } else if (vk == kVkLeft) {
        change(-1, settings, fov, first_person, dump, dump_user);
    } else if (vk == kVkRight) {
        change(1, settings, fov, first_person, dump, dump_user);
    } else if (vk == kVkReturn) {
        enter(settings, fov, first_person, dump, dump_user);
    }
}

void Menu::change(std::int32_t direction, Settings& settings, Fov& fov,
                  std::atomic<bool>& first_person, DumpCallback dump, void* dump_user) noexcept
{
    if (on_camera_page()) {
        change_camera(direction, settings, fov);
        return;
    }
    const std::size_t at =
        std::min<std::size_t>(row_.load(std::memory_order_relaxed), kMainRows - 1u);
    switch (at) {
    case kRowFirst: {
        const bool on = direction > 0;
        first_person.store(on, std::memory_order_release);
        logging::writef(VISE_LOG_INFO, "menu: first person %s", on ? "ON" : "OFF");
        break;
    }
    case kRowFov: {
        const float scale = fov.add_scale(static_cast<float>(direction) * Fov::kStep);
        settings.save_fov_line(scale);
        logging::writef(VISE_LOG_INFO, "menu: FOV multiplier x%.2f (first person only)",
                        static_cast<double>(scale));
        break;
    }
    case kRowHead: {
        const bool on = direction > 0;
        settings.save_head_follow(on);
        logging::writef(VISE_LOG_INFO,
                        "menu: head follow %s (forward %.2f m, up %.2f m)", on ? "ON" : "OFF",
                        static_cast<double>(settings.head_forward()),
                        static_cast<double>(settings.head_up()));
        break;
    }
    case kRowForward: {
        const float value = settings.add_head_forward(static_cast<float>(direction) * kHeadStep);
        logging::writef(VISE_LOG_INFO, "menu: head forward %.2f m", static_cast<double>(value));
        break;
    }
    case kRowUp: {
        const float value = settings.add_head_up(static_cast<float>(direction) * kHeadStep);
        logging::writef(VISE_LOG_INFO, "menu: head up %.2f m", static_cast<double>(value));
        break;
    }
    case kRowCamera:
        break;
    case kRowProbe: {
        const bool on = direction > 0;
        settings.save_probe(on);
        logging::writef(VISE_LOG_INFO, "menu: head/camera probe %s", on ? "ON" : "OFF");
        break;
    }
    case kRowDump:
        if (dump != nullptr)
            dump(dump_user);
        logging::info("menu: camera fields asked for");
        break;
    default:
        break;
    }
}

void Menu::enter(Settings& settings, Fov& fov, std::atomic<bool>& first_person,
                 DumpCallback dump, void* dump_user) noexcept
{
    if (on_camera_page()) {
        enter_camera(settings, fov);
        return;
    }
    const std::size_t at =
        std::min<std::size_t>(row_.load(std::memory_order_relaxed), kMainRows - 1u);
    switch (at) {
    case kRowFirst: {
        const bool on = !first_person.load(std::memory_order_acquire);
        first_person.store(on, std::memory_order_release);
        logging::writef(VISE_LOG_INFO, "menu: first person %s", on ? "ON" : "OFF");
        break;
    }
    case kRowFov: {
        const float scale = fov.set_scale(1.0f);
        settings.save_fov_line(scale);
        logging::writef(VISE_LOG_INFO, "menu: FOV multiplier x%.2f (reset)",
                        static_cast<double>(scale));
        break;
    }
    case kRowHead: {
        const bool on = !settings.head_follow();
        settings.save_head_follow(on);
        logging::writef(VISE_LOG_INFO,
                        "menu: head follow %s (forward %.2f m, up %.2f m)", on ? "ON" : "OFF",
                        static_cast<double>(settings.head_forward()),
                        static_cast<double>(settings.head_up()));
        break;
    }
    case kRowForward: {
        const float value = settings.reset_head_forward();
        logging::writef(VISE_LOG_INFO, "menu: head forward reset to %.2f m",
                        static_cast<double>(value));
        break;
    }
    case kRowUp: {
        const float value = settings.reset_head_up();
        logging::writef(VISE_LOG_INFO, "menu: head up reset to %.2f m",
                        static_cast<double>(value));
        break;
    }
    case kRowCamera:
        screen_.store(1u, std::memory_order_relaxed);
        mode_.store(0u, std::memory_order_relaxed);
        row_.store(0u, std::memory_order_relaxed);
        logging::info("menu: camera modes opened on the on-foot page");
        break;
    case kRowProbe: {
        const bool on = !settings.probe();
        settings.save_probe(on);
        logging::writef(VISE_LOG_INFO, "menu: head/camera probe %s", on ? "ON" : "OFF");
        break;
    }
    case kRowDump:
        if (dump != nullptr)
            dump(dump_user);
        logging::info("menu: camera fields asked for");
        break;
    default:
        break;
    }
}

void Menu::change_camera(std::int32_t direction, Settings& settings, Fov& fov) noexcept
{
    const bool vehicle = vehicle_page();
    const std::size_t count = camera_row_count(vehicle);
    const std::size_t index =
        std::min<std::size_t>(row_.load(std::memory_order_relaxed), count - 1u);
    const CameraRow row = camera_row_at(vehicle, index);
    const float step = static_cast<float>(direction) * Settings::kLookStep;
    const char* page = screen_mode_name(vehicle);
    switch (row) {
    case CameraRow::Mode:
        switch_mode(direction > 0 ? 1 : -1);
        break;
    case CameraRow::FootDown: {
        const float value = settings.add_look_foot_down(step);
        logging::writef(VISE_LOG_INFO, "menu: on foot look down %.1f deg",
                        static_cast<double>(value));
        break;
    }
    case CameraRow::FootUp: {
        const float value = settings.add_look_foot_up(step);
        logging::writef(VISE_LOG_INFO, "menu: on foot look up %.1f deg",
                        static_cast<double>(value));
        break;
    }
    case CameraRow::VehicleDown: {
        const float value = settings.add_look_vehicle_down(step);
        logging::writef(VISE_LOG_INFO, "menu: vehicle look down %.1f deg",
                        static_cast<double>(value));
        break;
    }
    case CameraRow::VehicleUp: {
        const float value = settings.add_look_vehicle_up(step);
        logging::writef(VISE_LOG_INFO, "menu: vehicle look up %.1f deg",
                        static_cast<double>(value));
        break;
    }
    case CameraRow::VehicleFov: {
        const float value =
            settings.add_look_vehicle_fov(static_cast<float>(direction) * Settings::kLookFovStep);
        logging::writef(VISE_LOG_INFO, "menu: vehicle FOV fallback %.0f deg",
                        static_cast<double>(value));
        break;
    }
    case CameraRow::FovDelta: {
        const float value =
            settings.add_fov_delta(vehicle, static_cast<float>(direction) * kFovDeltaStep);
        const float effective =
            std::fmin(std::fmax(fov.scale() + value, Fov::kMinScale), Fov::kMaxScale);
        logging::writef(VISE_LOG_INFO, "menu: %s FOV delta %+.2f (x%.2f)", page,
                        static_cast<double>(value), static_cast<double>(effective));
        break;
    }
    case CameraRow::ForwardDelta: {
        const float value =
            settings.add_head_forward_delta(vehicle, static_cast<float>(direction) * kHeadStep);
        logging::writef(VISE_LOG_INFO, "menu: %s forward delta %+.2f m (%.2f m)", page,
                        static_cast<double>(value),
                        static_cast<double>(settings.head_forward_for(vehicle)));
        break;
    }
    case CameraRow::UpDelta: {
        const float value =
            settings.add_head_up_delta(vehicle, static_cast<float>(direction) * kHeadStep);
        logging::writef(VISE_LOG_INFO, "menu: %s up delta %+.2f m (%.2f m)", page,
                        static_cast<double>(value),
                        static_cast<double>(settings.head_up_for(vehicle)));
        break;
    }
    case CameraRow::Leniency: {
        const float value =
            settings.add_head_leniency(vehicle, static_cast<float>(direction) * kLeniencyStep);
        logging::writef(VISE_LOG_INFO, "menu: %s horizon leniency %.0f%%", page,
                        static_cast<double>(value * 100.0f));
        break;
    }
    case CameraRow::Swing: {
        const float value =
            settings.add_head_swing(vehicle, static_cast<float>(direction) * kSwingStep);
        logging::writef(VISE_LOG_INFO, "menu: %s shoulder swing %.2f m", page,
                        static_cast<double>(value));
        break;
    }
    case CameraRow::Reset:
        break;
    }
}

void Menu::enter_camera(Settings& settings, Fov& fov) noexcept
{
    (void)fov;
    const bool vehicle = vehicle_page();
    const std::size_t count = camera_row_count(vehicle);
    const std::size_t index =
        std::min<std::size_t>(row_.load(std::memory_order_relaxed), count - 1u);
    const CameraRow row = camera_row_at(vehicle, index);
    const char* page = screen_mode_name(vehicle);
    switch (row) {
    case CameraRow::Mode:
        switch_mode(1);
        break;
    case CameraRow::FootDown: {
        const float value = settings.reset_look_foot_down();
        logging::writef(VISE_LOG_INFO, "menu: on foot look down reset to %.1f deg",
                        static_cast<double>(value));
        break;
    }
    case CameraRow::FootUp: {
        const float value = settings.reset_look_foot_up();
        logging::writef(VISE_LOG_INFO, "menu: on foot look up reset to %.1f deg",
                        static_cast<double>(value));
        break;
    }
    case CameraRow::VehicleDown: {
        const float value = settings.reset_look_vehicle_down();
        logging::writef(VISE_LOG_INFO, "menu: vehicle look down reset to %.1f deg",
                        static_cast<double>(value));
        break;
    }
    case CameraRow::VehicleUp: {
        const float value = settings.reset_look_vehicle_up();
        logging::writef(VISE_LOG_INFO, "menu: vehicle look up reset to %.1f deg",
                        static_cast<double>(value));
        break;
    }
    case CameraRow::VehicleFov: {
        const float value = settings.reset_look_vehicle_fov();
        logging::writef(VISE_LOG_INFO, "menu: vehicle FOV fallback reset to %.0f deg",
                        static_cast<double>(value));
        break;
    }
    case CameraRow::FovDelta:
        settings.reset_fov_delta(vehicle);
        logging::writef(VISE_LOG_INFO, "menu: %s FOV delta reset", page);
        break;
    case CameraRow::ForwardDelta:
        settings.reset_head_forward_delta(vehicle);
        logging::writef(VISE_LOG_INFO, "menu: %s forward delta reset", page);
        break;
    case CameraRow::UpDelta:
        settings.reset_head_up_delta(vehicle);
        logging::writef(VISE_LOG_INFO, "menu: %s up delta reset", page);
        break;
    case CameraRow::Leniency: {
        const float value = settings.reset_head_leniency(vehicle);
        logging::writef(VISE_LOG_INFO, "menu: %s horizon leniency reset to %.0f%%", page,
                        static_cast<double>(value * 100.0f));
        break;
    }
    case CameraRow::Swing: {
        const float value = settings.reset_head_swing(vehicle);
        logging::writef(VISE_LOG_INFO, "menu: %s shoulder swing reset to %.2f m", page,
                        static_cast<double>(value));
        break;
    }
    case CameraRow::Reset: {
        settings.reset_mode_deltas(vehicle);
        if (vehicle) {
            const float down = settings.reset_look_vehicle_down();
            const float up = settings.reset_look_vehicle_up();
            const float fov_fallback = settings.reset_look_vehicle_fov();
            logging::writef(
                VISE_LOG_INFO,
                "menu: vehicle camera values reset (down %.1f, up %.1f, FOV fallback %.0f, deltas 0)",
                static_cast<double>(down), static_cast<double>(up),
                static_cast<double>(fov_fallback));
        } else {
            const float down = settings.reset_look_foot_down();
            const float up = settings.reset_look_foot_up();
            logging::writef(
                VISE_LOG_INFO,
                "menu: on foot camera values reset (down %.1f, up %.1f, deltas 0)",
                static_cast<double>(down), static_cast<double>(up));
        }
        break;
    }
    }
}

void Menu::draw(const vise_draw_api_v1* draw, const Settings& settings, const Fov& fov,
                const Look& look, const CameraSnapshot& snap,
                bool first_person_on) const noexcept
{
    if (!is_open() || draw == nullptr ||
        draw->size < offsetof(vise_draw_api_v1, measure_text) + sizeof(draw->measure_text) ||
        draw->draw_rect == nullptr || draw->draw_text == nullptr) {
        return;
    }
    const bool sub = on_camera_page();
    const bool vehicle = vehicle_page();
    const float x = 40.0f;
    const float y = 40.0f;

    auto rect = [&](float rx, float ry, float rw, float rh, Color c, float rounding = 0.0f) {
        if (draw->draw_rect != nullptr)
            draw->draw_rect(draw->ctx, rx, ry, rw, rh, c.r, c.g, c.b, c.a, rounding);
    };
    auto outline = [&](float rx, float ry, float rw, float rh, Color c, float rounding,
                       float thickness = 1.0f) {
        if (draw->draw_rect_outline != nullptr) {
            draw->draw_rect_outline(draw->ctx, rx, ry, rw, rh, c.r, c.g, c.b, c.a, rounding,
                                    thickness);
        }
    };
    auto line = [&](float x1, float y1, float x2, float y2, Color c, float thickness = 1.0f) {
        if (draw->draw_line != nullptr)
            draw->draw_line(draw->ctx, x1, y1, x2, y2, c.r, c.g, c.b, c.a, thickness);
    };
    const bool has_px_text =
        draw->size >= offsetof(vise_draw_api_v1, measure_text_px) +
                           sizeof(draw->measure_text_px) &&
        draw->draw_text_px != nullptr && draw->measure_text_px != nullptr;
    auto text = [&](float tx, float ty, std::string_view value, float size_px, Color c,
                    int align = VISE_TEXT_ALIGN_LEFT,
                    int weight = VISE_TEXT_WEIGHT_REGULAR) {
        if (has_px_text) {
            draw->draw_text_px(draw->ctx, tx, ty, vise::view(value), size_px, weight, c.r, c.g,
                               c.b, c.a, align);
        } else if (draw->draw_text != nullptr) {
            draw->draw_text(draw->ctx, tx, ty, vise::view(value), size_px / 16.0f, c.r, c.g, c.b,
                            c.a, align);
        }
    };
    auto measure = [&](std::string_view value, float size_px, float* out_w, float* out_h) {
        if (has_px_text) {
            draw->measure_text_px(draw->ctx, vise::view(value), size_px,
                                  VISE_TEXT_WEIGHT_REGULAR, out_w, out_h);
        } else if (draw->measure_text != nullptr) {
            draw->measure_text(draw->ctx, vise::view(value), size_px / 16.0f, out_w, out_h);
        }
    };

    // Panel and header.
    rect(x, y, kWidth, kHeight, kPage, 12.0f);
    outline(x, y, kWidth, kHeight, kHair, 12.0f, 1.5f);
    line(x + 1.0f, y + kHeadH, x + kWidth - 1.0f, y + kHeadH, kHair, 1.0f);

    text(x + kEdge, y + 7.0f, sub ? "Camera modes" : "First Person Camera Control", 23.0f,
         kText, VISE_TEXT_ALIGN_LEFT, VISE_TEXT_WEIGHT_SEMIBOLD);
    if (sub) {
        text(x + kWidth - kEdge, y + 15.0f, "Backspace / " + settings.key_name() + "  Back / Close",
             13.0f, kMuted, VISE_TEXT_ALIGN_RIGHT);
    } else {
        text(x + kWidth - kEdge, y + 15.0f, settings.key_name() + " / Esc  Close", 13.0f, kMuted,
             VISE_TEXT_ALIGN_RIGHT);
    }

    struct RowText {
        std::string name;
        std::string value;
    };
    std::array<RowText, 12> rows{};
    std::size_t row_count = 0;
    if (sub) {
        const std::size_t count = camera_row_count(vehicle);
        for (std::size_t i = 0; i < count; ++i) {
            auto& item = rows[row_count++];
            switch (camera_row_at(vehicle, i)) {
            case CameraRow::Mode:
                item = {"Mode", screen_mode_name(vehicle)};
                break;
            case CameraRow::FootDown: {
                char v[32];
                std::snprintf(v, sizeof(v), "%.1f deg",
                              static_cast<double>(settings.look_foot_down()));
                item = {"Look down", v};
                break;
            }
            case CameraRow::FootUp: {
                char v[32];
                std::snprintf(v, sizeof(v), "%.1f deg",
                              static_cast<double>(settings.look_foot_up()));
                item = {"Look up", v};
                break;
            }
            case CameraRow::VehicleDown: {
                char v[32];
                std::snprintf(v, sizeof(v), "%.1f deg",
                              static_cast<double>(settings.look_vehicle_down()));
                item = {"Look down", v};
                break;
            }
            case CameraRow::VehicleUp: {
                char v[32];
                std::snprintf(v, sizeof(v), "%.1f deg",
                              static_cast<double>(settings.look_vehicle_up()));
                item = {"Look up", v};
                break;
            }
            case CameraRow::VehicleFov: {
                char v[32];
                std::snprintf(v, sizeof(v), "%.0f deg",
                              static_cast<double>(settings.look_vehicle_fov()));
                item = {"FOV fallback", v};
                break;
            }
            case CameraRow::FovDelta: {
                const float delta = settings.fov_delta(vehicle);
                const float effective =
                    std::fmin(std::fmax(fov.scale() + delta, Fov::kMinScale), Fov::kMaxScale);
                char v[48];
                std::snprintf(v, sizeof(v), "%+.2f (x%.2f)", static_cast<double>(delta),
                              static_cast<double>(effective));
                item = {"FOV delta", v};
                break;
            }
            case CameraRow::ForwardDelta: {
                const float delta = settings.head_forward_delta(vehicle);
                char v[48];
                std::snprintf(v, sizeof(v), "%+.2f (%.2f m)", static_cast<double>(delta),
                              static_cast<double>(settings.head_forward_for(vehicle)));
                item = {"Forward delta", v};
                break;
            }
            case CameraRow::UpDelta: {
                const float delta = settings.head_up_delta(vehicle);
                char v[48];
                std::snprintf(v, sizeof(v), "%+.2f (%.2f m)", static_cast<double>(delta),
                              static_cast<double>(settings.head_up_for(vehicle)));
                item = {"Up delta", v};
                break;
            }
            case CameraRow::Leniency: {
                char v[32];
                std::snprintf(v, sizeof(v), "%.0f%%",
                              static_cast<double>(settings.head_leniency(vehicle) * 100.0f));
                item = {"Horizon leniency", v};
                break;
            }
            case CameraRow::Swing: {
                char v[32];
                std::snprintf(v, sizeof(v), "%.2f m",
                              static_cast<double>(settings.head_swing(vehicle)));
                item = {"Shoulder swing", v};
                break;
            }
            case CameraRow::Reset:
                item = {"Reset this mode", ""};
                break;
            }
        }
    } else {
        rows[row_count++] = {"First person", first_person_on ? "ON" : "OFF"};
        {
            char v[32];
            std::snprintf(v, sizeof(v), "x%.2f", static_cast<double>(fov.scale()));
            rows[row_count++] = {"Field of view", v};
        }
        rows[row_count++] = {"Head follow", settings.head_follow() ? "ON" : "OFF"};
        {
            char v[32];
            std::snprintf(v, sizeof(v), "%.2f m", static_cast<double>(settings.head_forward()));
            rows[row_count++] = {"Head forward", v};
        }
        {
            char v[32];
            std::snprintf(v, sizeof(v), "%.2f m", static_cast<double>(settings.head_up()));
            rows[row_count++] = {"Head up", v};
        }
        rows[row_count++] = {"Camera modes", "open"};
        rows[row_count++] = {"Head probe", settings.probe() ? "ON" : "OFF"};
        rows[row_count++] = {"Camera dump", "write now"};
    }

    const std::size_t at =
        std::min<std::size_t>(row_.load(std::memory_order_relaxed), row_count - 1u);
    for (std::size_t i = 0; i < row_count; ++i) {
        const float ry = y + kHeadH + 8.0f + static_cast<float>(i) * kRowH;
        if (i == at) {
            rect(x + kPadX, ry, kWidth - 2.0f * kPadX, kRowH - 2.0f, kRaised, 6.0f);
            outline(x + kPadX, ry, kWidth - 2.0f * kPadX, kRowH - 2.0f, kHair, 6.0f, 1.0f);
            rect(x + kPadX + 4.0f, ry + 5.0f, 3.0f, kRowH - 12.0f, kAccent, 1.5f);
        }
        const Color color = i == at ? kText : kSecond;
        text(x + kPadX + 14.0f, ry + 7.0f, rows[i].name, 16.0f, color);
        text(x + kWidth - kPadX - 14.0f, ry + 7.0f, rows[i].value, 16.0f, color,
             VISE_TEXT_ALIGN_RIGHT);
        if (!rows[i].value.empty() && draw->measure_text != nullptr) {
            float name_w = 0.0f;
            float name_h = 0.0f;
            float value_w = 0.0f;
            float value_h = 0.0f;
            measure(rows[i].name, 16.0f, &name_w, &name_h);
            measure(rows[i].value, 16.0f, &value_w, &value_h);
            const float from = x + kPadX + 14.0f + name_w + 12.0f;
            const float to = x + kWidth - kPadX - 14.0f - value_w - 12.0f;
            if (to > from) {
                const float ly = ry + 18.0f;
                line(from, ly, to, ly, kDots, 1.0f);
            }
        }
    }

    // Live camera/loop diagnostics, from the worker snapshot.
    const float dy = y + kDiagT;
    rect(x + kPadX, dy, kWidth - 2.0f * kPadX, kDiagH, kCard, 8.0f);
    std::array<std::string, 7> diag{};
    std::size_t diag_count = 0;
    const char* phase = phase_name(snap.phase);
    char raw_text[64];
    if (snap.raw_fov > 1.0f)
        std::snprintf(raw_text, sizeof(raw_text), "%.1f deg", static_cast<double>(snap.raw_fov));
    else
        std::snprintf(raw_text, sizeof(raw_text), "not widened yet");
    if (sub) {
        const auto [base_down, base_up, down, up] = Look::limits(vehicle, settings);
        const float effective_fov = std::fmin(
            std::fmax(fov.scale() + settings.fov_delta(vehicle), Fov::kMinScale), Fov::kMaxScale);
        char line_buf[160];
        std::snprintf(line_buf, sizeof(line_buf), "page %s   raw FOV %s",
                      screen_mode_name(vehicle), raw_text);
        diag[diag_count++] = line_buf;
        std::snprintf(line_buf, sizeof(line_buf),
                      "wanted down/up %.1f/%.1f deg (title %.1f/%.1f)",
                      static_cast<double>(down), static_cast<double>(up),
                      static_cast<double>(base_down), static_cast<double>(base_up));
        diag[diag_count++] = line_buf;
        std::snprintf(line_buf, sizeof(line_buf), "seat picks the page; FOV fallback %.1f deg",
                      static_cast<double>(settings.look_vehicle_fov()));
        diag[diag_count++] = line_buf;
        std::snprintf(line_buf, sizeof(line_buf),
                      "FOV x%.2f   fwd %.2f   up %.2f m   leniency %.0f%%   swing %.2f m",
                      static_cast<double>(effective_fov),
                      static_cast<double>(settings.head_forward_for(vehicle)),
                      static_cast<double>(settings.head_up_for(vehicle)),
                      static_cast<double>(settings.head_leniency(vehicle) * 100.0f),
                      static_cast<double>(settings.head_swing(vehicle)));
        diag[diag_count++] = line_buf;
        diag[diag_count++] = settings.head_follow()
                                 ? "Head offsets apply while Head follow is ON."
                                 : "Head offsets need Head follow ON.";
        diag[diag_count++] = "Backspace goes back; Esc closes the menu.";
    } else {
        char component[128];
        if (snap.component == 0u) {
            std::snprintf(component, sizeof(component), "waiting for the camera update");
        } else if (snap.valid) {
            std::snprintf(component, sizeof(component), "%llx  this build's vtable",
                          static_cast<unsigned long long>(snap.component));
        } else {
            std::snprintf(component, sizeof(component), "%llx  vtable NOT this build's",
                          static_cast<unsigned long long>(snap.component));
        }
        char line_buf[192];
        std::snprintf(line_buf, sizeof(line_buf), "mode %d   prev %d   override %d   request %d",
                      snap.mode, snap.prev, snap.over, snap.request);
        diag[diag_count++] = line_buf;
        std::snprintf(line_buf, sizeof(line_buf), "phase %s   want %s   first person %s", phase,
                      snap.want ? "on" : "off", first_person_on ? "ON" : "OFF");
        diag[diag_count++] = line_buf;
        std::snprintf(line_buf, sizeof(line_buf), "component %s", component);
        diag[diag_count++] = line_buf;
        std::snprintf(line_buf, sizeof(line_buf), "final FOV %.1f deg   raw %s   x%.2f",
                      static_cast<double>(snap.final_fov), raw_text,
                      static_cast<double>(fov.effective_scale(settings.fov_delta_for(look.context()))));
        diag[diag_count++] = line_buf;
        std::snprintf(line_buf, sizeof(line_buf), "FOV store %s   log vise.log",
                      fov.installed() ? "hooked" : "off");
        diag[diag_count++] = line_buf;
        std::snprintf(line_buf, sizeof(line_buf), "%s: tap = view   hold = this menu",
                      settings.key_name().c_str());
        diag[diag_count++] = line_buf;
    }
    for (std::size_t i = 0; i < diag_count; ++i) {
        text(x + kPadX + 12.0f, dy + 9.0f + static_cast<float>(i) * 19.0f, diag[i], 14.0f,
             i == 0 ? kSecond : kMuted);
    }

    const float fy = y + kHeight - 32.0f;
    if (sub)
        text(x + kEdge, fy, "Up/Down Move   Left/Right Change   PgUp/PgDn Mode   Enter Reset   Backspace Back",
             13.0f, kMuted);
    else
        text(x + kEdge, fy, "Up/Down Move   Left/Right Change   Enter Do   Esc Close", 13.0f,
             kMuted);
}

} // namespace fp
