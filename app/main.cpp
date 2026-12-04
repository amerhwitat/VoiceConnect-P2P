#include <GLFW/glfw3.h>
#include <cstdio>
#include <string>
#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#include "engine.h"
#include "util.h"
int main(){
 if(!glfwInit())return 2;glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
 glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT,GL_TRUE);
#endif
 GLFWwindow*w=glfwCreateWindow(1360,860,"VoiceConnect P2P",nullptr,nullptr);if(!w){glfwTerminate();return 3;}glfwMakeContextCurrent(w);glfwSwapInterval(1);
 IMGUI_CHECKVERSION();ImGui::CreateContext();ImGui::GetIO().ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;ImGui::StyleColorsDark();auto&st=ImGui::GetStyle();st.WindowRounding=9;st.FrameRounding=6;st.WindowPadding=ImVec2(16,14);st.Colors[ImGuiCol_WindowBg]=ImVec4(.025f,.045f,.075f,1);st.Colors[ImGuiCol_Button]=ImVec4(.08f,.32f,.45f,1);st.Colors[ImGuiCol_ButtonHovered]=ImVec4(.12f,.45f,.60f,1);
 if(!ImGui_ImplGlfw_InitForOpenGL(w,true)||!ImGui_ImplOpenGL3_Init("#version 330"))return 4;
 vc::Engine e;std::string err;bool ok=e.init(&err);if(ok)e.startServices();char nick[96]="",guid[64]="",cn[96]="",ip[128]="",msg[1024]="",room[96]="Open Room",status[256]="";if(ok&&e.store().activeAccount())std::snprintf(nick,sizeof(nick),"%s",e.store().activeAccount()->nickname.c_str());int vp=43000,dp=43100,lp=43110;if(ok){auto s=e.settings();vp=s.voice_port;dp=s.discovery_port;lp=s.lobby_port;}
 while(!glfwWindowShouldClose(w)){glfwPollEvents();ImGui_ImplOpenGL3_NewFrame();ImGui_ImplGlfw_NewFrame();ImGui::NewFrame();auto*v=ImGui::GetMainViewport();ImGui::SetNextWindowPos(v->WorkPos);ImGui::SetNextWindowSize(v->WorkSize);ImGui::Begin("VoiceConnect Workspace",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize);
 ImGui::TextColored(ImVec4(.35f,.82f,.98f,1),"VOICECONNECT  /  P2P");ImGui::SameLine();ImGui::TextDisabled("Private communications");ImGui::Separator();
 if(!ok)ImGui::TextWrapped("Engine initialization failed: %s",err.c_str());else{
 auto stats=e.stats();ImGui::Text("Network: %s   |   Online peers: %d   |   Rooms: %d",stats.conn_state.c_str(),stats.peers_online,stats.lobbies);ImGui::SameLine();if(ImGui::Button("Discover now"))e.discoverNow();
 ImGui::Columns(2,"layout");ImGui::SetColumnWidth(0,370);
 ImGui::BeginChild("account",ImVec2(0,150),true);ImGui::Text("ACCOUNT");if(auto*a=e.store().activeAccount())ImGui::TextWrapped("GUID: %s",a->guid.c_str());ImGui::InputText("Nickname",nick,sizeof(nick));if(ImGui::Button("Save profile")){if(auto*a=e.store().activeAccount()){a->nickname=vc::trim(nick);e.store().saveAccounts();std::snprintf(status,sizeof(status),"Profile saved locally.");}}ImGui::EndChild();
 ImGui::BeginChild("ports",ImVec2(0,150),true);ImGui::Text("NETWORK PORTS");ImGui::InputInt("Voice UDP",&vp);ImGui::InputInt("Discovery UDP",&dp);ImGui::InputInt("Lobby UDP",&lp);if(ImGui::Button("Apply ports")){if(vp<1||vp>65535||dp<1||dp>65535||lp<1||lp>65535)std::snprintf(status,sizeof(status),"Ports must be 1–65535.");else{auto s=e.settings();s.voice_port=vp;s.discovery_port=dp;s.presence_port=dp;s.lobby_port=lp;e.applySettings(s);e.restartServices();std::snprintf(status,sizeof(status),"Ports saved; network restarted.");}}ImGui::EndChild();
 ImGui::BeginChild("contacts",ImVec2(0,0),true);ImGui::Text("KNOWN CONTACTS");ImGui::InputText("Contact GUID",guid,sizeof(guid));ImGui::InputText("Nickname##c",cn,sizeof(cn));ImGui::InputText("IP or host:port",ip,sizeof(ip));if(ImGui::Button("Add contact")){vc::Contact c;c.guid=vc::trim(guid);c.nickname=vc::trim(cn);c.ip=vc::trim(ip);if(c.guid.size()!=36)std::snprintf(status,sizeof(status),"Enter a canonical 36-character GUID.");else{e.store().upsertContact(c);if(!c.ip.empty())e.addKnownPeer(c.ip);std::snprintf(status,sizeof(status),"Contact saved.");guid[0]=cn[0]=ip[0]=0;}}for(const auto&c:e.store().contacts){ImGui::PushID(c.guid.c_str());ImGui::Text("%s  %.8s",c.nickname.c_str(),c.guid.c_str());ImGui::SameLine();if(ImGui::SmallButton("Remove"))e.store().removeContact(c.guid);ImGui::PopID();}ImGui::EndChild();
 ImGui::NextColumn();ImGui::BeginChild("rooms",ImVec2(0,180),true);ImGui::Text("LOBBIES");ImGui::InputText("Room name",room,sizeof(room));ImGui::SameLine();if(ImGui::Button("Host room")){if(e.hostLobby(vc::trim(room),8,true))std::snprintf(status,sizeof(status),"Room hosted.");else std::snprintf(status,sizeof(status),"Unable to host room; inspect port/log status.");}for(const auto&l:e.lobbies()){ImGui::PushID((int)l.id);ImGui::Text("%s (%d/%d)",l.name.c_str(),l.members,l.max_members);ImGui::SameLine();if(ImGui::SmallButton("Join"))e.joinLobby(l.id);ImGui::PopID();}if(ImGui::Button("Leave room"))e.leaveLobby();ImGui::EndChild();
 ImGui::BeginChild("peers",ImVec2(0,230),true);ImGui::Text("DISCOVERED PEERS");for(const auto&p:e.peers()){ImGui::PushID(p.guid.c_str());ImGui::Text("%s  %s:%u",p.nickname.c_str(),p.ip.c_str(),p.voice_port);ImGui::SameLine();if(ImGui::SmallButton("Call")){if(e.callPeer(p.guid))std::snprintf(status,sizeof(status),"Calling %s",p.nickname.c_str());}ImGui::PopID();}if(ImGui::Button("End call"))e.endCall();ImGui::EndChild();
 ImGui::BeginChild("chat",ImVec2(0,0),true);ImGui::Text("CHAT");for(const auto&m:e.threadMessages("global")){ImGui::TextColored(m.outgoing?ImVec4(.35f,.82f,.98f,1):ImVec4(.8f,.85f,.9f,1),"%s",m.from_nick.c_str());ImGui::SameLine();ImGui::TextWrapped("%s",m.text.c_str());}ImGui::InputText("Message",msg,sizeof(msg));ImGui::SameLine();if(ImGui::Button("Send")){auto t=vc::trim(msg);if(!t.empty()){e.sendText(t,"");msg[0]=0;}}ImGui::EndChild();ImGui::Columns(1);if(status[0]){ImGui::Separator();ImGui::TextWrapped("%s",status);}
 }ImGui::End();ImGui::Render();int ww,hh;glfwGetFramebufferSize(w,&ww,&hh);glViewport(0,0,ww,hh);glClearColor(.018f,.03f,.05f,1);glClear(GL_COLOR_BUFFER_BIT);ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());glfwSwapBuffers(w);}
 if(ok)e.shutdown();ImGui_ImplOpenGL3_Shutdown();ImGui_ImplGlfw_Shutdown();ImGui::DestroyContext();glfwDestroyWindow(w);glfwTerminate();return 0;
}
