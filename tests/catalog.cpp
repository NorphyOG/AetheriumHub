#include "MenuCatalog.h"
#include "AtomicWrite.h"
#include <chrono>
#include <iostream>
#include <stdexcept>

void TestCatalog()
{
	namespace fs = std::filesystem;
	const auto dir = fs::current_path() / "build" / ("catalog-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	if (!fs::create_directories(dir) || !hub::DiscoverMenus(dir).empty()) throw std::runtime_error("Empty menu catalog");
	for (const auto* file : {L"Interface/HUD/Map.SWF", L"Interface/HUD/Map.swf.bak", L"Scripts/Example_McM.pex",
			L"Scripts/Other.pex", L"Scripts/NotMcm.txt", L"MCM/Config/Example/Keybinds.json", L"MCM/Settings/keybinds.json",
			L"Interface/a/b/c/d/e/f/g/h/i/TooDeep.swf", L"Elsewhere/Hidden.swf"}) {
		if (!hub::WriteFileAtomic(dir / file, "fixture")) throw std::runtime_error("Menu fixture");
	}
	std::error_code ec;
	fs::create_directory_symlink(dir / "Elsewhere", dir / "Interface/Linked", ec);
	const std::vector<std::string> expected{
		"Keybinds  /  MCM/Config/Example/Keybinds.json",
		"MCM candidate  /  Scripts/Example_McM.pex",
		"SWF  /  Interface/HUD/Map.SWF"
	};
	if (hub::DiscoverMenus(dir) != expected || hub::DiscoverMenus(dir) != expected)
		throw std::runtime_error("Menu catalog filtering and order");
	if (!ec) fs::remove(dir / "Interface/Linked");
	fs::remove_all(dir);
	std::cout << "[PASS] TestCatalog\n";
}
