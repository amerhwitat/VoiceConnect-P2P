#include "secure_channel.h"

#include <cassert>
#include <string>
#include <vector>

int main() {
    vc::crypto::Key32 ab{}, ba{};
    for (std::size_t i = 0; i < 32; ++i) {
        ab[i] = static_cast<uint8_t>(i + 1);
        ba[i] = static_cast<uint8_t>(255 - i);
    }
    vc::crypto::SecureChannel alice(ab, ba, "peer-alice|peer-bob|session-1");
    vc::crypto::SecureChannel bob(ba, ab, "peer-alice|peer-bob|session-1");
    assert(alice.ready() && bob.ready());

    const std::string first = "encrypted hello 🌐";
    std::vector<uint8_t> firstBytes(first.begin(), first.end());
    std::string error;
    auto packet1 = alice.seal(firstBytes, &error);
    assert(!packet1.empty() && error.empty());
    std::vector<uint8_t> opened;
    assert(bob.open(packet1, opened, &error));
    assert(std::string(opened.begin(), opened.end()) == first);
    assert(!bob.open(packet1, opened, &error)); // exact replay rejected

    const std::string second = "second packet";
    std::vector<uint8_t> secondBytes(second.begin(), second.end());
    auto packet2 = alice.seal(secondBytes, &error);
    assert(bob.open(packet2, opened, &error));
    assert(std::string(opened.begin(), opened.end()) == second);
    assert(!bob.open(packet1, opened, &error)); // stale packet rejected

    auto tampered = alice.seal(firstBytes, &error);
    tampered.back() ^= 0x80;
    assert(!bob.open(tampered, opened, &error)); // authentication failure
    assert(opened.empty());

    vc::crypto::SecureChannel wrongContext(ba, ab, "different-session");
    auto contextBound = alice.seal(firstBytes, &error);
    assert(!wrongContext.open(contextBound, opened, &error));
    assert(opened.empty());
    return 0;
}
