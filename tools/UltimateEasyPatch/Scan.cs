using System.Diagnostics;
using System.Text;
using System.Text.RegularExpressions;
using System.Collections.Concurrent;

namespace EasyPatch;

public record Finding(string Level, string Subject, string Detail, string Action, string Group="");
public sealed class Scan
{
    static readonly StringComparer CI = StringComparer.OrdinalIgnoreCase;
    static readonly UTF8Encoding Utf = new(false,true);
    static readonly string[] Names = ["modlist.txt","plugins.txt","loadorder.txt"];
    static readonly string[] Stock = ["Skyrim.esm","Update.esm","Dawnguard.esm","HearthFires.esm","Dragonborn.esm"];
    const string DC="Devious Curses.esp", UD="Devious Curses UD.esp", Light="NativeMeshLightFlickerFix.dll";
    public string Root {get;}
    public string Profile {get;}
    public int ModCount {get; private set;}
    public int PluginCount {get; private set;}
    public List<Finding> Items {get;} = [];
    readonly Dictionary<string,byte[]> before, after;
    readonly Versions versions = new();
    readonly string ini;
    readonly List<string> mods,plugins,order;
    readonly Dictionary<string,List<string>> providers=new(CI), disabled=new(CI), dlls=new(CI), legacy=new(CI);
    readonly Dictionary<string,string[]> masters=new(CI);
    readonly HashSet<string> implicitFiles=new(Stock,CI);
    readonly HashSet<string> active=new(CI);
    readonly Dictionary<string,string> paths=new(CI);
    static bool Running(params string[] names)=>names.Any(n=>Process.GetProcessesByName(n).Length!=0);
    static bool Game=>Running("SkyrimSE","skse64_loader","SkyrimSELauncher");
    static bool Busy=>Game || Running("ModOrganizer");
    public bool Vortex {get;}
    public bool CanApply=>!Vortex && !Busy && Items.Any(x=>x.Level=="Patch") && !Items.Any(x=>x.Level=="Blocker");
    public bool UdCrash {get;private set;}
    public bool CanLaunch=>!Game && !UdCrash && !Items.Any(x=>x.Level is "Blocker" or "Patch") && (Vortex?
        CI.Equals(Profile,DefaultList)&&File.Exists(Path.Combine(Root,"SkyrimSE.exe"))&&File.Exists(Path.Combine(Root,"skse64_loader.exe")):
        File.Exists(Path.Combine(Root,"ModOrganizer.exe")) && ini.Contains("title=skse64_loader",StringComparison.OrdinalIgnoreCase));
    public static string DefaultList=>Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Skyrim Special Edition","plugins.txt");
    public static Scan Deployed(string game,string list)=>new(game,list,true);
    internal Scan(string game,string list,bool readLogs){
        Vortex=true;
        var input=new DirectoryInfo(game);
        Root=CI.Equals(input.Name,"Data")?input.Parent!.FullName:input.FullName;
        Profile=Path.GetFullPath(list);
        ini="";
        mods=[];plugins=[];order=[];before=[];after=[];
        var data=Path.Combine(Root,"Data");
        var scan=VortexScan.Run(data,Profile);
        Items.AddRange(scan.Items);
        ModCount=scan.Mods;
        PluginCount=scan.Plugins;
        VortexCatalog.Inspect(data,Items);
        if(File.Exists(Path.Combine(data,"SKSE","Plugins","OSLAroused.dll")))
            InspectOsl(Path.Combine(data,"SexLabAroused.esm"),Path.Combine(data,"Scripts","slaFrameworkScr.pex"));
        string folder=Path.Combine(data,"SKSE","Plugins");
        if(File.Exists(Path.Combine(folder,Light))&&File.Exists(Path.Combine(folder,"CommunityShaders.dll")))
            Add("Hinweis",Light,"CommunityShaders.dll und Flicker Fix sind bereitgestellt.","Falls Open Shaders einen Konflikt mit Light Limit Fix meldet, im Vortex-Testprofil den separaten Flicker Fix deaktivieren und erneut bereitstellen.");
        if(readLogs){
            var log=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),"My Games","Skyrim Special Edition","SKSE");
            foreach(var entry in LogRules.Analyze(log)){
                bool ud=entry.Contains("EXCEPTION_ACCESS_VIOLATION bei UDNative.dll+01CD749 (GetObjectHandlePolicy)",StringComparison.OrdinalIgnoreCase)
                    &&(File.Exists(Path.Combine(folder,"UDNative.dll"))||File.Exists(Path.Combine(folder,"Legacy","UDNative.dll")));
                UdCrash|=ud;
                Add("Hinweis","SKSE-Startprotokoll",entry,ud?"Profil abgleichen. In einer Vortex-Profilkopie mit eigenen Spielständen Unforgiving Devices und abhängige Patches deaktivieren. Neu bereitstellen und erneut prüfen.":"Mit dem letzten Start des aktiven Vortex-Profils abgleichen.");
            }
        }
        if(!CI.Equals(Profile,DefaultList))Add("Info","Externe Pluginliste","Start deaktiviert.","Für den Spielstart die aktive plugins.txt aus dem lokalen Skyrim-Verzeichnis verwenden.");
    }
    readonly bool rescue;
    public static Scan Run(string root,bool rescue=false)=>new(root,true,rescue);
    internal static Scan Fixture(string root,bool rescue=false,string? testLog=null)=>new(root,false,rescue,testLog);
    static string Safe(string name)
    {
        if(string.IsNullOrWhiteSpace(name)||name is "." or ".."||name.IndexOfAny(Path.GetInvalidFileNameChars())>=0||name.Trim()!=name||name.EndsWith('.')) throw new InvalidDataException("Ungültiger Profil- oder Ordnername.");
        return name;
    }
    static string ReadIni(string root)=>File.ReadAllText(Path.Combine(root,"ModOrganizer.ini"),Utf);
    string Value(string key)
    {
        string v=Regex.Match(ini,@"(?im)^"+key+@"=([^\r\n]*)").Groups[1].Value.Trim().Trim('"');
        if(v.StartsWith("@ByteArray(")&&v.EndsWith(')')) v=v[11..^1];
        return v.Replace(@"\\",@"\");
    }
    static bool Plugin(string name)=>Path.GetExtension(name).ToLowerInvariant() is ".esm" or ".esp" or ".esl";
    static string Leaf(string path)=>Path.GetFileName(path);
    void Add(string level,string subject,string detail,string action)=>Items.Add(new(level,subject,detail,action));
    void Block(string subject,string detail,string action)=>Add("Blocker",subject,detail,action);
    static void Register(Dictionary<string,List<string>> map,string file,string folder)
    {
        if(!map.TryGetValue(file,out var list)) map[file]=list=[];
        list.Add(folder);
    }
    static string[] Lines(byte[] bytes)=>Utf.GetString(bytes).TrimStart('\uFEFF').Replace("\r\n","\n").Split('\n');
    static byte[] Encode(byte[] source,List<string> lines)
    {
        var old=Utf.GetString(source);
        if(Lines(source).SequenceEqual(lines))return source;
        if(old.Replace("\r\n","").Contains('\r')||old.Contains("\r\n")&&old.Replace("\r\n","").Contains('\n'))
            throw new InvalidDataException("Uneinheitliche Zeilenenden. Profil in MO2 prüfen.");
        return Utf.GetBytes((old.StartsWith('\uFEFF')?"\uFEFF":"")+string.Join(old.Contains("\r\n")?"\r\n":"\n",lines));
    }
    Scan(string root,bool real,bool rescue,string? testLog=null)
    {
        this.rescue=rescue;
        Root=Path.TrimEndingDirectorySeparator(Path.GetFullPath(root));
        ini=ReadIni(Root);
        Profile=Path.Combine(Root,"profiles",Safe(Value("selected_profile")));
        foreach(string key in new[]{"base_directory","mod_directory","profiles_directory","overwrite_directory"})
            if(Value(key)!="") throw new InvalidDataException("Abweichende MO2-Pfade prüfen: "+key+". Diese Vorschau unterstützt die portable Standardstruktur.");
        before=Names.ToDictionary(n=>n,n=>File.ReadAllBytes(Path.Combine(Profile,n)));
        mods=Lines(before[Names[0]]).ToList();
        plugins=Lines(before[Names[1]]).ToList();
        order=Lines(before[Names[2]]).ToList();
        foreach(var list in new[]{mods,plugins,order})
            if(list.Where(t=>t.Length>0&&!t.StartsWith('#')).GroupBy(x=>list==mods?x[1..]:x.TrimStart('*'),CI).Any(g=>g.Count()>1))
                Block("Doppelte Profileinträge",Names[list==mods?0:list==plugins?1:2],"Duplikate in MO2 prüfen.");
        foreach(var line in plugins.Where(t=>t.StartsWith('*'))) active.Add(Safe(line[1..]));
        var game=Value("gamePath");
        if(game=="") game=Path.Combine(Root,"Game Root");
        if(!Path.IsPathFullyQualified(game)||game.StartsWith(@"\\")) throw new InvalidDataException("Lokaler Spielpfad fehlt.");
        var ccc=Path.Combine(game,"Skyrim.ccc");
        if(File.Exists(ccc)) foreach(var n in File.ReadLines(ccc).Select(s=>s.Trim()).Where(Plugin)) implicitFiles.Add(Safe(n));
        Index(game);
        foreach(var file in implicitFiles) if(providers.ContainsKey(file)) active.Add(file);
        foreach(var file in Stock) if(!providers.ContainsKey(file)) Block(file,"Spiel-Master fehlt.","MO2-Spielpfad und Installation prüfen.");
        PluginCount=active.Count;
        var errors=new ConcurrentQueue<string>();
        var headers=new ConcurrentDictionary<string,string[]>(CI);
        Parallel.ForEach(active,new ParallelOptions{MaxDegreeOfParallelism=6},file=>{
            if(!paths.TryGetValue(file,out var path))return;
            try { headers[file]=PluginHeader.Masters(path); }
            catch(Exception e) when(e is IOException or InvalidDataException or UnauthorizedAccessException){errors.Enqueue(file);}
        });
        foreach(var pair in headers) masters[pair.Key]=pair.Value;
        foreach(var file in errors) Block(file,"Plugin-Kopf nicht lesbar.","Datei und Spielversion prüfen. Keine automatische Änderung.");
        Rules();
        Dependencies();
        if(real||testLog!=null){
            var log=testLog??Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),"My Games","Skyrim Special Edition","SKSE");
            if(Directory.Exists(log)) foreach(var line in LogRules.Analyze(log)) Add("Hinweis","SKSE-Startprotokoll",line,"Mit dem letzten Start dieses Profils abgleichen.");
            CheckUdCrash();
            if(Busy)Add("Info","Profil in Verwendung","MO2 oder Skyrim ist geöffnet.","Vor Patch und Wiederherstellung beide schließen und neu prüfen.");
            if(!ini.Contains("title=skse64_loader",StringComparison.OrdinalIgnoreCase))Add("Hinweis","Startprofil fehlt","Kein Eintrag skse64_loader.","In MO2 den SKSE-Start unter diesem Namen einrichten.");
        }
        after=new(){[Names[0]]=Encode(before[Names[0]],mods),[Names[1]]=Encode(before[Names[1]],plugins),[Names[2]]=Encode(before[Names[2]],order)};
        Items.Sort((a,b)=>{int i=Rank(a.Level).CompareTo(Rank(b.Level));return i!=0?i:CI.Compare(a.Subject,b.Subject);});
    }
    static int Rank(string level)=>level switch{"Blocker"=>0,"Patch"=>1,"Hinweis"=>2,_=>3};
    bool IsolatedProfile(){
        if(!Leaf(Profile).EndsWith("-UD-Test",StringComparison.OrdinalIgnoreCase))return false;
        var path=Path.Combine(Profile,"settings.ini");
        if(!File.Exists(path)||(File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0)return false;
        bool general=false;
        int count=0;
        foreach(var raw in File.ReadLines(path)){
            var line=raw.Trim();
            if(line.StartsWith('['))general=CI.Equals(line,"[General]");
            if(general&&line.Split('=',2) is [var key,var value]&&CI.Equals(key.Trim(),"LocalSaves")){
                if(!CI.Equals(value.Trim(),"true"))return false;
                count++;
            }
        }
        return count==1;
    }
    void CheckUdCrash(){
        const string main="UnforgivingDevices.esp",library="UDNative.dll";
        if(!active.Contains(main)||!Items.Any(x=>x.Subject=="SKSE-Startprotokoll"&&x.Detail.Contains("EXCEPTION_ACCESS_VIOLATION bei UDNative.dll+01CD749 (GetObjectHandlePolicy)",StringComparison.OrdinalIgnoreCase)))return;
        if(!legacy.ContainsKey(library)&&!dlls.ContainsKey(library))return;
        UdCrash=true;
        Add("Hinweis",library,"Absturz beim Zugriff auf die Papyrus-VM. Die Meldung kann aus einem anderen Profil stammen.","Start abgleichen. Für einen Test das MO2-Profil mit lokalen Spielständen kopieren, den Namen mit -UD-Test beenden und Testplan wählen. iLoadMode unverändert lassen.");
        if(!rescue)return;
        if(!IsolatedProfile()){
            Block(library,"Nur in einer Profilkopie mit Endung -UD-Test und lokalen Spielständen erlaubt.","Profil in MO2 kopieren und die Kopie auswählen.");
            return;
        }
        string[] folders=["88_Unforgiving_Devices_3.2","44_DD_VibeToggle_1.3.0","186_UD_PetSuit_Anim_Fix_1.0.0"];
        string[] known=[main,"UnforgivingDevices - DD Patch.esp","UnforgivingDevices - Security Overhaul Patch.esp","DDVibeToggle.esp",UD,"UDPetSuitAnimFix.esp"];
        var excluded=known.Where(active.Contains).ToHashSet(CI);
        var owners=folders.Where(n=>mods.Contains("+"+n,CI)).ToArray();
        if(!legacy.TryGetValue(library,out var src)||src.Count!=1||!CI.Equals(src[0],folders[0])||dlls.ContainsKey(library)
            ||!owners.Contains(folders[0],CI)||!active.Contains(DC)
            ||Items.Any(x=>x.Level is "Blocker" or "Patch")
            ||excluded.Any(x=>!plugins.Contains("*"+x,CI)||!providers.TryGetValue(x,out var v)||v.Count!=1||
                !CI.Equals(v[0],CI.Equals(x,UD)?"124a_Devious_Curses_Base":CI.Equals(x,"DDVibeToggle.esp")?folders[1]:CI.Equals(x,"UDPetSuitAnimFix.esp")?folders[2]:folders[0]))
            ||providers.Any(x=>active.Contains(x.Key)&&!excluded.Contains(x.Key)&&x.Value.Intersect(owners,CI).Any())
            ||masters.Any(x=>!excluded.Contains(x.Key)&&x.Value.Any(excluded.Contains))
            ||dlls.Concat(legacy).Any(x=>!CI.Equals(x.Key,library)&&x.Value.Intersect(owners,CI).Any())){
            Block(library,"Die Anbieter oder Abhängigkeiten weichen vom geprüften Testfall ab.","UD und alle abhängigen Plugins manuell im Testprofil prüfen.");
            return;
        }
        foreach(var folder in owners){
            mods[mods.FindIndex(x=>CI.Equals(x,"+"+folder))]="-"+folder;
            Add("Patch",folder,"UD-Starttest ohne diesen Mod.","Nur im Testprofil abschalten. Keine bestehenden Spielstände laden.");
        }
        foreach(var file in excluded){
            plugins[plugins.FindIndex(x=>CI.Equals(x,"*"+file))]=file;
            Add("Patch",file,"Plugin für den UD-Starttest deaktivieren.","Die Devious-Curses-Basis bleibt aktiv.");
        }
    }
    record Folder(string PathName,bool Enabled,string[] Files,string[] Dll,string[] Old);
    void Index(string game)
    {
        var root=Path.Combine(Root,"mods");
        var dirs=Directory.GetDirectories(root).ToDictionary(Leaf,CI);
        var selected=mods.Where(x=>x.StartsWith('+')).Select(x=>Safe(x[1..])).ToList();
        ModCount=selected.Count(n=>!n.EndsWith("_separator",StringComparison.OrdinalIgnoreCase));
        var inputs=new List<(string folder,bool on)>{(Path.Combine(Root,"overwrite"),true)};
        foreach(var name in selected) {
            if(dirs.Remove(name,out var path))inputs.Add((path,true));
            else if(!name.EndsWith("_separator"))Add("Hinweis",name,"Aktiver Mod-Ordner fehlt.","Installation in MO2 kontrollieren.");
        }
        inputs.Add((Path.Combine(game,"Data"),true));
        inputs.AddRange(dirs.Values.Select(x=>(x,false)));
        var found=new Folder[inputs.Count];
        Parallel.For(0,inputs.Count,new ParallelOptions{MaxDegreeOfParallelism=6},i=>{
            var (folder,on)=inputs[i];
            var skse=Path.Combine(folder,"SKSE","Plugins");
            static string[] Dlls(string d)=>Directory.Exists(d)?Directory.GetFiles(d,"*.dll").Select(Leaf).ToArray():[];
            found[i]=new(folder,on,Directory.Exists(folder)?Directory.GetFiles(folder).Where(Plugin).ToArray():[],on?Dlls(skse):[],on?Dlls(Path.Combine(skse,"Legacy")):[]);
        });
        if(found.Any(f=>f.Enabled&&f.Dll.Contains("OSLAroused.dll",CI))){
            var script=found.Where(f=>f.Enabled).Select(f=>Path.Combine(f.PathName,"Scripts","slaFrameworkScr.pex")).FirstOrDefault(File.Exists);
            InspectOsl(found.Where(f=>f.Enabled).SelectMany(f=>f.Files).FirstOrDefault(p=>CI.Equals(Leaf(p),"SexLabAroused.esm")),script);
        }
        foreach(var f in found){
            var id=Leaf(f.PathName);
            foreach(var path in f.Files){
                Register(f.Enabled?providers:disabled,Leaf(path),id);
                if(f.Enabled)paths.TryAdd(Leaf(path),path);
            }
            if(!f.Enabled)continue;
            foreach(var dll in f.Dll)Register(dlls,dll,id);
            foreach(var dll in f.Old)Register(legacy,dll,id);
            if(f.PathName!=inputs[0].folder&&Directory.GetParent(f.PathName)?.FullName==root) versions.Inspect(f.PathName,f.Dll,Items);
        }
    }
    void InspectOsl(string? esm,string? script)
    {
        const string file="slaFrameworkScr.pex";
        static string Hash(string path){
            using var input=File.OpenRead(path);
            return Convert.ToHexString(System.Security.Cryptography.SHA256.HashData(input));
        }
        var action=Vortex?"In Vortex bei den Dateikonflikten für Scripts\\slaFrameworkScr.pex die passende OSL-Version wählen und neu bereitstellen.":"In einer Profilkopie nur Scripts\\slaFrameworkScr.pex aus der passenden OSL-Version mit höherer Priorität bereitstellen. Originale behalten.";
        if(!File.Exists(esm)||!File.Exists(script)){
            Add("Hinweis",file,"OSL aktiv. ESM oder loses Skript fehlt. Auch Archive prüfen.",action);
            return;
        }
        if(Hash(esm)!="40A7714D148AB4C5D01A81FA4F1194699BE4A8143E691AAB650D4503C408DF03")return;
        if(Hash(script)=="24C51294B1212F4519AB297D42C64E6212774DA26779EE55B07DF202FF21E223")
            Add("Blocker",file,"Bekannter OSL-Konflikt mit dem Animus-Skript. "+(Vortex?"Bereitgestellt in Data.":"Vorrang bei "+Leaf(Path.GetDirectoryName(Path.GetDirectoryName(script))!)),action);
    }
    internal const string Ddr="DynamicDialogueReplacer.dll";
    internal static void CheckBinding(List<Finding> items,bool binding,bool native,bool legacy,bool vortex)
    {
        if(!binding||native)return;
        var reason=legacy?"Nur im Legacy-Ordner gefunden.":"Im regulären SKSE-Ordner nicht gefunden.";
        var step=vortex?"In Vortex aktivieren und neu bereitstellen.":"In MO2 im Testprofil aktivieren.";
        items.Add(new("Hinweis","[Nexus 135618] Binding · Dynamic Dialogue Replacer",
            $"Binding 0.5.16 prüft SKSE\\Plugins\\{Ddr} beim Spielstart. {reason} Binding kann eine Fehlermeldung anzeigen.",
            $"DDR für die installierte Skyrim-Version prüfen. {step} Keine zweite DLL parallel laden. Nach dem Neustart das SKSE-Protokoll prüfen."));
    }
    void Rules()
    {
        CheckBinding(Items,active.Contains("BindingUpdated.esm"),dlls.ContainsKey(Ddr),legacy.ContainsKey(Ddr),false);
        Recommendations.Inspect(Items,dlls);
        foreach(var pair in dlls.Where(p=>p.Value.Count>1))Add("Hinweis",pair.Key,"Mehrere DLL-Anbieter. Vorrang in MO2: "+string.Join(" → ",pair.Value),"Version und Priorität vergleichen. Keine DLL automatisch löschen.");
        foreach(var pair in legacy){
            if(dlls.ContainsKey(pair.Key))Block(pair.Key,"Native und Legacy-Kopie gefunden.","Doppelladung ausschließen. Nur eine passende Variante verwenden.");
            else if(!dlls.ContainsKey("SKSE-Bridge.dll"))Add("Hinweis",pair.Key,"Legacy-Ordner ohne aktive SKSE-Bridge.","Bridge und Runtime prüfen.");
            else Add("Info",pair.Key,"Legacy über "+string.Join(", ",pair.Value),"Erfolg im SKSE-Bridge-Log prüfen. Keine pauschale Verschiebung.");
        }
        if(dlls.TryGetValue(Light,out var sources)&&dlls.TryGetValue("CommunityShaders.dll",out var shaders)&&shaders[0].Contains("Open Shaders",StringComparison.OrdinalIgnoreCase)){
            var id=sources[0];
            int i=mods.FindIndex(x=>CI.Equals(x,"+"+id));
            if(i>=0&&sources.Count==1&&OnlyLight(Path.Combine(Root,"mods",id))){
                mods[i]="-"+id;
                Add("Patch",Light,"Open Shaders meldet einen Konflikt mit Light Limit Fix.","Nur im Profil deaktivieren: "+id);
            }else Block(Light,"Open Shaders beansprucht dieselben Lichtfunktionen.","Nur die alte Flicker-Fix-DLL in MO2 prüfen.");
        }
        if(dlls.ContainsKey("DeviousCurses.dll")&&!active.Contains(DC)){
            if(!providers.ContainsKey(DC)){
                if(!RecoverBase())Missing(DC,"DeviousCurses.dll");
            }
            else PlanDC();
        }
    }
    bool RecoverBase(){
        const string folder="124a_Devious_Curses_Base", anchor="UnforgivingDevices.esp";
        var source=dlls["DeviousCurses.dll"];
        if(source.Count!=1||!source[0].StartsWith("124_DCurses_External_Events_",StringComparison.OrdinalIgnoreCase)
            ||!active.Contains(anchor)||active.Contains(UD)||providers.ContainsKey(UD)
            ||!disabled.TryGetValue(DC,out var bases)||bases.Count!=1||!CI.Equals(bases[0],folder))return false;
        var dir=Path.Combine(Root,"mods",folder);
        if((File.GetAttributes(dir)&FileAttributes.ReparsePoint)!=0)return false;
        string[] pair=[DC,UD];
        if(!Directory.GetFiles(dir).Where(Plugin).Select(Leaf).ToHashSet(CI).SetEquals(pair))return false;
        var extras=Directory.GetFiles(dir,"*.dll",new EnumerationOptions{RecurseSubdirectories=true,AttributesToSkip=0,IgnoreInaccessible=false,MaxRecursionDepth=4});
        if(extras.Length!=1||!CI.Equals(extras[0],Path.Combine(dir,"SKSE","Plugins","DeviousCurses.dll")))return false;
        var lines=new[]{plugins,order};
        if(lines.Any(list=>!list.Any(x=>CI.Equals(x.TrimStart('*'),anchor))))return false;
        int winner=mods.FindIndex(x=>CI.Equals(x,"+"+source[0]));
        if(winner<0)return false;
        foreach(var file in pair){
            var path=Path.Combine(dir,file);
            masters[file]=PluginHeader.Masters(path);
            providers[file]=[folder];
            paths[file]=path;
            active.Add(file);
        }
        mods.RemoveAll(x=>CI.Equals(x,"-"+folder));
        mods.Insert(mods.FindIndex(x=>CI.Equals(x,"+"+source[0]))+1,"+"+folder);
        foreach(var list in lines){
            list.RemoveAll(x=>pair.Contains(x.TrimStart('*'),CI));
            list.InsertRange(list.FindIndex(x=>CI.Equals(x.TrimStart('*'),anchor))+1,pair.Select(x=>(list==plugins?"*":"")+x));
        }
        Add("Patch",folder,"Basis mit Skripten und Ressourcen aktivieren. DLL-Vorrang bleibt bei "+source[0]+".","Devious Curses.esp und Devious Curses UD.esp nach UnforgivingDevices.esp aktivieren.");
        return true;
    }
    static bool OnlyLight(string dir)
    {
        if((File.GetAttributes(dir)&FileAttributes.ReparsePoint)!=0)return false;
        var files=new HashSet<string>(CI){"meta.ini",@"SKSE\Plugins\"+Light,@"SKSE\Plugins\NativeMeshLightFlickerFix.ini"};
        var dirs=new HashSet<string>(CI){"SKSE",@"SKSE\Plugins"};
        foreach(var entry in Directory.EnumerateFileSystemEntries(dir,"*",new EnumerationOptions{RecurseSubdirectories=true,IgnoreInaccessible=false,AttributesToSkip=0,MaxRecursionDepth=3})){
            var attr=File.GetAttributes(entry);
            if((attr&FileAttributes.ReparsePoint)!=0||!((attr&FileAttributes.Directory)!=0?dirs:files).Contains(Path.GetRelativePath(dir,entry)))return false;
        }
        return true;
    }
    void PlanDC()
    {
        var required=PluginHeader.Masters(paths[DC]);
        if(required.Any(m=>!active.Contains(m)||!paths.ContainsKey(m))){
            foreach(var m in required.Where(m=>!active.Contains(m)||!paths.ContainsKey(m)))Missing(m,DC);
            return;
        }
        if(providers[DC].Count!=1){Block(DC,"Mehrere Anbieter.","Basisversion auswählen.");return;}
        foreach(var list in new[]{plugins,order}){
            list.RemoveAll(x=>CI.Equals(x.TrimStart('*'),DC));
            int i=list.FindIndex(x=>CI.Equals(x.TrimStart('*'),UD));
            if(i<0){i=list.Count;while(i>0&&list[i-1]=="")i--;}
            if(list.Skip(i).Any(x=>required.Contains(x.TrimStart('*'),CI))){Block(DC,"Reihenfolge der Abhängigkeiten unklar.","Master vor UD in MO2 einsortieren.");return;}
            list.Insert(i,(list==plugins?"*":"")+DC);
        }
        active.Add(DC);
        masters[DC]=required;
        Add("Patch",DC,"Die aktive DeviousCurses.dll benötigt das Basis-Plugin.","Devious Curses.esp in plugins.txt und loadorder.txt aktivieren, vor einem vorhandenen UD-Patch.");
    }
    void Missing(string file,string owner)
    {
        var hint=disabled.TryGetValue(file,out var folders)?"In MO2 verfügbar: "+string.Join(", ",folders):providers.ContainsKey(file)?"In MO2 deaktiviert. Anbieter: "+string.Join(", ",providers[file]):"Kein lokaler Anbieter erkannt. Passende Mod installieren oder abhängigen Patch im separaten Testprofil deaktivieren.";
        Block(file,"Benötigt von "+owner,hint);
    }
    void Dependencies()
    {
        int first=Items.Count;
        var pos=new Dictionary<string,int>(CI);
        for(int i=0;i<order.Count;i++)pos.TryAdd(order[i],i);
        var enabled=plugins.Where(x=>x.StartsWith('*')).Select(x=>x[1..]).Where(x=>!implicitFiles.Contains(x)).ToArray();
        if(!enabled.SequenceEqual(order.Where(x=>active.Contains(x)&&!implicitFiles.Contains(x)),CI))
            Block("Profilreihenfolge","Die aktiven Plugins in plugins.txt und loadorder.txt stimmen nicht überein.","Listen im gleichen MO2-Profil neu erzeugen und erneut scannen.");
        var bad=new HashSet<string>(CI);
        foreach(var f in active){
            if(!paths.ContainsKey(f)){Missing(f,"aktives Profil");bad.Add(f);continue;}
            if(!masters.TryGetValue(f,out var deps)){bad.Add(f);continue;}
            foreach(var m in deps){
                if(!active.Contains(m)||!paths.ContainsKey(m)){Missing(m,f);bad.Add(f);}
                else if(pos.TryGetValue(m,out int a)&&pos.TryGetValue(f,out int b)&&a>=b)Block(f,"Master steht nicht davor: "+m,"In MO2 Master vor abhängiges Plugin setzen und LOOT prüfen.");
            }
        }
        bool more;
        do{
            more=false;
            foreach(var pair in masters){
                if(bad.Contains(pair.Key))continue;
                var cause=pair.Value.FirstOrDefault(bad.Contains);
                if(cause==null)continue;
                bad.Add(pair.Key);more=true;
                Block(pair.Key,"Indirekte Abhängigkeit defekt: "+cause,"Zuerst die fehlenden Master dieser Kette beheben.");
            }
        }while(more);
        if(!rescue||bad.Count==0)return;
        if(bad.Count>128||bad.Any(f=>implicitFiles.Contains(f)||CI.Equals(f,DC)||CI.Equals(f,UD)
            ||!plugins.Any(x=>CI.Equals(x,"*"+f))||!masters.ContainsKey(f)
            ||!providers.TryGetValue(f,out var owners)||owners.Any(o=>dlls.Values.Concat(legacy.Values).Any(v=>v.Contains(o,CI))))){
            Add("Hinweis","Testplan gesperrt","Zu viele Einträge, unlesbare Dateien, Spielinhalte oder DLL-abhängige Mods betroffen.","Fehlende Abhängigkeiten installieren. Keine automatische Deaktivierung.");
            return;
        }
        for(int i=first;i<Items.Count;i++)
            if(Items[i].Detail.StartsWith("Benötigt von ")||Items[i].Detail.StartsWith("Indirekte Abhängigkeit")) Items[i]=Items[i] with {Level="Hinweis"};
        foreach(var name in bad.OrderBy(x=>x,CI)){
            int idx=plugins.FindIndex(x=>CI.Equals(x,"*"+name));
            plugins[idx]=plugins[idx][1..];
            Add("Patch",name,"Testplan wegen fehlender Master. Keine bestehenden Spielstände laden.","Nur in plugins.txt deaktivieren. Dateien und Ladereihenfolge bleiben erhalten.");
        }
    }
    void Verify()
    {
        if(ini!=ReadIni(Root)||before.Any(x=>!File.ReadAllBytes(Path.Combine(Profile,x.Key)).SequenceEqual(x.Value)))throw new IOException("Profil wurde geändert. Erneut scannen.");
    }
    public string Apply()
    {
        if(!CanApply)throw new IOException("Erst Blocker beheben und MO2 sowie Skyrim schließen.");
        Verify();
        var fresh=Run(Root,rescue);
        if(!fresh.CanApply||!CI.Equals(fresh.Profile,Profile)||after.Any(x=>!x.Value.SequenceEqual(fresh.after[x.Key])))throw new IOException("Patchplan hat sich geändert.");
        Verify();
        return ProfileStore.Apply(Profile,before,after);
    }
    public void Restore(string backup){
        if(Vortex)throw new IOException("Vortex verwaltet die Wiederherstellung.");
        if(Busy)throw new IOException("MO2 und Skyrim schließen.");
        Verify();
        ProfileStore.Restore(Profile,backup);
    }
    public void Launch(){
        if(Vortex){
            if(!CanLaunch||!Deployed(Root,Profile).CanLaunch)throw new IOException("Vortex-Profil erneut prüfen.");
            var loader=new ProcessStartInfo(Path.Combine(Root,"skse64_loader.exe")){WorkingDirectory=Root,UseShellExecute=false};
            loader.Environment.Remove("NEXUS_API_KEY");
            if(Process.Start(loader)==null)throw new IOException("SKSE konnte nicht gestartet werden.");
            WaitForGame();
            return;
        }
        Verify();
        if(!CanLaunch)throw new IOException("Start nicht bereit. Profil, Blocker und laufende Prozesse prüfen.");
        var start=new ProcessStartInfo(Path.Combine(Root,"ModOrganizer.exe")){WorkingDirectory=Root,UseShellExecute=false};
        start.Environment.Remove("NEXUS_API_KEY");
        var managers=Process.GetProcessesByName("ModOrganizer");
        if(managers.Length>1||managers.Any(p=>!CI.Equals(p.MainModule?.FileName,start.FileName)))
            throw new IOException("Andere MO2-Instanz geöffnet. Vor dem Start schließen.");
        using var manager=managers.SingleOrDefault()??Process.Start(start)??throw new IOException("MO2 konnte nicht gestartet werden.");
        int ready=0;
        for(int i=0;i<120&&ready<5;i++){
            Thread.Sleep(1000);
            manager.Refresh();
            if(manager.HasExited)throw new IOException("MO2 wurde beendet.");
            ready=manager.Responding&&manager.MainWindowTitle.Contains("Mod Organizer",StringComparison.OrdinalIgnoreCase)?ready+1:0;
        }
        if(ready<5)throw new IOException("MO2-Fenster nicht bereit. Bitte Profil in MO2 prüfen.");
        var check=Run(Root);
        if(!CI.Equals(check.Profile,Profile)||!check.CanLaunch)throw new IOException("Profil erneut prüfen.");
        check.Verify();
        start.Arguments="moshortcut://:skse64_loader";
        if(Process.Start(start)==null)throw new IOException("MO2 konnte nicht gestartet werden.");
        WaitForGame();
    }
    static void WaitForGame(){
        for(int i=0;i<120;i++){
            Thread.Sleep(1000);
            if(Running("SkyrimSE"))return;
        }
        throw new IOException("Kein Skyrim-Prozess nach 120 Sekunden. SKSE und Modmanager auf Rückfragen prüfen.");
    }
#if PRIVATE_ONLINE
    public void CheckUpdates(){
        var next=new List<Finding>();
        var verified=new HashSet<string>();
        versions.Online(next,Items.Where(i=>i.Group=="Update").Select(i=>i.Subject).ToHashSet(),verified);
        Items.RemoveAll(x=>x.Subject=="Nexus"||x.Detail.StartsWith("Nexus ")||verified.Contains(x.Subject)&&x.Group is "Update" or "Vergleich");
        Items.InsertRange(0,next.Distinct());
    }
#endif
    public string Report()=> $"Ultimate Easy Patch   |   {DateTime.Now:g}   |   {(Vortex?"Vortex · Data":ModCount+" Mods")}   |   {PluginCount} Plugins\r\n"+string.Join("\r\n",Items.Select(x=>$"{x.Level}   {x.Subject}\r\n{x.Detail}\r\n{x.Action}\r\n"));
    internal Dictionary<string,byte[]> Planned=>after;
}
