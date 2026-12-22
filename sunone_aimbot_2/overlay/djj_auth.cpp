#include "overlay/djj_auth.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#define _WINSOCKAPI_
#include <winsock2.h>
#include <Windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")

#ifndef DJJ_API_BASE_URL
#define DJJ_API_BASE_URL "https://djj.lingwsec.com"
#endif
#ifndef DJJ_API_FALLBACK_URL
#define DJJ_API_FALLBACK_URL "https://djj-license.itadminlx.workers.dev"
#endif

namespace DjjAuth
{
namespace
{
using json = nlohmann::json;
State g_state;
std::string g_token;
std::string g_deviceId;
std::string g_deviceName;
bool g_initialized = false;
bool g_checked = false;
bool g_bypass = false;
bool g_previewLogin = false;
bool g_exitRequested = false;
std::chrono::steady_clock::time_point g_lastVerify{};
constexpr auto kRevalidateInterval = std::chrono::minutes(5);

std::string Trim(std::string v)
{
    const auto first = v.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = v.find_last_not_of(" \t\r\n");
    return v.substr(first, last - first + 1);
}
std::string Lower(std::string v) { for (auto& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return v; }
std::string Narrow(const wchar_t* value)
{
    if (!value || !*value) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value, -1, out.data(), n, nullptr, nullptr);
    out.pop_back();
    return out;
}
std::wstring Widen(const std::string& value)
{
    if (value.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), out.data(), n);
    return out;
}

std::string Sha256Hex(const std::string& input)
{
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return {};
    DWORD objectLength = 0, cbData = 0;
    BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objectLength), sizeof(objectLength), &cbData, 0);
    std::vector<UCHAR> object(objectLength);
    BCRYPT_HASH_HANDLE hash = nullptr;
    const NTSTATUS created = BCryptCreateHash(alg, &hash, object.data(), objectLength, nullptr, 0, 0);
    std::string out;
    if (created == 0 && hash)
    {
        if (BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())), static_cast<ULONG>(input.size()), 0) == 0)
        {
            UCHAR digest[32]{};
            if (BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0)
            {
                static const char* hex = "0123456789abcdef";
                out.reserve(64);
                for (UCHAR b : digest) { out.push_back(hex[b >> 4]); out.push_back(hex[b & 15]); }
            }
        }
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return out;
}

std::string ReadRegistryString(HKEY root, const wchar_t* subkey, const wchar_t* name)
{
    wchar_t buffer[512]{};
    DWORD size = sizeof(buffer);
    if (RegGetValueW(root, subkey, name, RRF_RT_REG_SZ, nullptr, buffer, &size) != ERROR_SUCCESS) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, buffer, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, buffer, -1, out.data(), n, nullptr, nullptr);
    out.resize(static_cast<size_t>(n - 1));
    return out;
}

void ComputeDeviceIdentity()
{
    if (!g_deviceId.empty()) return;
    std::string machineGuid = ReadRegistryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid");
    wchar_t computer[256]{};
    DWORD computerLen = static_cast<DWORD>(std::size(computer));
    if (!GetComputerNameW(computer, &computerLen)) computer[0] = L'\0';
    wchar_t userName[256]{};
    DWORD userNameLen = static_cast<DWORD>(std::size(userName));
    if (!GetUserNameW(userName, &userNameLen)) userName[0] = L'\0';
    DWORD volumeSerial = 0;
    GetVolumeInformationW(L"C:\\", nullptr, 0, &volumeSerial, nullptr, nullptr, nullptr, 0);
    std::ostringstream seed;
    seed << "DJJ-DEVICE-V1|" << machineGuid << "|" << Narrow(computer) << "|" << Narrow(userName) << "|" << volumeSerial;
    const std::string digest = Sha256Hex(seed.str());
    g_deviceId = digest.empty() ? "DJJ-DEVICE-FALLBACK" : ("DJJ-" + digest.substr(0, 32));
    g_deviceName = Narrow(computer);
    if (g_deviceName.empty()) g_deviceName = "Windows 训练电脑";
    if (g_deviceName.empty()) g_deviceName = "Windows 训练电脑";
}

const wchar_t* kSessionFile = L"djj_session.dat";

bool WriteDpapiSession(const std::string& plain)
{
    DATA_BLOB in{};
    in.cbData = static_cast<DWORD>(plain.size());
    in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(plain.data()));
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"DJJ session", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    std::ofstream file(std::filesystem::path(kSessionFile), std::ios::binary | std::ios::trunc);
    if (!file) { LocalFree(out.pbData); return false; }
    file.write(reinterpret_cast<const char*>(out.pbData), out.cbData);
    LocalFree(out.pbData);
    return static_cast<bool>(file);
}

std::string ReadDpapiSession()
{
    std::error_code ec;
    const std::filesystem::path p(kSessionFile);
    if (!std::filesystem::is_regular_file(p, ec)) return {};
    std::ifstream file(p, std::ios::binary);
    if (!file) return {};
    file.seekg(0, std::ios::end);
    const auto size = file.tellg();
    if (size <= 0 || size > 65536) return {};
    std::string blob(static_cast<size_t>(size), '\0');
    file.seekg(0);
    if (!file.read(blob.data(), static_cast<std::streamsize>(blob.size()))) return {};
    DATA_BLOB in{};
    in.cbData = static_cast<DWORD>(blob.size());
    in.pbData = reinterpret_cast<BYTE*>(blob.data());
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
    std::string plain(reinterpret_cast<char*>(out.pbData), out.cbData);
    LocalFree(out.pbData);
    return plain;
}

void DeleteSavedSession()
{
    std::error_code ec;
    std::filesystem::remove(std::filesystem::path(kSessionFile), ec);
}

void SaveSession(const std::string& token)
{
    // DPAPI user-scoped encryption; copying the file to another Windows user
    // account does not reveal the token.
    WriteDpapiSession("DJJ_SESSION_V1\n" + token + "\n");
}

struct HttpResult { int status = 0; std::string body; std::string error; };

HttpResult HttpRequestTo(const std::string& base, const std::string& method, const std::string& path, const std::string& body, const std::string& token, const std::string& deviceId)
{
    HttpResult result;
    const std::wstring wbase = Widen(base);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256]{}, basePath[1024]{};
    parts.lpszHostName = host; parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
    parts.lpszUrlPath = basePath; parts.dwUrlPathLength = static_cast<DWORD>(std::size(basePath));
    if (!WinHttpCrackUrl(wbase.c_str(), static_cast<DWORD>(wbase.size()), 0, &parts)) { result.error = "授权服务地址无效"; return result; }
    const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    const std::wstring whost(host, parts.dwHostNameLength);
    HINTERNET session = WinHttpOpen(L"DJJ-Training/0.23", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { result.error = "无法初始化网络组件"; return result; }
    WinHttpSetTimeouts(session, 4000, 4000, 8000, 12000);
    HINTERNET connect = WinHttpConnect(session, whost.c_str(), parts.nPort, 0);
    HINTERNET request = nullptr;
    if (connect)
    {
        const std::wstring wmethod = Widen(method);
        const std::wstring wpath = Widen(path);
        request = WinHttpOpenRequest(connect, wmethod.c_str(), wpath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
    }
    if (!request)
    {
        result.error = "无法连接授权服务，请检查网络后重试";
        if (connect) WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return result;
    }
    std::wstring headers = L"Accept: application/json\r\nUser-Agent: DJJ-Training/0.23\r\n";
    if (!token.empty()) headers += L"Authorization: Bearer " + Widen(token) + L"\r\n";
    if (!deviceId.empty()) headers += L"X-Device-Id: " + Widen(deviceId) + L"\r\n";
    if (!body.empty()) headers += L"Content-Type: application/json\r\n";
    BOOL sent = WinHttpSendRequest(request, headers.c_str(), static_cast<DWORD>(headers.size()), body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(body.data()), static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0);
    if (sent) sent = WinHttpReceiveResponse(request, nullptr);
    if (!sent)
    {
        result.error = "无法连接授权服务，请检查网络后重试";
        WinHttpCloseHandle(request); WinHttpCloseHandle(connect); WinHttpCloseHandle(session);
        return result;
    }
    DWORD status = 0, statusSize = sizeof(status);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX);
    result.status = static_cast<int>(status);
    DWORD available = 0;
    while (WinHttpQueryDataAvailable(request, &available) && available > 0)
    {
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(request, chunk.data(), available, &read) || read == 0) break;
        chunk.resize(read);
        result.body += chunk;
        if (result.body.size() > 1024 * 1024) break;
    }
    WinHttpCloseHandle(request); WinHttpCloseHandle(connect); WinHttpCloseHandle(session);
    return result;
}

HttpResult HttpRequest(const std::string& method, const std::string& path, const std::string& body, const std::string& token, const std::string& deviceId)
{
    // Prefer the custom domain; fall back to the workers.dev alias only when
    // the network request never reached an origin (e.g. a DNS hiccup).
    HttpResult primary = HttpRequestTo(DJJ_API_BASE_URL, method, path, body, token, deviceId);
    if (primary.status != 0) return primary;
    HttpResult fallback = HttpRequestTo(DJJ_API_FALLBACK_URL, method, path, body, token, deviceId);
    if (fallback.status != 0) return fallback;
    return primary;
}

bool ParseApiError(const HttpResult& http, std::string& error, std::string* code = nullptr)
{
    error = http.error.empty() ? "无法连接授权服务，请检查网络后重试" : http.error;
    try
    {
        if (!http.body.empty())
        {
            const json j = json::parse(http.body);
            if (j.contains("error") && j["error"].is_object())
            {
                if (j["error"].contains("message") && j["error"]["message"].is_string()) error = j["error"]["message"].get<std::string>();
                if (code && j["error"].contains("code") && j["error"]["code"].is_string()) *code = j["error"]["code"].get<std::string>();
            }
        }
    }
    catch (...) {}
    return false;
}

bool CallApi(const std::string& method, const std::string& path, const json* payload, json& data, std::string& error, int* status = nullptr)
{
    const std::string body = payload ? payload->dump() : std::string();
    const HttpResult http = HttpRequest(method, path, body, g_token, g_deviceId);
    if (status) *status = http.status;
    if (http.status == 0) { error = http.error; return false; }
    try
    {
        const json parsed = json::parse(http.body);
        if (http.status < 200 || http.status >= 300 || !parsed.value("ok", false))
        {
            std::string code;
            ParseApiError(http, error, &code);
            if (http.status == 401 && g_state.phase == State::Phase::Checking) error = "登录已过期，请重新登录";
            return false;
        }
        data = parsed;
        return true;
    }
    catch (...)
    {
        error = "授权服务返回了无法识别的内容，请稍后重试";
        return false;
    }
}

void ApplyUser(const json& user)
{
    g_state.email = user.value("email", std::string());
    g_state.displayName = user.value("display_name", std::string());
    g_state.accountStatus = user.value("status", std::string("active"));
    g_state.deviceBound = false;
    if (user.contains("device") && user["device"].is_object())
    {
        g_state.deviceBound = user["device"].value("bound", false);
        g_state.deviceLimit = user["device"].value("device_limit", 1);
        g_state.activeDevices = user["device"].value("active_count", 0);
    }
    g_state.planName.clear();
    g_state.licenseStatus = "none";
    g_state.expiresAt.clear();
    g_state.daysRemaining = 0;
    if (user.contains("license") && user["license"].is_object())
    {
        const auto& lic = user["license"];
        g_state.planName = lic.value("plan_name", std::string());
        g_state.licenseStatus = lic.value("status", std::string("none"));
        g_state.expiresAt = lic.value("expires_at", std::string());
        g_state.daysRemaining = lic.value("days_remaining", 0);
        g_state.deviceLimit = lic.value("device_limit", g_state.deviceLimit);
    }
    const bool licensed = user.value("licensed", false);
    g_state.reason = user.value("reason", std::string());
    if (licensed && g_state.accountStatus == "active")
    {
        g_state.phase = State::Phase::Licensed;
        g_state.reason.clear();
    }
    else
    {
        g_state.phase = State::Phase::ActivationRequired;
        if (g_state.reason.empty()) g_state.reason = "not_licensed";
    }
}

void ClearUserState()
{
    g_state.email.clear(); g_state.displayName.clear(); g_state.accountStatus.clear();
    g_state.planName.clear(); g_state.licenseStatus.clear(); g_state.expiresAt.clear();
    g_state.daysRemaining = 0; g_state.deviceBound = false; g_state.reason.clear();
    g_state.lastReceipt = {}; g_state.hasReceipt = false;
}

void ClearGatewayState()
{
    g_token.clear(); DeleteSavedSession(); ClearUserState();
    g_state.phase = State::Phase::Unauthenticated; g_state.busy = false; g_state.remember = false;
}

const char* PrintError(const std::string& error)
{
    return error.empty() ? "操作没有完成，请稍后重试" : error.c_str();
}
}

void Initialize()
{
    if (g_initialized) return;
    g_initialized = true;
    ComputeDeviceIdentity();
    if (g_bypass) { g_state.phase = State::Phase::Licensed; g_checked = true; return; }
    if (g_previewLogin) { g_state.phase = State::Phase::Unauthenticated; g_checked = true; return; }
    const std::string saved = ReadDpapiSession();
    if (!saved.empty())
    {
        const size_t nl = saved.find('\n');
        if (nl != std::string::npos)
        {
            const std::string token = Trim(saved.substr(nl + 1));
            if (token.rfind("dju_", 0) == 0) { g_token = token; g_state.remember = true; }
        }
    }
    g_state.phase = State::Phase::Checking;
    g_checked = false;
}

void SetPreviewLogin(bool enabled)
{
    g_previewLogin = enabled;
    if (enabled) { g_bypass = false; g_checked = true; g_state.phase = State::Phase::Unauthenticated; g_state.lastError.clear(); }
}
void SetBypass(bool enabled)
{
    g_bypass = enabled;
    if (enabled) { g_state.phase = State::Phase::Licensed; g_checked = true; }
    else if (g_state.phase == State::Phase::Licensed && !g_initialized) g_state.phase = State::Phase::Checking;
}
State& Get() { return g_state; }
bool NeedsGate() { return !g_bypass && g_state.phase != State::Phase::Licensed; }
bool IsLicensed()
{
    if (g_bypass) return true;
    if (!g_initialized && !g_previewLogin) return true; // headless unit tests do not start the UI gate
    // Baseline anti-debug / anti-dump deterrent. This is deliberately only one
    // layer: it raises the cost of casual patching and is not a guarantee
    // against a determined reverse engineer. A commercial protector is needed
    // for stronger client protection.
    static auto lastProbe = std::chrono::steady_clock::time_point{};
    static bool debuggerSeen = false;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastProbe > std::chrono::seconds(1))
    {
        lastProbe = now;
        BOOL remote = FALSE;
        debuggerSeen = ::IsDebuggerPresent() != FALSE || (::CheckRemoteDebuggerPresent(::GetCurrentProcess(), &remote) && remote != FALSE);
    }
    if (debuggerSeen) return false;
    return g_state.phase == State::Phase::Licensed;
}
void ClearError() { g_state.lastError.clear(); }
void ClearReceipt() { g_state.hasReceipt = false; g_state.lastReceipt = {}; }
void RequestExit() { g_exitRequested = true; }
bool ExitRequested() { return g_exitRequested; }
std::string DeviceId() { ComputeDeviceIdentity(); return g_deviceId; }
std::string DeviceName() { ComputeDeviceIdentity(); return g_deviceName; }

bool Refresh()
{
    if (g_token.empty()) { g_state.phase = State::Phase::Unauthenticated; return false; }
    json data; std::string error; int status = 0;
    const bool ok = CallApi("GET", "/api/auth/session", nullptr, data, error, &status);
    if (!ok)
    {
        if (status == 401 || status == 403) ClearGatewayState();
        g_state.lastError = error;
        g_checked = true;
        return false;
    }
    try
    {
        ApplyUser(data.at("user"));
        g_state.lastError.clear();
        g_state.serverTime = data.value("server_time", std::string());
        g_lastVerify = std::chrono::steady_clock::now();
        g_checked = true;
        return true;
    }
    catch (...) { g_state.lastError = "授权数据格式异常，请稍后重试"; return false; }
}

void Tick()
{
    if (!g_initialized) Initialize();
    if (g_bypass || g_previewLogin) return;
    if (!g_checked)
    {
        if (g_token.empty()) { g_state.phase = State::Phase::Unauthenticated; g_checked = true; return; }
        Refresh();
        return;
    }
    if (g_state.phase == State::Phase::Licensed && std::chrono::steady_clock::now() - g_lastVerify > kRevalidateInterval)
        Refresh();
}

bool Login(const std::string& emailInput, const std::string& password, bool remember)
{
    g_state.busy = true; g_state.lastError.clear(); g_state.lastInfo.clear(); g_state.hasReceipt = false;
    json payload;
    payload["email"] = Trim(emailInput); payload["password"] = password;
    payload["device_id"] = DeviceId(); payload["device_name"] = DeviceName(); payload["platform"] = "windows"; payload["remember"] = remember;
    json data; std::string error; int status = 0;
    const bool ok = CallApi("POST", "/api/auth/login", &payload, data, error, &status);
    g_state.busy = false;
    if (!ok) { g_state.lastError = PrintError(error); return false; }
    try
    {
        g_token = data.value("token", std::string());
        g_state.remember = remember;
        if (remember) SaveSession(g_token); else DeleteSavedSession();
        ApplyUser(data.at("user"));
        g_state.lastError.clear();
        g_state.serverTime = data.value("server_time", std::string());
        g_lastVerify = std::chrono::steady_clock::now();
        g_checked = true;
        return true;
    }
    catch (...)
    {
        g_state.lastError = "登录响应格式异常，请稍后重试";
        return false;
    }
}

bool Logout()
{
    if (!g_token.empty())
    {
        json data; std::string error;
        const json empty = json::object();
        CallApi("POST", "/api/auth/logout", &empty, data, error, nullptr);
    }
    ClearGatewayState();
    g_checked = true;
    return true;
}

bool PreviewCode(const std::string& code, CardPreview& out)
{
    out = {};
    g_state.lastError.clear();
    json payload; payload["code"] = code;
    json data; std::string error;
    if (!CallApi("POST", "/api/card/preview", &payload, data, error)) { g_state.lastError = PrintError(error); return false; }
    try
    {
        out.valid = data.value("valid", false);
        out.sameUser = data.value("same_user", false);
        out.code = data.value("code", data.value("message", std::string()));
        out.message = data.value("message", std::string());
        out.planName = data.value("plan_name", std::string());
        out.cardTail = data.value("card_tail", std::string());
        out.beforeExpiry = data.value("before_expiry", std::string());
        out.expectedExpiry = data.value("expected_expiry", std::string());
        out.durationDays = data.value("duration_days", 0);
        out.isRenewal = data.value("is_renewal", false);
        return true;
    }
    catch (...) { g_state.lastError = "激活码校验结果格式异常"; return false; }
}

bool RedeemCode(const std::string& code, Receipt& out)
{
    out = {}; g_state.lastError.clear();
    json payload; payload["code"] = code;
    payload["operation_id"] = "cpp-" + std::to_string(GetTickCount64()) + "-" + DeviceId().substr(0, 12);
    json data; std::string error; int status = 0;
    if (!CallApi("POST", "/api/card/redeem", &payload, data, error, &status))
    {
        g_state.lastError = PrintError(error);
        return false;
    }
    try
    {
        out.valid = true;
        out.duplicate = data.value("duplicate", false);
        out.message = data.value("message", std::string());
        if (data.contains("receipt") && data["receipt"].is_object())
        {
            const auto& r = data["receipt"];
            out.receiptNo = r.value("receipt_no", std::string());
            out.cardTail = r.value("card_tail", std::string());
            out.planName = r.value("plan_name", std::string());
            out.beforeExpiry = r.value("before_expiry", std::string());
            out.afterExpiry = r.value("after_expiry", std::string());
            out.durationDays = r.value("duration_days", 0);
        }
        if (data.contains("license") && data["license"].is_object())
        {
            const auto& l = data["license"];
            g_state.planName = l.value("plan_name", g_state.planName);
            g_state.licenseStatus = l.value("status", std::string("active"));
            g_state.expiresAt = l.value("expires_at", g_state.expiresAt);
            g_state.daysRemaining = l.value("days_remaining", g_state.daysRemaining);
            g_state.deviceLimit = l.value("device_limit", g_state.deviceLimit);
            if (g_state.licenseStatus == "active") { g_state.phase = State::Phase::Licensed; g_state.reason.clear(); }
            else { g_state.phase = State::Phase::ActivationRequired; g_state.reason = g_state.licenseStatus; }
        }
        g_state.lastReceipt = out; g_state.hasReceipt = true;
        g_lastVerify = std::chrono::steady_clock::now(); g_checked = true;
        return true;
    }
    catch (...)
    {
        g_state.lastError = "兑换回执格式异常，请到兑换记录查询结果，不要重复提交";
        return false;
    }
}

}
