#include "AtomicWrite.h"
#include "TimeMachine.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
	void Require(bool ok, const char* message)
	{
		if (!ok) {
			throw std::runtime_error(message);
		}
	}

	std::string ReadFileBytes(const std::filesystem::path& path)
	{
		std::ifstream stream(path, std::ios::binary);
		return {std::istreambuf_iterator<char>(stream), {}};
	}

	void TestAtomicWriteAndTimeMachine()
	{
		namespace fs = std::filesystem;
		const auto root = fs::current_path() / "build" / ("storage-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
		Require(fs::create_directories(root), "storage root");
		const auto previous = hub::SnapshotDirectory();
		hub::SetSnapshotDirectory(root / "snapshots");
		const auto path = root / "SKSE/Plugins/Fixture.ini";
		const std::string original = "[General]\r\niCount = 42\r\niOther = 17\r\n";
		Require(hub::WriteFileAtomic(path, original), "atomic write");
		Require(ReadFileBytes(path) == original, "atomic bytes");
		auto orphan = path;
		orphan += ".aetherium.tmp";
		Require(hub::WriteFileAtomic(orphan, "orphan"), "simulate interrupted write");
		Require(hub::WriteFileAtomic(path, original) && ReadFileBytes(orphan) == "orphan", "save past stale temp without clobbering");
		auto mods = hub::ScanAllMods(root, root / "plugins.txt");
		Require(mods.size() == 1, "storage scan");
		auto& mod = mods.front();
		auto& item = mod.sections.at(0).items.at(0);
		Require(item.intVal == 42, "integer baseline");
		item.intVal = 74;
		item.dirty = mod.dirty = true;
		Require(hub::PendingChanges(mods).size() == 1, "pending keys");
		Require(hub::SaveModEntry(mod), "save");
		const auto history = hub::SnapshotHistory();
		Require(history.size() == 1 && history.front().changes.size() == 1, "changed keys only");
		const auto& change = history.front().changes.front();
		Require(change.before == "42" && change.after == "74", "snapshot values");
		auto forged = history.front();
		forged.changes.front().path = "unscanned";
		Require(!hub::RollbackSnapshot(forged, mods), "unscanned path rejected");
		const auto saved = ReadFileBytes(path);
		auto external = saved;
		external.replace(external.find("74"), 2, "76");
		Require(hub::WriteFileAtomic(path, external), "external edit");
		Require(!hub::RollbackSnapshot(history.front(), mods), "stale disk rollback rejected");
		Require(ReadFileBytes(path) == external && hub::SnapshotHistory().size() == 1, "external edit preserved");
		Require(hub::WriteFileAtomic(path, saved), "restore baseline");
		Require(hub::RollbackSnapshot(history.front(), mods), "rollback");
		Require(!mod.dirty && mod.sections.at(0).items.at(0).intVal == 42, "rollback state");
		Require(ReadFileBytes(path) == original, "byte-exact INI rollback");
		Require(!hub::RollbackSnapshot(history.front(), mods), "stale rollback rejected");
		for (int i = 0; i < 32; ++i) {
			auto& setting = mod.sections.at(0).items.at(0);
			setting.intVal = 100 + i;
			setting.dirty = mod.dirty = true;
			Require(hub::SaveBatch(mods, "batch"), "batch write");
		}
		const auto retained = hub::SnapshotHistory();
		Require(retained.size() == 30 && retained.front().changes.front().after == "131", "newest history");
		Require(std::distance(fs::directory_iterator(hub::SnapshotDirectory()), fs::directory_iterator{}) == 30, "disk cap");
		Require(!hub::WriteFileAtomic(root / "snapshots", "x"), "replace directory rejected");
		Require(!fs::exists(root / "snapshots.aetherium.tmp"), "temporary file cleanup");
		const auto other = path.parent_path() / "Second.ini";
		const std::string utf8 = "\xEF\xBB\xBF[General]\niCount = 21";
		Require(hub::WriteFileAtomic(other, utf8), "second fixture");
		auto batch = hub::ScanAllMods(root, root / "plugins.txt");
		Require(batch.size() == 2, "batch size");
		for (auto& entry : batch) {
			auto& setting = entry.sections.at(0).items.at(0);
			++setting.intVal;
			setting.dirty = entry.dirty = true;
		}
		const auto baseline = ReadFileBytes(path);
		Require(hub::WriteFileAtomic(other, utf8 + "0"), "batch stale fixture");
		Require(!hub::SaveBatch(batch, "stale"), "stale batch rejected");
		Require(ReadFileBytes(path) == baseline && ReadFileBytes(other) == utf8 + "0", "batch files preserved");
		Require(!hub::SaveModEntry(batch.back()), "stale single save rejected");
		Require(hub::WriteFileAtomic(other, utf8), "restore second baseline");
		Require(hub::SaveBatch(batch, "edit"), "batch saved");
		Require(hub::RollbackSnapshot(hub::SnapshotHistory().front(), batch), "batch rollback");
		Require(ReadFileBytes(path) == baseline && ReadFileBytes(other) == utf8, "BOM and terminal EOL restored");
		const auto ambiguous = [&](const char* name, const std::string& raw) {
			const auto data = root / name;
			const auto target = data / "SKSE/Plugins" / name;
			Require(hub::WriteFileAtomic(target, raw), "ambiguity fixture");
			auto list = hub::ScanAllMods(data, data / "plugins.txt");
			Require(list.size() == 1, "ambiguity scan");
			auto& setting = list.front().sections.at(0).items.at(0);
			setting.intVal = 20;
			setting.dirty = list.front().dirty = true;
			Require(!hub::SaveModEntry(list.front()), "ambiguous key rejected");
			Require(ReadFileBytes(target) == raw && list.front().dirty, "ambiguous configuration unchanged");
		};
		ambiguous("Duplicate.ini", "[General]\niCount=1\niCount=2\n");
		ambiguous("Duplicate.yaml", "group:\n  a:\n    count: 1\n  b:\n    count: 2\n");
		ambiguous("Duplicate.json", R"({"count":1,"count":2})");
		const auto textData = root / "text";
		const auto textDir = textData / "SKSE/Plugins";
		const auto textScan = [&] { return hub::ScanAllMods(textData, textData / "plugins.txt"); };
		const auto toml = textDir / "Text.toml";
		const std::string quoted = R"(path = "A\\B\"C" # keep)";
		Require(hub::WriteFileAtomic(toml, quoted), "quoted string fixture");
		auto textMods = textScan();
		auto& initial = textMods.at(0).sections.at(0).items.at(0);
		Require(initial.stringVal == R"(A\B"C)", "quoted path decoded once");
		initial.stringVal = R"(C:\Music\new "file")";
		const auto edited = initial.stringVal;
		initial.dirty = textMods.front().dirty = true;
		Require(hub::SaveBatch(textMods, "text"), "quoted string saved");
		textMods = textScan();
		Require(textMods.at(0).sections.at(0).items.at(0).stringVal == edited, "quoted string survived rescan");
		Require(hub::RollbackSnapshot(hub::SnapshotHistory().at(0), textMods), "quoted string rollback");
		Require(ReadFileBytes(toml) == quoted, "escaped TOML restored without extra escaping");
		const auto ini = textDir / "Safe.ini";
		const auto json = textDir / "Numbers.json";
		const std::string plain = "name = old ; keep\nid = 18446744073709551615\n";
		Require(hub::WriteFileAtomic(ini, plain), "plain string fixture");
		Require(hub::WriteFileAtomic(json, R"({"id":18446744073709551615,"small":-2})"), "large unsigned fixture");
		textMods = textScan();
		Require(textMods.size() == 3, "text fixture count");
		for (auto& entry : textMods) {
			auto& section = entry.sections.at(0);
			Require(section.items.size() == 1, "oversized integers excluded");
			auto& setting = section.items.front();
			if (entry.configPath == ini) {
				setting.stringVal = "foo;bar";
				setting.dirty = entry.dirty = true;
				Require(!hub::SaveModEntry(entry) && ReadFileBytes(ini) == plain, "ambiguous string rejected without truncation");
			} else if (entry.configPath == json) {
				Require(setting.key == "/small" && setting.intVal == -2, "large unsigned never wraps to signed integer");
				setting.intVal = 8;
				setting.dirty = entry.dirty = true;
				Require(hub::SaveModEntry(entry) && ReadFileBytes(json).find("18446744073709551615") != std::string::npos, "untouched unsigned value preserved");
			}
		}
		const auto data = root / "mcm-test";
		const auto config = data / "MCM/Config/Example";
		const auto defaults = config / "settings.ini";
		const auto user = data / "MCM/Settings/Example.ini";
		const std::string base = "[General]\nbEnabled=1\niCount=14\n";
		const std::string layout = R"({"modName":"Example","content":[
			{"type":"toggle","id":"bEnabled:General","valueOptions":{"sourceType":"ModSettingBool"}},
			{"type":"slider","id":"iCount:General","valueOptions":{"sourceType":"ModSettingInt"}},
			{"type":"slider","id":"fTime:General","valueOptions":{"sourceType":"GlobalValue"}},
			{"type":"text","text":"Run action","action":{"type":"CallFunction"}},
			{"type":"slider","id":"iQuest:General","valueOptions":{"sourceType":"PropertyValueInt"}}
		]})";
		Require(hub::WriteFileAtomic(config / "config.json", layout) && hub::WriteFileAtomic(defaults, base), "MCM fixture");
		auto scanMcm = [&] { return hub::ScanAllMods(data, data / "plugins.txt"); };
		auto mcm = scanMcm();
		Require(mcm.size() == 1 && mcm.front().menuNotes.size() == 3 && mcm.front().sections.at(0).items.size() == 2, "runtime bindings read only");
		auto& flag = mcm.front().sections.front().items.front();
		Require(flag.boolVal && !fs::exists(user), "MCM defaults loaded without writes");
		flag.boolVal = false;
		flag.dirty = mcm.front().dirty = true;
		Require(hub::SaveModEntry(mcm.front()) && fs::exists(user), "create MCM override");
		Require(ReadFileBytes(defaults) == base && !fs::exists(config / "settings.ini.bak"), "MCM defaults untouched");
		mcm = scanMcm();
		const auto& merged = mcm.front().sections.front().items;
		Require(!merged.at(0).boolVal && merged.at(1).intVal == 14, "MCM user overrides merged with defaults");
		Require(hub::RollbackSnapshot(hub::SnapshotHistory().at(0), mcm) && scanMcm().front().sections.front().items.front().boolVal, "MCM override rollback");
		auto& count = mcm.front().sections.front().items.at(1);
		count.intVal = 20;
		count.dirty = mcm.front().dirty = true;
		Require(hub::WriteFileAtomic(defaults, base + ";new\n") && !hub::SaveModEntry(mcm.front()), "MCM stale defaults blocked");
		Require(hub::WriteFileAtomic(config / "config.json", R"({"content":[{"type":"text","text":"Script only"}]})"), "MCM script fixture");
		mcm = scanMcm();
		Require(mcm.at(0).sections.empty() && mcm.at(0).menuNotes.size() == 1, "MCM menu without editable controls retained");
		hub::SetSnapshotDirectory(previous);
		fs::remove_all(root);
	}
}

void TestStorage()
{
	TestAtomicWriteAndTimeMachine();
	std::cout << "  TestAtomicWriteAndTimeMachine passed\n";
}

