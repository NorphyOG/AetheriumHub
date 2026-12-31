#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace hub
{
	struct ErrorReportPayload
	{
		std::string pluginVersion = "3.10.0";
		std::uint32_t runtimeVersion = 0;
		std::uint32_t skseVersion = 0;
		float smfVersion = 0.0f;
		std::size_t modCount = 0;
		bool raceMenuHookActive = false;
		std::string category;
		std::string message;
	};

	std::string SanitizeErrorText(std::string_view a_raw);
	std::string BuildAnonymousReportJson(const ErrorReportPayload& a_payload);
	std::string BuildGitHubIssueUrl(const ErrorReportPayload& a_payload);
	bool IsValidHttpsEndpoint(std::string_view a_url) noexcept;

	// Always writes an inspectable, PII-stripped last_error_report.json atomically.
	// Only performs an HTTPS POST (via dynamically loaded winhttp.dll) when
	// a_optInSend is true AND a_httpsEndpoint is a valid https:// URL.
	bool ExportAnonymousErrorReport(
		const std::filesystem::path& a_reportDir,
		const ErrorReportPayload& a_payload,
		bool a_optInSend,
		const std::string& a_httpsEndpoint,
		std::string& a_statusOut);
}  // namespace hub
