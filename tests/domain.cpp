#include "ModCategorizer.h"
#include "ScanDelta.h"
#include "TimeMachine.h"
#include "AtomicWrite.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unordered_set>

namespace
{
	void Require(bool result, const char* message)
	{
		if (!result) {
			throw std::runtime_error(message);
		}
	}

	hub::ModEntry MakeBinding(const std::string& name, int code)
	{
		hub::SettingItem item;
		item.key = "iToggleKey";
		item.section = "Hotkeys";
		item.type = hub::SettingType::Int;
		item.intVal = item.origIntVal = code;
		hub::ModEntry mod;
		mod.displayName = mod.id = name;
		mod.sections = { { item.section, { item } } };
		return mod;
	}

	void TestScanDelta()
	{
		const auto one = MakeBinding("One", 59);
		auto two = MakeBinding("Two", 61);
		two.displayName = one.displayName;
		Require(hub::CompareScan({ one, two }, { two, one }).rows.empty(), "Order or display name affected scan identity");
		auto edited = one;
		edited.sections.front().items.front().intVal = 60;
		edited.sections.push_back({ "Other", one.sections.front().items });
		const auto delta = hub::CompareScan({ one, two }, { edited, MakeBinding("Three", 65) });
		Require(delta.added == 1 && delta.removed == 1 && delta.changed == 1 && delta.rows.size() == 3, "Scan totals incorrect");
		Require(delta.rows[0].state == hub::ScanState::Changed && delta.rows[0].changedSettings == 2 &&
			delta.rows[0].id == "One" && delta.rows[0].displayName == "One", "Scan missed a section or changed value");
		Require(delta.rows[1].state == hub::ScanState::Added && delta.rows[1].id == "Three" &&
			delta.rows[2].state == hub::ScanState::Removed && delta.rows[2].id == "Two", "Added and removed identities mixed");
		Require(hub::CompareScan({ edited }, { one }).rows.at(0).changedSettings == 2, "Removed setting missing");
		auto previous = edited;
		std::swap(edited.sections.front(), edited.sections.back());
		Require(hub::CompareScan({ previous }, { edited }).rows.empty(), "Section reorder reported changes");
		edited.isActivePlugin = true;
		Require(hub::CompareScan({ previous }, { edited }).rows.at(0).changedSettings == 0, "Activation changed setting count");
		edited = previous;
		edited.sourceBytes = "; revised";
		Require(hub::CompareScan({ previous }, { edited }).changed == 1, "Revision-only change missing");
		edited = previous;
		edited.sections.front().items.front().type = hub::SettingType::Bool;
		Require(hub::CompareScan({ previous }, { edited }).rows.at(0).changedSettings == 1, "Changed type missing");
		edited = previous;
		edited.configPath = "other.ini";
		Require(hub::CompareScan({ edited, previous }, { previous, edited }).rows.empty(), "Duplicate ID at distinct paths conflated");
		Require(hub::CompareScan({ one, one }, { one }).removed == 1, "Duplicate entry lost");
		std::cout << "TestScanDelta passed (identity, typed changes, activation, revisions, duplicates)\n";
	}

	void TestHotkeyAutoResolver()
	{
		std::vector<hub::ModEntry> mods{
			MakeBinding("Zulu", 59), MakeBinding("Echo", 60), MakeBinding("Sierra", 65),
			MakeBinding("Alpha", 59), MakeBinding("Beta", 59), MakeBinding("Charlie", 60),
			MakeBinding("Delta", 65), MakeBinding("Extra", 67), MakeBinding("Unbound", 0)
		};
		const auto index = hub::BuildHotkeyIndex(mods, {});
		const auto plan = hub::PlanHotkeyConflictResolution(index, mods);
		Require(plan.size() == 4, "Expected four duplicate bindings");
		const int expected[] = { 66, 68, 87, 88 };
		for (std::size_t i = 0; i < plan.size(); ++i) {
			const auto& step = plan[i];
			Require(step.modIndex == i + 3 && step.proposedScanCode == expected[i], "Priority or allocation order");
			auto& item = mods.at(step.modIndex).sections.at(step.sectionIndex).items.at(step.itemIndex);
			Require(item.intVal == step.oldScanCode, "Preview changed original hotkey");
			item.intVal = step.proposedScanCode;
		}
		Require(hub::BuildHotkeyIndex(mods, {}).conflictKeyCount == 0, "Unresolved conflict");
		Require(hub::PlanHotkeyConflictResolution(index, mods).empty(), "Stale index accepted");
		mods.clear();
		for (int i = 0; i < 70; ++i) {
			mods.push_back(MakeBinding(std::to_string(i), 59));
		}
		std::unordered_set<int> allowed{
			65, 66, 67, 68, 87, 88, 210, 199, 201, 207, 209,
			82, 79, 80, 81, 75, 76, 77, 71, 72, 73, 55, 78, 74,
			211, 181, 83, 156, 70, 197,
			60, 61, 62, 64,
			26, 27, 39, 40, 43, 51, 52, 53, 12, 13,
			21, 22, 24, 34,
			100, 101, 102, 69, 184, 157, 58, 14,
			258, 259, 260, 261, 262, 263, 11, 10
		};
		const auto partial = hub::PlanHotkeyConflictResolution(hub::BuildHotkeyIndex(mods, {}), mods);
		for (const auto& step : partial) {
			Require(std::string_view(hub::DecodeDXScanCode(step.proposedScanCode)) != "Unknown", "Hotkey preview requires a label");
			Require(allowed.erase(step.proposedScanCode) == 1, "Reserved key or reused key");
		}
		Require(allowed.empty(), "Safe key pool incomplete");

		auto makeKey = [](const char* name, int val) {
			hub::SettingItem it;
			it.section = "General";
			it.key = name;
			it.iniKey = name;
			it.type = hub::SettingType::Int;
			it.intVal = it.origIntVal = val;
			return it;
		};
		Require(!hub::IsHotkeySetting(makeKey("HotkeyEnabled", 1)), "HotkeyEnabled must be rejected");
		Require(!hub::IsHotkeySetting(makeKey("bUseHotkey", 1)), "bUseHotkey must be rejected");
		Require(!hub::IsHotkeySetting(makeKey("ComboKey", 1)), "ComboKey must be rejected");
		Require(!hub::IsHotkeySetting(makeKey("iGamepadWheelBinding", 1)), "iGamepadWheelBinding must be rejected");
		Require(!hub::IsHotkeySetting(makeKey("iModifierKey", 19)), "iModifierKey must be rejected");
		Require(hub::IsHotkeySetting(makeKey("iToggleKey", 87)), "iToggleKey must be detected");
		Require(hub::IsHotkeySetting(makeKey("OCPA KeyCode", 19)), "OCPA KeyCode must be detected");
		Require(hub::IsHotkeySetting(makeKey("OpenMenuKey", 60)), "OpenMenuKey must be detected");

		std::cout << "TestHotkeyAutoResolver passed (4 resolved, 64 safe keys, false positives rejected, stale index rejected)\n";
	}

	void TestProfileValidation()
	{
		const auto path = hub::SnapshotDirectory().parent_path() / "validation.json";
		std::vector<hub::ModEntry> mods{ MakeBinding("Fixture", 59) };
		auto& items = mods.front().sections.front().items;
		auto value = items.front();
		value.type = hub::SettingType::Float;
		value.key = "scale";
		items.push_back(value);
		value.type = hub::SettingType::String;
		value.key = "text";
		items.push_back(value);
		std::string error;
		const auto history = hub::SnapshotHistory().size();
		const auto check = [&](const std::string& fields) {
			Require(hub::WriteFileAtomic(path, R"({"mods":{"Fixture":{"Hotkeys":{)" + fields + "}}}}"), "Fixture profile write");
			Require(hub::ImportConfigProfile(mods, path, error) == 0 && !error.empty(), "Invalid profile accepted");
			Require(!mods.front().dirty && mods.front().sections.front().items.front().intVal == 59, "Partial import");
			Require(hub::SnapshotHistory().size() == history, "Invalid profile wrote history");
		};
		check(R"("iToggleKey":18446744073709551615)");
		check(R"("iToggleKey":2147483648.0)");
		check(R"("iToggleKey":60,"scale":1e100)");
		check(R"("iToggleKey":60,"text":"First\nOther=true")");
		check(R"("iToggleKey":60,"text":"First\u0000Other")");
		check(R"("iToggleKey":60,"iToggleKey":61)");
		mods.push_back(MakeBinding("Fixture", 60));
		check(R"("iToggleKey":61)");
		Require(!hub::ExportConfigProfile(mods, path, error) && !error.empty(), "Ambiguous profile export");
		std::ifstream input(path);
		std::string line;
		std::getline(input, line);
		Require(line == R"({"mods":{"Fixture":{"Hotkeys":{"iToggleKey":61}}}})", "Invalid export overwrote profile");
		std::cout << "TestProfileValidation passed (numeric limits, control characters, duplicate keys and IDs, no partial import)\n";
	}
}

void TestDomain()
{
	TestScanDelta();
	TestHotkeyAutoResolver();
	TestProfileValidation();
}
