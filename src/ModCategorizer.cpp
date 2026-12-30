#include "ModCategorizer.h"
#include "AtomicWrite.h"
#include "Localization.h"
#include "TimeMachine.h"
#include <tuple>
#include <unordered_set>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <optional>
#include <sstream>
#include <system_error>
#include <unordered_map>

namespace hub
{
	namespace
	{
		using Json = nlohmann::json;

		constexpr std::uintmax_t kOneKB = 1024ull;
		constexpr std::uintmax_t kOneMB = 1024ull * 1024ull;
		constexpr std::uintmax_t kMaxProfileBytes = 32 * kOneMB;
		struct InvalidProfile {};

		std::string ToLowerAscii(std::string_view a_sv)
		{
			std::string out;
			out.reserve(a_sv.size());
			for (char c : a_sv) {
				out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			return out;
		}

		std::string TrimAscii(std::string_view a_sv)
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

		std::vector<std::string> SplitWhitespaceTokens(std::string_view a_lower)
		{
			std::vector<std::string> tokens;
			std::size_t pos = 0;
			while (pos < a_lower.size()) {
				while (pos < a_lower.size() && std::isspace(static_cast<unsigned char>(a_lower[pos]))) {
					++pos;
				}
				const std::size_t start = pos;
				while (pos < a_lower.size() && !std::isspace(static_cast<unsigned char>(a_lower[pos]))) {
					++pos;
				}
				if (pos > start) {
					tokens.emplace_back(a_lower.substr(start, pos - start));
				}
			}
			return tokens;
		}

		bool ContainsAsciiCI(std::string_view a_haystack, std::string_view a_needleLower) noexcept
		{
			if (a_needleLower.empty()) {
				return true;
			}
			if (a_needleLower.size() > a_haystack.size()) {
				return false;
			}
			const std::size_t limit = a_haystack.size() - a_needleLower.size();
			for (std::size_t i = 0; i <= limit; ++i) {
				bool match = true;
				for (std::size_t j = 0; j < a_needleLower.size(); ++j) {
					if (static_cast<char>(std::tolower(static_cast<unsigned char>(a_haystack[i + j]))) != a_needleLower[j]) {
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

		bool ContainsAnySubstr(std::string_view a_haystack, std::initializer_list<const char*> a_needles) noexcept
		{
			for (const char* needle : a_needles) {
				if (a_haystack.find(needle) != std::string_view::npos) {
					return true;
				}
			}
			return false;
		}

		bool ContainsAnyWord(std::string_view a_lower, std::initializer_list<const char*> a_words) noexcept
		{
			std::size_t pos = 0;
			while (pos < a_lower.size()) {
				while (pos < a_lower.size() && !std::isalnum(static_cast<unsigned char>(a_lower[pos]))) {
					++pos;
				}
				const std::size_t start = pos;
				while (pos < a_lower.size() && std::isalnum(static_cast<unsigned char>(a_lower[pos]))) {
					++pos;
				}
				if (pos > start) {
					const std::string_view tok = a_lower.substr(start, pos - start);
					for (const char* word : a_words) {
						if (tok == word) {
							return true;
						}
					}
				}
			}
			return false;
		}

		std::string FormatByteSize(std::uintmax_t a_bytes)
		{
			char buf[64]{};
			if (a_bytes >= kOneMB) {
				std::snprintf(buf, sizeof(buf), "%.2f MB", static_cast<double>(a_bytes) / static_cast<double>(kOneMB));
			} else if (a_bytes >= kOneKB) {
				std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(a_bytes) / static_cast<double>(kOneKB));
			} else {
				std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(a_bytes));
			}
			return std::string(buf);
		}

		std::optional<std::uintmax_t> GetFileSizeSafe(const std::filesystem::path& a_path)
		{
			std::error_code ec;
			if (!std::filesystem::exists(a_path, ec) || ec) {
				return std::nullopt;
			}
			if (!std::filesystem::is_regular_file(a_path, ec) || ec) {
				return std::nullopt;
			}
			const auto sz = std::filesystem::file_size(a_path, ec);
			if (ec) {
				return std::nullopt;
			}
			return sz;
		}

		std::optional<std::string> ReadFileTextSafe(const std::filesystem::path& a_path)
		{
			std::error_code ec;
			if (!std::filesystem::is_regular_file(a_path, ec) || ec) {
				return std::nullopt;
			}
			const auto size = std::filesystem::file_size(a_path, ec);
			if (ec || size > kMaxProfileBytes) return std::nullopt;
			std::ifstream in(a_path, std::ios::binary);
			if (!in.is_open()) {
				return std::nullopt;
			}
			std::string data(static_cast<std::size_t>(size), '\0');
			if (!in.read(data.data(), static_cast<std::streamsize>(size)) || in.peek() != std::char_traits<char>::eof()) return std::nullopt;
			return data;
		}

		bool ContainsCyrillicUtf8(std::string_view a_text) noexcept
		{
			// Cyrillic block U+0400..U+04FF encodes to UTF-8: [0xD0..0xD3][0x80..0xBF]
			// Cyrillic Supplement U+0500..U+052F encodes to UTF-8: [0xD4][0x80..0xAF]
			for (std::size_t i = 0; i + 1 < a_text.size(); ++i) {
				const auto b0 = static_cast<unsigned char>(a_text[i]);
				const auto b1 = static_cast<unsigned char>(a_text[i + 1]);
				if ((b0 >= 0xD0 && b0 <= 0xD3) && (b1 >= 0x80 && b1 <= 0xBF)) {
					return true;
				}
				if (b0 == 0xD4 && (b1 >= 0x80 && b1 <= 0xAF)) {
					return true;
				}
			}
			return false;
		}

		bool ParseBoolString(std::string_view a_sv, bool& a_out)
		{
			const std::string lower = ToLowerAscii(TrimAscii(a_sv));
			if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") {
				a_out = true;
				return true;
			}
			if (lower == "false" || lower == "0" || lower == "no" || lower == "off") {
				a_out = false;
				return true;
			}
			return false;
		}

		bool ApplyJsonValueToItem(SettingItem& a_item, const Json& a_val)
		{
			if (a_val.is_string() && a_val.get_ref<const std::string&>().find_first_of("\0\r\n", 0, 3) != std::string::npos)
				throw InvalidProfile{};
			if (a_val.is_number()) {
				const auto d = a_val.get<double>();
				if (!std::isfinite(d) || std::fabs(d) > std::numeric_limits<float>::max()) throw InvalidProfile{};
				if (a_item.type != SettingType::Float &&
				    (d < std::numeric_limits<int>::min() || d > std::numeric_limits<int>::max() || std::trunc(d) != d))
					throw InvalidProfile{};
			}
			switch (a_item.type) {
				case SettingType::Bool: {
					bool newVal = a_item.boolVal;
					if (a_val.is_boolean()) {
						newVal = a_val.get<bool>();
					} else if (a_val.is_number_integer()) {
						const auto value = a_val.get<int>();
						if (value != 0 && value != 1) throw InvalidProfile{};
						newVal = value != 0;
					} else if (a_val.is_string()) {
						if (!ParseBoolString(a_val.get<std::string>(), newVal)) {
							throw InvalidProfile{};
						}
					} else {
						throw InvalidProfile{};
					}
					if (newVal == a_item.boolVal) {
						return false;
					}
					a_item.boolVal = newVal;
					a_item.dirty = true;
					return true;
				}
				case SettingType::Int: {
					int newVal = a_item.intVal;
					if (a_val.is_number()) {
						newVal = a_val.get<int>();
					} else if (a_val.is_boolean()) {
						newVal = a_val.get<bool>() ? 1 : 0;
					} else {
						throw InvalidProfile{};
					}
					if (newVal == a_item.intVal) {
						return false;
					}
					a_item.intVal = newVal;
					a_item.dirty = true;
					return true;
				}
				case SettingType::Float: {
					if (!a_val.is_number()) throw InvalidProfile{};
					const float newVal = a_val.get<float>();
					if (newVal == a_item.floatVal) {
						return false;
					}
					a_item.floatVal = newVal;
					a_item.dirty = true;
					return true;
				}
				case SettingType::String: {
					if (!a_val.is_string()) {
						throw InvalidProfile{};
					}
					const std::string newVal = a_val.get<std::string>();
					if (newVal == a_item.stringVal) {
						return false;
					}
					a_item.stringVal = newVal;
					a_item.dirty = true;
					return true;
				}
				case SettingType::Enum: {
					int newIdx = a_item.intVal;
					if (a_val.is_number_integer()) {
						const auto raw = a_val.get<std::int64_t>();
						if (!a_item.options.empty()) {
							const auto maxIdx = static_cast<std::int64_t>(a_item.options.size() - 1);
							if (raw < 0 || raw > maxIdx) throw InvalidProfile{};
							newIdx = static_cast<int>(raw);
						} else {
							newIdx = static_cast<int>(raw);
						}
					} else if (a_val.is_string() && !a_item.options.empty()) {
						const std::string target = ToLowerAscii(a_val.get<std::string>());
						bool matched = false;
						for (std::size_t i = 0; i < a_item.options.size(); ++i) {
							if (ToLowerAscii(a_item.options[i]) == target) {
								newIdx = static_cast<int>(i);
								matched = true;
								break;
							}
						}
						if (!matched) {
							throw InvalidProfile{};
						}
					} else {
						throw InvalidProfile{};
					}
					if (newIdx == a_item.intVal) {
						return false;
					}
					a_item.intVal = newIdx;
					if (!a_item.stringVal.empty() && !a_item.options.empty() && newIdx >= 0 &&
					    static_cast<std::size_t>(newIdx) < a_item.options.size()) {
						a_item.stringVal = a_item.options[static_cast<std::size_t>(newIdx)];
					}
					a_item.dirty = true;
					return true;
				}
			}
			return false;
		}
	}  // namespace

	const char* DomainLabel(ModDomain a_domain) noexcept
	{
		switch (a_domain) {
			case ModDomain::BodyPhysics:
				return Tr("domain.body_physics");
			case ModDomain::OStimLoversLab:
				return Tr("domain.social_frameworks");
			case ModDomain::CombatGameplay:
				return Tr("domain.combat_gameplay");
			case ModDomain::GraphicsWorld:
				return Tr("domain.graphics_world");
			case ModDomain::UiHud:
				return Tr("domain.ui_hud");
			case ModDomain::CorePerf:
				return Tr("domain.core_perf");
			case ModDomain::Other:
			default:
				return Tr("domain.other");
		}
	}

	ModDomain ClassifyMod(const ModEntry& a_mod)
	{
		try {
			std::string cleanId = a_mod.id;
			if (const std::size_t colon = cleanId.find(':'); colon != std::string::npos) {
				cleanId.erase(0, colon + 1);
			}

			std::string combined;
			combined.reserve(a_mod.displayName.size() + cleanId.size() + 64);
			combined += a_mod.displayName;
			combined.push_back(' ');
			combined += cleanId;
			if (!a_mod.configPath.empty()) {
				const std::string stem = ToLowerAscii(a_mod.configPath.stem().string());
				if (stem != "config" && stem != "settings" && stem != "configs") {
					combined.push_back(' ');
					combined += stem;
				}
				const std::string parent = ToLowerAscii(a_mod.configPath.parent_path().filename().string());
				if (!parent.empty() && parent != "plugins" && parent != "config" &&
				    parent != "configs" && parent != "settings" && parent != "data" &&
				    parent != "skse" && parent != "mcm" && parent != "interface" &&
				    parent != "scripts" && parent != "skyrim special edition") {
					combined.push_back(' ');
					combined += parent;
				}
			}

			const std::string lower = ToLowerAscii(combined);

			// 1. OStim / SexLab / LoversLab / Adult / AI / Patreon mods
			if (ContainsAnySubstr(lower, {
			        "ostim", "oscene", "ointeractive", "slove", "tonguelab",
			        "3dcumfx", "cumfx", "accuratepenetration", "accurate-penetration",
			        "penetration", "ppa-", "skyrimnet", "osnautotalk", "osnat",
			        "sexlab", "loverslab", "flowergirls", "flower girls",
			        "amorous", "devious", "paradise halls", "fertility", "aroused",
			        "arousal", "erotic", "nsfw", "hentai", "lewd", "orgasm",
			        "cumshot", "undress", "underwear", "prostitut", "brothel",
			        "enslave", "submissive", "bdsm", "fetish", "intimate",
			        "schlong", "naked defeat", "nakeddefeat", "udnative",
			        "thenewgentleman", "new gentleman", "lingerie", "panties",
			        "patreon", "milfactory", "daymarr", "babo", "anub", "billyy",
			        "nibbles", "slal", "slhh", "slac", "sldr", "pahe" }) ||
			    ContainsAnyWord(lower, {
			        "sex", "nude", "nudity", "strip", "lust", "kink", "adult",
			        "moan", "sos", "tng", "ppa", "zap", "dd", "ddi", "fg", "slave" })) {
				return ModDomain::OStimLoversLab;
			}

			// 2. Body, skeleton, physics, RaceMenu & skin mods
			if (ContainsAnySubstr(lower, {
			        "cbbe", "3bbb", "cbpc", "hdtsmp", "hdtskinnedmesh", "hdt-smp",
			        "fsmp", "bhunp", "himbo", "obody", "gtsoftbody", "softbody",
			        "shapephysics", "shape physics", "dinosoap", "seamfixer",
			        "hairtones", "muskeletoneditor", "bodyslide", "racemenu",
			        "skee64", "xpmse", "xpmsse", "highpoly", "high poly",
			        "expressive", "mfgfix", "mfg fix", "mfg-fix", "zhizhen",
			        "kshair", "ks hair", "tattoo", "piercing", "highheels",
			        "high heels", "racecompatibility", "overlay", "collision" }) ||
			    ContainsAnyWord(lower, {
			        "3ba", "unp", "tbd", "ube", "cbp", "hdt", "smp", "skee",
			        "body", "hair", "wig", "skin", "face", "physics", "bone",
			        "skeleton", "breast", "belly", "butt", "jiggle", "cape",
			        "cloak", "cloth", "heels", "heel", "pubic", "bnpl", "mfg" })) {
				return ModDomain::BodyPhysics;
			}

			// 3. UI, HUD, menus & overlays
			if (ContainsAnySubstr(lower, {
			        "skyui", "truehud", "morehud", "quickloot", "quicklight",
			        "quick light", "nordicui", "nordic ui", "deardiary", "dear diary",
			        "untarnished", "sksemenuframework", "unifiedui", "afterglow",
			        "prismaui", "prisma ui", "magelight", "liveportraits", "live portraits",
			        "pngiconinjector", "oiconforge", "hotkeyconflictresolver",
			        "needswidget", "iwantwidgets", "mcm-unlocked", "menuslagfix",
			        "dmenu", "wheeler", "minimap", "showplayerinmenus", "subtitle",
			        "crosshair", "compass", "inventory", "favorites", "casting bar",
			        "less intrusive", "immersive hud", "ihud", "skyhud", "edge ui",
			        "mcmhelper", "mcm helper", "mcmrecorder", "mcm recorder" }) ||
			    ContainsAnyWord(lower, {
			        "ui", "hud", "menu", "menus", "widget", "widgets", "dick",
			        "font", "fonts", "cursor", "icon", "icons", "atlas", "map",
			        "hotkey", "hotkeys", "notification", "loading", "pause",
			        "ahz", "meter", "bar", "uiextensions" })) {
				return ModDomain::UiHud;
			}

			// 4. Graphics, lighting, weather, shaders & audio
			if (ContainsAnySubstr(lower, {
			        "communityshaders", "community shaders", "reshade", "parallax",
			        "upscal", "framegen", "cathedral", "obsidian", "azurite",
			        "elfx", "realistic water", "dyndolod", "xlodgen", "texgen",
			        "evlas", "wetness", "subsurface", "footprints", "displaytweaks",
			        "display tweaks", "soundrecorddistributor", "acoustic", "ambient",
			        "blood", "decal", "great cities", "jk's", "weather", "lighting",
			        "shadow", "shader", "grass", "flora", "landscape", "mountain",
			        "texture", "particle", "aurora", "reverb" }) ||
			    ContainsAnyWord(lower, {
			        "enb", "dlss", "fsr", "xess", "hdr", "srgb", "pbr", "sss",
			        "dof", "ssao", "bloom", "lux", "nat", "rw2", "smim", "lod",
			        "sky", "cloud", "clouds", "fog", "mist", "snow", "rain",
			        "wind", "water", "tree", "trees", "light", "lights", "sound",
			        "audio", "music", "srd", "ebt", "mesh", "meshes", "cotn",
			        "jks", "city", "cities", "town", "interior", "exterior" })) {
				return ModDomain::GraphicsWorld;
			}

			// 5. Combat, movement, animation, AI & gameplay
			if (ContainsAnySubstr(lower, {
			        "precision", "valhalla", "wildcat", "smilodon", "tkdodge",
			        "tk dodge", "smoothcam", "true directional", "truedirectional",
			        "lock-on", "lockon", "helmet toggle", "helmettoggle",
			        "sunhelm", "frostfall", "campfire", "ineed", "ordinat",
			        "adamant", "vokrii", "sacrosanct", "convenient horses",
			        "openanimation", "open animation", "dynamic animation",
			        "immersive equipment", "dual wield", "mantella",
			        "nether", "traversal", "parkour", "stagger", "directional",
			        "archery", "gameplay", "combat", "stealth", "survival",
			        "follower", "economy", "alchemy", "enchant", "smithing",
			        "vampire", "werewolf", "dragon", "dialogue", "animation",
			        "nemesis", "pandora", "photo mode", "photomode", "backpack" }) ||
			    ContainsAnyWord(lower, {
			        "tdm", "mco", "bfco", "adxp", "dodge", "parry", "block",
			        "poise", "stamina", "bow", "magic", "spell", "spells",
			        "perk", "perks", "sneak", "crime", "bounty", "nff", "horse",
			        "mount", "sprint", "jump", "climb", "evg", "loot", "trade",
			        "merchant", "craft", "smith", "shout", "growl", "quest",
			        "equip", "weapon", "armor", "sheath", "ied", "oar", "dar",
			        "fnis", "pose", "poses", "ai", "npc", "npcs", "enai", "simon" })) {
				return ModDomain::CombatGameplay;
			}

			// 6. Core frameworks, bugfixes, SKSE utilities & performance
			if (ContainsAnySubstr(lower, {
			        "enginefixes", "engine fixes", "bugfixes", "bug fixes",
			        "scrfixes", "powerofthree", "papyrusutil", "jcontainers",
			        "address library", "addresslibrary", "crashlogger",
			        "crash logger", "netscript", "net script", "paththrottle",
			        "path throttle", "actor limit", "animation limit",
			        "animation queue", "keyworditemdistributor", "baseobjectswapper",
			        "spellperkitemdistributor", "formlistmanipulator", "commonlib",
			        "physics fixes", "recursion", "scramble", "performance",
			        "framework", "distributor", "swapper", "manipulator",
			        "mapper", "unlimiter", "preload", "console", "tweaks",
			        "optimiz", "havok", "memory", "heap", "cache", "throttle" }) ||
			    ContainsAnyWord(lower, {
			        "po3", "skse", "papyrus", "kid", "bos", "spid", "flm",
			        "fps", "perf", "tbb", "fix", "fixes", "patch", "util",
			        "utils", "lib", "core", "hook", "hooks", "script", "scripts",
			        "save", "limit", "log", "logs", "merge", "tweaker", "sse" })) {
				return ModDomain::CorePerf;
			}
		} catch (...) {
		}
		return ModDomain::Other;
	}

	std::vector<GlobalSettingMatch> SearchAllSettings(
		const std::vector<ModEntry>& a_mods,
		const std::vector<ModDomain>& a_precomputedDomains,
		std::string_view a_query,
		std::size_t a_maxResults)
	{
		std::vector<GlobalSettingMatch> results;
		if (a_maxResults == 0) {
			return results;
		}

		try {
			const std::string trimmed = TrimAscii(a_query);
			if (trimmed.empty()) {
				return results;
			}
			const std::string queryLower = ToLowerAscii(trimmed);
			const auto queryTokens = SplitWhitespaceTokens(queryLower);
			if (queryTokens.empty()) {
				return results;
			}

			results.reserve(std::min<std::size_t>(a_maxResults, 64));

			std::vector<std::size_t> remainingAfterMod;
			std::vector<std::size_t> remainingAfterSec;
			remainingAfterMod.reserve(queryTokens.size());
			remainingAfterSec.reserve(queryTokens.size());

			for (std::size_t mi = 0; mi < a_mods.size(); ++mi) {
				const ModEntry& mod = a_mods[mi];
				const ModDomain domain = (mi < a_precomputedDomains.size())
					? a_precomputedDomains[mi]
					: ModDomain::Other;

				// Pre-check which query tokens are already satisfied by mod displayName/id.
				// Zero per-mod/per-setting heap allocations!
				remainingAfterMod.clear();
				for (std::size_t ti = 0; ti < queryTokens.size(); ++ti) {
					const std::string_view tok = queryTokens[ti];
					if (!ContainsAsciiCI(mod.displayName, tok) && !ContainsAsciiCI(mod.id, tok)) {
						remainingAfterMod.push_back(ti);
					}
				}

				for (std::size_t si = 0; si < mod.sections.size(); ++si) {
					const SettingSection& sec = mod.sections[si];

					// Filter down tokens not satisfied by section name either.
					remainingAfterSec.clear();
					for (std::size_t ti : remainingAfterMod) {
						if (!ContainsAsciiCI(sec.name, queryTokens[ti])) {
							remainingAfterSec.push_back(ti);
						}
					}

					for (std::size_t ii = 0; ii < sec.items.size(); ++ii) {
						const SettingItem& item = sec.items[ii];

						bool allMatch = true;
						for (std::size_t ti : remainingAfterSec) {
							const std::string_view tok = queryTokens[ti];
							if (!ContainsAsciiCI(item.label, tok) &&
							    !ContainsAsciiCI(item.key, tok) &&
							    !ContainsAsciiCI(item.tooltip, tok)) {
								allMatch = false;
								break;
							}
						}

						if (allMatch) {
							GlobalSettingMatch match;
							match.modIndex = mi;
							match.sectionIndex = si;
							match.itemIndex = ii;
							match.modName = mod.displayName;
							match.sectionName = sec.name;
							match.label = item.label.empty() ? item.key : item.label;
							match.key = item.key;
							match.domain = (mi < a_precomputedDomains.size()) ? domain : ClassifyMod(mod);
							match.source = mod.source;
							results.push_back(std::move(match));

							if (results.size() >= a_maxResults) {
								return results;
							}
						}
					}
				}
			}
		} catch (...) {
		}
		return results;
	}

	std::vector<GlobalSettingMatch> SearchAllSettings(
		const std::vector<ModEntry>& a_mods,
		std::string_view a_query,
		std::size_t a_maxResults)
	{
		static const std::vector<ModDomain> kEmptyDomains;
		return SearchAllSettings(a_mods, kEmptyDomains, a_query, a_maxResults);
	}

	bool ExportConfigProfile(
		const std::vector<ModEntry>& a_mods,
		const std::filesystem::path& a_profilePath,
		std::string& a_outError)
	{
		a_outError.clear();
		try {
			Json root = Json::object();
			root["format"] = "UnifiedUIHubProfile";
			root["version"] = 2;

			Json modsObj = Json::object();
			for (const ModEntry& mod : a_mods) {
				if (mod.id.empty()) {
					continue;
				}
				Json sectionsObj = Json::object();
				for (const SettingSection& sec : mod.sections) {
					Json itemsObj = Json::object();
					for (const SettingItem& item : sec.items) {
						if (item.key.empty() || itemsObj.contains(item.key)) throw InvalidProfile{};
						switch (item.type) {
							case SettingType::Bool:
								itemsObj[item.key] = item.boolVal;
								break;
							case SettingType::Int:
								itemsObj[item.key] = item.intVal;
								break;
							case SettingType::Float:
								if (!std::isfinite(item.floatVal)) throw InvalidProfile{};
								itemsObj[item.key] = item.floatVal;
								break;
							case SettingType::String:
								itemsObj[item.key] = item.stringVal;
								break;
							case SettingType::Enum:
								if (!item.options.empty() && item.intVal >= 0 &&
								    static_cast<std::size_t>(item.intVal) < item.options.size()) {
									itemsObj[item.key] = item.options[static_cast<std::size_t>(item.intVal)];
								} else {
									itemsObj[item.key] = item.intVal;
								}
								break;
						}
					}
					if (!itemsObj.empty()) {
						if (sectionsObj.contains(sec.name)) throw InvalidProfile{};
						sectionsObj[sec.name] = std::move(itemsObj);
					}
				}
				if (!sectionsObj.empty()) {
					if (modsObj.contains(mod.id)) throw InvalidProfile{};
					modsObj[mod.id] = std::move(sectionsObj);
				}
			}

			root["mods"] = std::move(modsObj);
			const std::string dumped = root.dump(2) + "\n";
			if (dumped.size() > kMaxProfileBytes) throw InvalidProfile{};
			if (a_profilePath.has_parent_path()) {
				std::filesystem::create_directories(a_profilePath.parent_path());
			}
			if (!WriteFileAtomic(a_profilePath, dumped)) {
				a_outError = Tr("profile.export_failed");
				return false;
			}
			return true;
		} catch (const InvalidProfile&) {
			a_outError = Tr("profile.invalid");
			return false;
		} catch (const std::exception& e) {
			a_outError = std::string(Tr("profile.export_failed")) + " " + e.what();
			return false;
		} catch (...) {
			a_outError = Tr("profile.export_failed");
			return false;
		}
	}

	std::size_t ImportConfigProfile(
		std::vector<ModEntry>& a_mods,
		const std::filesystem::path& a_profilePath,
		std::string& a_outError)
	{
		a_outError.clear();
		std::vector<ModEntry> changes;
		std::vector<ModEntry*> modTargets;
		std::vector<SettingItem*> itemTargets;

		try {
			const auto textOpt = ReadFileTextSafe(a_profilePath);
			if (!textOpt) {
				a_outError = Tr("profile.read_failed");
				return 0;
			}

			std::array<std::unordered_set<std::string>, 9> keys;
			const Json root = Json::parse(*textOpt, [&](int depth, Json::parse_event_t event, Json& value) {
				if (depth < 0 || depth >= static_cast<int>(keys.size()) - 1) throw InvalidProfile{};
				if (event == Json::parse_event_t::object_start) keys[static_cast<std::size_t>(depth) + 1].clear();
				if (event == Json::parse_event_t::key && !keys[static_cast<std::size_t>(depth)].insert(value.get<std::string>()).second)
					throw InvalidProfile{};
				return true;
			}, true, true);
			if (!root.is_object() || !root.contains("mods") || !root["mods"].is_object() ||
			    (root.contains("format") && root["format"] != "UnifiedUIHubProfile") ||
			    (root.contains("version") && root["version"] != 2)) {
				a_outError = Tr("profile.invalid");
				return 0;
			}

			std::unordered_map<std::string, ModEntry*> modById;
			modById.reserve(a_mods.size());
			for (ModEntry& mod : a_mods) {
				if (!modById.emplace(mod.id, &mod).second && root["mods"].contains(mod.id)) throw InvalidProfile{};
			}

			const Json& modsObj = root["mods"];
			for (auto modIt = modsObj.begin(); modIt != modsObj.end(); ++modIt) {
				auto foundMod = modById.find(modIt.key());
				if (foundMod == modById.end()) continue;
				if (!modIt.value().is_object() || foundMod->second->dirty) throw InvalidProfile{};

				ModEntry& mod = *foundMod->second;
				const Json& secMap = modIt.value();
				ModEntry changed;
				changed.id = mod.id;
				changed.configPath = mod.configPath;
				changed.settingsIniPath = mod.settingsIniPath;
				changed.source = mod.source;
				changed.dirty = true;

				for (auto secIt = secMap.begin(); secIt != secMap.end(); ++secIt) {
					if (!secIt.value().is_object()) throw InvalidProfile{};
					SettingSection* targetSec = nullptr;
					for (SettingSection& sec : mod.sections) {
						if (sec.name == secIt.key()) {
							if (targetSec) throw InvalidProfile{};
							targetSec = &sec;
						}
					}
					if (!targetSec) {
						continue;
					}

					SettingSection changedSection;
					changedSection.name = targetSec->name;
					const Json& itemMap = secIt.value();
					std::unordered_set<std::string_view> unique;
					for (const auto& item : targetSec->items)
						if (itemMap.contains(item.key) && !unique.insert(item.key).second) throw InvalidProfile{};
					for (auto itemIt = itemMap.begin(); itemIt != itemMap.end(); ++itemIt) {
						for (SettingItem& item : targetSec->items) {
							if (item.key == itemIt.key()) {
								SettingItem next = item;
								if (ApplyJsonValueToItem(next, itemIt.value())) {
									next.origBoolVal = item.boolVal;
									next.origIntVal = item.intVal;
									next.origFloatVal = item.floatVal;
									next.origStringVal = item.stringVal;
									changedSection.items.push_back(std::move(next));
									itemTargets.push_back(&item);
								}
								break;
							}
						}
					}
					if (!changedSection.items.empty()) {
						changed.sections.push_back(std::move(changedSection));
					}
				}
				if (!changed.sections.empty()) {
					changes.push_back(std::move(changed));
					modTargets.push_back(&mod);
				}
			}
			if (!changes.empty() && !CaptureSnapshot(changes, "profile_import")) {
				a_outError = Tr("profile.snapshot_failed");
				return 0;
			}
			std::size_t index = 0;
			for (std::size_t i = 0; i < changes.size(); ++i) {
				for (auto& section : changes[i].sections) {
					for (auto& value : section.items) {
						auto& target = *itemTargets[index++];
						target.boolVal = value.boolVal;
						target.intVal = value.intVal;
						target.floatVal = value.floatVal;
						target.stringVal.swap(value.stringVal);
						target.dirty = true;
					}
				}
				modTargets[i]->dirty = true;
			}
			return index;
		} catch (const InvalidProfile&) {
			a_outError = Tr("profile.invalid");
			return 0;
		} catch (const std::exception& e) {
			a_outError = std::string(Tr("profile.import_failed")) + " " + e.what();
			return 0;
		} catch (...) {
			a_outError = Tr("profile.import_failed");
			return 0;
		}
	}

	std::vector<DiagnosticItem> RunLiveDiagnostics(const std::filesystem::path& a_dataDir)
	{
		std::vector<DiagnosticItem> items;
		try {
			const std::filesystem::path pluginsDir = a_dataDir / "SKSE" / "Plugins";

			{
				const auto sz = GetFileSizeSafe(pluginsDir / "skee64.dll");
				if (!sz) {
					items.push_back({ "skee64.dll (RaceMenu)", Tr("diag.missing"), DiagSeverity::Critical });
				} else if (*sz >= 4ull * kOneMB) {
					items.push_back({ "skee64.dll (RaceMenu)", std::string(Tr("diag.installed")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Ok });
				} else {
					items.push_back({ "skee64.dll (RaceMenu)", std::string(Tr("diag.race_small")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Critical });
				}
			}

			{
				const auto sz = GetFileSizeSafe(pluginsDir / "CrashLogger.dll");
				if (!sz) {
					items.push_back({ "CrashLogger.dll", Tr("diag.logger_missing"), DiagSeverity::Warning });
				} else if (*sz >= 3ull * kOneMB) {
					items.push_back({ "CrashLogger.dll", std::string(Tr("diag.installed")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Ok });
				} else {
					items.push_back({ "CrashLogger.dll", std::string(Tr("diag.logger_small")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Critical });
				}
			}

			{
				const auto sz = GetFileSizeSafe(pluginsDir / "hdtsmp64.dll");
				if (!sz) {
					items.push_back({ "hdtsmp64.dll (FSMP)", Tr("diag.missing"), DiagSeverity::Warning });
				} else {
					items.push_back({ "hdtsmp64.dll (FSMP)", std::string(Tr("diag.installed")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Ok });
				}

				const std::filesystem::path enJsonPath = pluginsDir / "hdtSkinnedMeshConfigs" / "localization" / "en.json";
				const auto enText = ReadFileTextSafe(enJsonPath);
				if (!enText) {
					items.push_back({ "FSMP en.json", Tr("diag.fsmp_default"), DiagSeverity::Ok });
				} else if (ContainsCyrillicUtf8(*enText)) {
					items.push_back({ "FSMP en.json", Tr("diag.fsmp_cyrillic"), DiagSeverity::Warning });
				} else {
					items.push_back({ "FSMP en.json", Tr("diag.fsmp_clean"), DiagSeverity::Ok });
				}
			}

			{
				const auto sz = GetFileSizeSafe(a_dataDir / "meshes" / "actors" / "character" / "character assets" / "femalebody_1.nif");
				constexpr std::uintmax_t kMinNifBytes = 1536ull * kOneKB;  // 1.5 MB
				if (!sz) {
					items.push_back({ "femalebody_1.nif", Tr("diag.mesh_missing"), DiagSeverity::Warning });
				} else if (*sz >= kMinNifBytes) {
					items.push_back({ "femalebody_1.nif", std::string(Tr("diag.installed")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Ok });
				} else {
					items.push_back({ "femalebody_1.nif", std::string(Tr("diag.mesh_small")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Warning });
				}
			}

			{
				const auto sz = GetFileSizeSafe(a_dataDir / "textures" / "actors" / "character" / "female" / "femalebody_1.dds");
				if (!sz) {
					items.push_back({ "femalebody_1.dds", Tr("diag.texture_missing"), DiagSeverity::Warning });
				} else if (*sz >= 18ull * kOneMB) {
					items.push_back({ "femalebody_1.dds", std::string(Tr("diag.installed")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Ok });
				} else {
					items.push_back({ "femalebody_1.dds", std::string(Tr("diag.texture_small")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Warning });
				}
			}

			struct PluginCheck
			{
				const char* file;
				const char* label;
				DiagSeverity missingSeverity;
			};
			constexpr std::array<PluginCheck, 9> kCorePlugins = {{
				{ "EngineFixes.dll", "EngineFixes.dll", DiagSeverity::Critical },
				{ "MCMHelper.dll", "MCMHelper.dll", DiagSeverity::Warning },
				{ "po3_KeywordItemDistributor.dll", "po3_KeywordItemDistributor.dll", DiagSeverity::Warning },
				{ "po3_BaseObjectSwapper.dll", "po3_BaseObjectSwapper.dll", DiagSeverity::Warning },
				{ "PapyrusUtil.dll", "PapyrusUtil.dll", DiagSeverity::Warning },
				{ "JContainers64.dll", "JContainers64.dll", DiagSeverity::Warning },
				{ "SkyrimNet.dll", "SkyrimNet.dll", DiagSeverity::Warning },
				{ "OStim.dll", "OStim.dll", DiagSeverity::Warning },
				{ "TrueDirectionalMovement.dll", "TrueDirectionalMovement.dll", DiagSeverity::Warning },
			}};
			for (const auto& check : kCorePlugins) {
				const auto sz = GetFileSizeSafe(pluginsDir / check.file);
				if (sz) {
					items.push_back({ check.label, std::string(Tr("diag.installed")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Ok });
				} else {
					items.push_back({ check.label, Tr("diag.missing"), check.missingSeverity });
				}
			}

			if (const auto sz = GetFileSizeSafe(pluginsDir / "Afterglow.dll")) {
				items.push_back({ "Afterglow.dll", std::string(Tr("diag.afterglow")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Warning });
			} else {
				items.push_back({ "Afterglow.dll", Tr("diag.absent"), DiagSeverity::Ok });
			}

			if (const auto sz = GetFileSizeSafe(pluginsDir / "OpenPapyrusVR.dll")) {
				items.push_back({ "OpenPapyrusVR.dll", std::string(Tr("diag.vr")) + " (" + FormatByteSize(*sz) + ")", DiagSeverity::Warning });
			} else {
				items.push_back({ "OpenPapyrusVR.dll", Tr("diag.absent"), DiagSeverity::Ok });
			}
		} catch (const std::exception& e) {
			items.push_back({ Tr("diag.error_title"), e.what(), DiagSeverity::Critical });
		} catch (...) {
			items.push_back({ Tr("diag.error_title"), Tr("diag.error_unknown"), DiagSeverity::Critical });
		}
		return items;
	}

	const char* DecodeDXScanCode(int a_code) noexcept
	{
		if (a_code <= 0) {
			return "Unbound";
		}
		switch (a_code) {
			case 1: return "Esc";
			case 2: return "1";
			case 3: return "2";
			case 4: return "3";
			case 5: return "4";
			case 6: return "5";
			case 7: return "6";
			case 8: return "7";
			case 9: return "8";
			case 10: return "9";
			case 11: return "0";
			case 12: return "-";
			case 13: return "=";
			case 14: return "Backspace";
			case 15: return "Tab";
			case 16: return "Q";
			case 17: return "W";
			case 18: return "E";
			case 19: return "R";
			case 20: return "T";
			case 21: return "Y";
			case 22: return "U";
			case 23: return "I";
			case 24: return "O";
			case 25: return "P";
			case 26: return "[";
			case 27: return "]";
			case 28: return "Enter";
			case 29: return "LCtrl";
			case 30: return "A";
			case 31: return "S";
			case 32: return "D";
			case 33: return "F";
			case 34: return "G";
			case 35: return "H";
			case 36: return "J";
			case 37: return "K";
			case 38: return "L";
			case 39: return ";";
			case 40: return "'";
			case 42: return "LShift";
			case 43: return "\\";
			case 44: return "Z";
			case 45: return "X";
			case 46: return "C";
			case 47: return "V";
			case 48: return "B";
			case 49: return "N";
			case 50: return "M";
			case 51: return ",";
			case 52: return ".";
			case 53: return "/";
			case 54: return "RShift";
			case 55: return "Num *";
			case 56: return "LAlt";
			case 57: return "Space";
			case 58: return "CapsLock";
			case 59: return "F1";
			case 60: return "F2";
			case 61: return "F3";
			case 62: return "F4";
			case 63: return "F5";
			case 64: return "F6";
			case 65: return "F7";
			case 66: return "F8";
			case 67: return "F9";
			case 68: return "F10";
			case 69: return "NumLock";
			case 70: return "ScrollLock";
			case 71: return "Num 7";
			case 72: return "Num 8";
			case 73: return "Num 9";
			case 74: return "Num -";
			case 75: return "Num 4";
			case 76: return "Num 5";
			case 77: return "Num 6";
			case 78: return "Num +";
			case 79: return "Num 1";
			case 80: return "Num 2";
			case 81: return "Num 3";
			case 82: return "Num 0";
			case 83: return "Num .";
			case 100: return "F13";
			case 101: return "F14";
			case 102: return "F15";
			case 181: return "Num /";
			case 87: return "F11";
			case 88: return "F12";
			case 156: return "NumEnter";
			case 157: return "RCtrl";
			case 184: return "RAlt";
			case 197: return "Pause";
			case 199: return "Home";
			case 200: return "Up";
			case 201: return "PgUp";
			case 203: return "Left";
			case 205: return "Right";
			case 207: return "End";
			case 208: return "Down";
			case 209: return "PgDn";
			case 210: return "Insert";
			case 211: return "Delete";
			case 256: return "Mouse1";
			case 257: return "Mouse2";
			case 258: return "Mouse3";
			case 259: return "Mouse4";
			case 260: return "Mouse5";
			case 261: return "Mouse6";
			case 262: return "Mouse7";
			case 263: return "Mouse8";
			default: return "Unknown";
		}
	}

	namespace
	{
		bool EndsWithCI(std::string_view a_haystack, std::string_view a_suffixLower) noexcept
		{
			if (a_suffixLower.size() > a_haystack.size()) {
				return false;
			}
			const std::size_t offset = a_haystack.size() - a_suffixLower.size();
			for (std::size_t i = 0; i < a_suffixLower.size(); ++i) {
				if (static_cast<char>(std::tolower(static_cast<unsigned char>(a_haystack[offset + i]))) != a_suffixLower[i]) {
					return false;
				}
			}
			return true;
		}

		bool ContainsAnySubstrCI(std::string_view a_haystack, std::initializer_list<const char*> a_needlesLower) noexcept
		{
			for (const char* needle : a_needlesLower) {
				if (ContainsAsciiCI(a_haystack, needle)) {
					return true;
				}
			}
			return false;
		}
	}  // namespace

	bool IsHotkeySetting(const SettingItem& a_item) noexcept
	{
		if (a_item.type != SettingType::Int) {
			return false;
		}
		if (a_item.intVal < -1 || a_item.intVal > 265) {
			return false;
		}

		const std::string_view keyName = a_item.iniKey.empty()
			? std::string_view(a_item.key)
			: std::string_view(a_item.iniKey);
		const std::string_view secName(a_item.section);

		// Reject Bethesda boolean-prefixed INI keys immediately (e.g. bUseHotkey = 1).
		if (keyName.size() >= 2 && (keyName[0] == 'b' || keyName[0] == 'B') &&
		    std::isupper(static_cast<unsigned char>(keyName[1]))) {
			return false;
		}

		// Reject common false positives immediately.
		static constexpr std::initializer_list<const char*> kFalsePositives = {
			"monkey", "keyframe", "keyword", "keyitem", "unlockkey",
			"hotkeydelay", "keydelay", "keyrepeat", "keydown", "keyup",
			"keycount", "keyspeed", "keysize", "keythreshold", "holdtime",
			"holddelay", "doubletap", "cooldown",
			"enabled", "enable", "disable", "active", "gamepad", "controller",
			"xbox", "mouse", "wheel", "modifier", "combokey", "combo",
			"mode", "type", "style", "behavior", "notify", "notification",
			"sound", "message", "alert", "prompt", "require", "allow",
			"block", "ignore", "prevent", "flag", "state", "index",
			"slot", "count", "delay", "time", "duration", "hold",
			"press", "tap", "repeat", "speed", "rate", "chance",
			"scale", "size", "alpha", "color", "offset", "pos",
			"width", "height", "radius", "distance", "min", "max",
			"limit", "threshold", "version", "debug", "log"
		};
		if (ContainsAnySubstrCI(keyName, kFalsePositives)) {
			return false;
		}

		// Strong key-name match.
		static constexpr std::initializer_list<const char*> kStrongKeyTokens = {
			"hotkey", "togglekey", "menukey", "openkey", "keycode", "scancode", "keybind"
		};
		if (ContainsAnySubstrCI(keyName, kStrongKeyTokens)) {
			return true;
		}

		// Ends with "_key" or "key" (avoiding false positives rejected above).
		if (EndsWithCI(keyName, "_key") || EndsWithCI(keyName, "key")) {
			return true;
		}

		// Section-name match only when key isn't obviously a non-key numeric parameter.
		if (ContainsAnySubstrCI(secName, { "hotkey", "keybind" })) {
			static constexpr std::initializer_list<const char*> kNonKeyParams = {
				"delay", "count", "size", "time", "duration", "enabled", "enable",
				"mode", "threshold", "alpha", "scale", "volume", "speed",
				"distance", "index", "version", "radius", "chance", "rate",
				"limit", "max", "min", "offset", "width", "height", "color"
			};
			if (!ContainsAnySubstrCI(keyName, kNonKeyParams)) {
				return true;
			}
		}

		return false;
	}

	std::vector<HotkeyResolutionPlan> PlanHotkeyConflictResolution(
		const HotkeyIndex& a_index,
		const std::vector<ModEntry>& a_mods)
	{
		constexpr int pool[] = {
			65, 66, 67, 68, 87, 88, 210, 199, 201, 207, 209,
			82, 79, 80, 81, 75, 76, 77, 71, 72, 73, 55, 78, 74,
			211, 181, 83, 156, 70, 197,
			60, 61, 62, 64,
			26, 27, 39, 40, 43, 51, 52, 53, 12, 13,
			21, 22, 24, 34,
			100, 101, 102, 69, 184, 157, 58, 14,
			258, 259, 260, 261, 262, 263, 11, 10
		};
		std::unordered_set<int> occupied;
		std::vector<const HotkeyEntry*> conflicts;
		for (const auto& entry : a_index.entries) {
			if (entry.modIndex >= a_mods.size()) {
				return {};
			}
			const auto& mod = a_mods[entry.modIndex];
			if (entry.sectionIndex >= mod.sections.size()) {
				return {};
			}
			const auto& section = mod.sections[entry.sectionIndex];
			if (entry.itemIndex >= section.items.size()) {
				return {};
			}
			const auto& item = section.items[entry.itemIndex];
			if (item.intVal != entry.scanCode || item.type != SettingType::Int ||
			    (item.iniKey.empty() ? item.key : item.iniKey) != entry.key) {
				return {};
			}
			if (entry.scanCode > 0) {
				occupied.insert(entry.scanCode);
				if (entry.isConflict) {
					conflicts.push_back(&entry);
				}
			}
		}
		std::sort(conflicts.begin(), conflicts.end(), [](const auto* a, const auto* b) {
			return std::tie(a->modIndex, a->sectionIndex, a->itemIndex) <
			       std::tie(b->modIndex, b->sectionIndex, b->itemIndex);
		});

		std::vector<HotkeyResolutionPlan> plan;
		std::unordered_set<int> owners;
		std::size_t next = 0;
		for (const auto* entry : conflicts) {
			if (owners.insert(entry->scanCode).second) {
				continue;
			}
			while (next < std::size(pool) && occupied.contains(pool[next])) {
				++next;
			}
			if (next == std::size(pool)) {
				break;
			}
			plan.push_back({ entry->modIndex, entry->sectionIndex, entry->itemIndex,
				entry->modName, entry->label, entry->scanCode, pool[next++] });
		}
		return plan;
	}

	HotkeyIndex BuildHotkeyIndex(
		const std::vector<ModEntry>& a_mods,
		const std::vector<ModDomain>& a_precomputedDomains)
	{
		HotkeyIndex index;
		try {
			std::unordered_map<int, std::vector<std::size_t>> codeToEntries;

			for (std::size_t mi = 0; mi < a_mods.size(); ++mi) {
				const ModEntry& mod = a_mods[mi];
				const ModDomain dom = (mi < a_precomputedDomains.size())
					? a_precomputedDomains[mi]
					: ClassifyMod(mod);

				for (std::size_t si = 0; si < mod.sections.size(); ++si) {
					const SettingSection& sec = mod.sections[si];
					for (std::size_t ii = 0; ii < sec.items.size(); ++ii) {
						const SettingItem& item = sec.items[ii];
						if (!IsHotkeySetting(item)) {
							continue;
						}

						HotkeyEntry e{};
						e.modIndex = mi;
						e.sectionIndex = si;
						e.itemIndex = ii;
						e.modName = mod.displayName;
						e.sectionName = sec.name;
						e.label = item.label.empty() ? item.key : item.label;
						e.key = item.iniKey.empty() ? item.key : item.iniKey;
						e.scanCode = item.intVal;
						e.keyName = DecodeDXScanCode(item.intVal);
						e.domain = dom;
						e.source = mod.source;

						const std::size_t idx = index.entries.size();
						index.entries.push_back(std::move(e));

						if (item.intVal > 0) {
							++index.boundCount;
							codeToEntries[item.intVal].push_back(idx);
						} else {
							++index.unboundCount;
						}
					}
				}
			}

			// Detect conflicts: any scanCode > 0 shared by 2+ distinct mods.
			for (const auto& [code, entryIndices] : codeToEntries) {
				if (entryIndices.size() < 2) {
					continue;
				}
				std::vector<std::size_t> distinctModIdx;
				distinctModIdx.reserve(entryIndices.size());
				for (std::size_t ei : entryIndices) {
					const std::size_t mi = index.entries[ei].modIndex;
					if (std::find(distinctModIdx.begin(), distinctModIdx.end(), mi) == distinctModIdx.end()) {
						distinctModIdx.push_back(mi);
					}
				}
				if (distinctModIdx.size() < 2) {
					continue;
				}

				++index.conflictKeyCount;
				for (std::size_t ei : entryIndices) {
					HotkeyEntry& e = index.entries[ei];
					e.isConflict = true;
					++index.conflictEntryCount;
					for (std::size_t otherEi : entryIndices) {
						const HotkeyEntry& other = index.entries[otherEi];
						if (other.modIndex == e.modIndex) {
							continue;
						}
						if (std::find(e.conflictMods.begin(), e.conflictMods.end(), other.modName) == e.conflictMods.end()) {
							e.conflictMods.push_back(other.modName);
						}
					}
				}
			}

			// Sort: conflicts first (by scanCode), then bound (by scanCode), then unbound (by modName).
			std::sort(index.entries.begin(), index.entries.end(), [](const HotkeyEntry& a, const HotkeyEntry& b) {
				if (a.isConflict != b.isConflict) {
					return a.isConflict;
				}
				const bool aBound = (a.scanCode > 0);
				const bool bBound = (b.scanCode > 0);
				if (aBound != bBound) {
					return aBound;
				}
				if (aBound && a.scanCode != b.scanCode) {
					return a.scanCode < b.scanCode;
				}
				if (a.modName != b.modName) {
					return a.modName < b.modName;
				}
				return a.key < b.key;
			});
		} catch (...) {
		}
		return index;
	}
}  // namespace hub
