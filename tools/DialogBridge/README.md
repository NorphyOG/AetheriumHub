# Aetherium Hub – native message boxes

This experimental module is specific to the tested Vel'dun UI build at 1920 × 1080 with RaceMenu Prisma at 100%. It applies the Hub ice palette to the original message box and moves the entire panel, including hit areas, 164 stage units to the right in every menu. It does not hide other overlays. Wide boxes, other resolutions and UI scaling require separate checks.

Build the plugin with the project CMake configuration. Run the composer with a local copy of each original movie and a new Interface folder inside an empty optional MO2 mod.

    python tools/DialogBridge/compose.py "<source>/Interface/messagebox.swf" "<source>/Interface/deardiary_dm/messagebox/messagebox_BG.swf" "<new mod>/Interface"
    python tests/test_dialogs.py

Run the tests from a directory with local copies named base.swf and bg.swf to include the movie test. Exact hashes are required for composition. Keep third-party SWFs and character meshes local. Never ship them with the Hub. Install the tested DLL under SKSE/Plugins and keep this mod above the original files in conflict priority. Disable the override to restore the previous interface.

The original button handler and ordering remain in the game. The observer waits for message text and buttons and records a category and button count via skse.Log. It does not log the body. The default composition leaves all answers manual. An optional fourth argument points to a locally installed AB_Controller.psc from the supported build. Its exact SHA-256 must match. This enables auto-confirmation exclusively for its known introductory text with one visible OK named Button0, through the native ClickCallback. Other prompts retain manual control. A change in text or button count must persist for two frames. Consecutive identical dialogs may share one record. Existing root frame handlers take priority. Unrecognized text is classified as standard. In the Hub dashboard use Check messages to read the last MiB of skse64.log. A zero count can also indicate unavailable logging or an unreadable file. This is a diagnostic counter, not a replay queue. Custom Flash proxies, NPC conversations, HUD toasts and independent HTML or native dialogs are outside this adapter.

The test build requires explicit [Automation] ApplyOnStartup=1 to run the existing broad configuration autopilot at startup. Leave this option absent for the test. The manual optimization button remains available and can change files.

