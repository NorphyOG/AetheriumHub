using System.Text;
namespace EasyPatch;
static class Program
{
    [STAThread]
    static int Main(string[] args)
    {
        ApplicationConfiguration.Initialize();
        try {
            if(args is ["--ui-test",var root,var destination]){
                using var window=new PatchWindow("");
                window.ShowInTaskbar=false;
                window.StartPosition=FormStartPosition.Manual;
                window.Location=new Point(-16000,-16000);
                Exception? failure=null;
                window.Shown+=async (_,_)=>{
                    try{await window.CheckFilters(root,destination);}
                    catch(Exception error){failure=error;}
                    finally{window.Close();}
                };
                Application.Run(window);
                if(failure!=null)throw failure;
                return 0;
            }
            if(args is ["--test",var log]){
                var temp=Directory.CreateTempSubdirectory("EasyPatch-").FullName;
                PluginHeader.SelfTest(temp);
                ProfileStore.SelfTest(temp);
                LogRules.SelfTest(temp);
                Versions.SelfTest(temp);
                Recommendations.SelfTest(temp);
                VortexScan.SelfTest(temp);
                VortexCatalog.SelfTest(temp);
                Test(temp);
                File.WriteAllText(log,"PASS TES4 + ProfileStore + LogRules + Versions + Recommendations + Scan + repair + rollback + Vortex");
                return 0;
            }
            if(args is ["--vortex",var game,var list,var report]){
                using var writer=new StreamWriter(new FileStream(report,FileMode.CreateNew,FileAccess.Write));
                try{writer.Write(Scan.Deployed(game,list).Report());return 0;}
                catch(Exception error){writer.Write(error.Message);return 1;}
            }
            if(args is ["--scan" or "--preview",var dir,var output]){
                string text=Scan.Run(dir,args[0]=="--preview").Report();
                using var writer=new StreamWriter(new FileStream(output,FileMode.CreateNew,FileAccess.Write));
                writer.Write(text);
                return 0;
            }
            Application.Run(new PatchWindow(args.FirstOrDefault()??""));
            return 0;
        }catch(Exception e){
            if(args is ["--ui-test",_,_])File.WriteAllText(Path.Combine(args.Last(),"ui-error.txt"),e.ToString());
            else if(args is ["--scan" or "--preview",_,_] or ["--test",_] or ["--vortex",_,_,_]){
                try{using var writer=new StreamWriter(new FileStream(args.Last(),FileMode.CreateNew,FileAccess.Write));writer.Write(e.ToString());}
                catch(IOException){}
                catch(UnauthorizedAccessException){}
            }
            else MessageBox.Show(e.Message,"Ultimate Easy Patch");
            return 1;
        }
    }
    static void Test(string temp)
    {
        string root=Directory.CreateDirectory(Path.Combine(temp,"MO2")).FullName;
        string profile=Directory.CreateDirectory(Path.Combine(root,"profiles","Sample")).FullName;
        string game=Directory.CreateDirectory(Path.Combine(root,"Game Root","Data")).FullName;
        string Folder(string name)=>Directory.CreateDirectory(Path.Combine(root,"mods",name)).FullName;
        void Dll(string folder,string name)=>File.WriteAllText(Path.Combine(Directory.CreateDirectory(Path.Combine(Folder(folder),"SKSE","Plugins")).FullName,name),"");
        void Esp(string file,params string[] deps){
            using var ms=new MemoryStream();
            using var w=new BinaryWriter(ms);
            w.Write("HEDR"u8);w.Write((ushort)12);w.Write(1.71f);w.Write(0);w.Write(2048);
            foreach(var m in deps){
                w.Write("MAST"u8);w.Write((ushort)(m.Length+1));w.Write(Encoding.ASCII.GetBytes(m));w.Write((byte)0);
                w.Write("DATA"u8);w.Write((ushort)8);w.Write(0L);
            }
            using var dest=new BinaryWriter(File.Create(file));
            dest.Write("TES4"u8);dest.Write((int)ms.Length);dest.Write(new byte[16]);dest.Write(ms.ToArray());
        }
        File.WriteAllText(Path.Combine(root,"ModOrganizer.ini"),"selected_profile=@ByteArray(Sample)");
        File.WriteAllText(Path.Combine(profile,"modlist.txt"),"+External\r\n+Base\r\n+Open Shaders\r\n+Old\r\n-Optional\r\n");
        File.WriteAllText(Path.Combine(profile,"plugins.txt"),"Devious Curses.esp\r\n*Devious Curses UD.esp\r\n");
        File.WriteAllText(Path.Combine(profile,"loadorder.txt"),"Devious Curses UD.esp\r\nDevious Curses.esp\r\n");
        foreach(var n in new[]{"Skyrim","Update","Dawnguard","HearthFires","Dragonborn"})Esp(Path.Combine(game,n+".esm"));
        Dll("External","DeviousCurses.dll");Dll("Open Shaders","CommunityShaders.dll");Dll("Old","NativeMeshLightFlickerFix.dll");
        Esp(Path.Combine(Folder("Base"),"Devious Curses.esp"),"Skyrim.esm");
        Esp(Path.Combine(Folder("Base"),"Devious Curses UD.esp"),"Devious Curses.esp");
        Dll("Base","OSLAroused.dll");
        if(!Scan.Fixture(root).Items.Any(i=>i.Subject=="slaFrameworkScr.pex"))throw new Exception("OSL missing");
        File.Delete(Path.Combine(Folder("Base"),"SKSE","Plugins","OSLAroused.dll"));
        var pluginList=Path.Combine(profile,"plugins.txt");
        var original=File.ReadAllBytes(pluginList);
        Esp(Path.Combine(Folder("Base"),"BindingUpdated.esm"),"Skyrim.esm");
        File.AppendAllText(pluginList,"*BindingUpdated.esm\r\n");
        bool MissingDdr()=>Scan.Fixture(root).Items.Any(i=>i.Subject.StartsWith("[Nexus 135618]"));
        if(!MissingDdr())throw new Exception("MO2 DDR missing");
        Dll("Base",Scan.Ddr);
        if(MissingDdr())throw new Exception("MO2 DDR present");
        File.Delete(Path.Combine(Folder("Base"),"SKSE","Plugins",Scan.Ddr));
        File.Delete(Path.Combine(Folder("Base"),"BindingUpdated.esm"));
        File.WriteAllBytes(pluginList,original);
        var plan=Scan.Fixture(root);
        if(plan.Items.Count(i=>i.Level=="Patch")!=2||plan.Items.Any(i=>i.Level=="Blocker"))throw new Exception(plan.Report());
        var backup=ProfileStore.Apply(profile,plan.Planned.Keys.ToDictionary(k=>k,k=>File.ReadAllBytes(Path.Combine(profile,k))),plan.Planned);
        var clean=Scan.Fixture(root);
        if(clean.Items.Any(i=>i.Level is "Patch" or "Blocker"))throw new Exception(clean.Report());
        ProfileStore.Restore(profile,backup);
        File.WriteAllText(Path.Combine(profile,"plugins.txt"),"*Devious Curses.esp\n*Devious Curses UD.esp\n");
        if(!Scan.Fixture(root).Items.Any(i=>i.Subject=="Profilreihenfolge"))throw new Exception("order");
        File.WriteAllText(Path.Combine(profile,"plugins.txt"),"Devious Curses.esp\r\n*Devious Curses UD.esp\r\n");
        Esp(Path.Combine(Folder("Optional"),"Gone.esm"));
        Esp(Path.Combine(Folder("Base"),"Devious Curses.esp"),"Gone.esm");
        var issue=Scan.Fixture(root);
        if(!issue.Items.Any(i=>i.Subject=="Gone.esm"&&i.Action.Contains("Optional")))throw new Exception(issue.Report());
        File.WriteAllText(Path.Combine(profile,"plugins.txt"),"*Feature.esp\n*Dependent.esp\n");
        File.WriteAllText(Path.Combine(profile,"loadorder.txt"),"Feature.esp\nDependent.esp\n");
        File.WriteAllText(Path.Combine(profile,"modlist.txt"),"+Base\n-Optional\n");
        Esp(Path.Combine(Folder("Base"),"Feature.esp"),"Gone.esm");
        Esp(Path.Combine(Folder("Base"),"Dependent.esp"),"Feature.esp");
        var plain=Scan.Fixture(root);
        var rescue=Scan.Fixture(root,true);
        if(plain.Items.Count(x=>x.Level=="Blocker")!=2||rescue.Items.Count(x=>x.Level=="Patch")!=2||rescue.Items.Any(x=>x.Level=="Blocker")||Encoding.UTF8.GetString(rescue.Planned["plugins.txt"]).Contains('*'))throw new Exception(rescue.Report());
        Dll("Base","Sample.dll");
        if(!Scan.Fixture(root,true).Items.Any(x=>x.Level=="Blocker"))throw new Exception("DLL guard");
        const string host="124_DCurses_External_Events_0.13.1",baseName="124a_Devious_Curses_Base";
        Dll(host,"DeviousCurses.dll");Dll(baseName,"DeviousCurses.dll");
        Esp(Path.Combine(Folder(host),"UnforgivingDevices.esp"),"Skyrim.esm");
        Esp(Path.Combine(Folder(baseName),"Devious Curses.esp"),"Skyrim.esm");
        Esp(Path.Combine(Folder(baseName),"Devious Curses UD.esp"),"Devious Curses.esp","UnforgivingDevices.esp");
        Directory.Move(Folder("Base"),Path.Combine(root,"Stored"));
        File.WriteAllText(Path.Combine(profile,"plugins.txt"),"*UnforgivingDevices.esp\n");
        File.WriteAllText(Path.Combine(profile,"loadorder.txt"),"UnforgivingDevices.esp\n");
        File.WriteAllText(Path.Combine(profile,"modlist.txt"),"+"+host+"\n");
        var dc=Scan.Fixture(root);
        if(!dc.Items.Any(x=>x.Level=="Patch"&&x.Subject==baseName)||dc.Items.Any(x=>x.Level=="Blocker")||
            Encoding.UTF8.GetString(dc.Planned["modlist.txt"])!="+"+host+"\n+"+baseName+"\n")throw new Exception(dc.Report());
        Dll(baseName,"Unexpected.dll");
        if(!Scan.Fixture(root).Items.Any(x=>x.Level=="Blocker"))throw new Exception("Unexpected DLL");
        const string mod="88_Unforgiving_Devices_3.2";
        string logs=Directory.CreateDirectory(Path.Combine(temp,"UDLogs")).FullName;
        var when=DateTime.Now.AddSeconds(-5);
        File.WriteAllText(Path.Combine(logs,$"crash-{when:yyyy-MM-dd-HH-mm-ss}.log"),$"CRASH TIME: {when:yyyy-MM-dd HH:mm:ss}\nCrashLoggerSSE v1\nUnhandled exception \"EXCEPTION_ACCESS_VIOLATION\" at 0x1234 UDNative.dll+01CD749 GetObjectHandlePolicy");
        Esp(Path.Combine(Folder(mod),"UnforgivingDevices.esp"),"Skyrim.esm");
        File.WriteAllText(Path.Combine(Directory.CreateDirectory(Path.Combine(Folder(mod),"SKSE","Plugins","Legacy")).FullName,"UDNative.dll"),"");
        File.WriteAllText(Path.Combine(profile,"modlist.txt"),"+"+mod+"\n+"+baseName+"\n");
        File.WriteAllText(Path.Combine(profile,"plugins.txt"),"*UnforgivingDevices.esp\n*Devious Curses.esp\n*Devious Curses UD.esp\n");
        File.WriteAllText(Path.Combine(profile,"loadorder.txt"),"UnforgivingDevices.esp\nDevious Curses.esp\nDevious Curses UD.esp\n");
        if(!Scan.Fixture(root,true,logs).Items.Any(i=>i.Level=="Blocker"&&i.Subject=="UDNative.dll"))throw new Exception("UD profile guard");
        profile=Directory.CreateDirectory(Path.Combine(root,"profiles","Sample-UD-Test")).FullName;
        foreach(string file in new[]{"modlist.txt","loadorder.txt","plugins.txt"})File.Copy(Path.Combine(root,"profiles","Sample",file),Path.Combine(profile,file));
        File.WriteAllText(Path.Combine(root,"ModOrganizer.ini"),"selected_profile=@ByteArray(Sample-UD-Test)");
        File.WriteAllText(Path.Combine(profile,"settings.ini"),"[General]\nLocalSaves=false\n[Other]\nLocalSaves=true\n");
        if(!Scan.Fixture(root,true,logs).Items.Any(i=>i.Level=="Blocker"&&i.Subject=="UDNative.dll"))throw new Exception("UD save guard");
        File.WriteAllText(Path.Combine(profile,"settings.ini"),"[General]\nLocalSaves=true\n");
        var isolation=Scan.Fixture(root,true,logs);
        if(isolation.Items.Count(i=>i.Level=="Patch")!=3||Encoding.UTF8.GetString(isolation.Planned["plugins.txt"])!="UnforgivingDevices.esp\n*Devious Curses.esp\nDevious Curses UD.esp\n")throw new Exception(isolation.Report());
        Esp(Path.Combine(Folder(baseName),"Other.esp"),"UnforgivingDevices.esp");
        File.AppendAllText(Path.Combine(profile,"plugins.txt"),"*Other.esp\n");
        File.AppendAllText(Path.Combine(profile,"loadorder.txt"),"Other.esp\n");
        if(!Scan.Fixture(root,true,logs).Items.Any(i=>i.Level=="Blocker"&&i.Subject=="UDNative.dll"))throw new Exception("UD dependencies");
    }
}
