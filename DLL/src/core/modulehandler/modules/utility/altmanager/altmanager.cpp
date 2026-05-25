#include "altmanager.h"
#include "../../../../managers/alt_manager.h"
#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace {
std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return (char)std::tolower(c);
    });
    return value;
}

std::string DisplayName(const AltAccount& account) {
    return account.alias.empty() ? account.username : account.alias;
}

bool Matches(const AltAccount& account, const std::string& query) {
    if (query.empty())
        return true;
    std::string haystack = Lower(account.username + " " + account.alias + " " + AltAccountTypeName(account.type));
    return haystack.find(query) != std::string::npos;
}
}

void AltManagerModule::DrawSettings() {
    AltManager& manager = AltManager::Instance();

    static char offlineUsername[32] = "";
    static char offlineAlias[48] = "";
    static char microsoftAlias[48] = "";
    static char exportPassphrase[96] = "";
    static char search[64] = "";
    static std::string selectedId;

    std::vector<AltAccount> accounts = manager.Accounts();
    std::string activeId = manager.ActiveAccountId();
    if (!selectedId.empty()) {
        bool stillExists = std::any_of(accounts.begin(), accounts.end(), [&](const AltAccount& account) {
            return account.id == selectedId;
        });
        if (!stillExists)
            selectedId.clear();
    }

    ImGui::Text("Account list");
    ImGui::SameLine();
    ImGui::TextDisabled("%d stored", (int)accounts.size());

    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##alt_search", "Search accounts", search, sizeof(search));
    std::string query = Lower(search);

    ImGui::BeginChild("##alt_rows", ImVec2(0, 190), true);
    bool any = false;
    if (ImGui::BeginTable("##alt_table", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.48f);
        ImGui::TableSetupColumn("Username", ImGuiTableColumnFlags_WidthStretch, 0.28f);
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 72.0f);
        ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 84.0f);
        for (const AltAccount& account : accounts) {
            if (!Matches(account, query))
                continue;
            any = true;
            ImGui::PushID(account.id.c_str());
            bool selected = selectedId == account.id;
            std::string label = DisplayName(account);
            if (label.empty())
                label = account.username.empty() ? "(unnamed)" : account.username;

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (ImGui::Selectable(label.c_str(), selected, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0, 28))) {
                selectedId = account.id;
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::TextDisabled("%s", account.username.c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::TextDisabled("%s", AltAccountTypeName(account.type));
            ImGui::TableSetColumnIndex(3);
            ImGui::TextColored(account.id == activeId ? ImVec4(0.55f, 0.95f, 0.72f, 1.0f) : ImVec4(0.55f, 0.58f, 0.58f, 1.0f),
                "%s", account.id == activeId ? "ACTIVE" : AltAccountStatusName(account.status));
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (!any)
        ImGui::TextDisabled("No accounts match the current search.");
    ImGui::EndChild();

    bool hasSelection = !selectedId.empty();
    ImGui::BeginDisabled(!hasSelection);
    if (ImGui::Button("Switch", ImVec2(88, 28)))
        manager.Switch(selectedId);
    ImGui::SameLine();
    if (ImGui::Button("Remove", ImVec2(88, 28))) {
        manager.Remove(selectedId);
        selectedId.clear();
    }
    ImGui::EndDisabled();
    ImGui::Separator();
    ImGui::Text("Portable .alts");
    ImGui::SetNextItemWidth(210.0f);
    ImGui::InputTextWithHint("##alt_export_passphrase", "Export passphrase", exportPassphrase,
        sizeof(exportPassphrase), ImGuiInputTextFlags_Password);
    ImGui::SameLine();
    if (ImGui::Button("Import", ImVec2(88, 28)))
        manager.ImportFromDefaultExport(exportPassphrase);
    ImGui::SameLine();
    if (ImGui::Button("Export", ImVec2(88, 28)))
        manager.ExportToDefaultExport(exportPassphrase);

    ImGui::Separator();
    ImGui::Text("Add offline");
    ImGui::SetNextItemWidth(160.0f);
    ImGui::InputTextWithHint("##offline_username", "Username", offlineUsername, sizeof(offlineUsername));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160.0f);
    ImGui::InputTextWithHint("##offline_alias", "Alias", offlineAlias, sizeof(offlineAlias));
    ImGui::SameLine();
    if (ImGui::Button("Add Offline", ImVec2(108, 28))) {
        if (manager.AddOffline(offlineUsername, offlineAlias)) {
            offlineUsername[0] = '\0';
            offlineAlias[0] = '\0';
        }
    }

    ImGui::Separator();
    ImGui::Text("Microsoft");
    ImGui::SetNextItemWidth(210.0f);
    ImGui::InputTextWithHint("##microsoft_alias", "Optional alias", microsoftAlias, sizeof(microsoftAlias));
    ImGui::SameLine();
    ImGui::BeginDisabled(manager.AuthInProgress());
    if (ImGui::Button(manager.AuthInProgress() ? "Waiting..." : "Sign In", ImVec2(96, 28)))
        manager.BeginMicrosoftLogin(microsoftAlias);
    ImGui::EndDisabled();

    ImGui::Separator();
    std::string status = manager.StatusMessage();
    ImGui::TextWrapped("%s", status.c_str());
    ImGui::TextDisabled("Store: %%APPDATA%%\\MeshClient\\alt-accounts.alts");
    ImGui::TextDisabled("Import/export: %%APPDATA%%\\MeshClient\\alt-export.alts");
}
