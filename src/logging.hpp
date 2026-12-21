#pragma once

#include <vise.hpp>

#include <cstdarg>
#include <string_view>

namespace fp::logging {

void set_host(const vise_host_api_v1* host) noexcept;
void write(vise_log_level_t level, std::string_view message) noexcept;
void writef(vise_log_level_t level, const char* format, ...) noexcept;

inline void info(std::string_view message) noexcept
{
    write(VISE_LOG_INFO, message);
}

inline void warn(std::string_view message) noexcept
{
    write(VISE_LOG_WARN, message);
}

inline void error(std::string_view message) noexcept
{
    write(VISE_LOG_ERROR, message);
}

} // namespace fp::logging
