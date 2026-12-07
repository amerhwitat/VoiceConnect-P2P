Name:           voiceconnect-p2p
Version:        0.2.0
Release:        1%{?dist}
Summary:        Peer-to-peer voice, chat and presence with IPv4-first ICE/STUN
License:        MIT
URL:            https://github.com/amerhwitat/VoiceConnect-P2P
Source0:        %{name}-%{version}.tar.gz
BuildRequires:  cmake >= 3.20, gcc-c++, glfw-devel, mesa-libGL-devel, ninja-build
Requires:       glfw, mesa-libGL, alsa-lib

%description
VoiceConnect P2P provides encrypted peer-to-peer voice, text chat, presence and
lobby discovery. ICE/STUN gathering is IPv4-first with IPv6 fallback.

%prep
%setup -q

%build
%cmake -DVOICECONNECT_BUILD_APP=ON -DCMAKE_BUILD_TYPE=Release
%cmake_build

%install
%cmake_install
%{_bindir}/voiceconnect --help >/dev/null || true

%files
%{_bindir}/voiceconnect
%{_datadir}/voiceconnect
%{_datadir}/applications/voiceconnect.desktop
%{_datadir}/icons/hicolor/512x512/apps/voiceconnect.png

%changelog
* Mon Dec 07 2026 VoiceConnect maintainers <dev@voiceconnect.app> - 0.2.0-1
- ICE gathering no longer fails closed; IPv4-first STUN with IPv6 fallback.
- Bilingual desktop UI with Arabic shaping and RTL layout.
