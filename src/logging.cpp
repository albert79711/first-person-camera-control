#include "logging.hpp"

#include <atomic>
#include <cstdio>
#include <string>

namespace fp::logging {
namespace {

const vise_host_api_v1* g_log_host = nullptr;
constexpr unsigned kMaxLines = 20000u;
constexpr const char* kLogPrefix = "first-person-camera-control: ";
std::atomic<unsigned> g_lines{0u};

} // namespace

void set_host(const vise_host_api_v1* host) noexcept
{
    g_log_host = host;
    g_lines.store(0u, std::memory_order_relaxed);
}

void write(vise_log_level_t level, std::string_view message) noexcept
{
    if (g_log_host == nullptr)
        return;
    if (g_lines.fetch_add(1u, std::memory_order_relaxed) >= kMaxLines)
        return;
    std::string line(kLogPrefix);
    line.append(message.data(), message.size());
    ::vise::Host(g_log_host).log(level, line);
}

void writef(vise_log_level_t level, const char* format, ...) noexcept
{
    if (format == nullptr)
        return;
    char buffer[1024];
    va_list args;
    va_start(args, format);
    const int written = std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (written <= 0)
        return;
    const std::size_t length =
        static_cast<std::size_t>(written) < sizeof(buffer) ? static_cast<std::size_t>(written)
                                                           : sizeof(buffer) - 1u;
    write(level, std::string_view(buffer, length));
}

} // namespace fp::logging
