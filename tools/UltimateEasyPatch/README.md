# Ultimate Easy Patch 0.1.5 Beta · Norphy

Bei aktivem BindingUpdated.esm prüfen MO2 und Vortex den von Binding 0.5.16 erwarteten DDR-Pfad. Der Hinweis prüft die Dateipräsenz. Die Laufzeitkompatibilität und den Ladeerfolg separat prüfen.

MO2 und Vortex prüfen bei OSLAroused.dll die bekannte Kombination aus OSL-Master und abweichendem Animus-Skript. Die Prüfung umfasst lose Dateien. Andere Versionen und Archive manuell prüfen.

„Startprotokoll“ erkennt auch fehlgeschlagene Eingabe-Hooks von Auto Input Switch. Bei funktionierender Steuerung ist allein wegen dieses Hinweises keine Profiländerung erforderlich.

„Next Gen“ zeigt bekannte Alternativen und Namenshinweise. Die Suche bleibt beim Wechsel zwischen Filtern erhalten. „Zurücksetzen“ zeigt wieder alle Ergebnisse. Zuerst Blocker und Patchvorschläge prüfen, dann Absturzberichte und Ladepausen.

## Absturz beim neuen Spiel

Der Scan unterscheidet automatische Freeze-Berichte und unbehandelte Ausnahmen aus aktuellen CrashLogger-Protokollen. Die aktive Sitzung und das Profil manuell abgleichen. Eine lange Pause beim Laden allein rechtfertigt keine Deaktivierung.

Bei UDNative.dll+01CD749 mit GetObjectHandlePolicy das MO2-Profil ohne Spielstände kopieren, lokale Spielstände einschalten und den Namen auf -UD-Test enden lassen. Diese Kopie auswählen und MO2 schließen. In Easy Patch „Profil prüfen“, „Testplan“ und „Patch prüfen“ wählen. Die Vorschau ist auch per --preview "MO2-Ordner" Bericht.txt verfügbar. Die Regel ist auf die erkannte 3.2-Packstruktur mit SKSE-Bridge begrenzt. Sie deaktiviert Unforgiving Devices, die erkannten Ergänzungen DD VibeToggle und UD PetSuit Anim Fix sowie betroffene Plugins nur in der Testkopie. Weitere Abhängigkeiten sperren den Plan. Die Devious-Curses-Basis bleibt aktiv. iLoadMode bleibt unverändert. Kein Austausch der nativen DLL. Zum Zurückwechseln in MO2 das ursprüngliche Profil auswählen. Keine Spielstände zwischen den Profilen übertragen.

Eigenständiges Windows-Werkzeug für Aetherium Hub und Skyrim Special Edition. Es arbeitet vor dem Spielstart mit der portablen Standardstruktur von Mod Organizer 2 (MO2). Windows x64 und .NET 8 Desktop Runtime x64 sind erforderlich.

## Vortex

Nach „Deploy Mods“ in Vortex links oben von MO2 auf Vortex wechseln. Skyrim- oder Data-Ordner wählen. Die aktive Liste wird unter %LOCALAPPDATA%\Skyrim Special Edition\plugins.txt erwartet. Mit „plugins.txt“ kann eine eigene Liste für die Analyse gewählt werden. Direkter Start über skse64_loader.exe ist nur für die Standardliste mit vorhandenem SkyrimSE.exe und ohne erkannte Blocker verfügbar. Nur vertrauenswürdige Installationen auswählen.

Der Modus liest bereitgestellte Dateien und optional vortex.deployment.json. Er prüft fehlende und inaktive Master, Reihenfolge, bekannte DLLs und NG-Alternativen. Versionsvergleiche aus dem MO2-Cache entfallen. Änderungen im Vortex-Testprofil vornehmen, erneut bereitstellen und F5 drücken. Keine Schreibzugriffe auf die Vortex-Datenbank oder automatische Profilreparaturen. Der Export enthält lokale Dateinamen. Für die Konsole steht --vortex "Data-Ordner" "plugins.txt" "Neuer-Bericht.txt" zur Verfügung. Mit synthetischen Testdaten geprüft.

## Einstieg mit Mod Organizer 2

1. ZIP vollständig entpacken. UltimateEasyPatch.exe direkt ausführen oder Install.cmd für eine geprüfte Installation im Benutzerkonto mit Startmenüeintrag starten. Falls PowerShell die Installation blockiert, die portable EXE verwenden. Das Programm gehört außerhalb des Spiel- und Mods-Ordners.
2. Unter „MO2-Ordner“ den Ordner mit ModOrganizer.ini, profiles und mods wählen. Das gespeicherte aktive Profil kontrollieren. F5 prüft erneut, Strg+F sucht. Für einen zuverlässigen Stand MO2 vorher schließen.
3. Blocker zuerst prüfen. „Next Gen“ zeigt bekannte Alternativen und Namenshinweise. „Updates“ zeigt numerisch höhere Versionen. „Startprotokoll“ filtert nach Problemen beim Laden. „Bericht speichern“ exportiert die vollständige Liste mit lokalen Modnamen. Vor dem Teilen prüfen.
4. Eine Kopie des Profils in MO2 für Starttests auswählen. MO2 und Spiel schließen, erneut scannen. „Patch prüfen“ zeigt alle geplanten Änderungen. Erst „Sichern und anwenden“ schreibt. Nach einem Testplan keine vorhandenen Spielstände laden oder speichern.
5. „SKSE starten“ nutzt den MO2-Eintrag skse64_loader. Nur vertrauenswürdige Installationen auswählen. Ein erkannter Spielprozess bestätigt noch kein Hauptmenü. Bei einer verzögerten Übergabe immer zuerst MO2 prüfen.

## Erkennung und Grenzen

* Der Scan liest TES4-Header, direkte und indirekte Master-Abhängigkeiten, aktive Profileinträge, DLL-Anbieter und Legacy-Verzeichnisse. SKSE-Protokolle können von früheren Starts oder anderen Profilen stammen. Gemeldete Überschreibungen sind häufig beabsichtigt.
* Bei fehlenden Mastern nennt er lokale Anbieter. „Testplan“ kann eine begrenzte Kette abhängiger Plugins zum Abschalten vorschlagen. Unlesbare Dateien, erkannte DLL-Anbieter und geschützte Inhalte sperren die Automatik. Skript- und Spielstandabhängigkeiten bleiben möglich. Fehlende Master werden nie durch leere Dateien ersetzt.
* Spezifische Regeln decken die Devious-Curses-Basis mit External Events und Unforgiving Devices sowie den isolierten Native Mesh Light Flicker Fix mit Open Shaders ab. Die Basisordner-Reparatur gilt nur für die erkannte Packstruktur. Alte DLLs werden weder verschoben noch gelöscht.
* Sechs Zuordnungen vergleichen Nexus-IDs und tatsächliche DLL-Anbieter für Mfg Fix, Behavior Data Injector, SCAR, Crash Logger, Dynamic Animation Replacer und ConsoleUtilSSE. NG ist ein Hinweis auf eine Variante. Eignung für die installierte Skyrim- und SKSE-Version, notwendige Basisdateien und Migrationshinweise auf der jeweiligen Modseite prüfen.
* Die Nexus-Ausgabe prüft offline. Sie vergleicht version und newestVersion aus MO2. Dieser Cache kann veraltet sein. Versionszusätze und optionale Dateien erfordern manuelle Prüfung. „Nexus öffnen“ öffnet auf ausdrücklichen Klick die Modseite im Standardbrowser. Es gibt keine API-Abfrage, automatischen Downloads oder Installationen von Mods.
* Keine vollständige LOOT-Sortierung, Konfliktauflösung auf Datensatzebene oder Garantie für CTD-Freiheit. Abweichende MO2-Pfade, beliebige virtuelle Dateisysteme und unbekannte Mod-Nachfolger sind nicht abgedeckt.

## Wiederherstellung

Sicherungen liegen im Profil unter EasyPatchBackups. MO2 und Skyrim schließen, dasselbe Profil prüfen und über „Wiederherstellen“ den passenden Zeitstempelordner auswählen. Bei abweichenden Prüfsummen stoppt die Wiederherstellung. Dann den aktuellen Stand separat sichern und modlist.txt, plugins.txt und loadorder.txt gegen die Sicherung vergleichen. Niemals eine Sicherung eines anderen Profils einspielen. Bei Stromausfall während mehrerer Schreibvorgänge kann ein manueller Vergleich nötig sein.

Installierte Fassungen liegen unter %LOCALAPPDATA%\Norphy\UltimateEasyPatch. Zur Deinstallation nur die betreffende Version und die zugehörige Startmenüverknüpfung entfernen. Die Profilsicherungen bleiben erhalten.

## Entwicklung

Build mit .NET SDK 8.0.428 und dotnet build -c Release. Die EXE unterstützt --test Ergebnis.txt und --scan "MO2-Ordner" Bericht.txt. Als Ausgabe eine eigene neue Datei wählen. Die Tests verwenden synthetische Profile. KI-unterstützte Entwicklung. Designprüfung mit Unslop von Damir Sokolovsky, https://github.com/heydamir/unslop, CC BY 4.0.
