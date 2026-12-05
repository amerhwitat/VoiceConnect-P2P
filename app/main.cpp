#include <GLFW/glfw3.h>
#if defined(VOICECONNECT_USE_DX11)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <d3d11.h>
#include <dxgi.h>
#include "backends/imgui_impl_dx11.h"
#else
#include "backends/imgui_impl_opengl3.h"
#endif
#include <cstdio>
#include <string>
#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "engine.h"
#include "util.h"

#if defined(VOICECONNECT_USE_DX11)
static ID3D11Device* g_device=nullptr;
static ID3D11DeviceContext* g_context=nullptr;
static IDXGISwapChain* g_swapChain=nullptr;
static ID3D11RenderTargetView* g_renderTarget=nullptr;
static bool createRenderTarget(){
 ID3D11Texture2D* backBuffer=nullptr;
 if(!g_swapChain||FAILED(g_swapChain->GetBuffer(0,IID_PPV_ARGS(&backBuffer))))return false;
 HRESULT hr=g_device->CreateRenderTargetView(backBuffer,nullptr,&g_renderTarget);backBuffer->Release();return SUCCEEDED(hr);
}
static void destroyRenderTarget(){if(g_renderTarget){g_renderTarget->Release();g_renderTarget=nullptr;}}
static bool createD3D11(HWND hwnd){
 DXGI_SWAP_CHAIN_DESC sd{};sd.BufferCount=2;sd.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;sd.BufferDesc.RefreshRate.Numerator=60;sd.BufferDesc.RefreshRate.Denominator=1;sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.OutputWindow=hwnd;sd.SampleDesc.Count=1;sd.Windowed=TRUE;sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
 D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_0};D3D_FEATURE_LEVEL obtained{};
 HRESULT hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,levels,2,D3D11_SDK_VERSION,&sd,&g_swapChain,&g_device,&obtained,&g_context);
 return SUCCEEDED(hr)&&createRenderTarget();
}
static void destroyD3D11(){destroyRenderTarget();if(g_swapChain){g_swapChain->Release();g_swapChain=nullptr;}if(g_context){g_context->Release();g_context=nullptr;}if(g_device){g_device->Release();g_device=nullptr;}}
#endif

int main(){
 if(!glfwInit())return 2;
#if defined(VOICECONNECT_USE_DX11)
 glfwWindowHint(GLFW_CLIENT_API,GLFW_NO_API);
#else
 glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
 glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT,GL_TRUE);
#endif
#endif
 GLFWwindow*w=glfwCreateWindow(1480,900,"VoiceConnect P2P",nullptr,nullptr);if(!w){glfwTerminate();return 3;}
#if !defined(VOICECONNECT_USE_DX11)
 glfwMakeContextCurrent(w);glfwSwapInterval(1);
#else
 if(!createD3D11(glfwGetWin32Window(w))){destroyD3D11();glfwDestroyWindow(w);glfwTerminate();return 4;}
#endif
 IMGUI_CHECKVERSION();ImGui::CreateContext();ImGui::GetIO().ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;ImGui::StyleColorsDark();auto&st=ImGui::GetStyle();st.WindowRounding=9;st.FrameRounding=6;st.WindowPadding=ImVec2(16,14);st.Colors[ImGuiCol_WindowBg]=ImVec4(.025f,.045f,.075f,1);st.Colors[ImGuiCol_Button]=ImVec4(.08f,.32f,.45f,1);st.Colors[ImGuiCol_ButtonHovered]=ImVec4(.12f,.45f,.60f,1);st.Colors[ImGuiCol_Header]=ImVec4(.05f,.25f,.36f,1);st.Colors[ImGuiCol_HeaderHovered]=ImVec4(.08f,.38f,.52f,1);st.Colors[ImGuiCol_CheckMark]=ImVec4(.35f,.82f,.98f,1);
#if defined(VOICECONNECT_USE_DX11)
 if(!ImGui_ImplGlfw_InitForOther(w,true)||!ImGui_ImplDX11_Init(g_device,g_context))return 5;
#else
 if(!ImGui_ImplGlfw_InitForOpenGL(w,true)||!ImGui_ImplOpenGL3_Init("#version 330"))return 5;
#endif
 vc::Engine e;std::string err;bool ok=e.init(&err);if(ok)e.startServices();char nick[96]="",guid[64]="",cn[96]="",ip[128]="",msg[1024]="",room[96]="Open Room",exchange[8192]="",bootstrap[512]="",status[256]="";if(ok&&e.store().activeAccount())std::snprintf(nick,sizeof(nick),"%s",e.store().activeAccount()->nickname.c_str());int vp=43000,dp=43100,lp=43110;bool autoDiscover=false,lanBroadcast=false,lanMulticast=false,subnetSweep=false,useBootstrap=false;if(ok){auto s=e.settings();vp=s.voice_port;dp=s.discovery_port;lp=s.lobby_port;autoDiscover=s.auto_discover;lanBroadcast=s.use_broadcast;lanMulticast=s.use_multicast;subnetSweep=s.use_subnet_sweep;useBootstrap=s.use_bootstrap;if(!s.bootstrap_servers.empty()){std::string endpoints;for(const auto&endpoint:s.bootstrap_servers){if(!endpoints.empty())endpoints+=";";endpoints+=endpoint;}std::snprintf(bootstrap,sizeof(bootstrap),"%s",endpoints.c_str());}}
 while(!glfwWindowShouldClose(w)){glfwPollEvents();
#if defined(VOICECONNECT_USE_DX11)
 int fw=0,fh=0;glfwGetFramebufferSize(w,&fw,&fh);if(fw>0&&fh>0&&g_swapChain){DXGI_SWAP_CHAIN_DESC desc{};g_swapChain->GetDesc(&desc);if(desc.BufferDesc.Width!=(UINT)fw||desc.BufferDesc.Height!=(UINT)fh){destroyRenderTarget();if(SUCCEEDED(g_swapChain->ResizeBuffers(0,(UINT)fw,(UINT)fh,DXGI_FORMAT_UNKNOWN,0)))createRenderTarget();}}
 ImGui_ImplDX11_NewFrame();
#else
 ImGui_ImplOpenGL3_NewFrame();
#endif
 ImGui_ImplGlfw_NewFrame();ImGui::NewFrame();auto*v=ImGui::GetMainViewport();ImGui::SetNextWindowPos(v->WorkPos);ImGui::SetNextWindowSize(v->WorkSize);ImGui::Begin("VoiceConnect Workspace",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize);
 ImGui::TextColored(ImVec4(.35f,.82f,.98f,1),"VOICECONNECT  /  P2P");ImGui::SameLine();ImGui::TextDisabled("Private communications");ImGui::Separator();
 if(!ok)ImGui::TextWrapped("Engine initialization failed: %s",err.c_str());else{
 auto stats=e.stats();ImGui::Text("Network: %s   |   Online peers: %d   |   Rooms: %d",stats.conn_state.c_str(),stats.peers_online,stats.lobbies);ImGui::SameLine();if(ImGui::Button("Discover now"))e.discoverNow();
 ImGui::Columns(3,"layout");
 ImGui::SetColumnWidth(0,290);
 ImGui::SetColumnWidth(1,420);
 ImGui::BeginChild("account",ImVec2(0,150),true);ImGui::Text("ACCOUNT");if(auto*a=e.store().activeAccount())ImGui::TextWrapped("GUID: %s",a->guid.c_str());ImGui::InputText("Nickname",nick,sizeof(nick));if(ImGui::Button("Save profile")){if(auto*a=e.store().activeAccount()){a->nickname=vc::trim(nick);e.store().saveAccounts();std::snprintf(status,sizeof(status),"Profile saved locally.");}}ImGui::EndChild();
 ImGui::BeginChild("contacts",ImVec2(0,0),true);ImGui::Text("KNOWN CONTACTS");ImGui::InputText("Contact GUID",guid,sizeof(guid));ImGui::InputText("Nickname##c",cn,sizeof(cn));ImGui::InputText("IP or host:port",ip,sizeof(ip));if(ImGui::Button("Add contact")){vc::Contact c;c.guid=vc::trim(guid);c.nickname=vc::trim(cn);c.ip=vc::trim(ip);if(c.guid.size()!=36)std::snprintf(status,sizeof(status),"Enter a canonical 36-character GUID.");else{e.store().upsertContact(c);if(!c.ip.empty())e.addKnownPeer(c.ip);std::snprintf(status,sizeof(status),"Contact saved.");guid[0]=cn[0]=ip[0]=0;}}std::string removeGuid;for(const auto&c:e.store().contacts){ImGui::PushID(c.guid.c_str());ImGui::Text("%s  %.8s",c.nickname.c_str(),c.guid.c_str());ImGui::SameLine();if(ImGui::SmallButton("Remove"))removeGuid=c.guid;ImGui::PopID();}if(!removeGuid.empty())e.store().removeContact(removeGuid);if(ImGui::Button("Copy contacts JSON")){auto data=e.store().exportContacts();ImGui::SetClipboardText(data.c_str());std::snprintf(status,sizeof(status),"Contacts JSON copied to clipboard.");}ImGui::InputTextMultiline("Import contacts JSON",exchange,sizeof(exchange),ImVec2(-1,90));if(ImGui::Button("Import contacts")){std::string importError;int added=e.store().importContacts(exchange,&importError);std::snprintf(status,sizeof(status),"Imported %d contacts%s%s",added,importError.empty()?"":": ",importError.c_str());}ImGui::EndChild();
 ImGui::NextColumn();
 ImGui::BeginChild("rooms",ImVec2(0,180),true);ImGui::Text("LOBBIES");ImGui::InputText("Room name",room,sizeof(room));ImGui::SameLine();if(ImGui::Button("Host room")){if(e.hostLobby(vc::trim(room),8,true))std::snprintf(status,sizeof(status),"Room hosted.");else std::snprintf(status,sizeof(status),"Unable to host room; inspect port/log status.");}for(const auto&l:e.lobbies()){ImGui::PushID((int)l.id);ImGui::Text("%s (%d/%d)",l.name.c_str(),l.members,l.max_members);ImGui::SameLine();if(ImGui::SmallButton("Join"))e.joinLobby(l.id);ImGui::PopID();}if(ImGui::Button("Leave room"))e.leaveLobby();ImGui::EndChild();
 ImGui::BeginChild("peers",ImVec2(0,230),true);ImGui::Text("DISCOVERED PEERS");if(e.stats().audio_running){if(ImGui::Button("Disable microphone / audio"))e.stopAudio();ImGui::SameLine();if(ImGui::Button(e.muted()?"Unmute":"Mute"))e.setMuted(!e.muted());}else if(ImGui::Button("Enable microphone / audio")){std::string audioError;if(!e.startAudio(&audioError))std::snprintf(status,sizeof(status),"Audio activation failed: %s",audioError.c_str());}for(const auto&p:e.peers()){ImGui::PushID(p.guid.c_str());ImGui::Text("%s  %s:%u",p.nickname.c_str(),p.ip.c_str(),p.voice_port);ImGui::SameLine();if(ImGui::SmallButton("Call")){if(e.callPeer(p.guid))std::snprintf(status,sizeof(status),"Calling %s",p.nickname.c_str());}ImGui::SameLine();if(ImGui::SmallButton("Request card"))e.requestContactCard(p.guid);ImGui::SameLine();if(ImGui::SmallButton("Share contacts"))e.sendContactsTo(p.guid);ImGui::PopID();}if(ImGui::Button("End call"))e.endCall();ImGui::EndChild();
 ImGui::NextColumn();
 ImGui::BeginChild("ports",ImVec2(0,360),true);ImGui::Text("NETWORK PORTS");ImGui::InputInt("Voice UDP",&vp);ImGui::InputInt("Discovery UDP",&dp);ImGui::InputInt("Lobby UDP",&lp);ImGui::Checkbox("Automatic discovery",&autoDiscover);ImGui::Checkbox("LAN broadcast",&lanBroadcast);ImGui::Checkbox("LAN multicast",&lanMulticast);ImGui::Checkbox("Local subnet sweep",&subnetSweep);ImGui::Checkbox("Configured bootstrap servers",&useBootstrap);ImGui::InputText("Bootstrap endpoints (host:port;...)",bootstrap,sizeof(bootstrap));if(ImGui::Button("Apply ports & discovery")){if(vp<1||vp>65535||dp<1||dp>65535||lp<1||lp>65535)std::snprintf(status,sizeof(status),"Ports must be 1–65535.");else{auto s=e.settings();s.voice_port=static_cast<uint16_t>(vp);s.discovery_port=static_cast<uint16_t>(dp);s.presence_port=s.discovery_port;s.lobby_port=static_cast<uint16_t>(lp);s.auto_discover=autoDiscover;s.use_broadcast=lanBroadcast;s.use_multicast=lanMulticast;s.use_subnet_sweep=subnetSweep;s.use_bootstrap=useBootstrap;s.bootstrap_servers.clear();for(const auto&endpoint:vc::split(bootstrap,';')){auto value=vc::trim(endpoint);if(!value.empty())s.bootstrap_servers.push_back(value);}if(useBootstrap&&s.bootstrap_servers.empty()){std::snprintf(status,sizeof(status),"Add at least one bootstrap endpoint before enabling bootstrap discovery.");useBootstrap=false;s.use_bootstrap=false;}e.applySettings(s);std::snprintf(status,sizeof(status),"Ports saved; network restarted.");}}ImGui::EndChild();
 ImGui::BeginChild("chat",ImVec2(0,0),true);ImGui::Text("CHAT");for(const auto&m:e.threadMessages("global")){ImGui::TextColored(m.outgoing?ImVec4(.35f,.82f,.98f,1):ImVec4(.8f,.85f,.9f,1),"%s",m.from_nick.c_str());ImGui::SameLine();ImGui::TextWrapped("%s",m.text.c_str());}ImGui::InputText("Message",msg,sizeof(msg));ImGui::SameLine();if(ImGui::Button("Send")){auto t=vc::trim(msg);if(!t.empty()){e.sendText(t,"");msg[0]=0;}}ImGui::EndChild();
 ImGui::BeginChild("native-media-status",ImVec2(0,150),true);
 ImGui::Text("MEDIA & NETWORK CAPABILITIES");
 ImGui::Separator();
 ImGui::TextWrapped("Native C++ client status: IPv4 UDP discovery and audio-only voice preview. Camera/video, ICE/STUN/TURN, DTLS-SRTP and IPv6 are not implemented in this renderer yet.");
 ImGui::TextColored(ImVec4(.95f,.72f,.28f,1),"Not production accepted: NAT traversal and encrypted media require the WebRTC transport milestone.");
 ImGui::TextWrapped("For camera/video calls, use the separate Electron WebRTC client: github.com/amerhwitat/test/tree/feat/voiceconnect-p2p-camera/voiceconnect-p2p");
 ImGui::EndChild();
 ImGui::Columns(1);if(status[0]){ImGui::Separator();ImGui::TextWrapped("%s",status);}
 }ImGui::End();ImGui::Render();
#if defined(VOICECONNECT_USE_DX11)
 const float clear[4]={.018f,.03f,.05f,1};g_context->OMSetRenderTargets(1,&g_renderTarget,nullptr);g_context->ClearRenderTargetView(g_renderTarget,clear);ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());g_swapChain->Present(1,0);
#else
 int ww,hh;glfwGetFramebufferSize(w,&ww,&hh);glViewport(0,0,ww,hh);glClearColor(.018f,.03f,.05f,1);glClear(GL_COLOR_BUFFER_BIT);ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());glfwSwapBuffers(w);
#endif
 }
 if(ok)e.shutdown();
#if defined(VOICECONNECT_USE_DX11)
 ImGui_ImplDX11_Shutdown();
#else
 ImGui_ImplOpenGL3_Shutdown();
#endif
 ImGui_ImplGlfw_Shutdown();ImGui::DestroyContext();
#if defined(VOICECONNECT_USE_DX11)
 destroyD3D11();
#endif
 glfwDestroyWindow(w);glfwTerminate();return 0;
}
