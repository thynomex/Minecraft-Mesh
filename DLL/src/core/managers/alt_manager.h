#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

enum class AltAccountType {
    Offline,
    Microsoft,
    Legacy
};

enum class AltAccountStatus {
    Offline,
    Unchecked,
    Valid,
    Invalid
};

struct AltAccount {
    std::string id;
    std::string username;
    std::string uuid;
    std::string refreshToken;
    std::string alias;
    long long lastUsed = 0;
    AltAccountType type = AltAccountType::Offline;
    AltAccountStatus status = AltAccountStatus::Offline;
};

struct AltSession {
    std::string username;
    std::string uuid;
    std::string accessToken;
    AltAccountType type = AltAccountType::Offline;
};

class AltManager {
public:
    static AltManager& Instance();

    void Load();
    bool Save();
    bool ImportFromDefaultExport(const std::string& passphrase);
    bool ExportToDefaultExport(const std::string& passphrase);

    std::vector<AltAccount> Accounts();
    std::string ActiveAccountId();
    std::string StatusMessage();
    bool AuthInProgress();

    bool AddOffline(const std::string& username, const std::string& alias);
    bool Remove(const std::string& id);
    bool Switch(const std::string& id);
    void BeginMicrosoftLogin(const std::string& alias);

private:
    AltManager();
    ~AltManager();

    AltManager(const AltManager&) = delete;
    AltManager& operator=(const AltManager&) = delete;

    void EnsureLoaded();
    void SetStatus(const std::string& message);
    bool SaveLocked();
    bool LoadFromPath(const std::string& path, const std::string& passphrase = "");
    bool SaveToPath(const std::string& path, const std::string& passphrase = "");
    bool ApplyAccountLocked(AltAccount& account);
    bool ApplySession(const AltSession& session);
    bool RefreshMicrosoftLocked(AltAccount& account, AltSession& outSession);
    void MicrosoftLoginWorker(std::string alias);

    std::mutex m_mutex;
    std::vector<AltAccount> m_accounts;
    std::string m_activeAccountId;
    std::string m_status = "Ready";
    bool m_loaded = false;
    std::atomic<bool> m_authInProgress{ false };
    std::thread m_authThread;
};

const char* AltAccountTypeName(AltAccountType type);
const char* AltAccountStatusName(AltAccountStatus status);
