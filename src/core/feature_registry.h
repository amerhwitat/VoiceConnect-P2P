// Cross-platform feature registry shared by desktop, Android and iOS frontends.
#pragma once
#include <string>
#include <vector>
namespace vc {
enum class Platform { Windows, Linux, MacOS, Android, IOS, Browser };
enum class FeatureId { TextChat, Presence, LanDiscovery, VoiceCalls, NativeIce, SecureMedia, VideoCalls, ScreenSharing, GroupCalls, MobileBackgroundAudio, RelayOnlyConnectivity, PeerGlobe };
enum class FeatureStage { Implemented, Partial, Scaffolded, Blocked };
struct FeatureDescriptor {
    FeatureId id; const char* key; const char* title; FeatureStage stage; const char* summary;
    bool requires_trusted_peer; bool requires_user_consent; bool requires_secure_transport; bool requires_signaling;
};
struct FeatureDecision { bool ready = false; std::string reason; };
const std::vector<FeatureDescriptor>& featureCatalog();
const FeatureDescriptor* findFeature(FeatureId id);
const char* toString(Platform platform);
const char* toString(FeatureStage stage);
FeatureDecision evaluateFeature(FeatureId id, Platform platform, bool peer_trusted = false,
    bool user_consented = false, bool secure_transport_ready = false, bool signaling_ready = false);
} // namespace vc
