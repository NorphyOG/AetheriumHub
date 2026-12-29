#include "ConfigScanner.h"
#include "TimeMachine.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <unordered_map>
#include <unordered_set>

namespace hub
{
	namespace
	{
		using Json = nlohmann::json;

		constexpr std::size_t kMaxJsonSettingsPerFile = 2500;
		constexpr std::size_t kMaxJsonDepth = 16;
		constexpr std::uintmax_t kMaxConfigFileBytes = 4ull * 1024ull * 1024ull;  // 4 MB safety guard

		std::string ToLower(std::string a_str)
		{
			std::transform(a_str.begin(), a_str.end(), a_str.begin(), [](unsigned char c) {
				return static_cast<char>(std::tolower(c));
			});
			return a_str;
		}

		std::string Trim(std::string_view a_sv)
		{
			std::size_t start = 0;
			while (start < a_sv.size() && std::isspace(static_cast<unsigned char>(a_sv[start]))) {
				++start;
			}
			std::size_t end = a_sv.size();
			while (end > start && std::isspace(static_cast<unsigned char>(a_sv[end - 1]))) {
				--end;
			}
			return std::string(a_sv.substr(start, end - start));
		}

		bool EqualsCaseInsensitive(std::string_view a_lhs, std::string_view a_rhs) noexcept
		{
			if (a_lhs.size() != a_rhs.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_lhs.size(); ++i) {
				if (std::tolower(static_cast<unsigned char>(a_lhs[i])) !=
				    std::tolower(static_cast<unsigned char>(a_rhs[i]))) {
					return false;
				}
			}
			return true;
		}

		bool ContainsCaseInsensitive(std::string_view a_haystack, std::string_view a_needle) noexcept
		{
			if (a_needle.empty()) {
				return true;
			}
			if (a_needle.size() > a_haystack.size()) {
				return false;
			}
			const std::size_t limit = a_haystack.size() - a_needle.size();
			for (std::size_t i = 0; i <= limit; ++i) {
				bool match = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					if (std::tolower(static_cast<unsigned char>(a_haystack[i + j])) !=
					    std::tolower(static_cast<unsigned char>(a_needle[j]))) {
						match = false;
						break;
					}
				}
				if (match) {
					return true;
				}
			}
			return false;
		}

		bool ShouldSkipConfigFile(std::string_view a_lowerName) noexcept
		{
			if (a_lowerName == "aetheriumhub.ini" || a_lowerName == "unifieduihub.ini" ||
			    a_lowerName == "schema.json" ||
			    a_lowerName == "legacy-fingerprints.json") {
				return true;
			}
			if (a_lowerName.ends_with(".bak") ||
			    a_lowerName.ends_with(".tmp") ||
			    a_lowerName.ends_with(".log") ||
			    a_lowerName.ends_with("_schema.json") ||
			    a_lowerName.ends_with(".schema.json")) {
				return true;
			}
			if (a_lowerName.ends_with(".json")) {
				if (ContainsCaseInsensitive(a_lowerName, "strings") ||
				    ContainsCaseInsensitive(a_lowerName, "localization") ||
				    ContainsCaseInsensitive(a_lowerName, "translation")) {
					return true;
				}
			}
			return false;
		}

		bool ShouldSkipConfigSubdir(std::string_view a_name) noexcept
		{
			const std::string lower = ToLower(std::string(a_name));
			static constexpr const char* kSkipDirs[] = {
				"scenes",
				"softbody-cloth",
				"storageutildata",
				"localization",
				"translations",
				"aetheriumhub",
				"ppa-translations",
				"logs",
				"log",
				"cache",
				"caches",
				"shaders",
				"textures",
				"meshes",
				"sound",
				"sounds",
				"portraits",
				"assets",
				"docs",
				"library",
				"sql",
				"models",
				"voice_blocklist",
				"pngiconinjector",
				"dick",
				"jcdata",
				"bhunp",
				"shapephysicsauthored",
				"shapephysicsfull",
				"shapephysicsregional",
				"dinosoapeffect_source",
				"communityshaders"
			};
			for (const char* skip : kSkipDirs) {
				if (lower == skip) {
					return true;
				}
			}
			return false;
		}

		std::string StripUtf8Bom(std::string a_text)
		{
			if (a_text.size() >= 3 &&
			    static_cast<unsigned char>(a_text[0]) == 0xEF &&
			    static_cast<unsigned char>(a_text[1]) == 0xBB &&
			    static_cast<unsigned char>(a_text[2]) == 0xBF) {
				a_text.erase(0, 3);
			}
			return a_text;
		}

		std::optional<std::string> ReadRevision(const std::filesystem::path& a_path)
		{
			std::error_code ec;
			const std::uintmax_t fileSize = std::filesystem::file_size(a_path, ec);
			if (ec == std::errc::no_such_file_or_directory) {
				return std::nullopt;
			}
			if (ec || fileSize > kMaxConfigFileBytes) {
				throw std::runtime_error("Unreadable or oversized configuration");
			}
			std::ifstream in(a_path, std::ios::binary);
			std::string buffer(static_cast<std::size_t>(fileSize), '\0');
			if (!in.read(buffer.data(), static_cast<std::streamsize>(fileSize)) ||
				in.peek() != std::char_traits<char>::eof() || in.bad()) {
				throw std::runtime_error("Incomplete configuration read");
			}
			return buffer;
		}

		std::string ReadWholeFile(const std::filesystem::path& path)
		{
			return StripUtf8Bom(ReadRevision(path).value_or(""));
		}

		std::vector<std::string> SplitLinesPreserveEol(const std::string& a_text, std::string& a_detectedEol)
		{
			std::vector<std::string> lines;
			a_detectedEol = (a_text.find("\r\n") != std::string::npos) ? "\r\n" : "\n";

			std::size_t pos = 0;
			while (pos <= a_text.size()) {
				const std::size_t nl = a_text.find('\n', pos);
				if (nl == std::string::npos) {
					if (pos < a_text.size()) {
						std::string line = a_text.substr(pos);
						if (!line.empty() && line.back() == '\r') {
							line.pop_back();
						}
						lines.push_back(std::move(line));
					}
					break;
				}
				std::string line = a_text.substr(pos, nl - pos);
				if (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				lines.push_back(std::move(line));
				pos = nl + 1;
			}
			return lines;
		}

		bool EnsureBackupExists(const std::filesystem::path& a_target, std::string& a_error)
		{
			std::error_code ec;
			if (!std::filesystem::exists(a_target, ec)) {
				if (ec) a_error = ec.message();
				return !ec;
			}
			std::filesystem::path bak = a_target;
			bak += ".bak";
			if (std::filesystem::exists(bak, ec)) {
				if (std::filesystem::is_regular_file(bak, ec) && !ec) return true;
				a_error = "Invalid backup path";
				return false;
			}
			std::filesystem::copy_file(a_target, bak, std::filesystem::copy_options::none, ec);
			if (ec) {
				a_error = "Backup failed: " + ec.message();
				return false;
			}
			return true;
		}

		bool StageText(ModEntry& mod, std::string content)
		{
			if (mod.sourceBytes) {
				const auto& raw = *mod.sourceBytes;
				if (raw.starts_with("\xEF\xBB\xBF")) content.insert(0, "\xEF\xBB\xBF");
				if (!raw.empty() && !raw.ends_with('\n') && content.ends_with('\n')) {
					content.pop_back();
					if (content.ends_with('\r')) content.pop_back();
				}
			}
			if (content.empty() || content.size() > kMaxConfigFileBytes) {
				mod.lastError = "Invalid configuration size";
				return false;
			}
			mod.sourceBytes = std::move(content);
			return true;
		}

		void SyncOriginals(SettingItem& a_item)
		{
			a_item.origBoolVal = a_item.boolVal;
			a_item.origIntVal = a_item.intVal;
			a_item.origFloatVal = a_item.floatVal;
			a_item.origStringVal = a_item.stringVal;
			a_item.dirty = false;
		}

		void SplitValueAndComment(std::string_view a_raw, bool a_isToml, std::string& a_valueOut, std::string& a_suffixOut)
		{
			bool inDouble = false;
			bool inSingle = false;
			std::size_t commentPos = std::string_view::npos;

			for (std::size_t i = 0; i < a_raw.size(); ++i) {
				const char c = a_raw[i];
				if (c == '\\' && inDouble && i + 1 < a_raw.size()) {
					++i;
					continue;
				}
				if (c == '"' && !inSingle) {
					inDouble = !inDouble;
				} else if (c == '\'' && !inDouble) {
					inSingle = !inSingle;
				} else if (!inDouble && !inSingle) {
					if (c == '#' || (!a_isToml && c == ';')) {
						commentPos = i;
						break;
					}
				}
			}

			if (commentPos == std::string_view::npos) {
				a_valueOut = Trim(a_raw);
				a_suffixOut.clear();
			} else {
				// Keep whitespace preceding the inline comment in the suffix for exact formatting preservation.
				std::size_t wsStart = commentPos;
				while (wsStart > 0 && (a_raw[wsStart - 1] == ' ' || a_raw[wsStart - 1] == '\t')) {
					--wsStart;
				}
				a_valueOut = Trim(a_raw.substr(0, wsStart));
				a_suffixOut = std::string(a_raw.substr(wsStart));
			}
		}

		std::string Unquote(std::string_view a_val)
		{
			if (a_val.size() >= 2 &&
			    ((a_val.front() == '"' && a_val.back() == '"') ||
			     (a_val.front() == '\'' && a_val.back() == '\''))) {
				return std::string(a_val.substr(1, a_val.size() - 2));
			}
			return std::string(a_val);
		}

		std::optional<std::string> DecodeText(const std::string& raw, bool structured)
		{
			if (structured && raw.starts_with('"')) {
				if (raw.size() < 2 || !raw.ends_with('"') || raw.starts_with("\"\"\"")) return std::nullopt;
				auto value = Json::parse(raw, nullptr, false);
				if (!value.is_string()) return std::nullopt;
				return value.get<std::string>();
			}
			return Unquote(raw);
		}

		bool TryParseBoolLiteral(std::string_view a_val, bool& a_out)
		{
			const std::string lower = ToLower(Trim(a_val));
			if (lower == "true" || lower == "yes" || lower == "on") {
				a_out = true;
				return true;
			}
			if (lower == "false" || lower == "no" || lower == "off") {
				a_out = false;
				return true;
			}
			return false;
		}

		bool IsHungarianBoolKey(std::string_view a_key)
		{
			return a_key.size() >= 2 &&
			       a_key[0] == 'b' &&
			       std::isupper(static_cast<unsigned char>(a_key[1])) != 0;
		}

		bool TryParseInt(std::string_view a_val, int& a_out)
		{
			const std::string s = Trim(a_val);
			if (s.empty()) {
				return false;
			}
			std::size_t idx = 0;
			try {
				const long long v = std::stoll(s, &idx, 10);
				if (idx != s.size()) {
					return false;
				}
				if (v < std::numeric_limits<int>::min() || v > std::numeric_limits<int>::max()) {
					return false;
				}
				a_out = static_cast<int>(v);
				return true;
			} catch (...) {
				return false;
			}
		}

		bool TryParseFloat(std::string_view a_val, float& a_out)
		{
			const std::string s = Trim(a_val);
			if (s.empty()) {
				return false;
			}
			std::size_t idx = 0;
			try {
				const float v = std::stof(s, &idx);
				if (idx != s.size() || !std::isfinite(v)) {
					return false;
				}
				a_out = v;
				return true;
			} catch (...) {
				return false;
			}
		}

		void InferFloatRange(float a_val, float& a_min, float& a_max, float& a_step)
		{
			const float absVal = std::fabs(a_val);
			if (a_val >= 0.0f && a_val <= 1.0f) {
				a_min = 0.0f;
				a_max = 1.0f;
				a_step = 0.01f;
			} else if (absVal <= 10.0f) {
				a_min = (a_val < 0.0f) ? -10.0f : 0.0f;
				a_max = 10.0f;
				a_step = 0.05f;
			} else if (absVal <= 100.0f) {
				a_min = (a_val < 0.0f) ? -100.0f : 0.0f;
				a_max = 100.0f;
				a_step = 0.5f;
			} else if (absVal <= 1000.0f) {
				a_min = (a_val < 0.0f) ? -1000.0f : 0.0f;
				a_max = 1000.0f;
				a_step = 1.0f;
			} else {
				const float bound = std::ceil(absVal * 2.0f / 100.0f) * 100.0f;
				a_min = (a_val < 0.0f) ? -bound : 0.0f;
				a_max = bound;
				a_step = std::max(1.0f, bound / 200.0f);
			}
		}

		void InferIntRange(int a_val, float& a_min, float& a_max, float& a_step)
		{
			const int absVal = (a_val == std::numeric_limits<int>::min()) ? 1000000 : std::abs(a_val);
			if (absVal <= 10) {
				a_min = (a_val < 0) ? -10.0f : 0.0f;
				a_max = 10.0f;
			} else if (absVal <= 100) {
				a_min = (a_val < 0) ? -100.0f : 0.0f;
				a_max = 100.0f;
			} else if (absVal <= 1000) {
				a_min = (a_val < 0) ? -1000.0f : 0.0f;
				a_max = 1000.0f;
			} else {
				const float bound = std::min(2147483520.0f, std::max(static_cast<float>(absVal) * 2.0f, 10000.0f));
				a_min = (a_val < 0) ? -bound : 0.0f;
				a_max = bound;
			}
			a_step = 1.0f;
		}

		std::string FormatFloatCompact(float a_val)
		{
			char buf[64]{};
			if (!std::isfinite(a_val)) throw std::runtime_error("Invalid float");
			const auto result = std::to_chars(buf, buf + sizeof(buf), a_val);
			if (result.ec != std::errc{}) throw std::runtime_error("Float serialization failed");
			std::string s(buf, result.ptr);
			if (s.find_first_of(".eE") == s.npos) s += ".0";
			return s;
		}

		std::string FormatSettingForIni(const SettingItem& a_item, std::string_view a_existingRaw, bool a_isToml)
		{
			const std::string existingTrim = Trim(a_existingRaw);
			switch (a_item.type) {
			case SettingType::Bool: {
				if (a_isToml) {
					return a_item.boolVal ? "true" : "false";
				}
				if (existingTrim == "0" || existingTrim == "1") {
					return a_item.boolVal ? "1" : "0";
				}
				const std::string lower = ToLower(existingTrim);
				if (lower == "true" || lower == "false") {
					return a_item.boolVal ? "true" : "false";
				}
				if (lower == "yes" || lower == "no") {
					return a_item.boolVal ? "yes" : "no";
				}
				if (lower == "on" || lower == "off") return a_item.boolVal ? "on" : "off";
				return a_item.boolVal ? "1" : "0";
			}
			case SettingType::Int:
			case SettingType::Enum:
				return std::to_string(a_item.intVal);
			case SettingType::Float:
				return FormatFloatCompact(a_item.floatVal);
			case SettingType::String: {
				if (a_item.stringVal.find_first_of("\r\n") != std::string::npos ||
					a_item.stringVal.find('\0') != std::string::npos) {
					throw std::runtime_error("Invalid multiline value");
				}
				const auto& text = a_item.stringVal;
				if (existingTrim.size() >= 2 && existingTrim.front() == '\'' && existingTrim.back() == '\'') {
					if (text.find('\'') != text.npos || a_item.origStringVal.find('\'') != text.npos) throw std::runtime_error("Ambiguous quoted string");
					return "'" + text + "'";
				}
				if (a_isToml) return Json(text).dump();
				if (existingTrim.size() >= 2 && existingTrim.front() == '"' && existingTrim.back() == '"') {
					if (text.find('"') != text.npos || text.ends_with('\\') || a_item.origStringVal.find('"') != text.npos || a_item.origStringVal.ends_with('\\'))
						throw std::runtime_error("Ambiguous quoted string");
					return "\"" + text + "\"";
				}
				bool boolean{};
				float number{};
				if (Trim(text) != text || text.find_first_of(";#\"'") != text.npos ||
					a_item.origStringVal.find_first_of(";#\"'") != text.npos || TryParseBoolLiteral(text, boolean) || TryParseFloat(text, number))
					throw std::runtime_error("Unsafe unquoted INI string");
				return text;
			}
			}
			return a_item.stringVal;
		}

		SettingSection& FindOrAddSection(std::vector<SettingSection>& a_sections, const std::string& a_name)
		{
			for (auto& sec : a_sections) {
				if (EqualsCaseInsensitive(sec.name, a_name)) {
					return sec;
				}
			}
			a_sections.push_back(SettingSection{ a_name, {} });
			return a_sections.back();
		}

		// Parses section -> (key -> raw value) map from an INI file (case-insensitive keys).
		std::map<std::string, std::map<std::string, std::string>> ReadIniMap(const std::string& content)
		{
			std::map<std::string, std::map<std::string, std::string>> result;
			if (content.empty()) {
				return result;
			}
			std::string eol;
			const auto lines = SplitLinesPreserveEol(content, eol);
			std::string currentSection = "general";

			for (const auto& line : lines) {
				const std::string trimmed = Trim(line);
				if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#') {
					continue;
				}
				if (trimmed.front() == '[') {
					const std::size_t close = trimmed.find(']');
					if (close != std::string::npos && close > 1) {
						currentSection = ToLower(Trim(std::string_view(trimmed).substr(1, close - 1)));
					}
					continue;
				}
				const std::size_t eq = trimmed.find('=');
				if (eq == std::string::npos || eq == 0) {
					continue;
				}
				const std::string key = ToLower(Trim(std::string_view(trimmed).substr(0, eq)));
				std::string val;
				std::string suffix;
				SplitValueAndComment(std::string_view(trimmed).substr(eq + 1), false, val, suffix);
				result[currentSection][key] = Unquote(val);
			}
			return result;
		}

		std::string ParseHeaderSection(std::string_view a_trimmed)
		{
			if (a_trimmed.size() < 2 || a_trimmed.front() != '[') {
				return {};
			}
			// Ignore TOML array-of-tables headers [[foo]]
			if (a_trimmed.size() >= 4 && a_trimmed[1] == '[') {
				return {};
			}
			const std::size_t close = a_trimmed.find(']');
			if (close == std::string_view::npos || close <= 1) {
				return {};
			}
			return Trim(a_trimmed.substr(1, close - 1));
		}

		std::string CleanDisplayToken(std::string a_text)
		{
			if (!a_text.empty() && a_text.front() == '$') {
				a_text.erase(0, 1);
				if (!a_text.empty() && a_text.front() == '_') {
					a_text.erase(0, 1);
				}
				std::replace(a_text.begin(), a_text.end(), '_', ' ');
			}
			return a_text;
		}

		std::string EscapeJsonPointerToken(std::string_view a_token)
		{
			std::string out;
			out.reserve(a_token.size());
			for (char c : a_token) {
				if (c == '~') {
					out += "~0";
				} else if (c == '/') {
					out += "~1";
				} else {
					out.push_back(c);
				}
			}
			return out;
		}

		using McmValues = std::map<std::string, std::map<std::string, std::string>>;

		bool BindMcmControl(const Json& ctrl, const McmValues& values, SettingItem& item)
		{
			const auto type = ToLower(ctrl.value("type", std::string{}));
			item.key = ctrl.value("id", std::string{});
			const auto colon = item.key.find(':');
			if (!colon || colon == item.key.npos || colon + 1 == item.key.size() ||
				item.key.find_first_of("\r\n=[];#\0", 0, 8) != item.key.npos ||
				item.key.find(':', colon + 1) != item.key.npos || ctrl.contains("action") ||
				!ctrl.contains("valueOptions") || !ctrl["valueOptions"].is_object()) return false;
			item.iniKey = item.key.substr(0, colon);
			item.section = item.key.substr(colon + 1);
			if (Trim(item.iniKey) != item.iniKey || Trim(item.section) != item.section) return false;
			const auto& options = ctrl["valueOptions"];
			const auto source = ToLower(options.value("sourceType", std::string{}));
			if (options.contains("sourceForm") || options.contains("scriptName") || options.contains("propertyName")) return false;
			const auto section = values.find(ToLower(item.section));
			const std::string* value = nullptr;
			if (section != values.end()) {
				const auto setting = section->second.find(ToLower(item.iniKey));
				if (setting != section->second.end()) value = &setting->second;
			}
			const auto prefix = item.iniKey.front();
			if (ctrl.contains("help") && ctrl["help"].is_string()) item.tooltip = CleanDisplayToken(ctrl["help"].get<std::string>());
			if (type == "toggle" && prefix == 'b' && source == "modsettingbool") {
				item.type = SettingType::Bool;
				if (value && (*value == "0" || *value == "1")) {
					item.boolVal = *value == "1";
					return true;
				}
				return value && TryParseBoolLiteral(*value, item.boolVal);
			}
			if ((type == "input" || type == "text") && prefix == 's' && source == "modsettingstring" && value) {
				item.type = SettingType::String;
				item.stringVal = *value;
				return true;
			}
			if (prefix == 'i' && source == "modsettingint" && value && TryParseInt(*value, item.intVal)) {
				item.type = SettingType::Int;
				if (type == "keymap") {
					item.minVal = -1;
					item.maxVal = 282;
					return item.intVal >= -1 && item.intVal <= 282;
				}
				if (type == "stepper" || type == "menu" || type == "enum") {
					if (!options.contains("options") || !options["options"].is_array()) return false;
					for (const auto& opt : options["options"]) {
						if (!opt.is_string()) return false;
						item.options.push_back(CleanDisplayToken(opt.get<std::string>()));
					}
					item.type = SettingType::Enum;
					return item.intVal >= 0 && static_cast<std::size_t>(item.intVal) < item.options.size();
				}
			} else if (prefix == 'f' && source == "modsettingfloat") {
				item.type = SettingType::Float;
				if (value) {
					if (!TryParseFloat(*value, item.floatVal)) return false;
				} else {
					item.floatVal = options.at("defaultValue").get<float>();
				}
				if (!std::isfinite(item.floatVal)) return false;
			} else return false;
			if (type != "slider") return false;
			item.minVal = options.value("min", 0.f);
			item.maxVal = options.value("max", 100.f);
			item.stepVal = options.value("step", 1.f);
			if (!(item.minVal >= -1.e9f && item.maxVal <= 1.e9f && item.minVal < item.maxVal &&
				std::isfinite(item.stepVal) && item.stepVal > 0.f)) return false;
			const auto numeric = item.type == SettingType::Int ? static_cast<float>(item.intVal) : item.floatVal;
			return numeric >= item.minVal && numeric <= item.maxVal;
		}

		void ParseMcmControlList(const Json& content, const std::string& page, const McmValues& values, ModEntry& mod, bool mismatch)
		{
			if (!content.is_array()) return;
			auto& section = FindOrAddSection(mod.sections, page.empty() ? "General" : page);
			for (const auto& ctrl : content) {
				if (!ctrl.is_object()) continue;
				SettingItem item{};
				try {
					const auto type = ToLower(ctrl.value("type", std::string{}));
					if (type == "empty" || type == "header") continue;
					item.label = CleanDisplayToken(ctrl.value("text", std::string{}));
					if (item.label.empty()) item.label = ctrl.value("id", type);
					if (!mismatch && BindMcmControl(ctrl, values, item)) {
						SyncOriginals(item);
						section.items.push_back(std::move(item));
						continue;
					}
				} catch (const Json::exception&) {
					if (item.label.empty()) item.label = "Invalid control";
				}
				mod.menuNotes.push_back(section.name + " / " + item.label);
			}
		}

		std::vector<std::filesystem::path> EnumerateDirEntries(const std::filesystem::path& a_dir, bool a_dirsOnly)
		{
			std::vector<std::filesystem::path> out;
#ifdef _WIN32
			const std::wstring pattern = (a_dir / L"*").wstring();
			WIN32_FIND_DATAW fd{};
			HANDLE hFind = ::FindFirstFileW(pattern.c_str(), &fd);
			if (hFind != INVALID_HANDLE_VALUE) {
				do {
					const wchar_t* name = fd.cFileName;
					if (name[0] == L'.' && (name[1] == L'\0' || (name[1] == L'.' && name[2] == L'\0'))) {
						continue;
					}
					const bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
					if (isDir == a_dirsOnly) {
						out.push_back(a_dir / name);
					}
				} while (::FindNextFileW(hFind, &fd));
				::FindClose(hFind);
				if (!out.empty()) {
					return out;
				}
			}
#endif
			std::error_code ec;
			if (!std::filesystem::is_directory(a_dir, ec) || ec) {
				return out;
			}
			for (const auto& entry : std::filesystem::directory_iterator(
					 a_dir, std::filesystem::directory_options::skip_permission_denied, ec)) {
				if (ec) {
					continue;
				}
				std::error_code tec;
				const bool isDir = entry.is_directory(tec);
				if (!tec && isDir == a_dirsOnly) {
					out.push_back(entry.path());
				}
			}
			return out;
		}

		void ScanMcmHelperMods(const std::filesystem::path& a_dataDir, std::vector<ModEntry>& a_out)
		{
			const std::filesystem::path mcmDir = a_dataDir / "MCM" / "Config";
			std::unordered_set<std::string> seenLower;

			const auto configDirs = EnumerateDirEntries(mcmDir, true);
			for (const auto& dirPath : configDirs) {
				const std::filesystem::path configPath = dirPath / "config.json";
				std::error_code ec;
				if (!std::filesystem::is_regular_file(configPath, ec)) {
					continue;
				}

				try {
					const auto menu = ReadRevision(configPath);
					const std::string raw = StripUtf8Bom(menu.value_or(""));
					const Json doc = Json::parse(raw, nullptr, true, true);
					if (!doc.is_object()) throw std::runtime_error("Invalid menu descriptor");

					ModEntry mod{};
					const std::string folderName = dirPath.filename().string();
					seenLower.insert(ToLower(folderName));
					mod.id = "mcm:" + folderName;
					mod.displayName = CleanDisplayToken(doc.value("displayName", doc.value("modName", folderName)));
					if (mod.displayName.empty()) {
						mod.displayName = folderName;
					}
					mod.source = ModSourceType::McmHelper;
					mod.configPath = configPath;
					mod.settingsIniPath = a_dataDir / "MCM" / "Settings" / (dirPath.filename().wstring() + L".ini");
					mod.menuBytes = menu;
					mod.defaultsBytes = ReadRevision(dirPath / "settings.ini");
					mod.isActivePlugin = true;

					mod.sourceBytes = ReadRevision(mod.settingsIniPath);
					auto iniMap = ReadIniMap(StripUtf8Bom(mod.defaultsBytes.value_or("")));
					for (const auto& [section, values] : ReadIniMap(StripUtf8Bom(mod.sourceBytes.value_or("")))) {
						for (const auto& [key, value] : values) iniMap[section][key] = value;
					}
					if (doc.contains("customContent")) mod.menuNotes.emplace_back("Custom content");
					const bool mismatch = !EqualsCaseInsensitive(doc.value("modName", folderName), folderName);

					if (doc.contains("content")) {
						ParseMcmControlList(doc["content"], "General", iniMap, mod, mismatch);
					}
					if (doc.contains("pages") && doc["pages"].is_array()) {
						for (const auto& page : doc["pages"]) {
							if (!page.is_object()) continue;
							const std::string pageName = CleanDisplayToken(page.value("pageDisplayName", std::string("General")));
							if (page.contains("customContent") || !page.contains("content")) mod.menuNotes.push_back(pageName);
							if (page.contains("content")) ParseMcmControlList(page["content"], pageName, iniMap, mod, mismatch);
						}
					}

					mod.sections.erase(
						std::remove_if(mod.sections.begin(), mod.sections.end(), [](const SettingSection& s) {
							return s.items.empty();
						}),
						mod.sections.end());

					if (mod.sections.empty() && mod.menuNotes.empty()) mod.menuNotes.push_back(mod.displayName);
					a_out.push_back(std::move(mod));
				} catch (...) {
					ModEntry unavailable{};
					unavailable.displayName = dirPath.filename().string();
					seenLower.insert(ToLower(unavailable.displayName));
					unavailable.id = "mcm:" + unavailable.displayName;
					unavailable.configPath = configPath;
					unavailable.source = ModSourceType::McmHelper;
					unavailable.menuNotes.emplace_back("Unreadable config or settings");
					a_out.push_back(std::move(unavailable));
				}
			}

			// Fallback pass for BSA-packed MCM Helper mods that expose MCM/Settings/*.ini without loose config.json
			const std::filesystem::path settingsDir = a_dataDir / "MCM" / "Settings";
			const auto settingFiles = EnumerateDirEntries(settingsDir, false);
			for (const auto& iniPath : settingFiles) {
				if (!EqualsCaseInsensitive(iniPath.extension().string(), ".ini")) {
					continue;
				}
				const std::string stem = iniPath.stem().string();
				if (stem.empty() || seenLower.contains(ToLower(stem))) {
					continue;
				}
				try {
					auto bytes = ReadRevision(iniPath);
					const std::string content = StripUtf8Bom(bytes.value_or(""));
					if (content.empty()) {
						continue;
					}
					std::string eol;
					const auto lines = SplitLinesPreserveEol(content, eol);
					ModEntry mod{};
					mod.id = "mcm:" + stem;
					mod.displayName = stem;
					mod.source = ModSourceType::McmHelper;
					mod.configPath = iniPath;
					mod.settingsIniPath = iniPath;
					mod.sourceBytes = std::move(bytes);
					mod.isActivePlugin = true;
					std::string currentSection = "General";
					for (const auto& line : lines) {
						const std::string trimmed = Trim(line);
						if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') {
							continue;
						}
						if (trimmed.front() == '[') {
							const std::string secName = ParseHeaderSection(trimmed);
							if (!secName.empty()) {
								currentSection = secName;
							}
							continue;
						}
						const std::size_t eq = trimmed.find('=');
						if (eq == std::string::npos || eq == 0) {
							continue;
						}
						const std::string key = Trim(std::string_view(trimmed).substr(0, eq));
						std::string valRaw;
						std::string suffix;
						SplitValueAndComment(std::string_view(trimmed).substr(eq + 1), false, valRaw, suffix);
						SettingItem item{};
						item.key = currentSection + ":" + key;
						item.iniKey = key;
						item.section = currentSection;
						item.label = key;
						bool bVal = false;
						int iVal = 0;
						float fVal = 0.0f;
						if (TryParseBoolLiteral(valRaw, bVal)) {
							item.type = SettingType::Bool;
							item.boolVal = bVal;
						} else if (IsHungarianBoolKey(key) && (valRaw == "0" || valRaw == "1")) {
							item.type = SettingType::Bool;
							item.boolVal = (valRaw == "1");
						} else if (valRaw.find('.') == std::string::npos && valRaw.find('e') == std::string::npos &&
						           valRaw.find('E') == std::string::npos && TryParseInt(valRaw, iVal)) {
							item.type = SettingType::Int;
							item.intVal = iVal;
							InferIntRange(iVal, item.minVal, item.maxVal, item.stepVal);
						} else if (TryParseFloat(valRaw, fVal)) {
							item.type = SettingType::Float;
							item.floatVal = fVal;
							InferFloatRange(fVal, item.minVal, item.maxVal, item.stepVal);
						} else {
							item.type = SettingType::String;
							item.stringVal = valRaw;
						}
						SyncOriginals(item);
						FindOrAddSection(mod.sections, currentSection).items.push_back(std::move(item));
					}
					if (!mod.sections.empty()) {
						seenLower.insert(ToLower(stem));
						a_out.push_back(std::move(mod));
					}
				} catch (...) {
				}
			}
		}

		void ScanIniOrTomlFile(const std::filesystem::path& a_path, bool a_isToml, std::vector<ModEntry>& a_out)
		{
			try {
				auto bytes = ReadRevision(a_path);
				const std::string content = StripUtf8Bom(bytes.value_or(""));
				if (content.empty()) {
					return;
				}
				std::string eol;
				const auto lines = SplitLinesPreserveEol(content, eol);

				ModEntry mod{};
				mod.sourceBytes = std::move(bytes);
				const std::string stem = a_path.stem().string();
				mod.id = (a_isToml ? "toml:" : "ini:") + a_path.filename().string();
				mod.displayName = stem;
				mod.source = a_isToml ? ModSourceType::SkseToml : ModSourceType::SkseIni;
				mod.configPath = a_path;
				mod.settingsIniPath = a_path;
				mod.isActivePlugin = true;

				std::string currentSection = "General";
				std::string pendingComment;
				bool insideMultilineArray = false;

				for (const auto& line : lines) {
					const std::string trimmed = Trim(line);
					if (trimmed.empty()) {
						pendingComment.clear();
						continue;
					}

					if (insideMultilineArray) {
						if (trimmed.find(']') != std::string::npos) {
							insideMultilineArray = false;
						}
						continue;
					}

					if (trimmed[0] == '#' || (!a_isToml && trimmed[0] == ';')) {
						std::string c = Trim(std::string_view(trimmed).substr(1));
						if (!c.empty()) {
							if (!pendingComment.empty()) {
								pendingComment += "\n";
							}
							pendingComment += c;
						}
						continue;
					}

					if (trimmed.front() == '[') {
						const std::string secName = ParseHeaderSection(trimmed);
						if (!secName.empty()) {
							currentSection = secName;
						}
						pendingComment.clear();
						continue;
					}

					const std::size_t eq = trimmed.find('=');
					if (eq == std::string::npos || eq == 0) {
						pendingComment.clear();
						continue;
					}

					const std::string key = Trim(std::string_view(trimmed).substr(0, eq));
					std::string valRaw;
					std::string suffix;
					SplitValueAndComment(std::string_view(trimmed).substr(eq + 1), a_isToml, valRaw, suffix);

					// Skip multiline arrays/inline tables in TOML to avoid corrupting structured blocks
					if (a_isToml && !valRaw.empty()) {
						if (valRaw.front() == '[' && valRaw.find(']') == std::string::npos) {
							insideMultilineArray = true;
							pendingComment.clear();
							continue;
						}
						if (valRaw.front() == '[' || valRaw.front() == '{') {
							pendingComment.clear();
							continue;
						}
					}

					SettingItem item{};
					item.key = currentSection + ":" + key;
					item.iniKey = key;
					item.section = currentSection;
					item.label = key;

					if (!suffix.empty()) {
						std::string inlineHelp = Trim(suffix);
						if (!inlineHelp.empty() && (inlineHelp[0] == '#' || inlineHelp[0] == ';')) {
							inlineHelp = Trim(std::string_view(inlineHelp).substr(1));
						}
						item.tooltip = inlineHelp;
					}
					if (item.tooltip.empty() && !pendingComment.empty()) {
						item.tooltip = pendingComment;
					}
					pendingComment.clear();

					const bool isQuoted = valRaw.size() >= 2 &&
					                      ((valRaw.front() == '"' && valRaw.back() == '"') ||
					                       (valRaw.front() == '\'' && valRaw.back() == '\''));

					bool bVal = false;
					int iVal = 0;
					float fVal = 0.0f;

					if (!isQuoted && TryParseBoolLiteral(valRaw, bVal)) {
						item.type = SettingType::Bool;
						item.boolVal = bVal;
					} else if (!isQuoted && !a_isToml && IsHungarianBoolKey(key) && (valRaw == "0" || valRaw == "1")) {
						item.type = SettingType::Bool;
						item.boolVal = (valRaw == "1");
					} else if (!isQuoted && valRaw.find('.') == std::string::npos && valRaw.find('e') == std::string::npos &&
					           valRaw.find('E') == std::string::npos && TryParseInt(valRaw, iVal)) {
						item.type = SettingType::Int;
						item.intVal = iVal;
						InferIntRange(iVal, item.minVal, item.maxVal, item.stepVal);
					} else if (!isQuoted && valRaw.find_first_not_of("+-0123456789") == valRaw.npos && !valRaw.empty()) {
						continue;
					} else if (!isQuoted && TryParseFloat(valRaw, fVal)) {
						item.type = SettingType::Float;
						item.floatVal = fVal;
						InferFloatRange(fVal, item.minVal, item.maxVal, item.stepVal);
					} else {
						item.type = SettingType::String;
						if (a_isToml && !isQuoted) continue;
						auto decoded = DecodeText(valRaw, a_isToml);
						if (!decoded) continue;
						item.stringVal = std::move(*decoded);
					}

					SyncOriginals(item);
					FindOrAddSection(mod.sections, currentSection).items.push_back(std::move(item));
				}

				if (!mod.sections.empty()) {
					a_out.push_back(std::move(mod));
				}
			} catch (...) {
				// Skip malformed config safely
			}
		}

		void FlattenJsonObject(
			const Json& a_node,
			const std::string& a_sectionName,
			const std::string& a_pointerPrefix,
			std::vector<SettingSection>& a_sections,
			std::size_t& a_count,
			std::size_t a_depth = 0)
		{
			if (!a_node.is_object() || a_count >= kMaxJsonSettingsPerFile || a_depth >= kMaxJsonDepth) {
				return;
			}

			for (const auto& [k, v] : a_node.items()) {
				if (a_count >= kMaxJsonSettingsPerFile) {
					return;
				}
				const std::string ptr = a_pointerPrefix + "/" + EscapeJsonPointerToken(k);
				if (v.is_object()) {
					const std::string childSection = (a_sectionName == "General") ? k : (a_sectionName + "." + k);
					FlattenJsonObject(v, childSection, ptr, a_sections, a_count, a_depth + 1);
					continue;
				}
				if (v.is_array() || v.is_null()) {
					continue;
				}

				SettingItem item{};
				item.key = ptr;
				item.iniKey = k;
				item.section = a_sectionName;
				item.label = k;
				item.jsonPath = ptr;

				if (v.is_boolean()) {
					item.type = SettingType::Bool;
					item.boolVal = v.get<bool>();
				} else if (v.is_number_integer() || v.is_number_unsigned()) {
					if (v.is_number_unsigned() && v.get<std::uint64_t>() > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) continue;
					const auto rawInt = v.get<long long>();
					if (rawInt < std::numeric_limits<int>::min() || rawInt > std::numeric_limits<int>::max()) {
						continue;
					}
					item.type = SettingType::Int;
					item.intVal = static_cast<int>(rawInt);
					InferIntRange(item.intVal, item.minVal, item.maxVal, item.stepVal);
				} else if (v.is_number_float()) {
					const float f = static_cast<float>(v.get<double>());
					if (!std::isfinite(f)) {
						continue;
					}
					item.type = SettingType::Float;
					item.floatVal = f;
					InferFloatRange(f, item.minVal, item.maxVal, item.stepVal);
				} else if (v.is_string()) {
					item.type = SettingType::String;
					item.stringVal = v.get<std::string>();
				} else {
					continue;
				}

				SyncOriginals(item);
				FindOrAddSection(a_sections, a_sectionName).items.push_back(std::move(item));
				++a_count;
			}
		}

		void ScanJsonFile(const std::filesystem::path& a_path, const std::string& a_displayName, std::vector<ModEntry>& a_out)
		{
			try {
				auto bytes = ReadRevision(a_path);
				const std::string raw = StripUtf8Bom(bytes.value_or(""));
				if (raw.empty()) {
					return;
				}
				const Json doc = Json::parse(raw, nullptr, true, true);
				if (!doc.is_object()) {
					return;
				}

				ModEntry mod{};
				mod.sourceBytes = std::move(bytes);
				mod.id = "json:" + a_displayName;
				mod.displayName = a_displayName;
				mod.source = ModSourceType::SkseJson;
				mod.configPath = a_path;
				mod.settingsIniPath = a_path;
				mod.isActivePlugin = true;

				std::size_t count = 0;
				FlattenJsonObject(doc, "General", "", mod.sections, count);

				mod.sections.erase(
					std::remove_if(mod.sections.begin(), mod.sections.end(), [](const SettingSection& s) {
						return s.items.empty();
					}),
					mod.sections.end());

				if (!mod.sections.empty()) {
					a_out.push_back(std::move(mod));
				}
			} catch (...) {
				// Skip malformed JSON safely
			}
		}

		void ScanYamlFile(const std::filesystem::path& a_path, const std::string& a_displayName, std::vector<ModEntry>& a_out)
		{
			try {
				auto bytes = ReadRevision(a_path);
				const std::string content = StripUtf8Bom(bytes.value_or(""));
				if (content.empty()) {
					return;
				}
				std::string eol;
				const auto lines = SplitLinesPreserveEol(content, eol);

				ModEntry mod{};
				mod.sourceBytes = std::move(bytes);
				mod.id = "yaml:" + a_displayName;
				mod.displayName = a_displayName;
				mod.source = ModSourceType::SkseYaml;
				mod.configPath = a_path;
				mod.settingsIniPath = a_path;
				mod.isActivePlugin = true;

				std::string currentSection = "General";
				std::string pendingComment;

				for (const auto& line : lines) {
					const std::string trimmed = Trim(line);
					if (trimmed.empty()) {
						pendingComment.clear();
						continue;
					}
					if (trimmed[0] == '#') {
						std::string c = Trim(std::string_view(trimmed).substr(1));
						if (!c.empty()) {
							if (!pendingComment.empty()) {
								pendingComment += "\n";
							}
							pendingComment += c;
						}
						continue;
					}
					// Skip YAML list items (- value)
					if (trimmed[0] == '-' && (trimmed.size() == 1 || trimmed[1] == ' ')) {
						pendingComment.clear();
						continue;
					}

					const std::size_t colon = trimmed.find(':');
					if (colon == std::string::npos || colon == 0) {
						pendingComment.clear();
						continue;
					}
					// Avoid matching colons inside URLs before key
					const std::string key = Trim(std::string_view(trimmed).substr(0, colon));
					if (key.empty() || key.find(' ') != std::string::npos) {
						pendingComment.clear();
						continue;
					}

					std::string valRaw;
					std::string suffix;
					const std::string_view afterColon = std::string_view(trimmed).substr(colon + 1);
					SplitValueAndComment(afterColon, true, valRaw, suffix);

					std::size_t indent = 0;
					while (indent < line.size() && line[indent] == ' ') {
						++indent;
					}

					if (valRaw.empty() || valRaw == "|" || valRaw == ">" || valRaw == "|-" || valRaw == ">-") {
						if (indent == 0 && valRaw.empty()) {
							currentSection = key;
						}
						pendingComment.clear();
						continue;
					}
					// Skip inline YAML arrays/objects
					if (valRaw.front() == '[' || valRaw.front() == '{') {
						pendingComment.clear();
						continue;
					}

					SettingItem item{};
					const std::string secName = (indent == 0) ? "General" : currentSection;
					item.key = secName + ":" + key;
					item.iniKey = key;
					item.section = secName;
					item.label = key;

					if (!suffix.empty()) {
						std::string inlineHelp = Trim(suffix);
						if (!inlineHelp.empty() && inlineHelp[0] == '#') {
							inlineHelp = Trim(std::string_view(inlineHelp).substr(1));
						}
						item.tooltip = inlineHelp;
					}
					if (item.tooltip.empty() && !pendingComment.empty()) {
						item.tooltip = pendingComment;
					}
					pendingComment.clear();

					const bool isQuoted = valRaw.size() >= 2 &&
					                      ((valRaw.front() == '"' && valRaw.back() == '"') ||
					                       (valRaw.front() == '\'' && valRaw.back() == '\''));

					bool bVal = false;
					int iVal = 0;
					float fVal = 0.0f;

					if (!isQuoted && TryParseBoolLiteral(valRaw, bVal)) {
						item.type = SettingType::Bool;
						item.boolVal = bVal;
					} else if (!isQuoted && valRaw.find('.') == std::string::npos && valRaw.find('e') == std::string::npos &&
					           valRaw.find('E') == std::string::npos && TryParseInt(valRaw, iVal)) {
						item.type = SettingType::Int;
						item.intVal = iVal;
						InferIntRange(iVal, item.minVal, item.maxVal, item.stepVal);
					} else if (!isQuoted && valRaw.find_first_not_of("+-0123456789") == valRaw.npos && !valRaw.empty()) {
						continue;
					} else if (!isQuoted && TryParseFloat(valRaw, fVal)) {
						item.type = SettingType::Float;
						item.floatVal = fVal;
						InferFloatRange(fVal, item.minVal, item.maxVal, item.stepVal);
					} else {
						item.type = SettingType::String;
						auto decoded = DecodeText(valRaw, true);
						if (!decoded) continue;
						item.stringVal = std::move(*decoded);
					}

					SyncOriginals(item);
					FindOrAddSection(mod.sections, secName).items.push_back(std::move(item));
				}

				if (!mod.sections.empty()) {
					a_out.push_back(std::move(mod));
				}
			} catch (...) {
				// Skip malformed YAML safely
			}
		}

		bool SaveYaml(ModEntry& a_mod)
		{
			if (!EnsureBackupExists(a_mod.configPath, a_mod.lastError)) {
				return false;
			}
			std::string eol = "\n";
			const std::string existing = StripUtf8Bom(a_mod.sourceBytes.value());
			if (existing.empty()) { a_mod.lastError = "Unreadable YAML"; return false; }
			auto lines = SplitLinesPreserveEol(existing, eol);

			std::unordered_map<std::string, std::unordered_map<std::string, SettingItem*>> lookup;
			for (auto& sec : a_mod.sections) {
				for (auto& item : sec.items) {
					if (!item.dirty) {
						continue;
					}
					const std::string keyName = item.iniKey.empty() ? item.key : item.iniKey;
					lookup[ToLower(item.section)][ToLower(keyName)] = &item;
				}
			}

			std::unordered_set<SettingItem*> written;
			std::string currentSection = "general";
			for (std::size_t i = 0; i < lines.size(); ++i) {
				const std::string trimmed = Trim(lines[i]);
				if (trimmed.empty() || trimmed[0] == '#') {
					continue;
				}
				if (trimmed[0] == '-' && (trimmed.size() == 1 || trimmed[1] == ' ')) {
					continue;
				}
				const std::size_t colon = lines[i].find(':');
				if (colon == std::string::npos || colon == 0) {
					continue;
				}
				std::size_t indent = 0;
				while (indent < lines[i].size() && lines[i][indent] == ' ') {
					++indent;
				}
				const std::string rawLhs = lines[i].substr(0, colon);
				const std::string key = Trim(rawLhs);
				const std::string_view rhsFull(lines[i].c_str() + colon + 1, lines[i].size() - colon - 1);
				std::string existingVal;
				std::string suffix;
				SplitValueAndComment(rhsFull, true, existingVal, suffix);

				if (existingVal.empty()) {
					if (indent == 0) {
						currentSection = ToLower(key);
					}
					continue;
				}

				const std::string secLower = (indent == 0) ? "general" : currentSection;
				auto sit = lookup.find(secLower);
				if (sit == lookup.end()) {
					continue;
				}
				auto kit = sit->second.find(ToLower(key));
				if (kit == sit->second.end()) {
					continue;
				}

				SettingItem* item = kit->second;
				if (!written.insert(item).second) {
					a_mod.lastError = "Ambiguous YAML setting";
					return false;
				}
				std::size_t leadingSpaces = 0;
				while (leadingSpaces < rhsFull.size() && (rhsFull[leadingSpaces] == ' ' || rhsFull[leadingSpaces] == '\t')) {
					++leadingSpaces;
				}
				const std::string afterColonWs = (leadingSpaces > 0) ? std::string(rhsFull.substr(0, leadingSpaces)) : " ";
				const std::string formatted = FormatSettingForIni(*item, existingVal, true);
				lines[i] = rawLhs + ":" + afterColonWs + formatted + suffix;
			}

			for (auto& sec : a_mod.sections) {
				for (auto& item : sec.items) {
					if (item.dirty && !written.contains(&item)) {
						a_mod.lastError = "Missing YAML setting";
						return false;
					}
				}
			}
			std::string output;
			for (const auto& l : lines) {
				output += l;
				output += eol;
			}
			return StageText(a_mod, std::move(output));
		}

		void ScanClassicMcmScripts(const std::filesystem::path& a_dataDir, std::vector<ModEntry>& a_out)
		{
			std::unordered_set<std::string> seenLower;
			for (const auto& existing : a_out) {
				if (existing.source == ModSourceType::McmHelper || existing.source == ModSourceType::ClassicMcm) {
					seenLower.insert(ToLower(existing.displayName));
				}
			}

			// 1. Scan MCMMemory recorded profiles for exact classic MCM names
			const std::filesystem::path memProfiles = a_dataDir / "SKSE" / "Plugins" / "MCMMemory" / "Profiles";
			for (const auto& p : EnumerateDirEntries(memProfiles, false)) {
				if (!EqualsCaseInsensitive(p.extension().string(), ".json")) {
					continue;
				}
				try {
					const std::string raw = StripUtf8Bom(ReadRevision(p).value_or(""));
					if (raw.empty()) continue;
					const Json doc = Json::parse(raw, nullptr, true, true);
					if (doc.is_object() && doc.contains("mods") && doc["mods"].is_object()) {
						for (const auto& [key, val] : doc["mods"].items()) {
							const std::size_t sep = key.find("::");
							const std::string clean = Trim(sep != std::string::npos ? key.substr(sep + 2) : key);
							if (clean.empty() || seenLower.contains(ToLower(clean))) continue;
							seenLower.insert(ToLower(clean));
							ModEntry m{};
							m.id = "classic_mcm:" + clean;
							m.displayName = clean;
							m.source = ModSourceType::ClassicMcm;
							m.configPath = p;
							m.isActivePlugin = true;
							m.menuNotes.emplace_back("Classic SkyUI MCM (tracked via MCM Memory)");
							a_out.push_back(std::move(m));
						}
					}
				} catch (...) {
				}
			}

			// 2. Scan Data\Scripts\*.pex for classic MCM / Config scripts
			const std::filesystem::path scriptsDir = a_dataDir / "Scripts";
			const bool hasRecorder = std::filesystem::exists(a_dataDir / "McmRecorder.esp") ||
			                         std::filesystem::is_directory(a_dataDir / "McmRecorder");
			for (const auto& p : EnumerateDirEntries(scriptsDir, false)) {
				if (!EqualsCaseInsensitive(p.extension().string(), ".pex")) {
					continue;
				}
				const std::string stem = p.stem().string();
				const std::string low = ToLower(stem);
				if (low.find("mcm") == std::string::npos && low.find("config") == std::string::npos) {
					continue;
				}
				// Skip SkyUI / MCM framework internals
				if (low.starts_with("ski_config") || low == "mcm" || low == "mcm_configbase" ||
				    low.starts_with("nl_mcm") || low.starts_with("mcmrecorder") || low == "mcmreplacer") {
					continue;
				}
				if (seenLower.contains(low)) {
					continue;
				}
				seenLower.insert(low);
				ModEntry m{};
				m.id = "classic_mcm:" + stem;
				m.displayName = stem;
				m.source = ModSourceType::ClassicMcm;
				m.configPath = p;
				m.isActivePlugin = true;
				m.menuNotes.emplace_back(hasRecorder
					? "Classic SkyUI MCM script (configurable via MCM Recorder)"
					: "Classic SkyUI MCM script (configure in SkyUI MCM)");
				a_out.push_back(std::move(m));
			}
		}

		void ScanSksePluginConfigs(const std::filesystem::path& a_dataDir, std::vector<ModEntry>& a_out)
		{
			const std::filesystem::path pluginsDir = a_dataDir / "SKSE" / "Plugins";
			std::error_code ec;
			if (!std::filesystem::is_directory(pluginsDir, ec) || ec) {
				return;
			}

			for (const auto& entry : std::filesystem::directory_iterator(pluginsDir, std::filesystem::directory_options::skip_permission_denied, ec)) {
				if (ec || !entry.is_regular_file(ec)) {
					continue;
				}
				const std::filesystem::path path = entry.path();
				const std::string filename = path.filename().string();
				const std::string lowerName = ToLower(filename);
				const std::string ext = ToLower(path.extension().string());

				if (ext == ".ini") {
					if (ShouldSkipConfigFile(lowerName)) {
						continue;
					}
					ScanIniOrTomlFile(path, false, a_out);
				} else if (ext == ".toml") {
					if (ShouldSkipConfigFile(lowerName)) {
						continue;
					}
					ScanIniOrTomlFile(path, true, a_out);
				} else if (ext == ".json") {
					if (ShouldSkipConfigFile(lowerName)) {
						continue;
					}
					ScanJsonFile(path, path.stem().string(), a_out);
				} else if (ext == ".yaml" || ext == ".yml") {
					if (ShouldSkipConfigFile(lowerName)) {
						continue;
					}
					ScanYamlFile(path, path.stem().string(), a_out);
				}
			}

			// Special nested config: FSMP (hdtSkinnedMeshConfigs/configs.json)
			const std::filesystem::path fsmpConfigs = pluginsDir / "hdtSkinnedMeshConfigs" / "configs.json";
			if (std::filesystem::is_regular_file(fsmpConfigs, ec) && !ec) {
				ScanJsonFile(fsmpConfigs, "FSMP (hdtSMP64)", a_out);
			}

			// Special nested configs: OStim options & OStimNet metadata
			// NOTE: Intentionally never traverses heavy asset subtrees (OStim\scenes,
			// skyrim-runtime-extender\softbody-cloth, StorageUtilData, localization, translations, logs).
			const std::filesystem::path ostimOptionsDir = pluginsDir / "OStim" / "options";
			if (std::filesystem::is_directory(ostimOptionsDir, ec) && !ec) {
				for (const auto& entry : std::filesystem::directory_iterator(ostimOptionsDir, std::filesystem::directory_options::skip_permission_denied, ec)) {
					if (ec || !entry.is_regular_file(ec)) {
						continue;
					}
					const std::string optLower = ToLower(entry.path().filename().string());
					if (ToLower(entry.path().extension().string()) == ".json" && !ShouldSkipConfigFile(optLower)) {
						ScanJsonFile(entry.path(), "OStim Option: " + entry.path().stem().string(), a_out);
					}
				}
			}
			const std::filesystem::path ostimNetMeta = pluginsDir / "OStimNet" / "OStimNetMetaData.json";
			if (std::filesystem::is_regular_file(ostimNetMeta, ec) && !ec) {
				ScanJsonFile(ostimNetMeta, "OStimNet MetaData", a_out);
			}

			// Special nested configs: SkyrimNet plugin manifests (YAML)
			const std::filesystem::path snPluginsDir = pluginsDir / "SkyrimNet" / "config" / "plugins";
			if (std::filesystem::is_directory(snPluginsDir, ec) && !ec) {
				for (const auto& entry : std::filesystem::directory_iterator(snPluginsDir, std::filesystem::directory_options::skip_permission_denied, ec)) {
					if (ec || !entry.is_directory(ec) || ShouldSkipConfigSubdir(entry.path().filename().string())) {
						continue;
					}
					const std::filesystem::path manifestYaml = entry.path() / "manifest.yaml";
					if (std::filesystem::is_regular_file(manifestYaml, ec) && !ec) {
						ScanYamlFile(manifestYaml, "SkyrimNet: " + entry.path().filename().string(), a_out);
					}
				}
			}

			// Special nested configs: SkyrimNet external packages & triggers (OSNAutoTalk, etc.)
			const std::filesystem::path snExtDir = pluginsDir / "SkyrimNet" / "external";
			if (std::filesystem::is_directory(snExtDir, ec) && !ec) {
				for (const auto& entry : std::filesystem::directory_iterator(snExtDir, std::filesystem::directory_options::skip_permission_denied, ec)) {
					if (ec || !entry.is_directory(ec) || ShouldSkipConfigSubdir(entry.path().filename().string())) {
						continue;
					}
					const std::string extName = entry.path().filename().string();
					const std::filesystem::path extManifest = entry.path() / "manifest.json";
					if (std::filesystem::is_regular_file(extManifest, ec) && !ec) {
						ScanJsonFile(extManifest, "SkyrimNet Ext: " + extName, a_out);
					}
					const std::filesystem::path triggersDir = entry.path() / "triggers";
					if (std::filesystem::is_directory(triggersDir, ec) && !ec) {
						for (const auto& tEntry : std::filesystem::directory_iterator(triggersDir, std::filesystem::directory_options::skip_permission_denied, ec)) {
							const std::string tExt = ToLower(tEntry.path().extension().string());
							if (!ec && tEntry.is_regular_file(ec) && (tExt == ".yaml" || tExt == ".yml")) {
								ScanYamlFile(tEntry.path(), "SkyrimNet Trigger: " + tEntry.path().stem().string(), a_out);
							}
						}
					}
				}
			}
		}

		void ScanPluginsTxt(const std::filesystem::path& a_dataDir, const std::filesystem::path& a_pluginsTxtPath, std::vector<ModEntry>& a_out)
		{
			try {
				const std::string raw = ReadWholeFile(a_pluginsTxtPath);
				if (raw.empty()) {
					return;
				}
				std::string eol;
				const auto lines = SplitLinesPreserveEol(raw, eol);

				std::unordered_set<std::string> seen;
				seen.reserve(std::min<std::size_t>(lines.size() + 16, 4096));
				for (const auto& line : lines) {
					std::string trimmed = Trim(line);
					if (trimmed.empty() || trimmed[0] == '#') {
						continue;
					}
					bool active = false;
					if (trimmed[0] == '*') {
						active = true;
						trimmed = Trim(std::string_view(trimmed).substr(1));
					}
					if (trimmed.empty()) {
						continue;
					}
					const std::string lowerKey = ToLower(trimmed);
					if (!seen.insert(lowerKey).second) {
						continue;
					}

					ModEntry mod{};
					mod.id = "plugin:" + lowerKey;
					mod.displayName = trimmed;
					mod.source = ModSourceType::ClassicMcm;
					mod.configPath = a_dataDir / trimmed;
					mod.isActivePlugin = active;
					a_out.push_back(std::move(mod));
				}
			} catch (...) {
				// Ignore unreadable plugins.txt safely
			}
		}

		bool SaveIniOrToml(ModEntry& a_mod, const std::filesystem::path& a_targetPath, bool a_isToml)
		{
			// Gather all items indexed by lowercase section -> lowercase key
			std::map<std::string, std::vector<SettingItem*>> pendingBySection;
			std::unordered_map<std::string, std::unordered_map<std::string, SettingItem*>> lookup;

			for (auto& sec : a_mod.sections) {
				for (auto& item : sec.items) {
					const std::string keyName = item.iniKey.empty() ? item.key : item.iniKey;
					const std::string secLower = ToLower(item.section);
					const std::string keyLower = ToLower(keyName);
					auto& previous = lookup[secLower][keyLower];
					if (previous && (item.dirty || previous->dirty)) {
						a_mod.lastError = "Ambiguous configuration setting";
						return false;
					}
					previous = &item;
					pendingBySection[secLower].push_back(&item);
				}
			}

			std::string eol = "\r\n";
			std::vector<std::string> lines;
			std::error_code ec;
			const bool existed = std::filesystem::exists(a_targetPath, ec) && !ec;
			if (ec) { a_mod.lastError = ec.message(); return false; }
			if (existed) {
				if (!EnsureBackupExists(a_targetPath, a_mod.lastError)) {
					return false;
				}
				const std::string existing = StripUtf8Bom(a_mod.sourceBytes.value());
				if (existing.empty() && std::filesystem::file_size(a_targetPath) != 0) { a_mod.lastError = "Unreadable configuration"; return false; }
				lines = SplitLinesPreserveEol(existing, eol);
			}

			std::unordered_set<SettingItem*> written;
			std::string currentSection = "general";

			// Track where each section ends so newly added keys (e.g. missing in settings.ini) can be inserted cleanly.
			std::unordered_map<std::string, std::size_t> sectionLastLine;

			for (std::size_t i = 0; i < lines.size(); ++i) {
				const std::string trimmed = Trim(lines[i]);
				if (trimmed.empty() || trimmed[0] == '#' || (!a_isToml && trimmed[0] == ';')) {
					continue;
				}
				if (trimmed.front() == '[') {
					const std::string secName = ParseHeaderSection(trimmed);
					if (!secName.empty()) {
						currentSection = ToLower(secName);
						sectionLastLine[currentSection] = i;
					}
					continue;
				}
				sectionLastLine[currentSection] = i;

				const std::size_t eq = lines[i].find('=');
				if (eq == std::string::npos) {
					continue;
				}
				const std::string rawLhs = lines[i].substr(0, eq);
				const std::string keyLower = ToLower(Trim(rawLhs));

				auto sit = lookup.find(currentSection);
				if (sit == lookup.end()) {
					continue;
				}
				auto kit = sit->second.find(keyLower);
				if (kit == sit->second.end()) {
					continue;
				}

				SettingItem* item = kit->second;
				if (!item->dirty) {
					continue;
				}
				if (!written.insert(item).second) {
					a_mod.lastError = "Duplicate setting in configuration";
					return false;
				}

				const std::string_view rhsFull(lines[i].c_str() + eq + 1, lines[i].size() - eq - 1);
				std::string existingVal;
				std::string suffix;
				SplitValueAndComment(rhsFull, a_isToml, existingVal, suffix);

				// Preserve original spacing immediately after '='
				std::size_t leadingSpaces = 0;
				while (leadingSpaces < rhsFull.size() && (rhsFull[leadingSpaces] == ' ' || rhsFull[leadingSpaces] == '\t')) {
					++leadingSpaces;
				}
				const std::string afterEqWs(rhsFull.substr(0, leadingSpaces));
				const std::string formatted = FormatSettingForIni(*item, existingVal, a_isToml);

				lines[i] = rawLhs + "=" + afterEqWs + formatted + suffix;
			}

			// Collect missing items that were not present in the existing file (only dirty ones, so we don't bloat settings.ini).
			std::map<std::string, std::vector<SettingItem*>> toInsert;
			for (const auto& [secLower, items] : pendingBySection) {
				for (SettingItem* item : items) {
					if (item->dirty && written.find(item) == written.end()) {
						toInsert[secLower].push_back(item);
					}
				}
			}

			if (!toInsert.empty()) {
				if (a_mod.source != ModSourceType::McmHelper) {
					a_mod.lastError = "Missing configuration setting";
					return false;
				}
				// First insert into existing sections from bottom to top so earlier line indices remain valid.
				std::vector<std::pair<std::size_t, std::string>> existingInserts;
				for (const auto& [secLower, items] : toInsert) {
					auto it = sectionLastLine.find(secLower);
					if (it != sectionLastLine.end()) {
						existingInserts.emplace_back(it->second, secLower);
					}
				}
				std::sort(existingInserts.begin(), existingInserts.end(), [](const auto& a, const auto& b) {
					return a.first > b.first;
				});

				for (const auto& [lastIdx, secLower] : existingInserts) {
					std::vector<std::string> newLines;
					for (SettingItem* item : toInsert[secLower]) {
						const std::string keyName = item->iniKey.empty() ? item->key : item->iniKey;
						newLines.push_back(keyName + " = " + FormatSettingForIni(*item, "", a_isToml));
					}
					lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(lastIdx + 1), newLines.begin(), newLines.end());
				}

				// Append brand new sections
				for (const auto& [secLower, items] : toInsert) {
					if (sectionLastLine.contains(secLower)) {
						continue;
					}
					if (!lines.empty() && !lines.back().empty()) {
						lines.emplace_back();
					}
					lines.push_back("[" + items.front()->section + "]");
					for (SettingItem* item : items) {
						const std::string keyName = item->iniKey.empty() ? item->key : item->iniKey;
						lines.push_back(keyName + " = " + FormatSettingForIni(*item, "", a_isToml));
					}
				}
			}

			std::string output;
			for (std::size_t i = 0; i < lines.size(); ++i) {
				output += lines[i];
				output += eol;
			}

			return StageText(a_mod, std::move(output));
		}

		bool SaveJson(ModEntry& a_mod)
		{
			if (!EnsureBackupExists(a_mod.configPath, a_mod.lastError)) {
				return false;
			}
			const std::string raw = StripUtf8Bom(a_mod.sourceBytes.value());
			std::vector<std::unordered_set<std::string>> names;
			Json doc = Json::parse(raw, [&](int depth, Json::parse_event_t event, Json& value) {
				if (depth > 128) throw std::runtime_error("Excessive JSON depth");
				if (event == Json::parse_event_t::object_start) names.emplace_back();
				if (event == Json::parse_event_t::object_end) names.pop_back();
				if (event == Json::parse_event_t::key && !names.back().insert(value.get<std::string>()).second)
					throw std::runtime_error("Duplicate JSON key");
				return true;
			});

			for (const auto& sec : a_mod.sections) {
				for (const auto& item : sec.items) {
					if (!item.dirty) {
						continue;
					}
					if (item.jsonPath.empty()) throw std::runtime_error("Missing JSON path");
					const Json::json_pointer ptr(item.jsonPath);
					switch (item.type) {
					case SettingType::Bool:
						doc.at(ptr) = item.boolVal;
						break;
					case SettingType::Int:
					case SettingType::Enum:
						doc.at(ptr) = item.intVal;
						break;
					case SettingType::Float:
						if (!std::isfinite(item.floatVal)) throw std::runtime_error("Invalid JSON float");
						doc.at(ptr) = static_cast<double>(item.floatVal);
						break;
					case SettingType::String:
						doc.at(ptr) = item.stringVal;
						break;
					}
				}
			}

			return StageText(a_mod, doc.dump(2) + "\n");
		}
	}  // namespace

	const char* SourceTypeLabel(ModSourceType a_type) noexcept
	{
		switch (a_type) {
		case ModSourceType::McmHelper:
			return "MCM Helper";
		case ModSourceType::SkseIni:
			return "SKSE INI";
		case ModSourceType::SkseJson:
			return "SKSE JSON";
		case ModSourceType::SkseToml:
			return "SKSE TOML";
		case ModSourceType::SkseYaml:
			return "YAML";
		case ModSourceType::ClassicMcm:
			return "Plugin inventory";
		}
		return "Unknown";
	}

	std::vector<ModEntry> ScanAllMods(
		const std::filesystem::path& a_dataDir,
		const std::filesystem::path& a_pluginsTxtPath)
	{
		std::vector<ModEntry> mods;
		try {
			ScanMcmHelperMods(a_dataDir, mods);
			ScanClassicMcmScripts(a_dataDir, mods);
			ScanSksePluginConfigs(a_dataDir, mods);
			ScanPluginsTxt(a_dataDir, a_pluginsTxtPath, mods);

			// Precompute lowercase sort keys once instead of O(N log N) heap allocations.
			struct SortKey
			{
				int sourceOrder;
				std::string lowerName;
				std::size_t origIdx;
			};
			std::vector<SortKey> keys;
			keys.reserve(mods.size());
			for (std::size_t i = 0; i < mods.size(); ++i) {
				keys.push_back(SortKey{
					static_cast<int>(mods[i].source),
					ToLower(mods[i].displayName),
					i
				});
			}
			std::sort(keys.begin(), keys.end(), [](const SortKey& a, const SortKey& b) {
				if (a.sourceOrder != b.sourceOrder) {
					return a.sourceOrder < b.sourceOrder;
				}
				return a.lowerName < b.lowerName;
			});

			std::vector<ModEntry> sorted;
			sorted.reserve(mods.size());
			for (const SortKey& k : keys) {
				sorted.push_back(std::move(mods[k.origIdx]));
			}
			mods = std::move(sorted);
		} catch (...) {
			// Return whatever was successfully scanned
		}
		return mods;
	}

	bool detail::MatchesRevision(const ModEntry& mod) noexcept
	{
		try {
			const bool mcm = mod.source == ModSourceType::McmHelper;
			if (mcm && (!mod.menuBytes || mod.settingsIniPath.empty() ||
				ReadRevision(mod.configPath) != mod.menuBytes ||
				ReadRevision(mod.configPath.parent_path() / "settings.ini") != mod.defaultsBytes)) return false;
			if (!mcm && !mod.sourceBytes) return false;
			return ReadRevision(mcm ? mod.settingsIniPath : mod.configPath) == mod.sourceBytes;
		} catch (...) {
			return false;
		}
	}

	bool detail::PrepareMod(ModEntry& a_mod)
	{
		a_mod.lastError.clear();
		if (!MatchesRevision(a_mod)) {
			a_mod.lastError = "Configuration changed or became unreadable. Rescan required.";
			return false;
		}
		try {
			bool ok = false;
			switch (a_mod.source) {
			case ModSourceType::McmHelper:
				ok = SaveIniOrToml(a_mod, a_mod.settingsIniPath, false);
				break;
			case ModSourceType::SkseIni:
				ok = SaveIniOrToml(a_mod, a_mod.configPath, false);
				break;
			case ModSourceType::SkseToml:
				ok = SaveIniOrToml(a_mod, a_mod.configPath, true);
				break;
			case ModSourceType::SkseJson:
				ok = SaveJson(a_mod);
				break;
			case ModSourceType::SkseYaml:
				ok = SaveYaml(a_mod);
				break;
			case ModSourceType::ClassicMcm:
				a_mod.lastError = "Classic plugins are read-only here";
				return false;
			}

			if (ok) {
				for (auto& sec : a_mod.sections) {
					for (auto& item : sec.items) {
						SyncOriginals(item);
					}
				}
				a_mod.dirty = false;
			}
			return ok;
		} catch (const std::exception& e) {
			a_mod.lastError = e.what();
			return false;
		} catch (...) {
			a_mod.lastError = "Unknown error while saving config";
			return false;
		}
	}

	void DiscardModChanges(ModEntry& a_mod)
	{
		for (auto& sec : a_mod.sections) {
			for (auto& item : sec.items) {
				item.boolVal = item.origBoolVal;
				item.intVal = item.origIntVal;
				item.floatVal = item.origFloatVal;
				item.stringVal = item.origStringVal;
				item.dirty = false;
			}
		}
		a_mod.dirty = false;
		a_mod.lastError.clear();
	}
}  // namespace hub
