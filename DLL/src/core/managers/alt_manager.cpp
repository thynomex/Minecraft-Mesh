#define WIN32_LEAN_AND_MEAN
#include "alt_manager.h"
#include "../java/java.h"
#include "../rendering/notification_manager.h"
#include "../sdk/mapping_resolver.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include "../utilities/logger.h"
#include "json.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <Windows.h>
#include <Wincrypt.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <ShlObj.h>
#include <winhttp.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <random>
#include <sstream>

using json = nlohmann::json;

namespace {
constexpr const char* kStoreFileName = "alt-accounts.alts";
constexpr const char* kExportFileName = "alt-export.alts";
constexpr const char* kClientId = "00000000402b5328";

std::string Trim(std::string value) {
    while (!value.empty() && std::isspace((unsigned char)value.front()))
        value.erase(value.begin());
    while (!value.empty() && std::isspace((unsigned char)value.back()))
        value.pop_back();
    return value;
}

std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return (char)std::tolower(c);
    });
    return value;
}

std::wstring Wide(const std::string& value) {
    if (value.empty()) return L"";
    int count = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, nullptr, 0);
    if (count <= 0) return L"";
    std::wstring out((size_t)count - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, &out[0], count);
    return out;
}

std::string MeshDir() {
    char appData[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, appData))) {
        std::string dir = std::string(appData) + "\\MeshClient";
        CreateDirectoryA(dir.c_str(), nullptr);
        return dir;
    }
    CreateDirectoryA(".\\MeshClient", nullptr);
    return ".\\MeshClient";
}

std::string StorePath() {
    return MeshDir() + "\\" + kStoreFileName;
}

std::string ExportPath() {
    return MeshDir() + "\\" + kExportFileName;
}

std::string NewId() {
    unsigned char bytes[16] = {};
    if (BCryptGenRandom(nullptr, bytes, sizeof(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        std::mt19937_64 rng((unsigned long long)GetTickCount64());
        for (unsigned char& byte : bytes)
            byte = (unsigned char)(rng() & 0xFF);
    }
    bytes[6] = (bytes[6] & 0x0f) | 0x40;
    bytes[8] = (bytes[8] & 0x3f) | 0x80;
    char buffer[64] = {};
    sprintf_s(buffer, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7],
        bytes[8], bytes[9], bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]);
    return buffer;
}

long long NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string OfflineUuid(const std::string& username) {
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    BYTE digest[16] = {};
    DWORD digestLen = sizeof(digest);
    std::string seed = "OfflinePlayer:" + username;

    if (CryptAcquireContextA(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT) &&
        CryptCreateHash(provider, CALG_MD5, 0, 0, &hash)) {
        CryptHashData(hash, (const BYTE*)seed.data(), (DWORD)seed.size(), 0);
        CryptGetHashParam(hash, HP_HASHVAL, digest, &digestLen, 0);
    }
    if (hash) CryptDestroyHash(hash);
    if (provider) CryptReleaseContext(provider, 0);

    digest[6] = (digest[6] & 0x0f) | 0x30;
    digest[8] = (digest[8] & 0x3f) | 0x80;

    char out[37] = {};
    sprintf_s(out, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        digest[0], digest[1], digest[2], digest[3], digest[4], digest[5], digest[6], digest[7],
        digest[8], digest[9], digest[10], digest[11], digest[12], digest[13], digest[14], digest[15]);
    return out;
}

static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string Base64Encode(const std::vector<unsigned char>& data) {
    std::string out;
    int val = 0;
    int bits = -6;
    for (unsigned char c : data) {
        val = (val << 8) + c;
        bits += 8;
        while (bits >= 0) {
            out.push_back(kB64[(val >> bits) & 0x3F]);
            bits -= 6;
        }
    }
    if (bits > -6)
        out.push_back(kB64[((val << 8) >> (bits + 8)) & 0x3F]);
    while (out.size() % 4)
        out.push_back('=');
    return out;
}

std::vector<unsigned char> Base64Decode(const std::string& text) {
    std::vector<int> table(256, -1);
    for (int i = 0; i < 64; ++i)
        table[(unsigned char)kB64[i]] = i;
    std::vector<unsigned char> out;
    int val = 0;
    int bits = -8;
    for (unsigned char c : text) {
        if (table[c] == -1) break;
        val = (val << 6) + table[c];
        bits += 6;
        if (bits >= 0) {
            out.push_back((unsigned char)((val >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

bool Sha256(const std::string& input, std::vector<unsigned char>& out) {
    out.assign(32, 0);
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    DWORD done = 0;
    bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
              BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0 &&
              BCryptHashData(hash, (PUCHAR)input.data(), (ULONG)input.size(), 0) == 0 &&
              BCryptFinishHash(hash, out.data(), (ULONG)out.size(), 0) == 0;
    (void)done;
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

std::string MachineFingerprint() {
    char user[256] = {};
    char computer[256] = {};
    DWORD userLen = sizeof(user);
    DWORD computerLen = sizeof(computer);
    GetUserNameA(user, &userLen);
    GetComputerNameA(computer, &computerLen);

    DWORD serial = 0;
    GetVolumeInformationA("C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0);
    return std::string("MeshAltStore|") + user + "|" + computer + "|" + std::to_string(serial);
}

bool AesCrypt(bool encrypt, const std::vector<unsigned char>& input, const std::vector<unsigned char>& key,
              const std::vector<unsigned char>& iv, std::vector<unsigned char>& output) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE hkey = nullptr;
    DWORD objLen = 0;
    DWORD dataLen = 0;
    DWORD outLen = 0;
    std::vector<unsigned char> keyObj;
    std::vector<unsigned char> ivCopy = iv;

    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0)
        return false;
    bool ok = BCryptSetProperty(alg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_CBC,
        (ULONG)sizeof(BCRYPT_CHAIN_MODE_CBC), 0) == 0 &&
        BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &dataLen, 0) == 0;
    if (ok) {
        keyObj.assign(objLen, 0);
        ok = BCryptGenerateSymmetricKey(alg, &hkey, keyObj.data(), objLen, (PUCHAR)key.data(), (ULONG)key.size(), 0) == 0;
    }
    if (ok) {
        NTSTATUS sizeStatus = encrypt
            ? BCryptEncrypt(hkey, (PUCHAR)input.data(), (ULONG)input.size(), nullptr, ivCopy.data(), (ULONG)ivCopy.size(),
                nullptr, 0, &outLen, BCRYPT_BLOCK_PADDING)
            : BCryptDecrypt(hkey, (PUCHAR)input.data(), (ULONG)input.size(), nullptr, ivCopy.data(), (ULONG)ivCopy.size(),
                nullptr, 0, &outLen, BCRYPT_BLOCK_PADDING);
        ok = sizeStatus == 0;
    }
    if (ok) {
        output.assign(outLen, 0);
        ivCopy = iv;
        NTSTATUS cryptStatus = encrypt
            ? BCryptEncrypt(hkey, (PUCHAR)input.data(), (ULONG)input.size(), nullptr, ivCopy.data(), (ULONG)ivCopy.size(),
                output.data(), outLen, &outLen, BCRYPT_BLOCK_PADDING)
            : BCryptDecrypt(hkey, (PUCHAR)input.data(), (ULONG)input.size(), nullptr, ivCopy.data(), (ULONG)ivCopy.size(),
                output.data(), outLen, &outLen, BCRYPT_BLOCK_PADDING);
        ok = cryptStatus == 0;
        if (ok) output.resize(outLen);
    }
    if (hkey) BCryptDestroyKey(hkey);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

bool BuildAesKey(const std::string& keyMaterial, const std::vector<unsigned char>& salt, std::vector<unsigned char>& key) {
    std::string material = keyMaterial;
    material.append("|");
    material.append((const char*)salt.data(), salt.size());
    return Sha256(material, key);
}

bool EncryptText(const std::string& plain, json& outRoot, const std::string& keyMaterial, const char* kdfName) {
    std::vector<unsigned char> key;
    std::vector<unsigned char> iv(16, 0);
    std::vector<unsigned char> salt(16, 0);
    if (BCryptGenRandom(nullptr, salt.data(), (ULONG)salt.size(), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        return false;
    if (!BuildAesKey(keyMaterial, salt, key))
        return false;
    if (BCryptGenRandom(nullptr, iv.data(), (ULONG)iv.size(), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        return false;
    std::vector<unsigned char> input(plain.begin(), plain.end());
    std::vector<unsigned char> cipher;
    if (!AesCrypt(true, input, key, iv, cipher))
        return false;
    outRoot = {
        {"version", 1},
        {"cipher", "aes-256-cbc"},
        {"kdf", kdfName},
        {"salt", Base64Encode(salt)},
        {"iv", Base64Encode(iv)},
        {"payload", Base64Encode(cipher)}
    };
    return true;
}

bool DecryptText(const json& root, const std::string& keyMaterial, std::string& plain) {
    if (!root.is_object() || root.value("cipher", "") != "aes-256-cbc")
        return false;
    std::vector<unsigned char> key;
    std::vector<unsigned char> salt = Base64Decode(root.value("salt", ""));
    std::vector<unsigned char> iv = Base64Decode(root.value("iv", ""));
    std::vector<unsigned char> cipher = Base64Decode(root.value("payload", ""));
    if (iv.size() != 16 || cipher.empty())
        return false;

    if (salt.empty()) {
        if (Sha256(keyMaterial, key)) {
            std::vector<unsigned char> legacyDecoded;
            if (AesCrypt(false, cipher, key, iv, legacyDecoded)) {
                plain.assign(legacyDecoded.begin(), legacyDecoded.end());
                return true;
            }
        }
        salt.assign(16, 0);
    }
    if (!BuildAesKey(keyMaterial, salt, key))
        return false;
    std::vector<unsigned char> decoded;
    if (!AesCrypt(false, cipher, key, iv, decoded))
        return false;
    plain.assign(decoded.begin(), decoded.end());
    return true;
}

std::string UrlEncode(const std::string& value) {
    std::ostringstream out;
    out << std::hex << std::uppercase;
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
            out << c;
        else if (c == ' ')
            out << "%20";
        else
            out << '%' << std::setw(2) << std::setfill('0') << (int)c;
    }
    return out.str();
}

std::string UrlDecode(const std::string& value) {
    std::string out;
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size()) {
            char hex[3] = { value[i + 1], value[i + 2], 0 };
            out.push_back((char)strtol(hex, nullptr, 16));
            i += 2;
        } else if (value[i] == '+') {
            out.push_back(' ');
        } else {
            out.push_back(value[i]);
        }
    }
    return out;
}

std::string JsonString(const json& object, const char* key) {
    if (!object.is_object() || !object.contains(key) || !object[key].is_string())
        return "";
    return object[key].get<std::string>();
}

bool IsPinnedAuthEndpoint(const std::string& host, const std::string& path) {
    std::string h = Lower(host);
    if (h == "login.live.com")
        return path == "/oauth20_token.srf";
    if (h == "user.auth.xboxlive.com")
        return path == "/user/authenticate";
    if (h == "xsts.auth.xboxlive.com")
        return path == "/xsts/authorize";
    if (h == "api.minecraftservices.com")
        return path == "/authentication/login_with_xbox" || path == "/minecraft/profile";
    return false;
}

bool HttpRequest(const std::string& host, const std::string& path, const std::string& method,
                 const std::string& body, const std::wstring& extraHeaders, std::string& response) {
    response.clear();
    if (!IsPinnedAuthEndpoint(host, path))
        return false;

    HINTERNET session = WinHttpOpen(L"MeshClient/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;

    HINTERNET connect = WinHttpConnect(session, Wide(host).c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = connect ? WinHttpOpenRequest(connect, Wide(method).c_str(), Wide(path).c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;

    bool ok = false;
    if (request) {
        DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
        WinHttpSetOption(request, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));

        std::wstring headers = extraHeaders;
        LPCVOID bodyPtr = body.empty() ? WINHTTP_NO_REQUEST_DATA : body.data();
        DWORD bodyLen = (DWORD)body.size();
        if (WinHttpSendRequest(request, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
                headers.empty() ? 0 : (DWORD)-1L, (LPVOID)bodyPtr, bodyLen, bodyLen, 0) &&
            WinHttpReceiveResponse(request, nullptr)) {
            DWORD status = 0;
            DWORD statusLen = sizeof(status);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusLen, WINHTTP_NO_HEADER_INDEX);

            DWORD available = 0;
            while (WinHttpQueryDataAvailable(request, &available) && available > 0) {
                std::string chunk(available, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(request, &chunk[0], available, &read))
                    break;
                chunk.resize(read);
                response += chunk;
            }
            ok = status >= 200 && status < 300;
        }
    }

    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

bool TokenRequest(const std::string& form, json& out) {
    std::string response;
    if (!HttpRequest("login.live.com", "/oauth20_token.srf", "POST", form,
        L"Content-Type: application/x-www-form-urlencoded\r\n", response))
        return false;
    try {
        out = json::parse(response);
        return true;
    } catch (...) {
        return false;
    }
}

bool BuildMinecraftSession(const std::string& msAccessToken, AltSession& outSession) {
    std::string response;
    json xblBody = {
        {"Properties", {
            {"AuthMethod", "RPS"},
            {"SiteName", "user.auth.xboxlive.com"},
            {"RpsTicket", "d=" + msAccessToken}
        }},
        {"RelyingParty", "http://auth.xboxlive.com"},
        {"TokenType", "JWT"}
    };
    if (!HttpRequest("user.auth.xboxlive.com", "/user/authenticate", "POST", xblBody.dump(),
        L"Content-Type: application/json\r\nAccept: application/json\r\n", response))
        return false;
    json xbl = json::parse(response, nullptr, false);
    std::string xblToken = JsonString(xbl, "Token");
    if (xblToken.empty())
        return false;

    json xstsBody = {
        {"Properties", {
            {"SandboxId", "RETAIL"},
            {"UserTokens", json::array({ xblToken })}
        }},
        {"RelyingParty", "rp://api.minecraftservices.com/"},
        {"TokenType", "JWT"}
    };
    if (!HttpRequest("xsts.auth.xboxlive.com", "/xsts/authorize", "POST", xstsBody.dump(),
        L"Content-Type: application/json\r\nAccept: application/json\r\n", response))
        return false;
    json xsts = json::parse(response, nullptr, false);
    std::string xstsToken = JsonString(xsts, "Token");
    std::string uhs;
    try {
        uhs = xsts["DisplayClaims"]["xui"][0]["uhs"].get<std::string>();
    } catch (...) {
        uhs.clear();
    }
    if (xstsToken.empty() || uhs.empty())
        return false;

    json mcBody = {
        {"identityToken", "XBL3.0 x=" + uhs + ";" + xstsToken}
    };
    if (!HttpRequest("api.minecraftservices.com", "/authentication/login_with_xbox", "POST", mcBody.dump(),
        L"Content-Type: application/json\r\nAccept: application/json\r\n", response))
        return false;
    json mcAuth = json::parse(response, nullptr, false);
    std::string mcToken = JsonString(mcAuth, "access_token");
    if (mcToken.empty())
        return false;

    std::wstring authHeader = L"Authorization: Bearer " + Wide(mcToken) + L"\r\nAccept: application/json\r\n";
    if (!HttpRequest("api.minecraftservices.com", "/minecraft/profile", "GET", "", authHeader, response))
        return false;
    json profile = json::parse(response, nullptr, false);
    std::string name = JsonString(profile, "name");
    std::string id = JsonString(profile, "id");
    if (name.empty() || id.empty())
        return false;

    outSession.username = name;
    outSession.uuid = id;
    outSession.accessToken = mcToken;
    outSession.type = AltAccountType::Microsoft;
    return true;
}

bool WaitForOAuthCode(unsigned short& outPort, std::string& outCode, std::string& outError) {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return false;

    SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == INVALID_SOCKET) {
        WSACleanup();
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    bool ok = bind(server, (sockaddr*)&addr, sizeof(addr)) == 0 && listen(server, 1) == 0;
    if (ok) {
        int len = sizeof(addr);
        getsockname(server, (sockaddr*)&addr, &len);
        outPort = ntohs(addr.sin_port);
    }
    if (!ok) {
        closesocket(server);
        WSACleanup();
        return false;
    }

    fd_set set{};
    FD_ZERO(&set);
    FD_SET(server, &set);
    timeval timeout{};
    timeout.tv_sec = 180;
    int ready = select(0, &set, nullptr, nullptr, &timeout);
    if (ready <= 0) {
        closesocket(server);
        WSACleanup();
        outError = "Microsoft login timed out";
        return false;
    }

    SOCKET client = accept(server, nullptr, nullptr);
    if (client == INVALID_SOCKET) {
        closesocket(server);
        WSACleanup();
        return false;
    }
    char buffer[4096] = {};
    int received = recv(client, buffer, sizeof(buffer) - 1, 0);
    std::string request = received > 0 ? std::string(buffer, buffer + received) : "";

    const char* html = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
                       "<html><body><h3>Mesh login captured. You can close this window.</h3></body></html>";
    send(client, html, (int)strlen(html), 0);
    closesocket(client);
    closesocket(server);
    WSACleanup();

    size_t pathStart = request.find(' ');
    size_t pathEnd = pathStart == std::string::npos ? std::string::npos : request.find(' ', pathStart + 1);
    std::string target = pathEnd == std::string::npos ? "" : request.substr(pathStart + 1, pathEnd - pathStart - 1);
    size_t queryPos = target.find('?');
    std::string query = queryPos == std::string::npos ? "" : target.substr(queryPos + 1);
    std::istringstream parts(query);
    std::string part;
    while (std::getline(parts, part, '&')) {
        size_t eq = part.find('=');
        std::string key = eq == std::string::npos ? part : part.substr(0, eq);
        std::string value = eq == std::string::npos ? "" : part.substr(eq + 1);
        if (key == "code")
            outCode = UrlDecode(value);
        else if (key == "error")
            outError = UrlDecode(value);
    }
    return !outCode.empty();
}

jobject NewJavaString(JNIEnv* env, const std::string& value) {
    return env ? env->NewStringUTF(value.c_str()) : nullptr;
}

bool SetMinecraftSession(JNIEnv* env, jobject mc, jobject session) {
    if (!env || !mc || !session)
        return false;
    jclass mcClass = env->GetObjectClass(mc);
    if (!mcClass)
        return false;

    const char* sigs[] = {
        "Lavm;",
        "Lnet/minecraft/util/Session;",
        "Ljava/lang/Object;"
    };
    const char* names[] = { "field_71449_j", "session", "j", "W" };
    for (const char* sig : sigs) {
        jfieldID field = MappingResolver::Field(env, mcClass, { names[0], names[1], names[2], names[3] }, sig);
        if (!field) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            continue;
        }
        env->SetObjectField(mc, field, session);
        bool ok = !env->ExceptionCheck();
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (ok) {
            jobject current = env->GetObjectField(mc, field);
            ok = current && env->IsSameObject(current, session);
            if (current) env->DeleteLocalRef(current);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                ok = false;
            }
        }
        env->DeleteLocalRef(mcClass);
        return ok;
    }

    jclass classClass = env->FindClass("java/lang/Class");
    jclass fieldClass = env->FindClass("java/lang/reflect/Field");
    jmethodID getDeclaredFields = classClass ? env->GetMethodID(classClass, "getDeclaredFields", "()[Ljava/lang/reflect/Field;") : nullptr;
    jmethodID setAccessible = fieldClass ? env->GetMethodID(fieldClass, "setAccessible", "(Z)V") : nullptr;
    jmethodID set = fieldClass ? env->GetMethodID(fieldClass, "set", "(Ljava/lang/Object;Ljava/lang/Object;)V") : nullptr;
    jmethodID get = fieldClass ? env->GetMethodID(fieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;") : nullptr;
    jmethodID getType = fieldClass ? env->GetMethodID(fieldClass, "getType", "()Ljava/lang/Class;") : nullptr;

    bool ok = false;
    jobjectArray fields = getDeclaredFields ? (jobjectArray)env->CallObjectMethod(mcClass, getDeclaredFields) : nullptr;
    if (fields && !env->ExceptionCheck()) {
        jsize count = env->GetArrayLength(fields);
        jclass sessionClass = env->GetObjectClass(session);
        for (jsize i = 0; i < count && !ok; ++i) {
            jobject field = env->GetObjectArrayElement(fields, i);
            jobject type = field && getType ? env->CallObjectMethod(field, getType) : nullptr;
            if (type && sessionClass && env->IsAssignableFrom((jclass)type, sessionClass)) {
                env->CallVoidMethod(field, setAccessible, JNI_TRUE);
                env->CallVoidMethod(field, set, mc, session);
                ok = !env->ExceptionCheck();
                if (ok && get) {
                    jobject current = env->CallObjectMethod(field, get, mc);
                    ok = current && env->IsSameObject(current, session);
                    if (current) env->DeleteLocalRef(current);
                }
            }
            if (env->ExceptionCheck()) env->ExceptionClear();
            if (type) env->DeleteLocalRef(type);
            if (field) env->DeleteLocalRef(field);
        }
        if (sessionClass) env->DeleteLocalRef(sessionClass);
        env->DeleteLocalRef(fields);
    } else if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }

    if (fieldClass) env->DeleteLocalRef(fieldClass);
    if (classClass) env->DeleteLocalRef(classClass);
    env->DeleteLocalRef(mcClass);
    return ok;
}
}

const char* AltAccountTypeName(AltAccountType type) {
    switch (type) {
        case AltAccountType::Offline: return "OFFLINE";
        case AltAccountType::Microsoft: return "MSA";
        case AltAccountType::Legacy: return "LEGACY";
    }
    return "UNKNOWN";
}

const char* AltAccountStatusName(AltAccountStatus status) {
    switch (status) {
        case AltAccountStatus::Offline: return "OFFLINE";
        case AltAccountStatus::Unchecked: return "UNCHECKED";
        case AltAccountStatus::Valid: return "VALID";
        case AltAccountStatus::Invalid: return "INVALID";
    }
    return "UNKNOWN";
}

AltManager& AltManager::Instance() {
    static AltManager manager;
    return manager;
}

AltManager::AltManager() = default;

AltManager::~AltManager() {
    if (m_authThread.joinable())
        m_authThread.join();
}

void AltManager::EnsureLoaded() {
    if (!m_loaded)
        Load();
}

void AltManager::SetStatus(const std::string& message) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_status = message;
}

void AltManager::Load() {
    std::lock_guard<std::mutex> lock(m_mutex);
    LoadFromPath(StorePath());
    m_loaded = true;
}

bool AltManager::LoadFromPath(const std::string& path, const std::string& passphrase) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        m_accounts.clear();
        m_activeAccountId.clear();
        m_status = "No alt account store found";
        return false;
    }
    std::string raw((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    json root = json::parse(raw, nullptr, false);
    if (root.is_discarded()) {
        m_status = "Alt account store is invalid JSON";
        return false;
    }

    std::string plain;
    std::string keyMaterial = passphrase.empty() ? MachineFingerprint() : passphrase;
    if (!DecryptText(root, keyMaterial, plain)) {
        m_status = passphrase.empty()
            ? "Alt account store could not be decrypted on this Windows profile"
            : "Alt export could not be decrypted with that passphrase";
        return false;
    }
    json data = json::parse(plain, nullptr, false);
    if (data.is_discarded() || !data.is_object()) {
        m_status = "Alt account payload is invalid";
        return false;
    }

    std::vector<AltAccount> parsed;
    for (const auto& entry : data.value("accounts", json::array())) {
        if (!entry.is_object()) continue;
        AltAccount account;
        account.id = entry.value("id", NewId());
        account.username = Trim(entry.value("username", ""));
        account.uuid = Trim(entry.value("uuid", ""));
        account.refreshToken = entry.value("refreshToken", "");
        account.alias = Trim(entry.value("alias", ""));
        account.lastUsed = entry.value("lastUsed", 0LL);
        std::string type = Lower(entry.value("type", "offline"));
        account.type = type == "microsoft" || type == "msa" ? AltAccountType::Microsoft :
                       type == "legacy" ? AltAccountType::Legacy : AltAccountType::Offline;
        std::string status = Lower(entry.value("status", "unchecked"));
        account.status = account.type == AltAccountType::Offline ? AltAccountStatus::Offline :
            status == "valid" ? AltAccountStatus::Valid :
            status == "invalid" ? AltAccountStatus::Invalid : AltAccountStatus::Unchecked;
        if (!account.username.empty() || account.type == AltAccountType::Microsoft)
            parsed.push_back(account);
    }

    m_accounts = parsed;
    m_activeAccountId = data.value("activeAccountId", "");
    m_status = "Loaded " + std::to_string(m_accounts.size()) + " alt account(s)";
    return true;
}

bool AltManager::SaveLocked() {
    return SaveToPath(StorePath());
}

bool AltManager::SaveToPath(const std::string& path, const std::string& passphrase) {
    json data;
    data["version"] = 1;
    data["activeAccountId"] = m_activeAccountId;
    data["accounts"] = json::array();
    for (const AltAccount& account : m_accounts) {
        data["accounts"].push_back({
            {"id", account.id},
            {"username", account.username},
            {"uuid", account.uuid},
            {"refreshToken", account.refreshToken},
            {"alias", account.alias},
            {"lastUsed", account.lastUsed},
            {"type", account.type == AltAccountType::Microsoft ? "microsoft" :
                     account.type == AltAccountType::Legacy ? "legacy" : "offline"},
            {"status", account.status == AltAccountStatus::Valid ? "valid" :
                       account.status == AltAccountStatus::Invalid ? "invalid" :
                       account.status == AltAccountStatus::Offline ? "offline" : "unchecked"}
        });
    }

    json encrypted;
    std::string keyMaterial = passphrase.empty() ? MachineFingerprint() : passphrase;
    const char* kdfName = passphrase.empty() ? "sha256-machine-user" : "sha256-passphrase";
    if (!EncryptText(data.dump(), encrypted, keyMaterial, kdfName)) {
        m_status = "Failed to encrypt alt account store";
        return false;
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        m_status = "Failed to open alt account store for writing";
        return false;
    }
    file << encrypted.dump(4);
    m_status = "Saved " + std::to_string(m_accounts.size()) + " alt account(s)";
    return true;
}

bool AltManager::Save() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return SaveLocked();
}

bool AltManager::ImportFromDefaultExport(const std::string& passphrase) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (Trim(passphrase).empty()) {
        m_status = "Import requires the export passphrase";
        return false;
    }
    bool ok = LoadFromPath(ExportPath(), passphrase);
    if (ok) SaveLocked();
    return ok;
}

bool AltManager::ExportToDefaultExport(const std::string& passphrase) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (Trim(passphrase).empty()) {
        m_status = "Export requires a passphrase";
        return false;
    }
    return SaveToPath(ExportPath(), passphrase);
}

std::vector<AltAccount> AltManager::Accounts() {
    EnsureLoaded();
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_accounts;
}

std::string AltManager::ActiveAccountId() {
    EnsureLoaded();
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_activeAccountId;
}

std::string AltManager::StatusMessage() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_status;
}

bool AltManager::AuthInProgress() {
    return m_authInProgress.load();
}

bool AltManager::AddOffline(const std::string& username, const std::string& alias) {
    EnsureLoaded();
    std::lock_guard<std::mutex> lock(m_mutex);
    std::string name = Trim(username);
    if (name.empty()) {
        m_status = "Offline username is required";
        return false;
    }
    if (name.size() > 16) {
        m_status = "Offline username must be 16 characters or less";
        return false;
    }
    AltAccount account;
    account.id = NewId();
    account.username = name;
    account.uuid = OfflineUuid(name);
    account.alias = Trim(alias);
    account.type = AltAccountType::Offline;
    account.status = AltAccountStatus::Offline;
    m_accounts.insert(m_accounts.begin(), account);
    bool ok = SaveLocked();
    if (ok) NotificationManager::Success("Alt added", name);
    return ok;
}

bool AltManager::Remove(const std::string& id) {
    EnsureLoaded();
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = std::find_if(m_accounts.begin(), m_accounts.end(), [&](const AltAccount& account) {
        return account.id == id;
    });
    if (it == m_accounts.end()) {
        m_status = "Select an account to remove";
        return false;
    }
    std::string name = it->username;
    if (it->id == m_activeAccountId)
        m_activeAccountId.clear();
    m_accounts.erase(it);
    bool ok = SaveLocked();
    if (ok) NotificationManager::Info("Alt removed", name);
    return ok;
}

bool AltManager::Switch(const std::string& id) {
    EnsureLoaded();
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = std::find_if(m_accounts.begin(), m_accounts.end(), [&](const AltAccount& account) {
        return account.id == id;
    });
    if (it == m_accounts.end()) {
        m_status = "Select an account to switch";
        return false;
    }
    if (!ApplyAccountLocked(*it))
        return false;
    AltAccount switched = *it;
    switched.lastUsed = NowMs();
    switched.status = switched.type == AltAccountType::Offline ? AltAccountStatus::Offline : AltAccountStatus::Valid;
    m_accounts.erase(it);
    m_accounts.insert(m_accounts.begin(), switched);
    m_activeAccountId = switched.id;
    bool ok = SaveLocked();
    if (ok) NotificationManager::Success("Alt switched", switched.username);
    return ok;
}

bool AltManager::ApplyAccountLocked(AltAccount& account) {
    AltSession session;
    if (account.type == AltAccountType::Offline) {
        session.username = account.username;
        session.uuid = account.uuid.empty() ? OfflineUuid(account.username) : account.uuid;
        session.accessToken.clear();
        session.type = AltAccountType::Offline;
    } else if (account.type == AltAccountType::Microsoft) {
        if (!RefreshMicrosoftLocked(account, session)) {
            account.status = AltAccountStatus::Invalid;
            m_status = "Microsoft refresh failed for " + account.username;
            NotificationManager::Error("Alt switch failed", m_status);
            return false;
        }
    } else {
        m_status = "Legacy password accounts are not applied; use Microsoft login";
        NotificationManager::Warning("Alt switch blocked", m_status);
        return false;
    }

    bool ok = ApplySession(session);
    if (!ok) {
        m_status = "Failed to replace Minecraft session";
        NotificationManager::Error("Alt switch failed", m_status);
    }
    return ok;
}

bool AltManager::ApplySession(const AltSession& session) {
    JNIEnv* env = Java::GetEnv();
    jobject mc = Minecraft::GetInstance();
    if (!env || !mc)
        return false;

    jclass sessionClass = MappingResolver::FindClassAny(env, { "avm", "net/minecraft/util/Session" });
    if (!sessionClass)
        return false;

    jobject username = NewJavaString(env, session.username);
    jobject uuid = NewJavaString(env, session.uuid);
    jobject token = NewJavaString(env, session.accessToken);
    jobject sessionType = NewJavaString(env, session.type == AltAccountType::Microsoft ? "mojang" : "legacy");
    jobject newSession = nullptr;

    jmethodID ctor = env->GetMethodID(sessionClass, "<init>",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
    if (ctor) {
        newSession = env->NewObject(sessionClass, ctor, username, uuid, token, sessionType);
    } else {
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    bool ok = newSession && SetMinecraftSession(env, mc, newSession);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        ok = false;
    }

    if (newSession) env->DeleteLocalRef(newSession);
    if (sessionType) env->DeleteLocalRef(sessionType);
    if (token) env->DeleteLocalRef(token);
    if (uuid) env->DeleteLocalRef(uuid);
    if (username) env->DeleteLocalRef(username);
    if (sessionClass) env->DeleteLocalRef(sessionClass);

    return ok;
}

bool AltManager::RefreshMicrosoftLocked(AltAccount& account, AltSession& outSession) {
    if (account.refreshToken.empty())
        return false;
    json token;
    std::string form = "client_id=" + UrlEncode(kClientId) +
        "&refresh_token=" + UrlEncode(account.refreshToken) +
        "&grant_type=refresh_token";
    if (!TokenRequest(form, token))
        return false;
    std::string access = JsonString(token, "access_token");
    std::string refresh = JsonString(token, "refresh_token");
    if (access.empty() || !BuildMinecraftSession(access, outSession))
        return false;
    if (!refresh.empty())
        account.refreshToken = refresh;
    account.username = outSession.username;
    account.uuid = outSession.uuid;
    account.status = AltAccountStatus::Valid;
    return true;
}

void AltManager::BeginMicrosoftLogin(const std::string& alias) {
    EnsureLoaded();
    if (m_authInProgress.exchange(true))
        return;
    if (m_authThread.joinable())
        m_authThread.join();
    m_authThread = std::thread(&AltManager::MicrosoftLoginWorker, this, alias);
}

void AltManager::MicrosoftLoginWorker(std::string alias) {
    SetStatus("Waiting for Microsoft browser login...");
    unsigned short port = 0;
    std::string code;
    std::string error;

    std::thread listener([&]() {
        WaitForOAuthCode(port, code, error);
    });

    for (int i = 0; i < 50 && port == 0; ++i)
        Sleep(20);

    if (port == 0) {
        error = "Failed to start local OAuth listener";
    } else {
        std::string redirect = "http://127.0.0.1:" + std::to_string(port) + "/callback";
        std::string url = "https://login.live.com/oauth20_authorize.srf?client_id=" + UrlEncode(kClientId) +
            "&response_type=code&redirect_uri=" + UrlEncode(redirect) +
            "&scope=" + UrlEncode("XboxLive.signin offline_access");
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    if (listener.joinable())
        listener.join();

    bool ok = false;
    AltAccount stored;
    if (!code.empty()) {
        SetStatus("Exchanging Microsoft OAuth code...");
        std::string redirect = "http://127.0.0.1:" + std::to_string(port) + "/callback";
        json token;
        std::string form = "client_id=" + UrlEncode(kClientId) +
            "&code=" + UrlEncode(code) +
            "&grant_type=authorization_code&redirect_uri=" + UrlEncode(redirect);
        if (TokenRequest(form, token)) {
            std::string access = JsonString(token, "access_token");
            std::string refresh = JsonString(token, "refresh_token");
            AltSession session;
            if (!access.empty() && !refresh.empty() && BuildMinecraftSession(access, session)) {
                std::lock_guard<std::mutex> lock(m_mutex);
                auto existing = std::find_if(m_accounts.begin(), m_accounts.end(), [&](const AltAccount& account) {
                    return account.type == AltAccountType::Microsoft && !account.uuid.empty() && account.uuid == session.uuid;
                });
                if (existing == m_accounts.end()) {
                    stored.id = NewId();
                    stored.alias = Trim(alias);
                    stored.type = AltAccountType::Microsoft;
                    stored.status = AltAccountStatus::Valid;
                    m_accounts.insert(m_accounts.begin(), stored);
                    existing = m_accounts.begin();
                }
                existing->username = session.username;
                existing->uuid = session.uuid;
                existing->refreshToken = refresh;
                existing->status = AltAccountStatus::Valid;
                existing->lastUsed = NowMs();
                stored = *existing;
                m_activeAccountId = existing->id;
                ok = ApplySession(session) && SaveLocked();
            }
        }
    }

    if (ok) {
        SetStatus("Microsoft account added: " + stored.username);
        NotificationManager::Success("Microsoft alt added", stored.username);
    } else {
        SetStatus(error.empty() ? "Microsoft login failed" : error);
        NotificationManager::Error("Microsoft login failed", error.empty() ? "Authentication did not complete" : error);
    }
    m_authInProgress.store(false);
}
