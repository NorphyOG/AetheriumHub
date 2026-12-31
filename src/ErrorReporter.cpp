#include "ErrorReporter.h"
#include "AtomicWrite.h"

#ifndef WIN32_LEAN_AND_MEAN
#	define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <system_error>

namespace hub
{
	namespace
	{
		std::string EscapeJson(std::string_view a_s)
		{
			std::string out;
			out.reserve(a_s.size() + 8);
			for (unsigned char c : a_s) {
				switch (c) {
				case '\"': out += "\\\""; break;
				case '\\': out += "\\\\"; break;
				case '\b': out += "\\b"; break;
				case '\f': out += "\\f"; break;
				case '\n': out += "\\n"; break;
				case '\r': out += "\\r"; break;
				case '\t': out += "\\t"; break;
				default:
					if (c < 0x20u) {
						char hex[8]{};
						std::snprintf(hex, sizeof(hex), "\\u%04x", static_cast<unsigned>(c));
						out += hex;
					} else {
						out.push_back(static_cast<char>(c));
					}
					break;
				}
			}
			return out;
		}

		std::string UrlEncode(std::string_view a_s)
		{
			static constexpr char kHex[] = "0123456789ABCDEF";
			std::string out;
			out.reserve(a_s.size() * 2);
			for (unsigned char c : a_s) {
				if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
					out.push_back(static_cast<char>(c));
				} else {
					out.push_back('%');
					out.push_back(kHex[(c >> 4) & 0x0Fu]);
					out.push_back(kHex[c & 0x0Fu]);
				}
			}
			return out;
		}

		bool MatchCI(std::string_view a_hay, std::size_t a_pos, std::string_view a_needle) noexcept
		{
			if (a_pos + a_needle.size() > a_hay.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_needle.size(); ++i) {
				const auto c1 = static_cast<unsigned char>(a_hay[a_pos + i]);
				const auto c2 = static_cast<unsigned char>(a_needle[i]);
				if (std::tolower(c1) != std::tolower(c2)) {
					return false;
				}
			}
			return true;
		}

		std::wstring Utf8ToWide(std::string_view a_s)
		{
			if (a_s.empty()) {
				return {};
			}
			const int needed = ::MultiByteToWideChar(
				CP_UTF8, 0, a_s.data(), static_cast<int>(a_s.size()), nullptr, 0);
			if (needed <= 0) {
				return {};
			}
			std::wstring out(static_cast<std::size_t>(needed), L'\0');
			::MultiByteToWideChar(
				CP_UTF8, 0, a_s.data(), static_cast<int>(a_s.size()), out.data(), needed);
			return out;
		}

		// Minimal WinHTTP typedefs so winhttp.dll is loaded dynamically with zero import table entries.
		using HINTERNET_D = void*;
		using INTERNET_PORT_D = std::uint16_t;
		static constexpr DWORD kAccessTypeDefaultProxy = 0;
		static constexpr DWORD kFlagSecure = 0x00800000u;
		static constexpr DWORD kOptionConnectTimeout = 3;
		static constexpr DWORD kOptionSendTimeout = 5;
		static constexpr DWORD kOptionReceiveTimeout = 6;
		static constexpr DWORD kQueryStatusCode = 19;
		static constexpr DWORD kQueryFlagNumber = 0x20000000u;

		using FnWinHttpOpen = HINTERNET_D(WINAPI*)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD);
		using FnWinHttpConnect = HINTERNET_D(WINAPI*)(HINTERNET_D, LPCWSTR, INTERNET_PORT_D, DWORD);
		using FnWinHttpOpenRequest = HINTERNET_D(WINAPI*)(HINTERNET_D, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR*, DWORD);
		using FnWinHttpSetOption = BOOL(WINAPI*)(HINTERNET_D, DWORD, LPVOID, DWORD);
		using FnWinHttpSendRequest = BOOL(WINAPI*)(HINTERNET_D, LPCWSTR, DWORD, LPVOID, DWORD, DWORD, DWORD_PTR);
		using FnWinHttpReceiveResponse = BOOL(WINAPI*)(HINTERNET_D, LPVOID);
		using FnWinHttpQueryHeaders = BOOL(WINAPI*)(HINTERNET_D, DWORD, LPCWSTR, LPVOID, LPDWORD, LPDWORD);
		using FnWinHttpCloseHandle = BOOL(WINAPI*)(HINTERNET_D);

		bool PostJsonHttpsDynamic(const std::string& a_url, const std::string& a_jsonBody, std::string& a_errOut)
		{
			if (!IsValidHttpsEndpoint(a_url)) {
				a_errOut = "Invalid HTTPS endpoint.";
				return false;
			}
			const std::string_view rest(a_url.c_str() + 8, a_url.size() - 8);
			const std::size_t slash = rest.find('/');
			const std::string_view hostPort = (slash == std::string_view::npos) ? rest : rest.substr(0, slash);
			const std::string pathStr = (slash == std::string_view::npos) ? "/" : std::string(rest.substr(slash));
			if (hostPort.empty()) {
				a_errOut = "Missing host in endpoint URL.";
				return false;
			}

			INTERNET_PORT_D port = 443;
			std::string hostStr(hostPort);
			const std::size_t colon = hostPort.rfind(':');
			if (colon != std::string_view::npos && colon + 1 < hostPort.size()) {
				hostStr.assign(hostPort.substr(0, colon));
				unsigned parsed = 0;
				for (char ch : hostPort.substr(colon + 1)) {
					if (ch < '0' || ch > '9') {
						a_errOut = "Invalid port in endpoint URL.";
						return false;
					}
					parsed = parsed * 10u + static_cast<unsigned>(ch - '0');
					if (parsed > 65535u) {
						a_errOut = "Port out of range.";
						return false;
					}
				}
				if (parsed == 0) {
					a_errOut = "Port cannot be zero.";
					return false;
				}
				port = static_cast<INTERNET_PORT_D>(parsed);
			}

			HMODULE http = ::LoadLibraryW(L"winhttp.dll");
			if (!http) {
				a_errOut = "winhttp.dll unavailable.";
				return false;
			}

			auto fnOpen = reinterpret_cast<FnWinHttpOpen>(::GetProcAddress(http, "WinHttpOpen"));
			auto fnConnect = reinterpret_cast<FnWinHttpConnect>(::GetProcAddress(http, "WinHttpConnect"));
			auto fnOpenReq = reinterpret_cast<FnWinHttpOpenRequest>(::GetProcAddress(http, "WinHttpOpenRequest"));
			auto fnSetOpt = reinterpret_cast<FnWinHttpSetOption>(::GetProcAddress(http, "WinHttpSetOption"));
			auto fnSend = reinterpret_cast<FnWinHttpSendRequest>(::GetProcAddress(http, "WinHttpSendRequest"));
			auto fnRecv = reinterpret_cast<FnWinHttpReceiveResponse>(::GetProcAddress(http, "WinHttpReceiveResponse"));
			auto fnQuery = reinterpret_cast<FnWinHttpQueryHeaders>(::GetProcAddress(http, "WinHttpQueryHeaders"));
			auto fnClose = reinterpret_cast<FnWinHttpCloseHandle>(::GetProcAddress(http, "WinHttpCloseHandle"));

			if (!fnOpen || !fnConnect || !fnOpenReq || !fnSend || !fnRecv || !fnClose) {
				::FreeLibrary(http);
				a_errOut = "Missing WinHTTP entry points.";
				return false;
			}

			const std::wstring wHost = Utf8ToWide(hostStr);
			const std::wstring wPath = Utf8ToWide(pathStr);
			bool ok = false;

			HINTERNET_D hSession = fnOpen(L"AetheriumHub/3.10.0", kAccessTypeDefaultProxy, nullptr, nullptr, 0);
			if (hSession) {
				if (fnSetOpt) {
					DWORD timeoutMs = 4000;
					fnSetOpt(hSession, kOptionConnectTimeout, &timeoutMs, sizeof(timeoutMs));
					fnSetOpt(hSession, kOptionSendTimeout, &timeoutMs, sizeof(timeoutMs));
					fnSetOpt(hSession, kOptionReceiveTimeout, &timeoutMs, sizeof(timeoutMs));
				}
				HINTERNET_D hConn = fnConnect(hSession, wHost.c_str(), port, 0);
				if (hConn) {
					HINTERNET_D hReq = fnOpenReq(hConn, L"POST", wPath.c_str(), nullptr, nullptr, nullptr, kFlagSecure);
					if (hReq) {
						static constexpr wchar_t kHeaders[] = L"Content-Type: application/json\r\n";
						const auto bodyLen = static_cast<DWORD>(a_jsonBody.size());
						if (fnSend(hReq, kHeaders, static_cast<DWORD>(-1),
						           const_cast<char*>(a_jsonBody.data()), bodyLen, bodyLen, 0) &&
						    fnRecv(hReq, nullptr)) {
							DWORD status = 0;
							DWORD statusSz = sizeof(status);
							if (fnQuery && fnQuery(hReq, kQueryStatusCode | kQueryFlagNumber, nullptr, &status, &statusSz, nullptr)) {
								ok = (status >= 200u && status < 300u);
								if (!ok) {
									char buf[64]{};
									std::snprintf(buf, sizeof(buf), "HTTP %lu", static_cast<unsigned long>(status));
									a_errOut = buf;
								}
							} else {
								ok = true;
							}
						} else {
							a_errOut = "Network send/receive failed.";
						}
						fnClose(hReq);
					} else {
						a_errOut = "WinHttpOpenRequest failed.";
					}
					fnClose(hConn);
				} else {
					a_errOut = "WinHttpConnect failed.";
				}
				fnClose(hSession);
			} else {
				a_errOut = "WinHttpOpen failed.";
			}

			::FreeLibrary(http);
			return ok;
		}
	}  // namespace

	bool IsValidHttpsEndpoint(std::string_view a_url) noexcept
	{
		if (a_url.size() <= 8 || a_url.size() > 260) {
			return false;
		}
		if (!MatchCI(a_url, 0, "https://")) {
			return false;
		}
		for (unsigned char c : a_url) {
			if (c <= 0x20u || c == 0x7Fu) {
				return false;
			}
		}
		return true;
	}

	std::string SanitizeErrorText(std::string_view a_raw)
	{
		std::string out;
		out.reserve(std::min<std::size_t>(a_raw.size(), 512));

		std::size_t i = 0;
		while (i < a_raw.size() && out.size() < 512) {
			// Detect Windows drive prefix like "C:\" or "O:/"
			if (i + 2 < a_raw.size() &&
			    std::isalpha(static_cast<unsigned char>(a_raw[i])) &&
			    a_raw[i + 1] == ':' &&
			    (a_raw[i + 2] == '\\' || a_raw[i + 2] == '/')) {
				if (MatchCI(a_raw, i + 3, "users") &&
				    i + 8 < a_raw.size() &&
				    (a_raw[i + 8] == '\\' || a_raw[i + 8] == '/')) {
					// Strip X:\Users\<username>
					out += "<USER>";
					i += 9;
					while (i < a_raw.size() && a_raw[i] != '\\' && a_raw[i] != '/' &&
					       a_raw[i] != ' ' && a_raw[i] != '"' && a_raw[i] != '\'' &&
					       a_raw[i] != '\r' && a_raw[i] != '\n') {
						++i;
					}
					continue;
				}
				// Strip drive prefix X:\... or X:/...
				out += "<PATH>";
				i += 2;
				continue;
			}

			const auto c = static_cast<unsigned char>(a_raw[i]);
			if (c < 0x20u) {
				if (c == '\n' || c == '\r' || c == '\t') {
					out.push_back(' ');
				}
			} else {
				out.push_back(static_cast<char>(c));
			}
			++i;
		}
		if (out.size() > 512) {
			out.resize(512);
		}
		return out;
	}

	std::string BuildAnonymousReportJson(const ErrorReportPayload& a_payload)
	{
		char hdr[256]{};
		std::snprintf(
			hdr,
			sizeof(hdr),
			"{\"pluginVersion\":\"%s\",\"runtimeVersion\":\"0x%08X\",\"skseVersion\":\"0x%08X\","
			"\"smfVersion\":%.2f,\"modCount\":%zu,\"raceMenuHookActive\":%s,\"piiStripped\":true,",
			EscapeJson(SanitizeErrorText(a_payload.pluginVersion)).c_str(),
			a_payload.runtimeVersion,
			a_payload.skseVersion,
			static_cast<double>(a_payload.smfVersion),
			a_payload.modCount,
			a_payload.raceMenuHookActive ? "true" : "false");

		std::string json(hdr);
		json += "\"category\":\"";
		json += EscapeJson(SanitizeErrorText(a_payload.category));
		json += "\",\"message\":\"";
		json += EscapeJson(SanitizeErrorText(a_payload.message));
		json += "\"}";
		return json;
	}

	std::string BuildGitHubIssueUrl(const ErrorReportPayload& a_payload)
	{
		const std::string title = "[Auto-Report] Aetherium Hub v" +
			SanitizeErrorText(a_payload.pluginVersion) + " (" +
			SanitizeErrorText(a_payload.category.empty() ? "report" : a_payload.category) + ")";
		const std::string body =
			"Anonymized diagnostics (no usernames or personal paths):\n\n```json\n" +
			BuildAnonymousReportJson(a_payload) + "\n```\n";
		return "https://github.com/NorphyOG/AetheriumHub/issues/new?title=" +
		       UrlEncode(title) + "&body=" + UrlEncode(body);
	}

	bool ExportAnonymousErrorReport(
		const std::filesystem::path& a_reportDir,
		const ErrorReportPayload& a_payload,
		bool a_optInSend,
		const std::string& a_httpsEndpoint,
		std::string& a_statusOut)
	{
		const std::string json = BuildAnonymousReportJson(a_payload);
		std::error_code ec;
		std::filesystem::create_directories(a_reportDir, ec);
		const std::filesystem::path outPath = a_reportDir / L"last_error_report.json";
		if (!WriteFileAtomic(outPath, json)) {
			a_statusOut = "Failed to write last_error_report.json.";
			return false;
		}

		if (!a_optInSend || !IsValidHttpsEndpoint(a_httpsEndpoint)) {
			a_statusOut = "Saved anonymized report to last_error_report.json (local only).";
			return true;
		}

		std::string netErr;
		if (PostJsonHttpsDynamic(a_httpsEndpoint, json, netErr)) {
			a_statusOut = "Saved locally and sent anonymized report.";
			return true;
		}
		a_statusOut = "Saved locally (send skipped: " + netErr + ").";
		return true;
	}
}  // namespace hub
