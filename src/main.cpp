#ifndef WIN32_LEAN_AND_MEAN
#	define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <windows.h>

#include "AfterglowTheme.h"
#include "DialogSummary.h"
#include "Localization.h"
#include "TimeMachine.h"
#include "RaceMenuHook.h"
#include "ErrorReporter.h"
#include "SKSEAbi.h"
#include "SMFBridge.h"
#include "UnifiedUI.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

namespace
{
	std::mutex g_logMutex;
	std::filesystem::path g_logPath;
	uint32_t g_runtimeVersion = 0;
	uint32_t g_skseVersion = 0;

	std::wstring GetEnvVarW(const wchar_t* a_name)
	{
		const DWORD needed = ::GetEnvironmentVariableW(a_name, nullptr, 0);
		if (needed == 0) {
			return {};
		}
		std::wstring value(needed, L'\0');
		const DWORD written = ::GetEnvironmentVariableW(a_name, value.data(), needed);
		if (written == 0) {
			return {};
		}
		value.resize(written);
		return value;
	}

	std::filesystem::path GetGameDirectory()
	{
		std::wstring buf(MAX_PATH, L'\0');
		for (;;) {
			const DWORD len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
			if (len == 0) {
				return std::filesystem::current_path();
			}
			if (len < buf.size() - 1) {
				buf.resize(len);
				return std::filesystem::path(buf).parent_path();
			}
			buf.resize(buf.size() * 2);
		}
	}

	std::filesystem::path GetLogFilePath()
	{
		const std::wstring profile = GetEnvVarW(L"USERPROFILE");
		if (profile.empty()) {
			return GetGameDirectory() / "AetheriumHub.log";
		}
		return std::filesystem::path(profile) /
		       L"Documents" / L"My Games" / L"Skyrim Special Edition" / L"SKSE" / L"AetheriumHub.log";
	}

	std::filesystem::path GetPluginsTxtPath()
	{
		const std::wstring localAppData = GetEnvVarW(L"LOCALAPPDATA");
		if (localAppData.empty()) {
			return {};
		}
		return std::filesystem::path(localAppData) / L"Skyrim Special Edition" / L"plugins.txt";
	}

	void LogLine(const char* a_level, const char* a_fmt, ...)
	{
		std::lock_guard<std::mutex> lock(g_logMutex);
		if (g_logPath.empty()) {
			return;
		}
		std::error_code ec;
		if (g_logPath.has_parent_path()) {
			std::filesystem::create_directories(g_logPath.parent_path(), ec);
		}

		SYSTEMTIME st{};
		::GetLocalTime(&st);

		char msgBuf[1024]{};
		va_list args;
		va_start(args, a_fmt);
		std::vsnprintf(msgBuf, sizeof(msgBuf), a_fmt, args);
		va_end(args);

		std::ofstream out(g_logPath, std::ios::out | std::ios::app | std::ios::binary);
		if (!out.is_open()) {
			return;
		}
		char lineBuf[1280]{};
		const int len = std::snprintf(
			lineBuf,
			sizeof(lineBuf),
			"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [%s] %s\r\n",
			st.wYear,
			st.wMonth,
			st.wDay,
			st.wHour,
			st.wMinute,
			st.wSecond,
			st.wMilliseconds,
			a_level,
			msgBuf);
		if (len > 0) {
			out.write(lineBuf, static_cast<std::streamsize>(len));
		}
	}

	void InitSmfAndRegisterUI(const char* a_phase)
	{
		if (hub::IsUIRegistered()) {
			return;
		}
		if (!smf::Init()) {
			LogLine("WARN", "[%s] SKSEMenuFramework unavailable or incompatible. Required: SMF 3.8, ImGui docking %s.", a_phase, IMGUI_VERSION);
			return;
		}

		const std::filesystem::path& iniPath = hub::GetThemeIniPath();
		hub::ThemeConfig& cfg = hub::GetThemeConfig();
		const bool loaded = hub::LoadThemeConfig(iniPath, cfg);
		hub::LoadTranslations(iniPath.parent_path() / L"AetheriumHub", cfg.language);
		LogLine("INFO", "[%s] Theme %s: %s, global=%s, language=%s, favorites=%zu",
			a_phase, loaded ? "loaded" : "defaults", hub::ThemePresetName(cfg.presetIndex),
			cfg.applyGlobally ? "true" : "false", hub::CurrentLanguage().c_str(), cfg.favorites.size());

		const float smfVer = smf::GetMenuFrameworkVersion();
		if (hub::RegisterUI()) {
			LogLine("INFO", "[%s] Registered Aetherium Hub with SKSEMenuFramework v%.2f.", a_phase, static_cast<double>(smfVer));
		} else {
			LogLine("ERROR", "[%s] Failed to register Aetherium Hub UI callbacks.", a_phase);
		}
	}

	void OnSKSEMessage(skse::SKSEMessagingInterface::Message* a_msg) try
	{
		if (!a_msg) {
			return;
		}
		switch (a_msg->type) {
		case skse::SKSEMessagingInterface::kPostLoad:
			InitSmfAndRegisterUI("kPostLoad");
			break;

		case skse::SKSEMessagingInterface::kPostPostLoad:
			if (!hub::IsUIRegistered()) {
				InitSmfAndRegisterUI("kPostPostLoad");
			}
			break;

		case skse::SKSEMessagingInterface::kDataLoaded: {
			InitSmfAndRegisterUI("kDataLoaded");
			const auto start = std::chrono::steady_clock::now();
			const std::size_t count = hub::RescanMods();
			const std::size_t mcmCount = hub::GetLastMcmHelperCount();
			const std::size_t classicMcmCount = hub::GetLastClassicMcmCount();
			const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
								std::chrono::steady_clock::now() - start)
								.count();
			LogLine("INFO", "[kDataLoaded] Initial scan complete: %zu entries (%zu MCM Helper, %zu Classic MCM) in %lld ms.", count, mcmCount, classicMcmCount, static_cast<long long>(ms));
			{
				std::string hookDiag;
				const bool hookOk = hub::InitRaceMenuHook(GetGameDirectory() / L"Data", g_runtimeVersion, hookDiag);
				LogLine(hookOk ? "INFO" : "WARN", "[kDataLoaded] %s", hookDiag.c_str());
			}
			const std::size_t presetCount = GetPrivateProfileIntW(L"Automation", L"ApplyOnStartup", 0, (GetGameDirectory() / L"Data/SKSE/Plugins/AetheriumHub.ini").c_str()) == 1 ? hub::RunStartupAutoPresets() : 0;
			if (presetCount > 0) {
				LogLine("INFO", "[kDataLoaded] Applied %zu startup author preset(s).", presetCount);
			}
			break;
		}

		default:
			break;
		}
	}
	catch (...) {
		LogLine("ERROR", "SKSE message processing failed.");
		const auto& cfg = hub::GetThemeConfig();
		hub::ErrorReportPayload payload{};
		payload.pluginVersion = "3.10.0";
		payload.runtimeVersion = g_runtimeVersion;
		payload.skseVersion = g_skseVersion;
		payload.raceMenuHookActive = hub::IsRaceMenuHookReady();
		payload.category = "skse_message_exception";
		payload.message = "Unhandled exception inside OnSKSEMessage";
		std::string reportStatus;
		hub::ExportAnonymousErrorReport(
			GetGameDirectory() / L"Data" / L"SKSE" / L"Plugins" / L"AetheriumHub",
			payload,
			cfg.sendAnonymousErrorReports,
			cfg.errorReportEndpoint,
			reportStatus);
		LogLine("INFO", "[ErrorReporter] %s", reportStatus.c_str());
	}

	consteval skse::SKSEPluginVersionData MakeVersionData() noexcept
	{
		skse::SKSEPluginVersionData v{};
		v.dataVersion = 1;
		v.pluginVersion = skse::kPluginVersion;
		v.SetName("AetheriumHub");
		v.SetAuthor("Norphy");
		v.SetSupportEmail("");
		v.versionIndependenceEx = skse::SKSEPluginVersionData::kNoStructUse;
		v.versionIndependence = skse::SKSEPluginVersionData::kAddressLibraryPostAE;
		v.compatibleVersions[0] = 0;
		v.seVersionRequired = 0;
		return v;
	}
}  // namespace

extern "C" __declspec(dllexport) const skse::SKSEPluginVersionData SKSEPlugin_Version = MakeVersionData();

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const skse::SKSELoadInterface* a_skse) try
{
	g_logPath = GetLogFilePath();
	{
		std::lock_guard<std::mutex> lock(g_logMutex);
		std::error_code ec;
		if (g_logPath.has_parent_path()) {
			std::filesystem::create_directories(g_logPath.parent_path(), ec);
		}
		std::ofstream trunc(g_logPath, std::ios::out | std::ios::trunc | std::ios::binary);
	}

	if (!a_skse) {
		LogLine("ERROR", "SKSELoadInterface pointer was null.");
		return false;
	}

		LogLine(
			"INFO",
			"AetheriumHub v3.10.0 loading (SKSE=0x%08X, runtime=0x%08X, isEditor=%u).",
			a_skse->skseVersion,
			a_skse->runtimeVersion,
			a_skse->isEditor);

	if (a_skse->isEditor) {
		LogLine("INFO", "Skipping load in Creation Kit.");
		return false;
	}
	g_runtimeVersion = a_skse->runtimeVersion;
	g_skseVersion = a_skse->skseVersion;

	const std::filesystem::path gameDir = GetGameDirectory();
	const std::filesystem::path dataDir = gameDir / L"Data";
	const std::filesystem::path themeIni = dataDir / L"SKSE" / L"Plugins" / L"AetheriumHub.ini";
	const std::filesystem::path pluginsTxt = GetPluginsTxtPath();

	hub::SetThemeIniPath(themeIni);
	hub::SetDialogLog(g_logPath.parent_path() / "skse64.log");
	hub::SetSnapshotDirectory(themeIni.parent_path() / L"AetheriumHub" / L"snapshots");
	hub::SetScanPaths(dataDir, pluginsTxt);

	LogLine("INFO", "Data dir: %ls", dataDir.c_str());
	LogLine("INFO", "Theme INI: %ls", themeIni.c_str());
	LogLine("INFO", "plugins.txt: %ls", pluginsTxt.c_str());

	if (!a_skse->GetPluginHandle || !a_skse->QueryInterface) return false;
	const auto pluginHandle = a_skse->GetPluginHandle();
	if (pluginHandle == UINT32_MAX || pluginHandle == 0) return false;
	auto* messaging = a_skse->QueryInterface
		? static_cast<skse::SKSEMessagingInterface*>(a_skse->QueryInterface(skse::SKSELoadInterface::kMessaging))
		: nullptr;

	if (!messaging || messaging->interfaceVersion < 2 || !messaging->RegisterListener) {
		LogLine("ERROR", "Failed to acquire SKSE messaging interface.");
		return false;
	}

	if (!messaging->RegisterListener(pluginHandle, "SKSE", OnSKSEMessage)) {
		LogLine("ERROR", "Failed to register SKSE message listener.");
		return false;
	}

	LogLine("INFO", "AetheriumHub v3.10.0 initialized; awaiting kPostLoad and kDataLoaded.");
	return true;
}
catch (...) {
	return false;
}

BOOL APIENTRY DllMain(HMODULE a_module, DWORD a_reason, LPVOID /*a_reserved*/)
{
	if (a_reason == DLL_PROCESS_ATTACH) {
		::DisableThreadLibraryCalls(a_module);
	}
	return TRUE;
}
