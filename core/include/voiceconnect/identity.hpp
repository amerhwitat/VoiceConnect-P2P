#pragma once
#include <string>
#include <string_view>
namespace voiceconnect {
std::string make_guid();
bool is_guid(std::string_view value) noexcept;
std::string unique_nickname(std::string_view nickname, std::string_view guid);
}
