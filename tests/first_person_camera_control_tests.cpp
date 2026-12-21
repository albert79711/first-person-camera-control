#include <first_person/math.hpp>
#include <first_person/settings_codec.hpp>

#include "fov.hpp"
#include "look.hpp"
#include "menu.hpp"
#include "settings.hpp"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {

int g_failures = 0;

void check(bool condition, const char* what)
{
    if (!condition) {
        std::cerr << "FAIL: " << what << '\n';
        ++g_failures;
    }
}

bool close(float a, float b, float eps = 1e-4f)
{
    return std::fabs(a - b) <= eps;
}

bool close_vec(fp::Vec3 a, fp::Vec3 b, float eps = 1e-5f)
{
    return close(a.x, b.x, eps) && close(a.y, b.y, eps) && close(a.z, b.z, eps);
}

void test_math()
{
    check(close(fp::widen_fov(54.0f, 1.0f), 54.0f), "widen identity");
    const float narrow = fp::widen_fov(30.0f, 1.5f) / 30.0f;
    const float wide = fp::widen_fov(80.0f, 1.5f) / 80.0f;
    check(narrow > wide, "tangent widening is even");
    check(std::isfinite(fp::widen_fov(54.0f, 1.6f)) && fp::widen_fov(54.0f, 1.6f) < 170.0f,
          "widen stays away from pole");

    check(close(fp::horizon_weight(0.0f), 1.0f), "horizon weight level");
    check(close(fp::horizon_weight(35.0f), 0.0f), "horizon weight 35");
    check(close(fp::horizon_weight(-40.0f), 0.0f), "horizon weight -40");

    const fp::Vec3 body{0.0f, 1.0f, 0.0f};
    check(close_vec(fp::swing_offset(body, body, 0.1f), {0.0f, 0.0f, 0.0f}),
          "swing zero along body");
    check(close_vec(fp::swing_offset(body, {1.0f, 0.0f, 0.0f}, 0.1f),
                    {0.1f, -0.1f, 0.0f}),
          "swing right");
    check(close_vec(fp::swing_offset(body, {-1.0f, 0.0f, 0.0f}, 0.1f),
                    {-0.1f, -0.1f, 0.0f}),
          "swing left");
    check(close_vec(fp::swing_offset(body, {0.0f, -1.0f, 0.0f}, 0.1f),
                    {0.0f, -0.2f, 0.0f}),
          "swing back");
    check(fp::joaat("skel_head") == 0x34C53E77u, "joaat skel_head");
}

void test_packed_position()
{
    const std::array<std::uint8_t, 16> raw = {
        0x93, 0xA7, 0x18, 0xC0, 0x3C, 0x39, 0x56, 0x41,
        0xC3, 0xDE, 0xAE, 0x40, 0xDE, 0xFF, 0x16, 0x00,
    };
    const auto pos = fp::decode_position(raw);
    check(pos.has_value(), "decode packed position");
    if (pos) {
        check(close(pos->x, -1090.385f, 0.001f), "decode packed x");
        check(close(pos->y, 717.389f, 0.001f), "decode packed y");
        check(close(pos->z, 5.465f, 0.001f), "decode packed z");
        const auto encoded = fp::encode_position(*pos);
        check(encoded.has_value(), "encode packed position");
        if (encoded) {
            const std::int16_t cx =
                static_cast<std::int16_t>((*encoded)[12] | ((*encoded)[13] << 8));
            const std::int16_t cy =
                static_cast<std::int16_t>((*encoded)[14] | ((*encoded)[15] << 8));
            check(cx == -34 && cy == 22, "negative packed cells");
            const auto again = fp::decode_position(*encoded);
            check(again && close(again->x, pos->x, 0.001f) &&
                      close(again->y, pos->y, 0.001f) && close(again->z, pos->z, 0.001f),
                  "packed position roundtrip");
        }
    }
}

void test_key_and_codec()
{
    using namespace fp::ini;
    auto key = parse_key("F3");
    check(key && key->vk == 0x72 && key->name == "F3", "parse F3");
    key = parse_key("vk_f4");
    check(key && key->vk == 0x73 && key->name == "F4", "parse vk_f4");
    key = parse_key("Insert");
    check(key && key->vk == 0x2D && key->name == "Insert", "parse Insert");
    key = parse_key("0x78");
    check(key && key->vk == 0x78 && key->name == "0x78", "parse hex key");
    check(!parse_key("117").has_value(), "decimal multi-digit is not a key");
    check(!parse_key("0xFF").has_value(), "0xFF rejected");
    check(reserved_key(0x26) && reserved_key(0x0D) && reserved_key(0x1B), "reserved keys");
    check(!reserved_key(0x72), "F3 not reserved");

    check(parse_bool("ON") == true && parse_bool("0") == false && !parse_bool("maybe"),
          "parse bool");
    check(close(parse_fov("150").value_or(0), 1.5f), "parse percentage fov");
    check(close(parse_fov("1.25").value_or(0), 1.25f), "parse multiplier fov");
    check(!parse_float("nan").has_value(), "parse float rejects nan");

    const std::string templ(fp::ini::template_text());
    check(find_value(templ, "key") == std::optional<std::string_view>("F3"), "template key");
    check(find_value(templ, "head_leniency_vehicle").has_value(), "template leniency");

    const std::string custom =
        "; comment key=F9\nkey=F8\nfov=1.25\n# fov=9\n";
    const std::string replaced = replace_or_append(custom, "fov", "fov=1.35");
    check(find_value(replaced, "fov") == std::optional<std::string_view>("1.35"),
          "replace option");
    check(replaced.find("; comment key=F9") != std::string::npos, "preserve comment");
    check(find_value(replaced, "key") == std::optional<std::string_view>("F8"),
          "preserve custom key");
    const std::string appended = replace_or_append(custom, "probe", "probe=on");
    check(find_value(appended, "probe") == std::optional<std::string_view>("on"),
          "append missing option");
}

void test_look_and_fov()
{
    fp::Settings settings;
    check(close(settings.look_foot_down(), 80.0f) && close(settings.look_foot_up(), 85.0f),
          "default foot look");
    check(close(settings.look_vehicle_down(), 28.6f) &&
              close(settings.look_vehicle_up(), 45.8f),
          "default vehicle look");
    const float down = fp::kPi / 2.0f;
    check(close(fp::Look::scaled_down(down, std::nullopt, settings), down), "no context passthrough");
    check(close(fp::Look::scaled_down(80.0f * fp::kPi / 180.0f, false, settings),
                80.0f * fp::kPi / 180.0f),
          "default foot scale");
    check(close(fp::Look::scaled_down(-85.0f * fp::kPi / 180.0f, false, settings),
                -85.0f * fp::kPi / 180.0f),
          "default foot up scale");

    fp::Fov fov;
    check(close(fov.set_scale(9.0f), 2.0f) && close(fov.set_scale(0.0f), 1.0f),
          "fov clamp");
    fov.set_scale(1.0f);
    check(close(fov.add_scale(0.05f), 1.05f), "fov add step");
    fov.set_scale(1.0f);
    check(close(fov.add_scale(0.03f), 1.05f), "fov add stays on grid");
    fov.set_scale(1.35f);
    fov.set_active(true);
    fov.tick(1u);
    const float in = 54.0f;
    const float out = fov.filter(in, 0x1000u, 0x1000u, 1.35f);
    check(out > in && std::isfinite(out), "fov filter widens final frame");
    check(close(fov.filter(out, 0x1000u, 0x1000u, 1.35f), out, 1e-5f),
          "recent output is not widened again");
    check(close(fov.filter(in, 0x2000u, 0x1000u, 1.35f), in), "other frame untouched");
    fov.set_active(false);
    check(close(fov.filter(in, 0x1000u, 0x1000u, 1.35f), in), "inactive fov untouched");
}

void test_settings_roundtrip()
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "first_person_camera_control_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    const auto path = dir / "first-person-camera-control.ini";
    {
        fp::Settings settings;
        settings.set_path(path);
        check(settings.load(), "settings load fresh");
        check(fs::exists(path), "ini written");
        check(settings.toggle_key() == 0x72 && settings.key_name() == "F3", "default key");
        check(close(settings.initial_fov(), 1.0f), "default initial fov");
        settings.save_head_follow(true);
        check(close(settings.add_head_forward(0.02f), 0.20f), "add head forward");
        settings.save_probe(true);
        settings.add_fov_delta(true, 0.15f);
        check(close(settings.fov_delta(true), 0.15f), "vehicle fov delta");
    }
    {
        fp::Settings settings;
        settings.set_path(path);
        check(settings.load(), "settings reload");
        check(settings.head_follow(), "head follow persisted");
        check(close(settings.head_forward(), 0.20f), "head forward persisted");
        check(settings.probe(), "probe persisted");
        check(close(settings.fov_delta(true), 0.15f), "delta persisted");
    }
    {
        std::ofstream out(path, std::ios::trunc);
        out << "key=F8\nfov=1.50\n";
    }
    {
        fp::Settings settings;
        settings.set_path(path);
        check(settings.load(), "settings load old file");
        check(settings.toggle_key() == 0x77 && settings.key_name() == "F8", "custom key loaded");
        check(close(settings.initial_fov(), 1.5f), "custom fov loaded");
        const std::string text = [&] {
            std::ifstream in(path);
            return std::string(std::istreambuf_iterator<char>(in), {});
        }();
        check(fp::ini::find_value(text, "head_swing_vehicle").has_value(),
              "old file gained missing option");
        check(fp::ini::find_value(text, "key") == std::optional<std::string_view>("F8"),
              "old file kept custom key");
    }
    fs::remove_all(dir, ec);
}

void test_settings_path_and_migration()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / "first_person_camera_control_path_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    {
        std::ofstream legacy(root / "first-person.ini", std::ios::trunc);
        legacy << "key=F8\nfov=1.25\n";
    }
    const auto path = fp::prepare_settings_path(root);
    check(path == root / "first-person-camera-control" / "first-person-camera-control.ini",
          "settings path follows plugin folder convention");
    check(fs::is_regular_file(path), "legacy settings migrated to new folder");
    fp::Settings settings;
    settings.set_path(path);
    check(settings.load(), "migrated settings load");
    check(settings.toggle_key() == 0x77 && close(settings.initial_fov(), 1.25f),
          "migrated settings values preserved");
    // A second call must not overwrite the new file with the legacy one.
    settings.save_head_follow(true);
    const auto again = fp::prepare_settings_path(root);
    check(again == path, "settings path stable");
    fp::Settings reloaded;
    reloaded.set_path(again);
    check(reloaded.load() && reloaded.head_follow(), "new settings kept after migration");
    fs::remove_all(root, ec);
}

void test_menu_actions()
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "first_person_camera_control_menu_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    fp::Settings settings;
    settings.set_path(dir / "first-person-camera-control.ini");
    check(settings.load(), "menu settings load");
    fp::Fov fov;
    fp::Menu menu;
    std::atomic<bool> first_person{false};

    menu.open();
    check(menu.is_open(), "menu open");
    // Row 0: First person; Right sets ON, Enter toggles OFF.
    menu.process_key(0x27, true, false, settings, fov, first_person, nullptr, nullptr);
    check(first_person.load(), "menu first person on");
    menu.process_key(0x0D, true, false, settings, fov, first_person, nullptr, nullptr);
    check(!first_person.load(), "menu first person toggle off");
    // Row 1: Field of view; Right adds 0.05; Enter resets to 1.00.
    menu.process_key(0x28, true, false, settings, fov, first_person, nullptr, nullptr);
    menu.process_key(0x27, true, false, settings, fov, first_person, nullptr, nullptr);
    check(close(fov.scale(), 1.05f), "menu fov step");
    menu.process_key(0x0D, true, false, settings, fov, first_person, nullptr, nullptr);
    check(close(fov.scale(), 1.0f), "menu fov reset");
    // Move to Camera modes (row 5), open it, change on-foot look down, go back, close.
    for (int i = 0; i < 4; ++i)
        menu.process_key(0x28, true, false, settings, fov, first_person, nullptr, nullptr);
    menu.process_key(0x0D, true, false, settings, fov, first_person, nullptr, nullptr);
    menu.process_key(0x28, true, false, settings, fov, first_person, nullptr, nullptr);
    menu.process_key(0x27, true, false, settings, fov, first_person, nullptr, nullptr);
    check(close(settings.look_foot_down(), 85.0f), "menu foot look down step");
    menu.process_key(0x0D, true, false, settings, fov, first_person, nullptr, nullptr);
    check(close(settings.look_foot_down(), 80.0f), "menu foot look down reset");
    menu.process_key(0x08, true, false, settings, fov, first_person, nullptr, nullptr);
    menu.process_key(0x1B, true, false, settings, fov, first_person, nullptr, nullptr);
    check(!menu.is_open(), "menu escape closes");
    fs::remove_all(dir, ec);
}

} // namespace

int main()
{
    test_math();
    test_packed_position();
    test_key_and_codec();
    test_look_and_fov();
    test_settings_roundtrip();
    test_settings_path_and_migration();
    test_menu_actions();
    if (g_failures != 0) {
        std::cerr << g_failures << " test(s) failed\n";
        return 1;
    }
    std::cout << "first-person-camera-control tests passed\n";
    return 0;
}
