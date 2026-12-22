#pragma once

#include <string>

// Client-side authorization state for DJJ / 大将军.
// All entitlement decisions are made by the Cloudflare Worker; the client only
// renders the latest server response and gates UI/output on it.
namespace DjjAuth
{
struct CardPreview
{
    bool valid = false;
    bool sameUser = false;
    std::string code;
    std::string message;
    std::string planName;
    std::string cardTail;
    std::string beforeExpiry;
    std::string expectedExpiry;
    int durationDays = 0;
    bool isRenewal = false;
};

struct Receipt
{
    bool valid = false;
    bool duplicate = false;
    std::string receiptNo;
    std::string cardTail;
    std::string planName;
    std::string beforeExpiry;
    std::string afterExpiry;
    int durationDays = 0;
    std::string message;
};

// reason values: none, expired, paused, revoked, device_limit, device_unbound, account_restricted, network, server
struct State
{
    enum class Phase { Checking, Unauthenticated, ActivationRequired, Licensed };
    Phase phase = Phase::Checking;
    bool busy = false;
    bool remember = false;
    std::string email;
    std::string displayName;
    std::string accountStatus;
    std::string reason;
    std::string planName;
    std::string licenseStatus;
    std::string expiresAt;
    int daysRemaining = 0;
    int deviceLimit = 1;
    int activeDevices = 0;
    bool deviceBound = false;
    std::string lastError;
    std::string lastInfo;
    Receipt lastReceipt;
    bool hasReceipt = false;
    std::string serverTime;
};

void Initialize();
void SetPreviewLogin(bool enabled);
void SetBypass(bool enabled);
void Tick();
bool NeedsGate();
bool IsLicensed();
State& Get();

bool Login(const std::string& email, const std::string& password, bool remember);
bool Logout();
bool PreviewCode(const std::string& code, CardPreview& out);
bool RedeemCode(const std::string& code, Receipt& out);
bool Refresh();
void ClearError();
void ClearReceipt();
void RequestExit();
bool ExitRequested();

std::string DeviceId();
std::string DeviceName();
}
