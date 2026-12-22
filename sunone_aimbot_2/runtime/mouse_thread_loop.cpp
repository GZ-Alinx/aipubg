#define _WINSOCKAPI_
#include <winsock2.h>
#include <Windows.h>
#include "overlay/djj_auth.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <map>
#include <string>
#include <limits>
#include <optional>
#include <unordered_map>
#include <vector>

#include "capture.h"
#include "mouse.h"
#include "AimbotTarget.h"
#include "config.h"
#include "detection_buffer.h"
#include "runtime/input_state.h"
#include "keyboard/graph_key_state.h"
#include "runtime/thread_loops.h"
#include "nodes/node_graph.h"
#include "nodes/vision_outputs.h"
#include "nodes/vision_runtime.h"
#include "runtime/recoil_profiles.h"

namespace
{
constexpr int kPredictedOnlyMoveGraceFrames = 3;
constexpr double kPredictedOnlyMoveGraceSec =
    static_cast<double>(kPredictedOnlyMoveGraceFrames) / 60.0;
constexpr int kPredictedOnlyMoveStalePadMs = 16;

double trackerFrameIntervalSec(int captureFpsValue)
{
    return 1.0 / std::clamp(
        static_cast<double>((captureFpsValue > 0) ? captureFpsValue : 60), 15.0, 500.0);
}

bool allowPredictedOnlyMove(
    int activeTrackId, bool hasActiveTarget,
    const LockedTargetInfo& lockInfo, int captureFpsValue)
{
    if (activeTrackId != lockInfo.trackId || !hasActiveTarget || lockInfo.missedFrames <= 0)
        return false;
    const double frameDtSec = trackerFrameIntervalSec(captureFpsValue);
    const double missedSec = static_cast<double>(lockInfo.missedFrames) * frameDtSec;
    return missedSec <= kPredictedOnlyMoveGraceSec + frameDtSec * 0.51;
}

int trackerStaleTimeoutMs(int captureFpsValue)
{
    const int frameBasedMs = 2000 / std::max(1, captureFpsValue);
    const int graceBasedMs = static_cast<int>(kPredictedOnlyMoveGraceSec * 1000.0 + 0.5) +
        kPredictedOnlyMoveStalePadMs;
    return std::clamp(std::max(frameBasedMs, graceBasedMs), 25, 180);
}

struct SelectionState
{
    MultiTargetTracker tracker;
    std::optional<AimbotTarget> target;
    int trackId = -1;
    std::int64_t version = -1;
    bool observed = false;
    bool moveEligible = false;
    double confidence = 0.0;
    double velocityX = 0.0, velocityY = 0.0;
    int missedFrames = 0;
    std::chrono::steady_clock::time_point updatedAt{};
};

// PUBG's displayed magazine count is centred near the bottom of the gameplay
// HUD. The ROI was checked against real 1280x720 and 1920x1080 PUBG PC gameplay:
// red zero glyphs are about 10x20 px at 720p and 16x30 px at 1080p, with the
// glyph top around 91% of screen height. 90x64 px at 1440 height (top y=1296),
// centred horizontally and scaled by screen height, leaves a little margin
// above the glyph. A red '0' has a hollow centre; this separates it from solid
// red damage/flash patches. Screen pixels only.
bool HasRedZeroGlyph(const cv::Mat& bgra)
{
    if (bgra.empty() || bgra.type() != CV_8UC4 || bgra.cols < 10 || bgra.rows < 10)
        return false;
    cv::Mat bgr, hsv, low, high, red;
    cv::cvtColor(bgra, bgr, cv::COLOR_BGRA2BGR);
    cv::cvtColor(bgr, hsv, cv::COLOR_BGR2HSV);
    cv::inRange(hsv, cv::Scalar(0, 90, 70), cv::Scalar(14, 255, 255), low);
    cv::inRange(hsv, cv::Scalar(165, 90, 70), cv::Scalar(179, 255, 255), high);
    cv::bitwise_or(low, high, red);
    std::vector<std::vector<cv::Point>> contours;
    std::vector<cv::Vec4i> hierarchy;
    cv::findContours(red, contours, hierarchy, cv::RETR_CCOMP, cv::CHAIN_APPROX_SIMPLE);
    int redGlyphs = 0;
    int redZeroGlyphs = 0;
    for (std::size_t i = 0; i < contours.size(); ++i)
    {
        if (hierarchy[i][3] != -1) continue; // outer contours only
        const cv::Rect r = cv::boundingRect(contours[i]);
        if (r.height < std::max(5, static_cast<int>(std::lround(bgra.rows * 0.45))))
            continue;
        if (r.width < 2 || r.width > bgra.cols / 2 || r.width > r.height)
            continue;
        if (cv::contourArea(contours[i]) < bgra.rows * bgra.cols * 0.015)
            continue;
        ++redGlyphs;
        // Zero has exactly one central hole. Six/nine also have a hole but off
        // centre; eight has two holes and will fail the single-hole check.
        int holes = 0;
        double holeArea = 0.0;
        double holeCenterY = 0.0;
        for (int k = hierarchy[i][2]; k >= 0; k = hierarchy[k][0])
        {
            ++holes;
            const double area = cv::contourArea(contours[k]);
            if (area > holeArea)
            {
                holeArea = area;
                const cv::Moments m = cv::moments(contours[k]);
                holeCenterY = m.m00 > 0 ? m.m01 / m.m00 : r.y;
            }
        }
        if (holes == 1 && holeArea >= r.width * r.height * 0.12 &&
            holeCenterY >= r.y + r.height * 0.34 && holeCenterY <= r.y + r.height * 0.66)
            ++redZeroGlyphs;
    }
    // Low-ammo counts can turn the whole number red/yellow. "10", "20", "30"
    // and "40" contain a red zero glyph, which used to be mistaken for an empty
    // magazine and silently cut all recoil compensation after 30 rounds of a
    // 40-round extended mag. Only a SINGLE red glyph shaped like 0 means empty.
    return redGlyphs == 1 && redZeroGlyphs == 1;
}

bool HasWhiteAmmoDigits(const cv::Mat& bgra)
{
    if (bgra.empty() || bgra.type() != CV_8UC4 || bgra.cols < 10 || bgra.rows < 10)
        return false;
    cv::Mat gray, bright;
    cv::cvtColor(bgra, gray, cv::COLOR_BGRA2GRAY);
    cv::threshold(gray, bright, 190, 255, cv::THRESH_BINARY);
    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(bright, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    for (const auto& contour : contours)
    {
        const cv::Rect r = cv::boundingRect(contour);
        if (r.height < std::max(5, static_cast<int>(std::lround(bgra.rows * 0.45))))
            continue;
        if (r.width < 2 || r.width > bgra.cols / 2 || r.width > r.height)
            continue;
        return true;
    }
    return false;
}

// Returns false on a failed screen copy. The caller then keeps its previous
// ammo state. normalDigits means white (loaded) ammo digits are visible; a red
// zero and normal digits are mutually exclusive in this small HUD strip.
bool CaptureAmmoHudState(bool& redZero, bool& normalDigits)
{
    redZero = false;
    normalDigits = false;
    const int sw = ::GetSystemMetrics(SM_CXSCREEN);
    const int sh = ::GetSystemMetrics(SM_CYSCREEN);
    if (sw < 640 || sh < 480) return false;
    const double scale = std::clamp(static_cast<double>(sh) / 1440.0, 0.5, 2.0);
    const int roiW = std::max(10, static_cast<int>(std::lround(90.0 * scale)));
    const int roiH = std::max(8, static_cast<int>(std::lround(64.0 * scale)));
    const int x = (sw - roiW) / 2;
    const int y = static_cast<int>(std::lround(sh * (1296.0 / 1440.0)));
    if (x < 0 || y < 0 || x + roiW > sw || y + roiH > sh) return false;

    HDC screen = ::GetDC(nullptr);
    if (!screen) return false;
    HDC memory = ::CreateCompatibleDC(screen);
    HBITMAP bitmap = memory ? ::CreateCompatibleBitmap(screen, roiW, roiH) : nullptr;
    if (!memory || !bitmap)
    {
        if (bitmap) ::DeleteObject(bitmap);
        if (memory) ::DeleteDC(memory);
        ::ReleaseDC(nullptr, screen);
        return false;
    }
    HGDIOBJ old = ::SelectObject(memory, bitmap);
    const BOOL blt = old ? ::BitBlt(memory, 0, 0, roiW, roiH, screen, x, y, SRCCOPY | CAPTUREBLT) : FALSE;
    if (old) ::SelectObject(memory, old);

    bool success = false;
    if (blt)
    {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = roiW;
        info.bmiHeader.biHeight = -roiH; // top-down DIB
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        cv::Mat bgra(roiH, roiW, CV_8UC4);
        if (::GetDIBits(memory, bitmap, 0, roiH, bgra.data, &info, DIB_RGB_COLORS) == roiH)
        {
            const bool whiteDigits = HasWhiteAmmoDigits(bgra);
            const bool zeroOnly = HasRedZeroGlyph(bgra);
            redZero = zeroOnly && !whiteDigits;
            normalDigits = !redZero && whiteDigits;
            success = true;
        }
    }
    ::DeleteObject(bitmap);
    ::DeleteDC(memory);
    ::ReleaseDC(nullptr, screen);
    return success;
}

bool ContainsNoCase(const wchar_t* haystack, const wchar_t* needle)
{
    if (!haystack || !needle || !*needle) return false;
    const size_t haystackLength = std::wcslen(haystack);
    const size_t needleLength = std::wcslen(needle);
    if (needleLength > haystackLength) return false;
    for (size_t i = 0; i + needleLength <= haystackLength; ++i)
    {
        size_t j = 0;
        for (; j < needleLength; ++j)
            if (std::towlower(haystack[i + j]) != std::towlower(needle[j])) break;
        if (j == needleLength) return true;
    }
    return false;
}

// Safety gate: only PUBG's foreground window should produce mouse output.
// PUBG is an Unreal Engine game (window class UnrealWindow, executable
// TslGame.exe). Process-name lookup is preferred but class is also checked so
// the guard still works when anti-cheat blocks process handle access.
bool IsPubgForegroundWindow()
{
    const HWND foreground = ::GetForegroundWindow();
    if (!foreground) return false;

    wchar_t windowClass[128] = {};
    if (::GetClassNameW(foreground, windowClass, 128) > 0 &&
        ContainsNoCase(windowClass, L"UnrealWindow"))
        return true;

    DWORD processId = 0;
    ::GetWindowThreadProcessId(foreground, &processId);
    if (processId != 0)
    {
        HANDLE process = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
        if (process)
        {
            wchar_t imagePath[MAX_PATH] = {};
            DWORD length = MAX_PATH;
            if (::QueryFullProcessImageNameW(process, 0, imagePath, &length))
            {
                const wchar_t* baseName = imagePath;
                for (const wchar_t* p = imagePath; *p; ++p)
                    if (*p == L'\\' || *p == L'/') baseName = p + 1;
                if (ContainsNoCase(baseName, L"tslgame") || ContainsNoCase(baseName, L"pubg"))
                {
                    ::CloseHandle(process);
                    return true;
                }
            }
            ::CloseHandle(process);
        }
    }
    return false;
}

// --- Weapon HUD recognition -------------------------------------------------
// The HUD draws the two weapon slots at fixed right-anchored positions (the
// reference 3440x1440 layout is 206x53 at x=2808, y=1262/1345). The exemplar
// bank is a compact projection of real PUBG HUD icon captures; see
// docs/weapon_scope_recognition.md. Recognition is only accepted at high
// confidence; otherwise the previous weapon profile is kept.
struct WeaponHudRecognition
{
    bool valid = false;
    std::string code;
    int classId = -1; // 0 auto rifle/SMG/LMG, 1 DMR, 2 bolt-action, 3 other
    float similarity = 0.0f;
    float margin = 0.0f;
};

float PercentileValue(std::vector<float> values, double percentile)
{
    if (values.empty()) return 0.0f;
    std::sort(values.begin(), values.end());
    const double position = (static_cast<double>(values.size()) - 1.0) * percentile;
    const size_t lo = static_cast<size_t>(std::floor(position));
    const size_t hi = std::min(values.size() - 1, lo + 1);
    const float fraction = static_cast<float>(position - static_cast<double>(lo));
    return values[lo] + (values[hi] - values[lo]) * fraction;
}

float HighlightScore(const cv::Mat& bgr)
{
    if (bgr.empty() || bgr.type() != CV_8UC3) return 0.0f;
    cv::Mat f, bg, diff;
    bgr.convertTo(f, CV_32FC3);
    cv::GaussianBlur(f, bg, cv::Size(31, 31), 10.0);
    cv::subtract(f, bg, diff);
    diff *= 2.0f;
    for (int y = 0; y < diff.rows; ++y)
    {
        float* row = diff.ptr<float>(y);
        for (int k = 0; k < diff.cols * 3; ++k)
            row[k] = std::clamp(row[k], 0.0f, 255.0f);
    }
    cv::Mat sig8, gray, grayF;
    diff.convertTo(sig8, CV_8UC3);
    cv::cvtColor(sig8, gray, cv::COLOR_BGR2GRAY);
    gray.convertTo(grayF, CV_32FC1);
    std::vector<float> dewhite(grayF.begin<float>(), grayF.end<float>());
    std::vector<float> redGreen;
    redGreen.reserve(bgr.rows * bgr.cols);
    for (int y = 0; y < bgr.rows; ++y)
    {
        const cv::Vec3b* row = bgr.ptr<cv::Vec3b>(y);
        for (int x = 0; x < bgr.cols; ++x)
            redGreen.push_back(static_cast<float>(row[x][2]) - static_cast<float>(row[x][1]));
    }
    return std::max(PercentileValue(std::move(dewhite), 0.95),
        PercentileValue(std::move(redGreen), 0.90));
}

bool WeaponHudDrawn(const cv::Mat& bgr)
{
    if (bgr.empty()) return false;
    cv::Mat gray, lap;
    if (bgr.channels() == 3) cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);
    else gray = bgr;
    cv::Laplacian(gray, lap, CV_32F);
    cv::Scalar mean, stddev;
    cv::meanStdDev(lap, mean, stddev);
    return stddev[0] * stddev[0] >= 12.0;
}

bool WeaponHudFeature(const cv::Mat& bgr, std::vector<float>& out)
{
    out.clear();
    if (bgr.empty() || bgr.type() != CV_8UC3) return false;
    cv::Mat f, bg, diff;
    bgr.convertTo(f, CV_32FC3);
    cv::GaussianBlur(f, bg, cv::Size(31, 31), 10.0);
    cv::subtract(f, bg, diff);
    diff *= 2.0f;
    for (int y = 0; y < diff.rows; ++y)
    {
        float* row = diff.ptr<float>(y);
        for (int k = 0; k < diff.cols * 3; ++k)
            row[k] = std::clamp(row[k], 0.0f, 255.0f);
    }
    cv::Mat sig8, gray, grayF;
    diff.convertTo(sig8, CV_8UC3);
    cv::cvtColor(sig8, gray, cv::COLOR_BGR2GRAY);
    gray.convertTo(grayF, CV_32FC1);
    std::vector<float> values(grayF.begin<float>(), grayF.end<float>());
    const float p99 = PercentileValue(values, 0.99);
    if (p99 < 1e-3f) return false;
    out.resize(values.size());
    for (size_t i = 0; i < values.size(); ++i) out[i] = values[i] / p99;
    return true;
}

class WeaponHudBank
{
public:
    static WeaponHudBank& Instance()
    {
        static WeaponHudBank bank;
        return bank;
    }

    bool EnsureLoaded()
    {
        if (attempted_) return loaded_;
        attempted_ = true;
        loaded_ = Load("models/weapon_hud_bank.bin") || Load("weapon_hud_bank.bin");
        if (!loaded_)
            std::cerr << "[WeaponHUD] models/weapon_hud_bank.bin not found; "
                         "automatic weapon recognition stays disabled." << std::endl;
        return loaded_;
    }

    bool Recognize(const cv::Mat& bgr, WeaponHudRecognition& result) const
    {
        result = WeaponHudRecognition{};
        if (!loaded_ || bgr.empty() || bgr.type() != CV_8UC3) return false;
        if (bgr.cols != 206 || bgr.rows != 53) return false;
        if (!WeaponHudDrawn(bgr)) return false;
        std::vector<float> f;
        if (!WeaponHudFeature(bgr, f) || static_cast<int>(f.size()) != featureDim_) return false;

        std::vector<float> q(static_cast<size_t>(dims_), 0.0f);
        double normSq = 0.0;
        for (int d = 0; d < dims_; ++d)
        {
            const float* row = &basis_[static_cast<size_t>(d) * featureDim_];
            double sum = 0.0;
            for (int k = 0; k < featureDim_; ++k)
                sum += static_cast<double>(f[k] - mean_[k]) * row[k];
            q[static_cast<size_t>(d)] = static_cast<float>(sum);
            normSq += sum * sum;
        }
        if (normSq < 1e-12) return false;
        const float norm = static_cast<float>(std::sqrt(normSq));
        for (float& v : q) v /= norm;

        std::vector<float> best(static_cast<size_t>(codeCount_), -1.0f);
        for (size_t i = 0; i < labels_.size(); ++i)
        {
            const float* row = &proj_[i * static_cast<size_t>(dims_)];
            double sum = 0.0;
            for (int d = 0; d < dims_; ++d) sum += static_cast<double>(row[d]) * q[d];
            const int code = labels_[i];
            if (code >= 0 && code < codeCount_)
                best[static_cast<size_t>(code)] = std::max(best[static_cast<size_t>(code)], static_cast<float>(sum));
        }
        int bestIndex = -1;
        float bestScore = -2.0f, secondScore = -2.0f;
        for (int i = 0; i < codeCount_; ++i)
        {
            if (best[i] > bestScore) { secondScore = bestScore; bestScore = best[i]; bestIndex = i; }
            else if (best[i] > secondScore) secondScore = best[i];
        }
        if (bestIndex < 0) return false;
        result.valid = true;
        result.code = codes_[static_cast<size_t>(bestIndex)];
        result.classId = codeClass_[static_cast<size_t>(bestIndex)];
        result.similarity = bestScore;
        result.margin = bestScore - secondScore;
        return true;
    }

private:
    bool Load(const char* path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file) return false;
        char magic[8] = {};
        file.read(magic, 8);
        if (!file || std::memcmp(magic, "WHBANK1\0", 8) != 0) return false;
        std::uint32_t version = 0, dims = 0, featureDim = 0, codeCount = 0, sampleCount = 0;
        file.read(reinterpret_cast<char*>(&version), 4);
        file.read(reinterpret_cast<char*>(&dims), 4);
        file.read(reinterpret_cast<char*>(&featureDim), 4);
        file.read(reinterpret_cast<char*>(&codeCount), 4);
        file.read(reinterpret_cast<char*>(&sampleCount), 4);
        if (!file || version != 1 || dims == 0 || dims > 512 || featureDim == 0 || featureDim > 500000 ||
            codeCount == 0 || codeCount > 512 || sampleCount == 0 || sampleCount > 20000)
            return false;
        std::vector<std::string> codes;
        for (std::uint32_t i = 0; i < codeCount; ++i)
        {
            std::uint16_t length = 0;
            file.read(reinterpret_cast<char*>(&length), sizeof(length));
            if (!file || length == 0 || length > 64) return false;
            std::string code(length, '\0');
            file.read(code.data(), length);
            if (!file) return false;
            codes.push_back(std::move(code));
        }
        std::vector<unsigned char> classes(codeCount);
        file.read(reinterpret_cast<char*>(classes.data()), static_cast<std::streamsize>(classes.size()));
        if (!file) return false;
        std::vector<float> mean(featureDim), basis(static_cast<size_t>(dims) * featureDim), proj(static_cast<size_t>(sampleCount) * dims);
        std::vector<std::uint16_t> labels(sampleCount);
        file.read(reinterpret_cast<char*>(mean.data()), static_cast<std::streamsize>(mean.size() * sizeof(float)));
        file.read(reinterpret_cast<char*>(basis.data()), static_cast<std::streamsize>(basis.size() * sizeof(float)));
        file.read(reinterpret_cast<char*>(proj.data()), static_cast<std::streamsize>(proj.size() * sizeof(float)));
        file.read(reinterpret_cast<char*>(labels.data()), static_cast<std::streamsize>(labels.size() * sizeof(std::uint16_t)));
        if (!file) return false;
        for (std::uint16_t label : labels) if (label >= codeCount) return false;
        dims_ = static_cast<int>(dims); featureDim_ = static_cast<int>(featureDim); codeCount_ = static_cast<int>(codeCount);
        codes_ = std::move(codes); codeClass_ = std::move(classes); mean_ = std::move(mean);
        basis_ = std::move(basis); proj_ = std::move(proj); labels_ = std::move(labels);
        return true;
    }

    bool attempted_ = false;
    bool loaded_ = false;
    int dims_ = 0, featureDim_ = 0, codeCount_ = 0;
    std::vector<std::string> codes_;
    std::vector<unsigned char> codeClass_;
    std::vector<float> mean_, basis_, proj_;
    std::vector<std::uint16_t> labels_;
};

bool CaptureWeaponHudPair(cv::Mat& top, cv::Mat& bottom, int offsetRefX = 0, int offsetRefY = 0)
{
    const int sw = ::GetSystemMetrics(SM_CXSCREEN);
    const int sh = ::GetSystemMetrics(SM_CYSCREEN);
    if (sw < 640 || sh < 480) return false;
    const double scale = static_cast<double>(sh) / 1440.0;
    const int slotW = std::max(20, static_cast<int>(std::lround(206.0 * scale)));
    const int slotH = std::max(8, static_cast<int>(std::lround(53.0 * scale)));
    const int x = sw - static_cast<int>(std::lround((426.0 + 206.0) * scale)) + static_cast<int>(std::lround(offsetRefX * scale));
    const int topY = static_cast<int>(std::lround(1262.0 * scale)) + static_cast<int>(std::lround(offsetRefY * scale));
    const int bottomY = static_cast<int>(std::lround(1345.0 * scale)) + static_cast<int>(std::lround(offsetRefY * scale));
    const int unionH = bottomY + slotH - topY;
    if (x < 0 || topY < 0 || x + slotW > sw || topY + unionH > sh || unionH <= 0) return false;

    HDC screen = ::GetDC(nullptr);
    if (!screen) return false;
    HDC memory = ::CreateCompatibleDC(screen);
    HBITMAP bitmap = memory ? ::CreateCompatibleBitmap(screen, slotW, unionH) : nullptr;
    if (!memory || !bitmap)
    {
        if (bitmap) ::DeleteObject(bitmap);
        if (memory) ::DeleteDC(memory);
        ::ReleaseDC(nullptr, screen);
        return false;
    }
    HGDIOBJ old = ::SelectObject(memory, bitmap);
    const BOOL blt = old ? ::BitBlt(memory, 0, 0, slotW, unionH, screen, x, topY, SRCCOPY | CAPTUREBLT) : FALSE;
    if (old) ::SelectObject(memory, old);
    bool success = false;
    if (blt)
    {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = slotW;
        info.bmiHeader.biHeight = -unionH;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        cv::Mat bgra(unionH, slotW, CV_8UC4);
        if (::GetDIBits(memory, bitmap, 0, unionH, bgra.data, &info, DIB_RGB_COLORS) == unionH)
        {
            cv::Mat bgr;
            cv::cvtColor(bgra, bgr, cv::COLOR_BGRA2BGR);
            cv::Mat topCrop = bgr(cv::Rect(0, 0, slotW, slotH)).clone();
            cv::Mat bottomCrop = bgr(cv::Rect(0, bottomY - topY, slotW, slotH)).clone();
            const int interpolation = (slotW >= 206) ? cv::INTER_AREA : cv::INTER_LINEAR;
            cv::resize(topCrop, top, cv::Size(206, 53), 0, 0, interpolation);
            cv::resize(bottomCrop, bottom, cv::Size(206, 53), 0, 0, interpolation);
            success = true;
        }
    }
    ::DeleteObject(bitmap);
    ::DeleteDC(memory);
    ::ReleaseDC(nullptr, screen);
    return success;
}

NodeGraph::Movement ScaleMovementAxes(const NodeGraph::Movement& input, double scaleX, double scaleY)
{
    if (std::abs(scaleX - 1.0) < 1e-6 && std::abs(scaleY - 1.0) < 1e-6) return input;
    NodeGraph::Movement out = input;
    out.steps.clear();
    out.steps.reserve(input.steps.size());
    for (const auto& step : input.steps)
    {
        out.steps.push_back({static_cast<int>(std::lround(std::clamp(step.dx * scaleX, -32767.0, 32767.0))),
            static_cast<int>(std::lround(std::clamp(step.dy * scaleY, -32767.0, 32767.0)))});
    }
    if (out.hasPreciseCounts)
    {
        out.preciseCounts.x *= scaleX;
        out.preciseCounts.y *= scaleY;
    }
    return out;
}

}

std::atomic<int> g_weapon_class_detected{-1};
std::atomic<int> g_weapon_confidence_pct{0};
std::atomic<int> g_weapon_hud_margin_pct{0};
std::atomic<const char*> g_weapon_hud_code{nullptr};
std::atomic<bool> g_recoil_pattern_active{false};
std::atomic<const char*> g_recoil_pattern_code{nullptr};

namespace
{
// Keep returned code pointers valid for the UI's atomic reads.
const char* InternWeaponHudCode(const std::string& code)
{
    static std::mutex mutex;
    static std::map<std::string, std::string> names;
    std::lock_guard<std::mutex> lock(mutex);
    const auto inserted = names.emplace(code, code);
    return inserted.first->second.c_str();
}
}

void createInputDevices();
void assignInputDevices();

void mouseThreadFunction(MouseThread& mouseThread)
{
    struct StopOnExit
    {
        MouseThread& mouse;
        ~StopOnExit() { graphAimActive = false; mouse.stop(); }
    } stopOnExit{ mouseThread };

    int lastVersion = -1;
    const auto runtimeStartedAt = std::chrono::steady_clock::now();
    NodeGraph::DetectionStream detections;
    std::chrono::steady_clock::time_point detectionTimestamp{};
    auto lastDetectionArrival = std::chrono::steady_clock::time_point::min();
    // Selection is state owned by Target Selection nodes. No tracker or target
    // algorithm executes unless an evaluated graph requests its selection mode.
    std::unordered_map<int, SelectionState> selectionStates;
    int appliedDetectionResolution = -1;
    std::uint64_t controlGeneration = detectionBuffer.currentGeneration();
    std::uint64_t graphRevision = 0;
    struct PredictionCache { NodeGraph::Point input; NodeGraph::Point output; std::int64_t version=-1; };
    std::unordered_map<int, PredictionCache> predictionCache;
    struct MotionCache {NodeGraph::Point input;NodeGraph::MotionData output;std::int64_t version=-1;};
    std::unordered_map<int,MotionCache> motionCache;
    double observationDelaySeconds=0;
    std::unordered_map<int, NodeGraph::Movement> windCache;
    bool inputWasCaptured = false;
    double recoilRemainder = 0.0;
    bool ammoHudEmpty = false;
    bool ammoBlockedLogged = false;
    std::chrono::steady_clock::time_point lastTargetSeenAt{};
    std::chrono::steady_clock::time_point lastAmmoHudSample{};
    std::chrono::steady_clock::time_point lastForegroundCheck{};
    bool safetyForegroundOnlyLast = false;
    bool foregroundAllowsOutput = true;
    int recognizedWeaponClass = -1;
    std::string recognizedWeaponCode;
    std::string lastLoggedWeaponCode;
    std::string lastFallbackLoggedCode;
    std::chrono::steady_clock::time_point lastWeaponHudSample{};
    std::chrono::steady_clock::time_point lastWeaponHudWarn{};
    std::string recoilPatternCode;
    const RecoilProfiles::Profile* recoilPatternProfile = nullptr;
    bool recoilPatternRunning = false;
    int recoilPatternNextStep = 0;
    double recoilPatternNextAt = 0.0;
    double recoilPatternAccX = 0.0, recoilPatternAccY = 0.0;
    std::chrono::steady_clock::time_point recoilPatternStart{};

    auto resetSelections = [&]() {
        recoilRemainder = 0.0;
        recoilPatternRunning = false;
        recoilPatternCode.clear();
        recoilPatternProfile = nullptr;
        recoilPatternNextStep = 0;
        recoilPatternNextAt = 0.0;
        recoilPatternAccX = 0.0;
        recoilPatternAccY = 0.0;
        lastTargetSeenAt = {};
        selectionStates.clear();
        predictionCache.clear();
        motionCache.clear();
        windCache.clear();
        mouseThread.clearFuturePositions();
        mouseThread.resetPrediction();
        std::lock_guard<std::mutex> lk(g_trackerDebugMutex);
        g_trackerDebugTracks.clear();
        g_trackerLockedId = -1;
    };

    while (!shouldExit)
    {
        g_recoil_pattern_active.store(false, std::memory_order_relaxed);
        g_recoil_pattern_code.store(nullptr, std::memory_order_relaxed);
        // License gate: the caller starts this worker only after login, and a
        // revoked/expired/revalidated session stops all mouse output here.
        if (!DjjAuth::IsLicensed())
        {
            mouseThread.clearFuturePositions();
            mouseThread.resetPrediction();
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        bool hasNewDetection = false;
        int detectionResolution = 0;
        int aimDeadzonePx = 0;
        bool ammoGuardEnabled = false;
        bool safetyForegroundOnly = false;
        float recoilTargetHoldSec = 3.0f;
        bool weaponAutoRecognize = false;
        float weaponConfidenceThreshold = 0.90f;
        bool recoilPatternEnabled = true;
        float recoilPatternStrength = 1.0f;
        bool recoilFollowAim = false;
        float recoilGameAdsSensitivity = 50.0f;
        float recoilGameScopeSensitivity = 50.0f;
        float recoilGameVerticalMultiplier = 1.0f;
        float recoilFallbackStrength = 1.4f;
        int weaponProfile = 0;
        int scopeProfile = 1;
        float aimSpeedXMult = 1.0f, aimSpeedYMult = 1.0f;
        float aimSpeedDmrMult = 1.0f, aimSpeedBoltMult = 1.0f;
        float scopeRecoil2x = 1.69f, scopeRecoil3x = 2.46f, scopeRecoil4x = 3.27f;
        float scopeRecoil6x = 4.90f, scopeRecoil8x = 6.50f;
        float weaponRecoilDmr = 1.0f, weaponRecoilBolt = 1.0f;
        bool pausedNow = false;
        std::uint64_t observationGeneration = controlGeneration;

        {
            std::lock_guard<std::mutex> cfgLock(configMutex);
            detectionResolution = config.detection_resolution;
            aimDeadzonePx = config.aim_deadzone_px;
            ammoGuardEnabled = config.ammo_guard_enabled;
            safetyForegroundOnly = config.safety_foreground_only;
            recoilTargetHoldSec = config.recoil_target_hold_sec;
            weaponAutoRecognize = config.weapon_auto_recognize;
            recoilPatternEnabled = config.recoil_pattern_enabled;
            recoilPatternStrength = config.recoil_pattern_strength;
            recoilFollowAim = config.recoil_follow_aim;
            recoilGameAdsSensitivity = config.recoil_game_ads_sensitivity;
            recoilGameScopeSensitivity = config.recoil_game_scope_sensitivity;
            recoilGameVerticalMultiplier = config.recoil_game_vertical_multiplier;
            recoilFallbackStrength = std::clamp(config.easynorecoilstrength, 0.0f, 20.0f);
            weaponProfile = config.weapon_profile;
            scopeProfile = config.scope_profile;
            aimSpeedXMult = config.aim_speed_x_multiplier;
            aimSpeedYMult = config.aim_speed_y_multiplier;
            aimSpeedDmrMult = config.aim_speed_dmr_multiplier;
            aimSpeedBoltMult = config.aim_speed_bolt_multiplier;
            scopeRecoil2x = config.scope_recoil_2x;
            scopeRecoil3x = config.scope_recoil_3x;
            scopeRecoil4x = config.scope_recoil_4x;
            scopeRecoil6x = config.scope_recoil_6x;
            scopeRecoil8x = config.scope_recoil_8x;
            weaponRecoilDmr = config.weapon_recoil_dmr;
            weaponRecoilBolt = config.weapon_recoil_bolt;
        }

        const bool aimingNow = aiming.load();

        {
            std::unique_lock<std::mutex> lock(detectionBuffer.mutex);
            detectionBuffer.cv.wait_for(lock, std::chrono::milliseconds(1), [&] {
                return detectionBuffer.version > lastVersion || shouldExit;
            });
            if (shouldExit)
                break;
            pausedNow = detectionBuffer.paused;
            observationGeneration = detectionBuffer.generation;
            if (detectionBuffer.version > lastVersion)
            {
                detectionTimestamp = detectionBuffer.frameTimestamp;
                lastVersion = detectionBuffer.version;
                hasNewDetection = true;
                lastDetectionArrival = std::chrono::steady_clock::now();
                auto frame=std::make_shared<NodeGraph::DetectionFrame>();
                frame->version=lastVersion;frame->generation=observationGeneration;frame->fresh=true;
                frame->timestampSeconds=std::chrono::duration<double>(detectionTimestamp.time_since_epoch()).count();
                frame->width=frame->height=detectionResolution;
                const auto count=std::min(detectionBuffer.boxes.size(),detectionBuffer.classes.size());
                frame->objects.reserve(count);
                for(std::size_t i=0;i<count;++i)
                {
                    const auto& box=detectionBuffer.boxes[i];
                    frame->objects.push_back({static_cast<double>(box.x),static_cast<double>(box.y),
                        static_cast<double>(box.width),static_cast<double>(box.height),detectionBuffer.classes[i],
                        i<detectionBuffer.confidences.size()?detectionBuffer.confidences[i]:0.0});
                }
                detections=std::move(frame);
            }
        }

        mouseThread.setDetectionGeneration(observationGeneration);
        if (observationGeneration != controlGeneration)
        {
            controlGeneration = observationGeneration;
            resetSelections();
            mouseThread.releaseMouse();
        }

        if (input_method_changed.exchange(false))
        {
            recoilRemainder = 0.0;
            lastTargetSeenAt = {};
            createInputDevices();
            assignInputDevices();
        }

        if(detectionResolution!=appliedDetectionResolution)
        {
            appliedDetectionResolution=detectionResolution;
            mouseThread.setCaptureResolution(detectionResolution);resetSelections();
        }

        const auto requestedRevision = NodeGraph::service().revision();
        if (requestedRevision != graphRevision)
        {
            resetSelections();
            mouseThread.releaseMouse();
            graphRevision = requestedRevision;
        }

        const bool inputCaptured = editorInputCaptured.load();
        if(inputCaptured!=inputWasCaptured)
        {
            resetSelections();
            inputWasCaptured=inputCaptured;
        }
        if (pausedNow)
        {
            recoilRemainder = 0.0;
            recoilPatternRunning = false;
            recoilPatternCode.clear();
            recoilPatternProfile = nullptr;
            recoilPatternNextStep = 0;
            recoilPatternAccX = 0.0;
            recoilPatternAccY = 0.0;
            lastTargetSeenAt = {};
            graphAimActive = false;
            NodeGraph::Context pausedContext;
            pausedContext.inputCaptured = inputCaptured;
            pausedContext.captureFps = captureFps.load();
            NodeGraph::service().evaluate(pausedContext);NodeVision::retainControlDrawings({});
            mouseThread.clearQueuedMoves();
            mouseThread.releaseMouse();
            continue;
        }

        NodeGraph::Context context;
        context.inputCaptured = editorInputCaptured.load();
        context.inputCapturedNow = []{return editorInputCaptured.load();};
        context.aimHeld = aimingNow;
        context.shootHeld = shooting.load();
        context.zoomHeld = zooming.load();
        context.controlActive = graphAimActive.load();
        context.center = { detectionResolution * 0.5, detectionResolution * 0.5 };
        context.captureFps = captureFps.load();
        context.elapsedSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - runtimeStartedAt).count();
        context.detectionsAvailable = lastVersion >= 0;
        context.detections = detections;
        if(hasNewDetection)observationDelaySeconds=std::clamp(std::chrono::duration<double>(std::chrono::steady_clock::now()-detectionTimestamp).count(),0.0,0.35);
        context.observationDelaySeconds=observationDelaySeconds;

        context.selectTarget = [&](int nodeKey,const NodeGraph::DetectionStream& stream,bool lockTarget,const NodeGraph::Node& node) {
            NodeGraph::TargetData selected;
            if(!stream || stream->generation!=controlGeneration) return selected;
            auto& state=selectionStates[nodeKey];
            const int mode=node.kind==NodeGraph::NodeKind::TrackDetections?2:node.kind==NodeGraph::NodeKind::ChooseTarget?1:static_cast<int>(NodeGraph::parameter(node,"mode"));
            TargetSelectionSettings settings;
            settings.classPlayer=static_cast<int>(NodeGraph::parameter(node,"class_player"));
            settings.classHead=static_cast<int>(NodeGraph::parameter(node,"class_head"));
            settings.applyOffsets=NodeGraph::parameter(node,"legacy_offsets")!=0;
            settings.bodyOffset=NodeGraph::parameter(node,"body_y_offset");
            settings.headOffset=NodeGraph::parameter(node,"head_y_offset");
            settings.filterClasses=NodeGraph::parameter(node,"filter_classes")!=0;
            settings.preferHead=NodeGraph::parameter(node,"prefer_head")!=0;
            settings.mergeHeadBody=NodeGraph::parameter(node,"merge_head_body")!=0;
            settings.maxMissedFrames=static_cast<int>(NodeGraph::parameter(node,"max_missed_frames"));
            const bool disableHeadshot=NodeGraph::parameter(node,"disable_headshot")!=0;
            const auto now=std::chrono::steady_clock::now();
            if(state.version!=stream->version)
            {
                std::vector<cv::Rect> boxes;
                std::vector<int> classes;
                std::vector<float> confidences;
                boxes.reserve(stream->objects.size());classes.reserve(stream->objects.size());confidences.reserve(stream->objects.size());
                for(const auto& detection:stream->objects)
                {
                    boxes.emplace_back(static_cast<int>(std::lround(detection.x)),static_cast<int>(std::lround(detection.y)),
                        static_cast<int>(std::lround(detection.width)),static_cast<int>(std::lround(detection.height)));
                    classes.push_back(detection.classId);confidences.push_back(static_cast<float>(detection.confidence));
                }
                state.version=stream->version;state.updatedAt=lastDetectionArrival;
                const int previousTrackId=state.trackId;const bool hadTarget=state.target.has_value();
                const auto observedAt=std::chrono::steady_clock::time_point(
                    std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(stream->timestampSeconds)));
                if(mode==2)
                {
                    state.tracker.update(boxes,classes,static_cast<int>(stream->width),static_cast<int>(stream->height),
                        disableHeadshot,lockTarget,settings,confidences,observedAt);
                    {
                        std::lock_guard<std::mutex> lock(g_trackerDebugMutex);
                        g_trackerDebugTracks=state.tracker.getDebugTracks();g_trackerLockedId=state.tracker.getLockedTrackId();
                    }
                    LockedTargetInfo info;
                    if(state.tracker.getLockedTarget(info))
                    {
                        state.target=info.target;state.trackId=info.trackId;state.observed=info.observedThisFrame;
                        state.confidence=info.confidence;state.velocityX=info.velocityX;state.velocityY=info.velocityY;state.missedFrames=info.missedFrames;
                        state.moveEligible=state.observed||allowPredictedOnlyMove(previousTrackId,hadTarget,info,captureFps.load());
                    }
                    else {state.target.reset();state.trackId=-1;state.observed=state.moveEligible=false;}
                }
                else
                {
                    std::unique_ptr<AimbotTarget> nearest(sortTargets(boxes,classes,static_cast<int>(stream->width),static_cast<int>(stream->height),disableHeadshot,settings));
                    state.target=nearest?std::optional<AimbotTarget>(*nearest):std::nullopt;
                    state.trackId=-1;state.observed=state.moveEligible=nearest!=nullptr;
                    state.velocityX=state.velocityY=0;state.missedFrames=0;state.confidence=0;
                    if(nearest)
                    {
                        double closest=std::numeric_limits<double>::max();
                        for(const auto& detection:stream->objects) if(detection.classId==nearest->classId)
                        {
                            const double offset=settings.applyOffsets?(detection.classId==settings.classHead?settings.headOffset:settings.bodyOffset):0.5;
                            const double distance=std::hypot(detection.x+detection.width*0.5-nearest->pivotX,detection.y+detection.height*offset-nearest->pivotY);
                            if(distance<closest){closest=distance;state.confidence=detection.confidence;}
                        }
                    }
                }
            }
            if(state.target&&now-state.updatedAt<=std::chrono::milliseconds(trackerStaleTimeoutMs(captureFps.load())))
            {
                const auto& target=*state.target;
                selected.point={target.pivotX,target.pivotY};
                selected.x=target.x;selected.y=target.y;selected.width=target.w;selected.height=target.h;
                selected.valid=state.observed||state.moveEligible;selected.observed=state.observed;
                selected.fresh=hasNewDetection&&state.moveEligible;selected.classId=target.classId;
                selected.confidence=state.confidence;selected.trackId=state.trackId;
                selected.velocityX=state.velocityX;selected.velocityY=state.velocityY;
                selected.missedFrames=state.missedFrames;
                selected.ageSeconds=std::max(0.0,std::chrono::duration<double>(now-state.updatedAt).count());
                selected.pointPrepared=settings.applyOffsets;
                if(node.kind==NodeGraph::NodeKind::Target&&NodeGraph::parameter(node,"legacy_camera_compensation")!=0)
                {
                    const auto delta=mouseThread.getMotionCompensationSince(detectionTimestamp);
                    selected.point.x-=delta.first;selected.point.y-=delta.second;
                }
            }
            else if(state.target){state.target.reset();state.trackId=-1;state.observed=state.moveEligible=false;}
            return selected;
        };
        context.inScope = [](const NodeGraph::TargetData& target,double multiplier,NodeGraph::Point center) {
            return target.valid&&target.observed&&std::abs(target.x+target.width*0.5-center.x)<target.width*multiplier*0.5&&
                std::abs(target.y+target.height*0.5-center.y)<target.height*multiplier*0.5;
        };
        context.predict = [&](int nodeKey,NodeGraph::Point point,const NodeGraph::Node& node,double lookahead,bool reset) {
            // A drawing branch may sample after the iteration that received
            // this observation. Consume each node's latest unseen version.
            const auto cached=predictionCache.find(nodeKey);
            if(lastVersion>=0&&(cached==predictionCache.end()||cached->second.version!=lastVersion))
            {
                auto predicted=mouseThread.graphPredict(nodeKey,point.x,point.y,detectionTimestamp,node,lookahead,reset);
                predictionCache[nodeKey]={point,{predicted.first,predicted.second},lastVersion};
                if(NodeGraph::parameter(node,"draw_futurePositions")!=0)
                    mouseThread.storeFuturePositions(mouseThread.graphFuturePositions(nodeKey,static_cast<int>(NodeGraph::parameter(node,"prediction_futurePositions"))));
            }
            else if(reset)
            {
                predictionCache.erase(nodeKey);
                mouseThread.graphPredict(nodeKey,point.x,point.y,detectionTimestamp,node,lookahead,true);
            }
            const auto found=predictionCache.find(nodeKey);
            return found==predictionCache.end()?point:NodeGraph::Point{
                point.x+found->second.output.x-found->second.input.x,
                point.y+found->second.output.y-found->second.input.y};
        };
        context.speedCurve = [&](NodeGraph::Point point,NodeGraph::Point center,double maximumDistance,const NodeGraph::Node& node) {
            return mouseThread.graphSpeedCurve(point.x,point.y,center,maximumDistance,node);
        };
        context.estimateMotion=[&](int key,NodeGraph::Point point,const NodeGraph::Node& node,bool reset){
            const auto cached=motionCache.find(key);
            if(lastVersion>=0&&(cached==motionCache.end()||cached->second.version!=lastVersion))motionCache[key]={point,mouseThread.graphEstimateMotion(key,point,detectionTimestamp,node,reset),lastVersion};
            else if(reset){motionCache.erase(key);mouseThread.graphEstimateMotion(key,point,detectionTimestamp,node,true);}
            const auto found=motionCache.find(key);
            if(found==motionCache.end())return NodeGraph::MotionData{point,{},NodeGraph::parameter(node,"kalman_velocity_damping"),false,false};
            auto motion=found->second.output;motion.position.x+=point.x-found->second.input.x;motion.position.y+=point.y-found->second.input.y;return motion;
        };
        context.futureTrail=[&](const NodeGraph::MotionData& motion,double seconds,const NodeGraph::Node& node){
            if(!hasNewDetection)return;
            const int frames=static_cast<int>(NodeGraph::parameter(node,"prediction_futurePositions"));
            const double dt=trackerFrameIntervalSec(captureFps.load());
            std::vector<std::pair<double,double>> points;points.reserve(frames);
            for(int i=1;i<=frames;++i){const auto p=NodeGraph::projectPoint(motion.position,motion.velocity,seconds+i*dt,motion.damping,motion.futureReady);points.emplace_back(p.x,p.y);}
            mouseThread.storeFuturePositions(points);
        };
        context.mouseDelta = [&](NodeGraph::Point point,double speed,NodeGraph::Point center,const NodeGraph::Node& node) {
            return mouseThread.graphMouseDelta(point.x,point.y,speed,center,node);
        };
        context.windMotion = [&](int nodeKey,const NodeGraph::Movement& movement,const NodeGraph::Node& node) {
            if(hasNewDetection)windCache[nodeKey]=mouseThread.graphWindMotion(nodeKey,movement,node);
            const auto found=windCache.find(nodeKey);
            return found==windCache.end()?NodeGraph::Movement{}:found->second;
        };
        context.motionCompensation = [&](NodeGraph::Point point) {
            const auto delta=mouseThread.getMotionCompensationSince(detectionTimestamp);
            return NodeGraph::Point{point.x-delta.first,point.y-delta.second};
        };
        context.keyDown = GraphInput::keyDown;
        context.draw=[&](int key,const NodeGraph::Drawing& drawing,NodeGraph::Point size,const NodeGraph::Node& node){
            return NodeVision::publishDrawingAtRevision(key,drawing,size,node,observationGeneration,graphRevision,true);
        };
        context.drawError=NodeVision::nodeError;

        const auto actions = NodeGraph::service().evaluate(context);
        NodeVision::retainControlDrawings(actions.activeRenderKeys);
        if(editorInputCaptured.load())
        {
            recoilRemainder = 0.0;
            lastTargetSeenAt = {};
            graphAimActive=false;mouseThread.clearQueuedMoves();mouseThread.releaseMouse();continue;
        }
        // If publication raced the pre-evaluation revision snapshot, discard
        // this iteration. The next iteration resets state before using it.
        if (actions.revision != graphRevision)
        {
            graphAimActive = false;
            resetSelections();
            mouseThread.releaseMouse();
            graphRevision = actions.revision;
            continue;
        }

        const auto graphActionNow = std::chrono::steady_clock::now();
        if (safetyForegroundOnly)
        {
            if (!safetyForegroundOnlyLast || lastForegroundCheck.time_since_epoch().count() == 0 ||
                graphActionNow - lastForegroundCheck >= std::chrono::milliseconds(100))
            {
                foregroundAllowsOutput = IsPubgForegroundWindow();
                lastForegroundCheck = graphActionNow;
            }
        }
        else
        {
            foregroundAllowsOutput = true;
            lastForegroundCheck = {};
        }
        safetyForegroundOnlyLast = safetyForegroundOnly;
        const bool foregroundBlocked = safetyForegroundOnly && !foregroundAllowsOutput;
        if (foregroundBlocked) lastTargetSeenAt = {};
        else if (actions.valid && actions.aim) lastTargetSeenAt = graphActionNow;
        const auto recoilHold = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(std::max(0.0f, recoilTargetHoldSec)));
        const bool targetSeenRecently = lastTargetSeenAt.time_since_epoch().count() != 0 &&
            graphActionNow - lastTargetSeenAt <= recoilHold;

        // Per-weapon recoil always needs the specific HUD gun code. The old
        // auto-recognize toggle only controls class-based aim/fallback scaling,
        // so a user who turned it off still gets per-weapon pattern switching.
        const bool wantWeaponHud = weaponAutoRecognize || recoilPatternEnabled;
        if (wantWeaponHud)
        {
            if (!foregroundBlocked &&
                (lastWeaponHudSample.time_since_epoch().count() == 0 ||
                 graphActionNow - lastWeaponHudSample >= std::chrono::milliseconds(100)))
            {
                lastWeaponHudSample = graphActionNow;
                cv::Mat topSlot, bottomSlot;
                if (WeaponHudBank::Instance().EnsureLoaded() && CaptureWeaponHudPair(topSlot, bottomSlot))
                {
                    WeaponHudRecognition bestRejected;
                    float bestRejectedScore = -1.0f;
                    auto evaluatePair = [&](const cv::Mat& top, const cv::Mat& bottom, int refDx, int refDy) -> bool
                    {
                        const float topScore = HighlightScore(top);
                        const float bottomScore = HighlightScore(bottom);
                        if (std::abs(topScore - bottomScore) < 1e-3f) return false;
                        const bool topActive = topScore > bottomScore;
                        const cv::Mat& activeSlot = topActive ? top : bottom;
                        WeaponHudRecognition rec;
                        if (!WeaponHudBank::Instance().Recognize(activeSlot, rec)) return false;
                        // pubg_derecoil's detector decides on the cosine margin
                        // (MARGIN_MIN=0.08), not on absolute similarity; the old
                        // 0.90 similarity gate rejected valid reads (e.g. 720p
                        // Kar98k 0.82-0.84 with a large margin).
                        if (rec.margin < 0.08f || rec.similarity < 0.55f)
                        {
                            if (rec.similarity + rec.margin > bestRejectedScore)
                            {
                                bestRejectedScore = rec.similarity + rec.margin;
                                bestRejected = rec;
                            }
                            return false;
                        }
                        recognizedWeaponClass = rec.classId;
                        recognizedWeaponCode = rec.code;
                        g_weapon_class_detected.store(rec.classId, std::memory_order_relaxed);
                        g_weapon_confidence_pct.store(static_cast<int>(std::lround(rec.similarity * 100.0f)), std::memory_order_relaxed);
                        g_weapon_hud_margin_pct.store(static_cast<int>(std::lround(rec.margin * 100.0f)), std::memory_order_relaxed);
                        g_weapon_hud_code.store(InternWeaponHudCode(rec.code), std::memory_order_relaxed);
                        if (lastLoggedWeaponCode != rec.code)
                        {
                            lastLoggedWeaponCode = rec.code;
                            std::cerr << "[WeaponHUD] " << rec.code << " class=" << rec.classId
                                      << " similarity=" << rec.similarity << " margin=" << rec.margin
                                      << " slot=" << (topActive ? "top" : "bottom")
                                      << " offset=" << refDx << "," << refDy << std::endl;
                        }
                        return true;
                    };

                    bool accepted = evaluatePair(topSlot, bottomSlot, 0, 0);
                    if (!accepted)
                    {
                        // Fallback search for HUD-scale / resolution layouts where
                        // the fixed right-anchored reference coordinates are a few
                        // dozen pixels off. Nominal layout costs nothing when it works.
                        static const int kOffsetsX[] = { -120, -60, 60, 120, -180, 180 };
                        static const int kOffsetsY[] = { -60, -30, 30, 60 };
                        for (int oy : kOffsetsY)
                        {
                            for (int ox : kOffsetsX)
                            {
                                if (CaptureWeaponHudPair(topSlot, bottomSlot, ox, oy) &&
                                    evaluatePair(topSlot, bottomSlot, ox, oy))
                                {
                                    accepted = true;
                                    break;
                                }
                            }
                            if (accepted) break;
                        }
                    }
                    if (!accepted && bestRejected.code.size() && bestRejected.similarity > 0.0f &&
                        (lastWeaponHudWarn.time_since_epoch().count() == 0 ||
                         graphActionNow - lastWeaponHudWarn >= std::chrono::seconds(2)))
                    {
                        lastWeaponHudWarn = graphActionNow;
                        std::cerr << "[WeaponHUD] no confident read: best=" << bestRejected.code
                                  << " similarity=" << bestRejected.similarity << " margin=" << bestRejected.margin
                                  << " (need margin>=0.08, similarity>=0.55)" << std::endl;
                    }
                }
            }
        }
        else
        {
            recognizedWeaponClass = -1;
            recognizedWeaponCode.clear();
            lastWeaponHudSample = {};
            lastLoggedWeaponCode.clear();
            g_weapon_class_detected.store(-1, std::memory_order_relaxed);
            g_weapon_confidence_pct.store(0, std::memory_order_relaxed);
            g_weapon_hud_margin_pct.store(0, std::memory_order_relaxed);
            g_weapon_hud_code.store(nullptr, std::memory_order_relaxed);
        }

        int effectiveWeaponClass = -1;
        if (weaponProfile >= 1 && weaponProfile <= 4) effectiveWeaponClass = weaponProfile - 1;
        else if (weaponAutoRecognize) effectiveWeaponClass = recognizedWeaponClass;
        float classAimScale = 1.0f;
        float classRecoilScale = 1.0f;
        if (effectiveWeaponClass == 1) { classAimScale = aimSpeedDmrMult; classRecoilScale = weaponRecoilDmr; }
        else if (effectiveWeaponClass == 2) { classAimScale = aimSpeedBoltMult; classRecoilScale = weaponRecoilBolt; }
        float scopeRecoil = 1.0f;
        switch (scopeProfile)
        {
            case 2: scopeRecoil = scopeRecoil2x; break;
            case 3: scopeRecoil = scopeRecoil3x; break;
            case 4: scopeRecoil = scopeRecoil4x; break;
            case 5: scopeRecoil = scopeRecoil6x; break;
            case 6: scopeRecoil = scopeRecoil8x; break;
            default: scopeRecoil = 1.0f; break;
        }
        const double recoilMultiplier = static_cast<double>(std::clamp(classRecoilScale, 0.0f, 10.0f)) *
            static_cast<double>(std::clamp(scopeRecoil, 0.0f, 10.0f));
        const double aimScaleX = static_cast<double>(std::clamp(aimSpeedXMult, 0.2f, 3.0f)) *
            static_cast<double>(std::clamp(classAimScale, 0.2f, 3.0f));
        const double aimScaleY = static_cast<double>(std::clamp(aimSpeedYMult, 0.2f, 3.0f)) *
            static_cast<double>(std::clamp(classAimScale, 0.2f, 3.0f));

        // Sample the small bottom-centre ammo strip ~20 Hz. A failed screen
        // copy keeps the previous state rather than assuming a reload finished.
        if (ammoGuardEnabled)
        {
            if (lastAmmoHudSample.time_since_epoch().count() == 0 ||
                graphActionNow - lastAmmoHudSample >= std::chrono::milliseconds(50))
            {
                lastAmmoHudSample = graphActionNow;
                bool redZero = false, normalDigits = false;
                if (CaptureAmmoHudState(redZero, normalDigits))
                {
                    if (redZero) ammoHudEmpty = true;
                    else if (normalDigits) ammoHudEmpty = false;
                    // Neither glyph: HUD hidden/between animations; keep state.
                }
            }
        }
        else ammoHudEmpty = false;
        const bool ammoBlocked = ammoGuardEnabled && ammoHudEmpty;
        if (ammoBlocked != ammoBlockedLogged)
        {
            ammoBlockedLogged = ammoBlocked;
            std::cerr << "[AmmoGuard] " << (ammoBlocked ? "HUD empty -> aim/recoil paused" : "HUD ammo visible -> resumed") << "\n";
        }
        const bool aimInsideDeadzone = actions.valid && actions.aim && aimDeadzonePx > 0 &&
            std::hypot(actions.aimPoint.x - context.center.x, actions.aimPoint.y - context.center.y) <= aimDeadzonePx;

        graphAimActive = actions.valid && actions.aim;
        if (actions.valid && actions.aim && hasNewDetection && !ammoBlocked && !foregroundBlocked && !aimInsideDeadzone)
            for (const auto& movement : actions.movements)
                mouseThread.dispatchGraphMovement(ScaleMovementAxes(movement, aimScaleX, aimScaleY));
        else if (!actions.valid || !actions.aim || ammoBlocked || foregroundBlocked || aimInsideDeadzone)
            mouseThread.clearQueuedMoves();

        // Stateful nodes belong to every evaluated branch, including conditions
        // in Auto Shoot/Recoil. An inactive Aim output cannot clear their history.
        mouseThread.retainGraphStates(actions.activePredictionKeys,actions.activeWindKeys);
        if(actions.activePredictionKeys.empty())mouseThread.clearFuturePositions();
        for(auto it=predictionCache.begin();it!=predictionCache.end();)
            if(std::find(actions.activePredictionKeys.begin(),actions.activePredictionKeys.end(),it->first)==actions.activePredictionKeys.end())it=predictionCache.erase(it);else++it;
        for(auto it=motionCache.begin();it!=motionCache.end();)
            if(std::find(actions.activePredictionKeys.begin(),actions.activePredictionKeys.end(),it->first)==actions.activePredictionKeys.end())it=motionCache.erase(it);else++it;
        for(auto it=windCache.begin();it!=windCache.end();)
            if(std::find(actions.activeWindKeys.begin(),actions.activeWindKeys.end(),it->first)==actions.activeWindKeys.end())it=windCache.erase(it);else++it;
        for(auto it=selectionStates.begin();it!=selectionStates.end();)
            if(std::find(actions.activeSelectionKeys.begin(),actions.activeSelectionKeys.end(),it->first)==actions.activeSelectionKeys.end())it=selectionStates.erase(it);else++it;

        // Scope and activation are explicit graph nodes. Runtime only enforces
        // current observed-target ownership and the capture generation gate.
        if (!ammoBlocked && !foregroundBlocked && actions.valid && actions.autoShoot && actions.shootTarget.valid && actions.shootTarget.observed)
            mouseThread.pressMouse();
        else
            mouseThread.releaseMouse();

        const bool recoilFollowAimAllowed = !recoilFollowAim || actions.aim;
        const bool recoilBaseActive = actions.valid && actions.recoil && !ammoBlocked && !foregroundBlocked && recoilFollowAimAllowed;
        const RecoilProfiles::Profile* activePattern = nullptr;
        if (recoilPatternEnabled && recoilBaseActive && !recognizedWeaponCode.empty())
            activePattern = RecoilProfiles::Find(recognizedWeaponCode.c_str());

        if (activePattern)
        {
            g_recoil_pattern_active.store(true, std::memory_order_relaxed);
            g_recoil_pattern_code.store(activePattern->code, std::memory_order_relaxed);
            // Per-weapon macro-like pattern: fire+ADS gate, independent of target
            // detection. The pattern handles both vertical and horizontal drift.
            if (!recoilPatternRunning || recoilPatternCode != recognizedWeaponCode || recoilPatternProfile != activePattern)
            {
                recoilPatternRunning = true;
                recoilPatternCode = recognizedWeaponCode;
                recoilPatternProfile = activePattern;
                recoilPatternStart = graphActionNow;
                recoilPatternNextStep = 0;
                recoilPatternNextAt = activePattern->steps[0].delayMs;
                recoilPatternAccX = 0.0;
                recoilPatternAccY = 0.0;
                std::cerr << "[RecoilPattern] " << activePattern->code << " source=" << (activePattern->source ? activePattern->source : "?")
                          << " steps=" << activePattern->count << " duration=" << activePattern->totalDurationMs
                          << "ms slider=" << (scopeProfile <= 1 ? recoilGameAdsSensitivity : recoilGameScopeSensitivity)
                          << " vsm=" << recoilGameVerticalMultiplier << "\n";
            }
            double elapsedMs = std::chrono::duration<double, std::milli>(graphActionNow - recoilPatternStart).count();
            const int totalMs = std::max(1, activePattern->totalDurationMs);
            // PUBG sensitivity sliders use a log scale (community consensus:
            // +50 = ~10x turn rate). Measured data is at aim/scope 50 + VSM 1.0.
            // Auto-compensate for the user's actual sliders so the same pattern
            // can be used without forcing their in-game sensitivity.
            const double activeSlider = scopeProfile <= 1 ? static_cast<double>(recoilGameAdsSensitivity) : static_cast<double>(recoilGameScopeSensitivity);
            const double sliderScale = std::pow(10.0, (50.0 - std::clamp(activeSlider, 1.0, 100.0)) / 50.0);
            const double vsmScale = 1.0 / std::clamp(static_cast<double>(recoilGameVerticalMultiplier), 0.25, 4.0);
            const double strength = static_cast<double>(std::clamp(recoilPatternStrength, 0.1f, 3.0f)) * activePattern->factor * sliderScale * vsmScale;
            for (int guard = 0; guard < 64; ++guard)
            {
                while (recoilPatternNextStep < activePattern->count && elapsedMs >= recoilPatternNextAt)
                {
                    const auto& step = activePattern->steps[recoilPatternNextStep];
                    recoilPatternAccX += static_cast<double>(step.x) * strength;
                    recoilPatternAccY += static_cast<double>(step.y) * strength;
                    ++recoilPatternNextStep;
                    if (recoilPatternNextStep < activePattern->count)
                        recoilPatternNextAt += activePattern->steps[recoilPatternNextStep].delayMs;
                }
                if (recoilPatternNextStep < activePattern->count || elapsedMs < totalMs) break;
                const double cycles = std::floor(elapsedMs / totalMs);
                recoilPatternStart += std::chrono::milliseconds(static_cast<long long>(cycles) * totalMs);
                elapsedMs -= cycles * totalMs;
                recoilPatternNextStep = 0;
                recoilPatternNextAt = activePattern->steps[0].delayMs;
            }
            const int outX = static_cast<int>(recoilPatternAccX);
            const int outY = static_cast<int>(recoilPatternAccY);
            recoilPatternAccX -= outX;
            recoilPatternAccY -= outY;
            if (outX != 0 || outY != 0)
            {
                double pixelsPerCount = 1.0;
                if (std::abs(actions.recoilStrength) > 1e-6)
                {
                    const double candidate = actions.recoilPixelDeltaY / actions.recoilStrength;
                    if (std::isfinite(candidate) && candidate > 0.0) pixelsPerCount = candidate;
                }
                mouseThread.dispatchGraphRecoil2D(outX, outY, pixelsPerCount, pixelsPerCount);
            }
            recoilRemainder = 0.0;
        }
        else
        {
            recoilPatternRunning = false;
            recoilPatternCode.clear();
            recoilPatternProfile = nullptr;
            recoilPatternNextStep = 0;
            recoilPatternNextAt = 0.0;
            recoilPatternAccX = 0.0;
            recoilPatternAccY = 0.0;
            // Default/legacy recoil is a FALLBACK ONLY for guns that have no
            // per-weapon profile. Guns with a profile never reach this branch
            // (activePattern above handles them, ignoring this strength and
            // the class/scope multipliers entirely).
            // The user's profile sets RecoilStrength=0 to keep per-gun data
            // clean; for no-profile guns fall back to the built-in default
            // strength (config easynorecoilstrength, 1.4) instead of doing
            // nothing. If a positive node strength is set, it is used here too.
            const bool usingDefaultFallback = recoilPatternEnabled && actions.recoilStrength <= 1e-6;
            const double effectiveRecoilStrength = usingDefaultFallback
                ? static_cast<double>(recoilFallbackStrength) : actions.recoilStrength;
            const double scaledRecoilStrength = effectiveRecoilStrength * recoilMultiplier;
            if (usingDefaultFallback && scaledRecoilStrength != 0 && lastFallbackLoggedCode != recognizedWeaponCode)
            {
                lastFallbackLoggedCode = recognizedWeaponCode;
                std::cerr << "[RecoilFallback] " << (recognizedWeaponCode.empty() ? "(unknown weapon)" : recognizedWeaponCode)
                          << " has no per-gun profile; using default recoil strength=" << effectiveRecoilStrength
                          << " (pattern strength does not apply here)\n";
            }
            if (recoilFollowAimAllowed && !ammoBlocked && !foregroundBlocked && actions.valid && actions.recoil && targetSeenRecently &&
                std::isfinite(scaledRecoilStrength) && scaledRecoilStrength != 0)
            {
                // Legacy fixed-strength recoil (fallback for weapons without a
                // per-weapon profile, e.g. M16/Mk47/DMR/bolt/unknown HUD).
                // Device counts are integers. Carry sub-count strength between
                // active ticks instead of truncating each tick's movement to zero.
                // The aim speed axis scales do not touch the recoil branch.
                recoilRemainder += std::clamp(scaledRecoilStrength, -1000.0, 1000.0);
                const int compensation = static_cast<int>(recoilRemainder);
                recoilRemainder -= compensation;
                double pixelsPerCount = 1.0;
                if (std::abs(actions.recoilStrength) > 1e-6)
                {
                    const double candidate = actions.recoilPixelDeltaY / actions.recoilStrength;
                    if (std::isfinite(candidate) && candidate > 0.0) pixelsPerCount = candidate;
                }
                mouseThread.dispatchGraphRecoil(compensation, pixelsPerCount);
            }
            else
                recoilRemainder = 0.0;
        }
    }
    NodeVision::retainControlDrawings({});
}

