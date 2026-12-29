#include "AutoConfigurator.h"

#include "AtomicWrite.h"
#include "TimeMachine.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>
#include <tuple>
#include <unordered_set>

namespace hub
{
	namespace
	{
		using Json = nlohmann::json;

		std::string ToLowerAscii(std::string_view a_sv)
		{
			std::string out(a_sv);
			std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
				return static_cast<char>(std::tolower(c));
			});
			return out;
		}

		bool EqualsCI(std::string_view a_lhs, std::string_view a_rhs) noexcept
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

		bool ContainsCI(std::string_view a_haystack, std::string_view a_needleLower) noexcept
		{
			if (a_needleLower.empty()) {
				return true;
			}
			if (a_needleLower.size() > a_haystack.size()) {
				return false;
			}
			const std::size_t limit = a_haystack.size() - a_needleLower.size();
			for (std::size_t i = 0; i <= limit; ++i) {
				bool ok = true;
				for (std::size_t j = 0; j < a_needleLower.size(); ++j) {
					if (static_cast<char>(std::tolower(static_cast<unsigned char>(a_haystack[i + j]))) !=
					    a_needleLower[j]) {
						ok = false;
						break;
					}
				}
				if (ok) {
					return true;
				}
			}
			return false;
		}

		bool KeyMatchesSetting(std::string_view a_itemKey, std::string_view a_section, std::string_view a_presetKey) noexcept
		{
			if (EqualsCI(a_itemKey, a_presetKey)) {
				return true;
			}
			const std::size_t colon = a_itemKey.find(':');
			if (colon != std::string_view::npos) {
				const std::string_view bare = a_itemKey.substr(colon + 1);
				if (EqualsCI(bare, a_presetKey)) {
					return true;
				}
			}
			if (!a_section.empty()) {
				std::string combined;
				combined.reserve(a_section.size() + 1 + a_presetKey.size());
				combined.append(a_section);
				combined.push_back(':');
				combined.append(a_presetKey);
				if (EqualsCI(a_itemKey, combined)) {
					return true;
				}
			}
			return false;
		}

		std::string BareKey(std::string_view a_key)
		{
			const std::size_t colon = a_key.find(':');
			return (colon != std::string_view::npos) ? std::string(a_key.substr(colon + 1)) : std::string(a_key);
		}

		std::string FormatFloat(float a_val)
		{
			char buf[64]{};
			std::snprintf(buf, sizeof(buf), "%.4g", static_cast<double>(a_val));
			return std::string(buf);
		}

		std::string FormatCurrentValue(const SettingItem& a_item)
		{
			switch (a_item.type) {
			case SettingType::Bool:
				return a_item.boolVal ? "true" : "false";
			case SettingType::Int:
			case SettingType::Enum:
				return std::to_string(a_item.intVal);
			case SettingType::Float:
				return FormatFloat(a_item.floatVal);
			case SettingType::String:
			default:
				return a_item.stringVal;
			}
		}

		std::string FormatTargetValue(const AuthorPresetSetting& a_s)
		{
			switch (a_s.valueType) {
			case SettingType::Bool:
				return a_s.boolVal ? "true" : "false";
			case SettingType::Int:
			case SettingType::Enum:
				return std::to_string(a_s.intVal);
			case SettingType::Float:
				return FormatFloat(a_s.floatVal);
			case SettingType::String:
			default:
				return a_s.stringVal;
			}
		}

		bool SettingEqualsTarget(const SettingItem& a_item, const AuthorPresetSetting& a_target) noexcept
		{
			switch (a_item.type) {
			case SettingType::Bool:
				if (a_target.valueType == SettingType::Bool) {
					return a_item.boolVal == a_target.boolVal;
				}
				if (a_target.valueType == SettingType::Int) {
					return a_item.boolVal == (a_target.intVal != 0);
				}
				return false;
			case SettingType::Int:
			case SettingType::Enum:
				if (a_target.valueType == SettingType::Int) {
					return a_item.intVal == a_target.intVal;
				}
				if (a_target.valueType == SettingType::Bool) {
					return a_item.intVal == (a_target.boolVal ? 1 : 0);
				}
				if (a_target.valueType == SettingType::Float) {
					return a_item.intVal == static_cast<int>(std::lround(a_target.floatVal));
				}
				return false;
			case SettingType::Float:
				if (a_target.valueType == SettingType::Float) {
					return std::fabs(a_item.floatVal - a_target.floatVal) < 0.0001f;
				}
				if (a_target.valueType == SettingType::Int) {
					return std::fabs(a_item.floatVal - static_cast<float>(a_target.intVal)) < 0.0001f;
				}
				return false;
			case SettingType::String:
			default:
				return a_item.stringVal == a_target.stringVal;
			}
		}

		bool IsDebugLogKey(const SettingItem& a_item) noexcept
		{
			if (a_item.type != SettingType::Bool && a_item.type != SettingType::Int) {
				return false;
			}
			static constexpr std::array<std::string_view, 5> kPatterns = {
				"bdebug", "bverbose", "debuglog", "enabledebug", "verboselog"
			};
			for (const std::string_view pat : kPatterns) {
				if (ContainsCI(a_item.key, pat)) {
					return true;
				}
			}
			return false;
		}

		bool IsMcmMasterEnableCandidate(const ModEntry& a_mod, const SettingItem& a_item) noexcept
		{
			if (a_mod.source != ModSourceType::McmHelper) {
				return false;
			}
			if (a_item.type != SettingType::Bool && a_item.type != SettingType::Int) {
				return false;
			}
			const std::string modLower = ToLowerAscii(a_mod.id + " " + a_mod.displayName);
			static constexpr std::array<std::string_view, 5> kSkipMods = {
				"streamer", "overlay", "noggin", "debug", "cheat"
			};
			for (const std::string_view pat : kSkipMods) {
				if (modLower.find(pat) != std::string::npos) {
					return false;
				}
			}
			const std::string bare = ToLowerAscii(BareKey(a_item.key));
			static constexpr std::array<std::string_view, 5> kSkipKeys = {
				"debug", "verbose", "cheat", "disable", "overlay"
			};
			for (const std::string_view pat : kSkipKeys) {
				if (bare.find(pat) != std::string::npos) {
					return false;
				}
			}
			static constexpr std::array<std::string_view, 5> kEnableKeys = {
				"benabled", "benablemod", "bmodenabled", "bactive", "bmodactive"
			};
			for (const std::string_view ek : kEnableKeys) {
				if (bare == ek) {
					return true;
				}
			}
			return false;
		}

		bool FileExistsCI(const std::filesystem::path& a_root, const std::string& a_relPath)
		{
			if (a_root.empty() || a_relPath.empty()) {
				return false;
			}
			std::error_code ec;
			const std::filesystem::path direct = a_root / std::filesystem::path(a_relPath);
			if (std::filesystem::exists(direct, ec)) {
				return true;
			}
			// Walk components case-insensitively on Windows-like / mixed-case trees
			std::filesystem::path cur = a_root;
			const std::filesystem::path rel(a_relPath);
			for (const auto& part : rel) {
				const std::string partStr = part.string();
				if (partStr.empty() || partStr == ".") {
					continue;
				}
				const std::filesystem::path exact = cur / part;
				if (std::filesystem::exists(exact, ec)) {
					cur = exact;
					continue;
				}
				bool found = false;
				if (std::filesystem::is_directory(cur, ec)) {
					for (const auto& entry : std::filesystem::directory_iterator(cur, ec)) {
						if (EqualsCI(entry.path().filename().string(), partStr)) {
							cur = entry.path();
							found = true;
							break;
						}
					}
				}
				if (!found) {
					return false;
				}
			}
			return true;
		}

		std::unordered_set<std::string> LoadAppliedIds(const std::filesystem::path& a_path)
		{
			std::unordered_set<std::string> out;
			if (a_path.empty()) {
				return out;
			}
			std::ifstream in(a_path, std::ios::in | std::ios::binary);
			if (!in.is_open()) {
				return out;
			}
			try {
				Json doc;
				in >> doc;
				if (doc.is_array()) {
					for (const auto& v : doc) {
						if (v.is_string()) {
							out.insert(ToLowerAscii(v.get<std::string>()));
						}
					}
				} else if (doc.is_object() && doc.contains("applied") && doc["applied"].is_array()) {
					for (const auto& v : doc["applied"]) {
						if (v.is_string()) {
							out.insert(ToLowerAscii(v.get<std::string>()));
						}
					}
				}
			} catch (...) {
			}
			return out;
		}

		bool SaveAppliedIds(const std::filesystem::path& a_path, const std::unordered_set<std::string>& a_ids)
		{
			if (a_path.empty()) {
				return false;
			}
			std::vector<std::string> sorted(a_ids.begin(), a_ids.end());
			std::sort(sorted.begin(), sorted.end());
			Json doc = Json::object();
			doc["applied"] = sorted;
			std::error_code ec;
			if (a_path.has_parent_path()) {
				std::filesystem::create_directories(a_path.parent_path(), ec);
			}
			return WriteFileAtomic(a_path, doc.dump(2) + "\n");
		}

		std::vector<std::string> ReadStringArray(const Json& a_obj, const char* a_key)
		{
			std::vector<std::string> out;
			if (!a_obj.contains(a_key) || !a_obj[a_key].is_array()) {
				return out;
			}
			for (const auto& elem : a_obj[a_key]) {
				if (elem.is_string()) {
					out.push_back(elem.get<std::string>());
				}
			}
			return out;
		}

		bool EvaluateConditions(
			const AuthorPresetCondition& a_cond,
			const std::filesystem::path& a_dataDir,
			const std::vector<ModEntry>& a_mods)
		{
			for (const auto& rel : a_cond.requiresFiles) {
				if (!FileExistsCI(a_dataDir, rel)) {
					return false;
				}
			}
			for (const auto& rel : a_cond.conflictsWithFiles) {
				if (FileExistsCI(a_dataDir, rel)) {
					return false;
				}
			}
			for (const auto& reqMod : a_cond.requiresMods) {
				bool found = false;
				for (const auto& mod : a_mods) {
					if (EqualsCI(mod.id, reqMod) || EqualsCI(mod.displayName, reqMod)) {
						found = true;
						break;
					}
				}
				if (!found) {
					return false;
				}
			}
			return true;
		}

		void ApplyChangeToItem(SettingItem& a_item, const AutoConfigChange& a_change) noexcept
		{
			switch (a_item.type) {
			case SettingType::Bool:
				if (a_change.valueType == SettingType::Bool) {
					a_item.boolVal = a_change.boolVal;
				} else if (a_change.valueType == SettingType::Int) {
					a_item.boolVal = (a_change.intVal != 0);
				}
				break;
			case SettingType::Int:
			case SettingType::Enum:
				if (a_change.valueType == SettingType::Int) {
					a_item.intVal = a_change.intVal;
				} else if (a_change.valueType == SettingType::Bool) {
					a_item.intVal = a_change.boolVal ? 1 : 0;
				} else if (a_change.valueType == SettingType::Float) {
					a_item.intVal = static_cast<int>(std::lround(a_change.floatVal));
				}
				break;
			case SettingType::Float:
				if (a_change.valueType == SettingType::Float) {
					a_item.floatVal = a_change.floatVal;
				} else if (a_change.valueType == SettingType::Int) {
					a_item.floatVal = static_cast<float>(a_change.intVal);
				}
				break;
			case SettingType::String:
			default:
				a_item.stringVal = a_change.stringVal;
				break;
			}
			a_item.dirty = true;
		}

		bool EndsWithCI(std::string_view a_text, std::string_view a_suffix) noexcept
		{
			if (a_suffix.size() > a_text.size()) {
				return false;
			}
			return EqualsCI(a_text.substr(a_text.size() - a_suffix.size()), a_suffix);
		}
	}  // namespace

	std::vector<AuthorPreset> DiscoverAuthorPresets(
		const std::filesystem::path& a_dataDir,
		const std::vector<ModEntry>& a_mods,
		const std::filesystem::path& a_appliedIdsPath)
	{
		std::vector<AuthorPreset> presets;
		const std::filesystem::path presetDir = a_dataDir / L"SKSE" / L"Plugins" / L"AetheriumHub" / L"presets";
		std::error_code ec;
		if (!std::filesystem::is_directory(presetDir, ec)) {
			return presets;
		}

		const std::unordered_set<std::string> appliedIds = LoadAppliedIds(a_appliedIdsPath);

		for (const auto& entry : std::filesystem::directory_iterator(presetDir, ec)) {
			if (!entry.is_regular_file(ec)) {
				continue;
			}
			const std::string fname = entry.path().filename().string();
			if (!EndsWithCI(fname, ".aetherium.json")) {
				continue;
			}
			std::ifstream in(entry.path(), std::ios::in | std::ios::binary);
			if (!in.is_open()) {
				continue;
			}
			Json doc;
			try {
				in >> doc;
			} catch (...) {
				continue;
			}
			if (!doc.is_object()) {
				continue;
			}

			AuthorPreset p;
			p.sourcePath = entry.path();
			p.id = doc.value("id", entry.path().stem().string());
			p.name = doc.value("name", p.id);
			p.author = doc.value("author", std::string{});
			p.description = doc.value("description", std::string{});
			p.priority = doc.value("priority", 0);
			p.autoApplyOnStartup = doc.value("autoApplyOnStartup", false);

			if (doc.contains("conditions") && doc["conditions"].is_object()) {
				const auto& cond = doc["conditions"];
				p.conditions.requiresFiles = ReadStringArray(cond, "requiresFiles");
				p.conditions.conflictsWithFiles = ReadStringArray(cond, "conflictsWithFiles");
				p.conditions.requiresMods = ReadStringArray(cond, "requiresMods");
			}

			if (doc.contains("settings") && doc["settings"].is_array()) {
				for (const auto& sObj : doc["settings"]) {
					if (!sObj.is_object() || !sObj.contains("key") || !sObj.contains("value")) {
						continue;
					}
					AuthorPresetSetting s;
					s.modId = sObj.value("modId", std::string{});
					s.section = sObj.value("section", std::string{});
					s.key = sObj.value("key", std::string{});
					const auto& val = sObj["value"];
					if (val.is_boolean()) {
						s.valueType = SettingType::Bool;
						s.boolVal = val.get<bool>();
					} else if (val.is_number_integer()) {
						s.valueType = SettingType::Int;
						s.intVal = val.get<int>();
					} else if (val.is_number_float()) {
						s.valueType = SettingType::Float;
						s.floatVal = val.get<float>();
					} else if (val.is_string()) {
						s.valueType = SettingType::String;
						s.stringVal = val.get<std::string>();
					} else {
						continue;
					}
					p.settings.push_back(std::move(s));
				}
			}

			p.conditionsMet = EvaluateConditions(p.conditions, a_dataDir, a_mods);
			p.alreadyApplied = appliedIds.contains(ToLowerAscii(p.id));
			presets.push_back(std::move(p));
		}

		std::sort(presets.begin(), presets.end(), [](const AuthorPreset& a, const AuthorPreset& b) {
			if (a.priority != b.priority) {
				return a.priority > b.priority;
			}
			return ToLowerAscii(a.id) < ToLowerAscii(b.id);
		});

		return presets;
	}

	std::vector<AutoConfigChange> BuildAutoConfigPlan(
		const std::vector<ModEntry>& a_mods,
		const HotkeyIndex& a_hotkeyIndex,
		const std::vector<AuthorPreset>& a_presets,
		const AutoConfigOptions& a_opts,
		const std::filesystem::path& a_dataDir)
	{
		std::vector<AutoConfigChange> plan;
		std::unordered_set<std::uint64_t> claimedKeys;
		auto makeSlot = [](std::size_t m, std::size_t s, std::size_t i) noexcept -> std::uint64_t {
			return (static_cast<std::uint64_t>(m & 0xFFFFFu) << 40) |
			       (static_cast<std::uint64_t>(s & 0xFFFFFu) << 20) |
			       static_cast<std::uint64_t>(i & 0xFFFFFu);
		};

		// Pass 0: Built-in zero-config synergy harmonization (OCum + 3DCumFX)
		if (a_opts.harmonizeOverlaps) {
			bool has3dCum = !a_dataDir.empty() && FileExistsCI(a_dataDir, "SKSE/Plugins/3DCumFX.dll");
			bool hasOCum = false;
			for (const auto& mod : a_mods) {
				if (ContainsCI(mod.id, "3dcumfx") || ContainsCI(mod.displayName, "3dcumfx")) {
					has3dCum = true;
				}
				if (ContainsCI(mod.id, "ocum") || ContainsCI(mod.displayName, "ocum")) {
					hasOCum = true;
				}
			}
			if (has3dCum && hasOCum) {
				struct Kv { const char* key; SettingType type; bool b; int i; };
				static constexpr std::array<Kv, 5> kOCumSynergy = {{
					{ "bdisableCumshot",     SettingType::Bool, true,  1 },
					{ "bdisableCumDecal",    SettingType::Bool, true,  1 },
					{ "bdisableCumMeshes",   SettingType::Bool, true,  1 },
					{ "benableVagAnOverlays",SettingType::Bool, false, 0 },
					{ "icheckCumKey",        SettingType::Int,  false, 0 }
				}};
				for (std::size_t mi = 0; mi < a_mods.size(); ++mi) {
					const auto& mod = a_mods[mi];
					if (!ContainsCI(mod.id, "ocum") && !ContainsCI(mod.displayName, "ocum")) {
						continue;
					}
					for (std::size_t si = 0; si < mod.sections.size(); ++si) {
						const auto& sec = mod.sections[si];
						for (std::size_t ii = 0; ii < sec.items.size(); ++ii) {
							const auto& item = sec.items[ii];
							for (const auto& kv : kOCumSynergy) {
								if (!KeyMatchesSetting(item.key, sec.name, kv.key)) {
									continue;
								}
								const std::uint64_t slot = makeSlot(mi, si, ii);
								if (claimedKeys.contains(slot)) {
									continue;
								}
								AuthorPresetSetting ps;
								ps.valueType = kv.type;
								ps.boolVal = kv.b;
								ps.intVal = kv.i;
								if (SettingEqualsTarget(item, ps)) {
									claimedKeys.insert(slot);
									continue;
								}
								AutoConfigChange ch;
								ch.modIndex = mi;
								ch.sectionIndex = si;
								ch.itemIndex = ii;
								ch.modName = mod.displayName;
								ch.sectionName = sec.name;
								ch.key = item.key;
								ch.beforeStr = FormatCurrentValue(item);
								ch.afterStr = FormatTargetValue(ps);
								ch.reason = "Synergy: 3D CumFX";
								ch.valueType = (item.type == SettingType::Int) ? SettingType::Int : kv.type;
								ch.boolVal = kv.b;
								ch.intVal = kv.i;
								claimedKeys.insert(slot);
								plan.push_back(std::move(ch));
							}
						}
					}
				}
			}
		}

		// Pass 1: Author presets (highest priority first)
		if (a_opts.applyAuthorPresets) {
			for (const auto& preset : a_presets) {
				if (!preset.conditionsMet) {
					continue;
				}
				for (const auto& ps : preset.settings) {
					for (std::size_t mi = 0; mi < a_mods.size(); ++mi) {
						const auto& mod = a_mods[mi];
						if (!ps.modId.empty() && !EqualsCI(mod.id, ps.modId) && !EqualsCI(mod.displayName, ps.modId)) {
							continue;
						}
						for (std::size_t si = 0; si < mod.sections.size(); ++si) {
							const auto& sec = mod.sections[si];
							if (!ps.section.empty() && !EqualsCI(sec.name, ps.section)) {
								continue;
							}
							for (std::size_t ii = 0; ii < sec.items.size(); ++ii) {
								const auto& item = sec.items[ii];
								if (!KeyMatchesSetting(item.key, sec.name, ps.key)) {
									continue;
								}
								const std::uint64_t slot = makeSlot(mi, si, ii);
								if (claimedKeys.contains(slot)) {
									continue;
								}
								if (SettingEqualsTarget(item, ps)) {
									claimedKeys.insert(slot);
									continue;
								}
								AutoConfigChange ch;
								ch.modIndex = mi;
								ch.sectionIndex = si;
								ch.itemIndex = ii;
								ch.modName = mod.displayName;
								ch.sectionName = sec.name;
								ch.key = item.key;
								ch.beforeStr = FormatCurrentValue(item);
								ch.afterStr = FormatTargetValue(ps);
								ch.reason = "Author Preset: " + preset.name;
								ch.valueType = ps.valueType;
								ch.boolVal = ps.boolVal;
								ch.intVal = ps.intVal;
								ch.floatVal = ps.floatVal;
								ch.stringVal = ps.stringVal;
								claimedKeys.insert(slot);
								plan.push_back(std::move(ch));
							}
						}
					}
				}
			}
		}

		// Pass 2: Silence debug / verbose log flags
		if (a_opts.silenceDebugLogs) {
			for (std::size_t mi = 0; mi < a_mods.size(); ++mi) {
				const auto& mod = a_mods[mi];
				for (std::size_t si = 0; si < mod.sections.size(); ++si) {
					const auto& sec = mod.sections[si];
					for (std::size_t ii = 0; ii < sec.items.size(); ++ii) {
						const auto& item = sec.items[ii];
						if (!IsDebugLogKey(item)) {
							continue;
						}
						const std::uint64_t slot = makeSlot(mi, si, ii);
						if (claimedKeys.contains(slot)) {
							continue;
						}
						if (item.type == SettingType::Bool && item.boolVal) {
							AutoConfigChange ch;
							ch.modIndex = mi;
							ch.sectionIndex = si;
							ch.itemIndex = ii;
							ch.modName = mod.displayName;
							ch.sectionName = sec.name;
							ch.key = item.key;
							ch.beforeStr = "true";
							ch.afterStr = "false";
							ch.reason = "Silence Debug Log";
							ch.valueType = SettingType::Bool;
							ch.boolVal = false;
							claimedKeys.insert(slot);
							plan.push_back(std::move(ch));
						} else if (item.type == SettingType::Int && item.intVal == 1) {
							AutoConfigChange ch;
							ch.modIndex = mi;
							ch.sectionIndex = si;
							ch.itemIndex = ii;
							ch.modName = mod.displayName;
							ch.sectionName = sec.name;
							ch.key = item.key;
							ch.beforeStr = "1";
							ch.afterStr = "0";
							ch.reason = "Silence Debug Log";
							ch.valueType = SettingType::Int;
							ch.intVal = 0;
							claimedKeys.insert(slot);
							plan.push_back(std::move(ch));
						}
					}
				}
			}
		}

		// Pass 2b: Enable disabled MCM Helper master toggles safely
		if (a_opts.enableMcmDefaults) {
			for (std::size_t mi = 0; mi < a_mods.size(); ++mi) {
				const auto& mod = a_mods[mi];
				if (mod.source != ModSourceType::McmHelper) {
					continue;
				}
				for (std::size_t si = 0; si < mod.sections.size(); ++si) {
					const auto& sec = mod.sections[si];
					for (std::size_t ii = 0; ii < sec.items.size(); ++ii) {
						const auto& item = sec.items[ii];
						if (!IsMcmMasterEnableCandidate(mod, item)) {
							continue;
						}
						const std::uint64_t slot = makeSlot(mi, si, ii);
						if (claimedKeys.contains(slot)) {
							continue;
						}
						if (item.type == SettingType::Bool && !item.boolVal) {
							AutoConfigChange ch;
							ch.modIndex = mi;
							ch.sectionIndex = si;
							ch.itemIndex = ii;
							ch.modName = mod.displayName;
							ch.sectionName = sec.name;
							ch.key = item.key;
							ch.beforeStr = "false";
							ch.afterStr = "true";
							ch.reason = "Enable MCM Helper mod";
							ch.valueType = SettingType::Bool;
							ch.boolVal = true;
							claimedKeys.insert(slot);
							plan.push_back(std::move(ch));
						} else if (item.type == SettingType::Int && item.intVal == 0) {
							AutoConfigChange ch;
							ch.modIndex = mi;
							ch.sectionIndex = si;
							ch.itemIndex = ii;
							ch.modName = mod.displayName;
							ch.sectionName = sec.name;
							ch.key = item.key;
							ch.beforeStr = "0";
							ch.afterStr = "1";
							ch.reason = "Enable MCM Helper mod";
							ch.valueType = SettingType::Int;
							ch.intVal = 1;
							claimedKeys.insert(slot);
							plan.push_back(std::move(ch));
						}
					}
				}
			}
		}

		// Pass 3: Hotkey auto-resolve
		if (a_opts.resolveHotkeyConflicts) {
			const auto hkPlan = PlanHotkeyConflictResolution(a_hotkeyIndex, a_mods);
			for (const auto& hk : hkPlan) {
				const std::uint64_t slot = makeSlot(hk.modIndex, hk.sectionIndex, hk.itemIndex);
				if (claimedKeys.contains(slot)) {
					continue;
				}
				const auto& mod = a_mods[hk.modIndex];
				const auto& sec = mod.sections[hk.sectionIndex];
				const auto& item = sec.items[hk.itemIndex];
				AutoConfigChange ch;
				ch.modIndex = hk.modIndex;
				ch.sectionIndex = hk.sectionIndex;
				ch.itemIndex = hk.itemIndex;
				ch.modName = hk.modName;
				ch.sectionName = sec.name;
				ch.key = item.key;
				ch.beforeStr = DecodeDXScanCode(hk.oldScanCode);
				ch.afterStr = DecodeDXScanCode(hk.proposedScanCode);
				ch.reason = "Hotkey Auto-Resolve";
				ch.valueType = SettingType::Int;
				ch.intVal = hk.proposedScanCode;
				claimedKeys.insert(slot);
				plan.push_back(std::move(ch));
			}
		}

		return plan;
	}

	bool ApplyAutoConfigPlan(
		std::vector<ModEntry>& a_mods,
		const std::vector<AutoConfigChange>& a_plan,
		std::string& a_outError)
	{
		a_outError.clear();
		if (a_plan.empty()) {
			return true;
		}
		std::vector<std::size_t> touched;
		std::unordered_set<std::size_t> seen;
		for (const auto& ch : a_plan) {
			if (ch.modIndex >= a_mods.size()) {
				continue;
			}
			auto& mod = a_mods[ch.modIndex];
			if (ch.sectionIndex >= mod.sections.size()) {
				continue;
			}
			auto& sec = mod.sections[ch.sectionIndex];
			if (ch.itemIndex >= sec.items.size()) {
				continue;
			}
			ApplyChangeToItem(sec.items[ch.itemIndex], ch);
			mod.dirty = true;
			if (seen.insert(ch.modIndex).second) {
				touched.push_back(ch.modIndex);
			}
		}

		if (touched.empty()) {
			return true;
		}

		if (!SaveBatch(a_mods, "auto_configure")) {
			a_outError = "One or more configuration files could not be saved atomically.";
			return false;
		}
		return true;
	}

	std::size_t ApplyStartupAuthorPresets(
		const std::filesystem::path& a_dataDir,
		std::vector<ModEntry>& a_mods,
		const std::filesystem::path& a_appliedIdsPath,
		std::string& a_outError)
	{
		a_outError.clear();
		auto presets = DiscoverAuthorPresets(a_dataDir, a_mods, a_appliedIdsPath);
		std::vector<AuthorPreset> pending;
		for (const auto& p : presets) {
			if (p.autoApplyOnStartup && p.conditionsMet && !p.alreadyApplied) {
				pending.push_back(p);
			}
		}
		if (pending.empty()) {
			return 0;
		}

		AutoConfigOptions opts;
		opts.applyAuthorPresets = true;
		opts.silenceDebugLogs = false;
		opts.resolveHotkeyConflicts = false;
		opts.enableMcmDefaults = false;

		HotkeyIndex emptyHk;
		const auto plan = BuildAutoConfigPlan(a_mods, emptyHk, pending, opts);
		if (!plan.empty()) {
			if (!ApplyAutoConfigPlan(a_mods, plan, a_outError)) {
				return 0;
			}
		}

		std::unordered_set<std::string> applied = LoadAppliedIds(a_appliedIdsPath);
		for (const auto& p : pending) {
			applied.insert(ToLowerAscii(p.id));
		}
		if (!SaveAppliedIds(a_appliedIdsPath, applied)) {
			a_outError = "Failed to persist applied_presets.json.";
			return 0;
		}
		return pending.size();
	}

	bool ExportModAuthorPreset(
		const ModEntry& a_mod,
		const std::filesystem::path& a_outPath,
		std::string& a_outError)
	{
		a_outError.clear();
		Json doc = Json::object();
		doc["id"] = a_mod.id;
		doc["name"] = a_mod.displayName + " - Author Preset";
		doc["author"] = "";
		doc["description"] = "Auto-generated preset exported from Aetherium Hub.";
		doc["priority"] = 10;
		doc["autoApplyOnStartup"] = true;
		doc["conditions"] = Json{
			{ "requiresFiles", Json::array() },
			{ "conflictsWithFiles", Json::array() },
			{ "requiresMods", Json::array({ a_mod.id }) }
		};

		Json settings = Json::array();
		for (const auto& sec : a_mod.sections) {
			for (const auto& item : sec.items) {
				Json entry = Json::object();
				entry["modId"] = a_mod.id;
				entry["section"] = sec.name;
				entry["key"] = BareKey(item.key);
				switch (item.type) {
				case SettingType::Bool:
					entry["value"] = item.boolVal;
					break;
				case SettingType::Int:
				case SettingType::Enum:
					entry["value"] = item.intVal;
					break;
				case SettingType::Float:
					entry["value"] = item.floatVal;
					break;
				case SettingType::String:
				default:
					entry["value"] = item.stringVal;
					break;
				}
				settings.push_back(std::move(entry));
			}
		}
		doc["settings"] = std::move(settings);

		std::error_code ec;
		if (a_outPath.has_parent_path()) {
			std::filesystem::create_directories(a_outPath.parent_path(), ec);
		}
		if (!WriteFileAtomic(a_outPath, doc.dump(2) + "\n")) {
			a_outError = "Failed to write preset file atomically.";
			return false;
		}
		return true;
	}

	std::vector<SystemOverlap> DetectSystemOverlaps(
		const std::filesystem::path& a_dataDir,
		const std::vector<ModEntry>& a_mods)
	{
		std::vector<SystemOverlap> out;

		// Gather lowercase identifiers from both scanned mods and SKSE/Plugins/*.dll
		std::vector<std::string> dllNames;
		std::error_code ec;
		const std::filesystem::path pluginsDir = a_dataDir / L"SKSE" / L"Plugins";
		if (std::filesystem::is_directory(pluginsDir, ec)) {
			for (const auto& entry : std::filesystem::directory_iterator(pluginsDir, ec)) {
				if (entry.is_regular_file(ec) && EqualsCI(entry.path().extension().string(), ".dll")) {
					dllNames.push_back(entry.path().stem().string());
				}
			}
		}

		auto hasToken = [&](std::string_view a_tokenLower, std::string& a_matchedLabel) -> bool {
			for (const auto& d : dllNames) {
				if (ContainsCI(d, a_tokenLower)) {
					a_matchedLabel = d + ".dll";
					return true;
				}
			}
			for (const auto& m : a_mods) {
				if (ContainsCI(m.id, a_tokenLower) || ContainsCI(m.displayName, a_tokenLower)) {
					a_matchedLabel = m.displayName;
					return true;
				}
			}
			return false;
		};

		auto settingBoolIs = [&](std::string_view a_modToken, std::string_view a_keyToken, bool a_expected) -> bool {
			for (const auto& m : a_mods) {
				if (!ContainsCI(m.id, a_modToken) && !ContainsCI(m.displayName, a_modToken)) {
					continue;
				}
				for (const auto& sec : m.sections) {
					for (const auto& it : sec.items) {
						if (!ContainsCI(it.key, a_keyToken)) {
							continue;
						}
						if (it.type == SettingType::Bool && it.boolVal == a_expected) {
							return true;
						}
						if (it.type == SettingType::Int && (it.intVal != 0) == a_expected) {
							return true;
						}
					}
				}
			}
			return false;
		};

		struct OverlapRule
		{
			const char* category;
			std::vector<std::pair<const char*, const char*>> members;  // (tokenLower, displayName)
			const char* recommendation;
			int harmonyCheck;  // 0 = none, 1 = OCum visuals disabled, 2 = OSNAutoTalk muteOStimNet
		};

		const std::array<OverlapRule, 6> rules = {{
			{
				"Camera & POV",
				{
					{ "oimmersivecamera", "OImmersiveCamera" },
					{ "operspectiveswitch", "OPerspectiveSwitch" },
					{ "slimmersivecamera", "SLImmersiveCamera" },
					{ "slperspectiveswitch", "SLPerspectiveSwitch" },
					{ "voyeur", "Voyeur Camera" },
					{ "smoothcam", "SmoothCam" },
					{ "improvedcamera", "ImprovedCamera" }
				},
				"Keep O* camera plugins for OStim and SL* camera plugins with separate/unbound hotkeys so they never fight the same keybind.",
				0
			},
			{
				"Defeat & Capture",
				{
					{ "deddowned", "DeD Downed" },
					{ "delectatio", "Delectatio et Dominium" },
					{ "ostimdefeatbridge", "OStim Defeat Bridge" },
					{ "tms_defeatbridge", "TMS Defeat Bridge" },
					{ "acheron", "Acheron" },
					{ "simplecapture", "Simple Capture" },
					{ "nakeddefeat", "Naked Defeat" }
				},
				"Use Delectatio et Dominium as primary defeat arbiter and keep secondary defeat bridges on lower priority or distinct triggers.",
				0
			},
			{
				"Fluid & Cum Visuals",
				{
					{ "3dcumfx", "3D CumFX" },
					{ "ocum", "OCum Ascended" },
					{ "ostrands", "OStrands Unified" },
					{ "cfxfield", "CFX Free Play" },
					{ "cfx_free_play", "CFX Free Play" }
				},
				"Disable OCum Ascended's 2D cumshots/decals (bdisableCumshot=1, bdisableCumDecal=1) so 3D CumFX renders cleanly without double overlays.",
				1
			},
			{
				"Scene Lighting & Gaze",
				{
					{ "osimplelight", "OSimpleLight" },
					{ "slsimplelight", "SLSimpleLight" },
					{ "osimplegaze", "OSimpleGaze" },
					{ "slsimplegaze", "SLSimpleGaze" },
					{ "thefourthwall", "The Fourth Wall" }
				},
				"Assign distinct or unbound hotkeys so OStim and SexLab lighting/gaze helpers stay cleanly scoped to their own scenes.",
				0
			},
			{
				"AI Dialogue & Auto-Talk",
				{
					{ "skyrimnet", "SkyrimNet" },
					{ "ostimnet", "OStimNet" },
					{ "osnautotalk", "OSNAutoTalk" }
				},
				"Enable osnat.climax.muteOStimNet=true and set interval >= 45s so climax reactions never collide or spam during scenes.",
				2
			},
			{
				"MCM & UI Frameworks",
				{
					{ "aetheriumhub", "Aetherium Hub" },
					{ "mcmreplacer", "MCM Replacer SMF" },
					{ "mcmmemory", "MCM Memory" },
					{ "prismamcm", "Prisma MCM Redux" },
					{ "magelightui", "Magelight UI" }
				},
				"All UI frameworks coexist safely as long as menu hotkeys do not overlap (verify via Hotkeys tab / Auto-Configurator).",
				0
			}
		}};

		for (const auto& rule : rules) {
			std::vector<std::string> found;
			std::unordered_set<std::string> seen;
			for (const auto& [tok, label] : rule.members) {
				std::string matchLabel;
				if (hasToken(tok, matchLabel) && seen.insert(ToLowerAscii(label)).second) {
					found.push_back(label);
				}
			}
			if (found.size() < 2) {
				continue;
			}
			bool harmonized = false;
			if (rule.harmonyCheck == 1) {
				harmonized = settingBoolIs("ocum", "bdisablecumshot", true) ||
				             settingBoolIs("ocum", "bdisablecumdecal", true);
			} else if (rule.harmonyCheck == 2) {
				// Also check OSNAutoTalk manifest.yaml defaultValue for muteOStimNet: true
				const std::filesystem::path osnYaml =
					a_dataDir / L"SKSE" / L"Plugins" / L"SkyrimNet" / L"config" / L"plugins" / L"OSNAutoTalk" / L"manifest.yaml";
				if (std::ifstream in(osnYaml, std::ios::in | std::ios::binary); in.is_open()) {
					std::ostringstream ss;
					ss << in.rdbuf();
					const std::string body = ss.str();
					const std::size_t pos = body.find("osnat.climax.muteOStimNet");
					if (pos != std::string::npos) {
						const std::string slice = body.substr(pos, std::min<std::size_t>(600, body.size() - pos));
						harmonized = ContainsCI(slice, "defaultvalue: true");
					}
				}
			}
			SystemOverlap ov;
			ov.category = rule.category;
			ov.mods = std::move(found);
			ov.recommendation = rule.recommendation;
			ov.harmonized = harmonized;
			out.push_back(std::move(ov));
		}

		// Real-world AE 1.7+ safety & dependency checks (v3.3.2)
		if (!a_dataDir.empty()) {
			std::error_code checkEc;
			const auto checkPluginsDir = a_dataDir / L"SKSE" / L"Plugins";
			const auto legacySeamless = checkPluginsDir / L"Legacy" / L"SeamlessSaving.dll";
			if (std::filesystem::exists(legacySeamless, checkEc) && !checkEc) {
				SystemOverlap ov;
				ov.category = "Save & Stability";
				ov.mods = { "SeamlessSaving.dll (Legacy)" };
				ov.recommendation = "Disable SKSE/Plugins/Legacy/SeamlessSaving.dll on Skyrim AE 1.7+ to prevent save-thread access violation CTDs.";
				ov.harmonized = false;
				out.push_back(std::move(ov));
			}

			checkEc.clear();
			const auto statePropEsp = a_dataDir / L"State Property.esp";
			const auto leashDll = checkPluginsDir / L"LeashFramework.dll";
			std::string dummyMatch;
			if ((std::filesystem::exists(statePropEsp, checkEc) && !checkEc) || hasToken("state property", dummyMatch)) {
				checkEc.clear();
				if (!std::filesystem::exists(leashDll, checkEc) || checkEc) {
					SystemOverlap ov;
					ov.category = "Devious & Escort Synergy";
					ov.mods = { "State Property", "Leash Framework (missing)" };
					ov.recommendation = "Install a matching LeashFramework.dll for your Skyrim runtime to enable State Property escort and leash features.";
					ov.harmonized = false;
					out.push_back(std::move(ov));
				}
			}

			checkEc.clear();
			const auto dcDll = checkPluginsDir / L"DeviousCurses.dll";
			const auto dcEsp = a_dataDir / L"Devious Curses.esp";
			if (std::filesystem::exists(dcDll, checkEc) && !checkEc) {
				checkEc.clear();
				if (!std::filesystem::exists(dcEsp, checkEc) || checkEc) {
					SystemOverlap ov;
					ov.category = "Devious Curses Integration";
					ov.mods = { "DeviousCurses.dll", "Devious Curses.esp (missing)" };
					ov.recommendation = "Install and enable Devious Curses.esp (base mod) so DeviousCurses.dll can initialize without startup errors.";
					ov.harmonized = false;
					out.push_back(std::move(ov));
				}
			}
		}

		return out;
	}

	std::vector<McmRecordingInfo> DiscoverMcmRecordings(
		const std::filesystem::path& a_dataDir)
	{
		std::vector<McmRecordingInfo> out;
		if (a_dataDir.empty()) {
			return out;
		}
		const std::filesystem::path recDir = a_dataDir / L"McmRecorder";
		std::error_code ec;
		if (!std::filesystem::is_directory(recDir, ec) || ec) {
			return out;
		}
		for (const auto& entry : std::filesystem::directory_iterator(
				 recDir, std::filesystem::directory_options::skip_permission_denied, ec)) {
			if (ec || !entry.is_regular_file(ec)) {
				continue;
			}
			const std::string ext = ToLowerAscii(entry.path().extension().string());
			if (ext != ".json") {
				continue;
			}
			std::ifstream in(entry.path(), std::ios::in | std::ios::binary);
			if (!in.is_open()) {
				continue;
			}
			try {
				Json doc;
				in >> doc;
				if (!doc.is_object()) {
					continue;
				}
				McmRecordingInfo info;
				info.metaPath = entry.path();
				info.name = doc.value("name", entry.path().stem().string());
				info.version = doc.value("version", std::string{});
				info.author = doc.value("author", std::string{});
				if (doc.contains("autorun")) {
					if (doc["autorun"].is_boolean()) {
						info.autorun = doc["autorun"].get<bool>();
					} else if (doc["autorun"].is_string()) {
						info.autorun = EqualsCI(doc["autorun"].get<std::string>(), "true");
					}
				}
				const std::filesystem::path stepDir = recDir / entry.path().stem();
				std::error_code sec;
				if (std::filesystem::is_directory(stepDir, sec) && !sec) {
					for (const auto& se : std::filesystem::directory_iterator(
							 stepDir, std::filesystem::directory_options::skip_permission_denied, sec)) {
						if (!sec && se.is_regular_file(sec) &&
						    EqualsCI(se.path().extension().string(), ".json")) {
							++info.stepCount;
						}
					}
				}
				out.push_back(std::move(info));
			} catch (...) {
			}
		}
		std::sort(out.begin(), out.end(), [](const McmRecordingInfo& a, const McmRecordingInfo& b) {
			return ToLowerAscii(a.name) < ToLowerAscii(b.name);
		});
		return out;
	}

	bool SetMcmRecordingAutorun(
		const std::filesystem::path& a_metaPath,
		bool a_autorun,
		std::string& a_outError)
	{
		a_outError.clear();
		std::ifstream in(a_metaPath, std::ios::in | std::ios::binary);
		if (!in.is_open()) {
			a_outError = "Could not open MCM Recorder metadata file.";
			return false;
		}
		try {
			Json doc;
			in >> doc;
			in.close();
			if (!doc.is_object()) {
				a_outError = "Invalid MCM Recorder metadata JSON.";
				return false;
			}
			doc["autorun"] = a_autorun ? "true" : "false";
			if (!WriteFileAtomic(a_metaPath, doc.dump(2) + "\n")) {
				a_outError = "Failed to write MCM Recorder metadata atomically.";
				return false;
			}
			return true;
		} catch (const std::exception& e) {
			a_outError = e.what();
			return false;
		}
	}

	AutopilotResult RunFullAutopilot(
		const std::filesystem::path& a_dataDir,
		std::vector<ModEntry>& a_mods,
		const HotkeyIndex& a_hotkeyIndex,
		const std::filesystem::path& a_appliedIdsPath)
	{
		AutopilotResult res;
		auto presets = DiscoverAuthorPresets(a_dataDir, a_mods, a_appliedIdsPath);
		AutoConfigOptions opts;
		opts.applyAuthorPresets = true;
		opts.silenceDebugLogs = true;
		opts.resolveHotkeyConflicts = true;
		opts.harmonizeOverlaps = true;
		opts.enableMcmDefaults = true;

		const auto plan = BuildAutoConfigPlan(a_mods, a_hotkeyIndex, presets, opts, a_dataDir);
		res.changesApplied = plan.size();
		for (const auto& ch : plan) {
			if (ch.reason.rfind("Author Preset:", 0) == 0) {
				++res.presetsApplied;
			} else if (ch.reason == "Silence Debug Log") {
				++res.debugSilenced;
			} else if (ch.reason == "Hotkey Auto-Resolve") {
				++res.hotkeysFixed;
			} else if (ch.reason.rfind("Synergy:", 0) == 0) {
				++res.synergiesHarmonized;
			}
		}

		if (!plan.empty()) {
			if (!ApplyAutoConfigPlan(a_mods, plan, res.error)) {
				res.ok = false;
				return res;
			}
		}

		// Record matching startup preset IDs so they are never re-applied over later user tweaks
		std::unordered_set<std::string> applied = LoadAppliedIds(a_appliedIdsPath);
		bool addedAny = false;
		for (const auto& p : presets) {
			if (p.autoApplyOnStartup && p.conditionsMet && !p.alreadyApplied) {
				applied.insert(ToLowerAscii(p.id));
				addedAny = true;
			}
		}
		if (addedAny) {
			SaveAppliedIds(a_appliedIdsPath, applied);
		}
		return res;
	}
}  // namespace hub
