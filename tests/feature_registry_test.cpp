#include "feature_registry.h"
#include <cassert>
#include <iostream>
int main(){using namespace vc;
 assert(featureCatalog().size()>=10); assert(findFeature(FeatureId::TextChat)); assert(!findFeature(static_cast<FeatureId>(999)));
 assert(evaluateFeature(FeatureId::TextChat,Platform::Linux).ready);
 auto a=evaluateFeature(FeatureId::VoiceCalls,Platform::Android);assert(!a.ready&&a.reason.find("trusted")!=std::string::npos);
 assert(!evaluateFeature(FeatureId::VoiceCalls,Platform::IOS,true,false,true).ready);
 assert(!evaluateFeature(FeatureId::VoiceCalls,Platform::Windows,true,true,false).ready);
 assert(evaluateFeature(FeatureId::VoiceCalls,Platform::MacOS,true,true,true).ready);
 auto video=evaluateFeature(FeatureId::VideoCalls,Platform::Android,true,true,true,true);assert(!video.ready&&video.reason.find("scaffolded")!=std::string::npos);
 assert(!evaluateFeature(FeatureId::SecureMedia,Platform::Linux,true,true,true,true).ready);
 assert(std::string(toString(Platform::IOS))=="ios");assert(std::string(toString(FeatureStage::Partial))=="partial");
 std::cout<<"feature registry and fail-closed gates passed\n";
}
