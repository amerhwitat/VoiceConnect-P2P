#include "voiceconnect/identity.hpp"
#include <cassert>
#include <stdexcept>
int main() {
    const auto guid = voiceconnect::make_guid();
    assert(voiceconnect::is_guid(guid));
    assert(guid[14] == '4');
    assert(guid[19] == '8' || guid[19] == '9' || guid[19] == 'a' || guid[19] == 'b');
    assert(voiceconnect::unique_nickname("Nova", guid) == "Nova#" + guid.substr(0, 8));
    assert(voiceconnect::unique_nickname("  ", guid).rfind("User#", 0) == 0);
    assert(!voiceconnect::is_guid("not-a-guid"));
    bool rejected = false;
    try { (void)voiceconnect::unique_nickname("Nova", "bad"); }
    catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);
}
