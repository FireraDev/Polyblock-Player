static class Program {
    [STAThread]
    static int Main(string[] args){
        ApplicationConfiguration.Initialize();
        if(args is ["--self-test"]){
            Directory.SetCurrentDirectory(AppContext.BaseDirectory);
            var arena=Place.Load("TeamArena.bplace");
            if(arena.Scripts.Any(s=>s.ServerOnly)||!arena.Tools.Any(t=>t.Sword))return 1;
            if(!System.Runtime.InteropServices.NativeLibrary.TryLoad(Path.GetFullPath("PolyView.dll"),out var dll))return 2;
            try{
                foreach(var method in new[]{"DrawPlayer","NetReceive","SetLand","StartPlay","StepPlay","ArenaInput"})
                    if(!System.Runtime.InteropServices.NativeLibrary.TryGetExport(dll,method,out _))return 3;
                foreach(var method in new[]{"NetTick","CaptureArena","SimulateArena","DrawStudio","CheckScript","RoomExchange"})
                    if(System.Runtime.InteropServices.NativeLibrary.TryGetExport(dll,method,out _))return 4;
            }finally{System.Runtime.InteropServices.NativeLibrary.Free(dll);}
            return 0;
        }
        if(args.Length==2&&args[0] is "--portal" or "--portal-check"){
            Directory.SetCurrentDirectory(AppContext.BaseDirectory);
            return Room.Portal(args[1],args[0]=="--portal-check");
        }
        MessageBox.Show("Select a game and press Play on the Polyblock website.","Polyblock Player");
        return 0;
    }
}
