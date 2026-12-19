#include "feature_registry.h"
namespace vc {
namespace {
const std::vector<FeatureDescriptor> kFeatures = {
 {FeatureId::TextChat,"text_chat","Text chat",FeatureStage::Implemented,"Peer and room text messaging is present in the shared core.",false,false,false,false},
 {FeatureId::Presence,"presence","Presence",FeatureStage::Implemented,"LAN peer presence and status exchange are present.",false,false,false,false},
 {FeatureId::LanDiscovery,"lan_discovery","LAN discovery",FeatureStage::Implemented,"Local network discovery and remembered endpoint probing are present.",false,false,false,false},
 {FeatureId::VoiceCalls,"voice_calls","Voice calls",FeatureStage::Partial,"Existing VCHM UDP call path is present; authenticated ICE media path is not integrated.",true,true,true,false},
 {FeatureId::NativeIce,"native_ice","Native ICE transport",FeatureStage::Partial,"libjuice adapter exists; authenticated signaling and Engine call-path integration remain open.",true,true,false,true},
 {FeatureId::SecureMedia,"secure_media","Secure media",FeatureStage::Blocked,"No end-to-end DTLS-SRTP media acceptance is claimed.",true,true,true,true},
 {FeatureId::VideoCalls,"video_calls","Video calls",FeatureStage::Scaffolded,"UI hooks exist; capture, encode, transport and decode pipeline are incomplete.",true,true,true,true},
 {FeatureId::ScreenSharing,"screen_sharing","Screen sharing",FeatureStage::Scaffolded,"UI hooks exist; consented capture, transport and remote rendering are incomplete.",true,true,true,true},
 {FeatureId::GroupCalls,"group_calls","Group calls",FeatureStage::Scaffolded,"Group-call state helpers exist; production multi-party media routing is incomplete.",true,true,true,true},
 {FeatureId::MobileBackgroundAudio,"mobile_background_audio","Mobile background audio",FeatureStage::Scaffolded,"Mobile targets exist; OS background modes and interruption recovery need device acceptance.",true,true,true,true},
 {FeatureId::RelayOnlyConnectivity,"relay_only","Relay-only connectivity",FeatureStage::Partial,"Relay candidate policy exists; TURN allocation and external relay acceptance remain open.",true,true,true,true},
 {FeatureId::PeerGlobe,"peer_globe","Peer globe",FeatureStage::Scaffolded,"Visualization concept; no production location-sharing implementation is enabled.",false,true,false,false}
};
}
const std::vector<FeatureDescriptor>& featureCatalog(){return kFeatures;}
const FeatureDescriptor* findFeature(FeatureId id){for(const auto& f:kFeatures)if(f.id==id)return &f;return nullptr;}
const char* toString(Platform p){switch(p){case Platform::Windows:return "windows";case Platform::Linux:return "linux";case Platform::MacOS:return "macos";case Platform::Android:return "android";case Platform::IOS:return "ios";case Platform::Browser:return "browser";}return "unknown";}
const char* toString(FeatureStage s){switch(s){case FeatureStage::Implemented:return "implemented";case FeatureStage::Partial:return "partial";case FeatureStage::Scaffolded:return "scaffolded";case FeatureStage::Blocked:return "blocked";}return "unknown";}
FeatureDecision evaluateFeature(FeatureId id,Platform,bool trusted,bool consent,bool secure,bool signaling){
 const auto* f=findFeature(id); if(!f)return {false,"Unknown feature."};
 if(f->stage==FeatureStage::Scaffolded)return {false,"Feature is scaffolded and is not operational yet."};
 if(f->stage==FeatureStage::Blocked)return {false,"Feature is blocked pending security and integration acceptance."};
 if(f->requires_trusted_peer&&!trusted)return {false,"Peer identity must be trusted before enabling this feature."};
 if(f->requires_user_consent&&!consent)return {false,"Explicit user consent is required."};
 if(f->requires_secure_transport&&!secure)return {false,"A verified secure transport is required; plaintext fallback is not allowed."};
 if(f->requires_signaling&&!signaling)return {false,"Authenticated signaling is not ready."};
 return {true,f->stage==FeatureStage::Partial?"Partially implemented; runtime acceptance is still required.":"Feature is available."};
}
} // namespace vc
