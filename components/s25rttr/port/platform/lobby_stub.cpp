// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The lobby client that is never logged in.
#include "liblobby/LobbyClient.h"
#include "liblobby/LobbyInterface.h"
LobbyClient::LobbyClient() : recv_queue(nullptr), send_queue(nullptr), state(CS_STOPPED), isHost(false) {}
LobbyClient::~LobbyClient() {}
void LobbyClient::addListener(LobbyInterface*) {}
void LobbyClient::removeListener(LobbyInterface*) {}
void LobbyClient::run() {}
void LobbyClient::stop() {}
void LobbyClient::sendServerJoinRequest() {}
void LobbyClient::sendLeaveServer() {}
void LobbyClient::sendChat(const std::string&) {}
void LobbyClient::addServer(const std::string&, const std::string&, bool, unsigned short) {}
void LobbyClient::deleteServer() {}
void LobbyClient::updateServerNumPlayers(unsigned, unsigned) {}
bool LobbyClient::OnNMSLobbyLoginError(unsigned, const std::string&) { return false; }
bool LobbyClient::OnNMSLobbyLoginDone(unsigned, const std::string&) { return false; }
bool LobbyClient::OnNMSLobbyID(unsigned, unsigned) { return false; }
bool LobbyClient::OnNMSLobbyChat(unsigned, const std::string&, const std::string&) { return false; }
bool LobbyClient::OnNMSLobbyPing(unsigned) { return false; }
bool LobbyClient::OnNMSLobbyServerList(unsigned, const LobbyServerList&) { return false; }
bool LobbyClient::OnNMSLobbyPlayerList(unsigned, const LobbyPlayerList&, const LobbyPlayerList&) { return false; }
bool LobbyClient::OnNMSLobbyServerInfo(unsigned, const LobbyServerInfo&) { return false; }
bool LobbyClient::OnNMSLobbyServerAdd(unsigned, const LobbyServerInfo&) { return false; }
bool LobbyClient::OnNMSLobbyServerAddFailed(unsigned, const std::string&) { return false; }
bool LobbyClient::OnNMSDeadMsg(unsigned) { return false; }
