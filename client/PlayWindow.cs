using System.Runtime.InteropServices;
using System.Diagnostics;
using System.Text;
using V=System.Numerics.Vector3;

static class Runtime {
    const string DLL="PolyView.dll";
    [DllImport(DLL)] static extern IntPtr StartPlay([MarshalAs(UnmanagedType.LPUTF8Str)]string setup);
    [DllImport(DLL)] static extern IntPtr RunScript([MarshalAs(UnmanagedType.LPUTF8Str)]string name,[MarshalAs(UnmanagedType.LPUTF8Str)]string source,int index);
    [DllImport(DLL)] static extern IntPtr StepPlay(float yaw,int keys,int ticks,out V feet,float pitch);
    [DllImport(DLL)] static extern IntPtr PlayOutput();
    [DllImport(DLL)] public static extern int PlayHud(int kind=0,int x=0,int y=0);
    [DllImport(DLL,EntryPoint="EndPreview")] static extern void EndNative();
    [DllImport(DLL)] public static extern int LandState();
    [DllImport(DLL)] public static extern float SpawnYaw();
    public static bool Active;
    public static void EndPreview(){EndNative();Active=false;}
    [DllImport(DLL)] public static extern int VehicleState(out float heading,out float speed);
    [DllImport(DLL)] public static extern float LookSpeed();
    [DllImport(DLL)] public static extern uint StartedSounds();
    [DllImport(DLL)] public static extern ulong SoundFrames();
    internal static void Probe(string source)=>Check(RunScript("=Probe",source,1));
    public static string Output()=>Marshal.PtrToStringUTF8(PlayOutput());
    static void Check(IntPtr err){if(err!=IntPtr.Zero)throw new Exception(Marshal.PtrToStringUTF8(err));}
    public static V Step(float yaw,int keys,int ticks,float pitch=0){
        Check(StepPlay(yaw,keys,ticks,out V feet,pitch));return feet;
    }
    static string Quote(string s)=>"\""+string.Concat(Encoding.UTF8.GetBytes(s).Select(b=>"\\"+b.ToString("D3")))+"\"";
    static string Vec(V v)=>FormattableString.Invariant($"Vector3.new({v.X:R},{v.Y:R},{v.Z:R})");
    public static string Start(Place place){
        Physics.Start(place.Terrain);
        var sb=new StringBuilder("local t={} local p\n");
        string Key(Guid id)=>id==Guid.Empty?"workspace":id==Place.Server?"game.ServerScriptService":id==Place.Pack?"game.StarterPack":$"t['{id:N}']";
        foreach(var obj in place.Items()){
            string kind=obj switch{Connection joint=>joint.Kind.ToString(),Attachment=>"Attachment",VehicleSeat=>"VehicleSeat",Seat=>"Seat",ToolItem=>"Tool",ProximityPrompt=>"ProximityPrompt",Effect or Sound or ClickDetector=>obj.GetType().Name,Folder {IsModel:true}=>"Model",Folder=>"Folder",ScriptItem=>"Script",Part {SpawnLocation:true}=>"SpawnLocation",_=>"Part"};
            sb.AppendLine($"p=Instance.new('{kind}') {Key(obj.Id)}=p p.Name={Quote(obj.Name)}");
            if(obj is VehicleSeat car)sb.AppendLine(FormattableString.Invariant($"p.PhysicalWheels={(car.PhysicalWheels?"true":"false")} p.DamageEnabled={(car.DamageEnabled?"true":"false")} p.TireGrip={car.TireGrip:R} p.Torque={car.Torque:R} p.MaxSpeed={car.MaxSpeed:R} p.TurnSpeed={car.TurnSpeed:R} p.HeadsUpDisplay={(car.HeadsUpDisplay?"true":"false")}"));
            if(obj is Seat seat)sb.AppendLine($"p.Disabled={(seat.Disabled?"true":"false")}");
            if(obj is ProximityPrompt prompt){
                sb.AppendLine($"p.ActionText={Quote(prompt.ActionText)} p.ObjectText={Quote(prompt.ObjectText)} p.KeyboardKeyCode=Enum.KeyCode.{prompt.KeyboardKeyCode}");
                sb.AppendLine(FormattableString.Invariant($"p.MaxActivationDistance={prompt.MaxActivationDistance:R} p.HoldDuration={prompt.HoldDuration:R}"));
                sb.AppendLine($"p.Enabled={(prompt.Enabled?"true":"false")} p.RequiresLineOfSight={(prompt.RequiresLineOfSight?"true":"false")}");
            }
            if(obj is ToolItem tool){
                if(tool.Sword)sb.AppendLine("p.Sword=true");
                sb.AppendLine($"p.ToolTip={Quote(tool.ToolTip)} p.Enabled={(tool.Enabled?"true":"false")} p.ManualActivationOnly={(tool.ManualActivationOnly?"true":"false")}");
                if(tool.RequiresHandle)sb.AppendLine($"do local h=Instance.new('Part',p) h.Name='Handle' h.Size={Vec(tool.HandleSize)} h.Color={tool.RGB} h.CanCollide=false end");
                else sb.AppendLine("p.RequiresHandle=false");
            }
            if(obj is Attachment a0)sb.AppendLine($"p.Position={Vec(a0.Position)} p.Axis={Vec(a0.Axis)}");
            if(obj is ClickDetector cd)sb.AppendLine(FormattableString.Invariant($"p.CursorIcon='{cd.CursorIcon}' p.MaxActivationDistance={cd.MaxActivationDistance:R}"));
            if(obj is Sound sound){
                sb.AppendLine(FormattableString.Invariant($"p.SoundId='{sound.SoundId}' p.Volume={sound.Volume:R} p.PlaybackSpeed={sound.PlaybackSpeed:R}"));
                if(sound.Looped)sb.AppendLine("p.Looped=true");
                if(sound.Playing)sb.AppendLine("p:Play()");
            }
            if(obj is Effect fx){
                sb.AppendLine($"p.Enabled={(fx.Enabled?"true":"false")} p.Color={fx.RGB}");
                if(fx is LightEffect l)sb.AppendLine(FormattableString.Invariant($"p.Range={l.Range:R} p.Brightness={l.Brightness:R}"));
                if(fx is FaceLight d)sb.AppendLine(FormattableString.Invariant($"p.Angle={d.Angle:R} p.Face=Enum.NormalId.{d.Face}"));
                if(fx is Fire fire)sb.AppendLine(FormattableString.Invariant($"p.Size={fire.Size:R} p.Heat={fire.Heat:R} p.SecondaryColor={fire.SecondaryRGB}"));
                if(fx is Smoke smoke)sb.AppendLine(FormattableString.Invariant($"p.Size={smoke.Size:R} p.RiseVelocity={smoke.RiseVelocity:R} p.Opacity={smoke.Opacity:R}"));
                if(fx is ParticleEmitter a)sb.AppendLine(FormattableString.Invariant($"p.Rate={a.Rate:R} p.Speed={a.Speed:R} p.Lifetime={a.Lifetime:R} p.Size={a.Size:R}"));
            }
            if(obj is Part b){
                if(b.SpawnLocation)sb.AppendLine($"p.SpawnTeam={Quote(b.SpawnTeam)}");
                if(b.Joint!=JointType.None)sb.AppendLine($"p.Joint='{b.Joint}'");
                sb.AppendLine($"p.Anchored={(b.Anchored?"true":"false")} p.Position={Vec(b.Position)} p.Size={Vec(b.Size)} p.Orientation={Vec(b.Orientation)}");
                sb.AppendLine($"p.Color={b.RGB} p.Shape={(int)b.Shape} p.CanCollide={(b.CanCollide?"true":"false")}");
                if(b.Material is Material.Water or Material.Studs)sb.AppendLine($"p.Surface={(int)b.Material}");
                else sb.AppendLine($"p.Material={(int)b.Material}");
            }
        }
        foreach(var obj in place.Items())sb.AppendLine($"{Key(obj.Id)}.Parent={Key(obj.Owner)}");
        foreach(var c in place.Connections){
            sb.AppendLine(FormattableString.Invariant($"p={Key(c.Id)} p.Enabled={(c.Enabled?"true":"false")} p.BreakForce={c.BreakForce:R}"));
            if(c.Attachment0!=Guid.Empty)sb.AppendLine($"p.Attachment0={Key(c.Attachment0)}");
            if(c.Attachment1!=Guid.Empty)sb.AppendLine($"p.Attachment1={Key(c.Attachment1)}");
            if(c.Kind==Mechanism.HingeConstraint)sb.AppendLine(FormattableString.Invariant($"p.AngularVelocity={c.AngularVelocity:R} p.MotorMaxTorque={c.MotorMaxTorque:R}"));
            if(c.Kind==Mechanism.SpringConstraint)sb.AppendLine(FormattableString.Invariant($"p.FreeLength={c.FreeLength:R} p.Damping={c.Damping:R} p.Stiffness={c.Stiffness:R}"));
            if(c.Kind==Mechanism.RopeConstraint)sb.AppendLine(FormattableString.Invariant($"p.Length={c.Length:R}"));
        }
        sb.AppendLine("local scripts={"+string.Join(",",place.Scripts.Select(s=>Key(s.Id)))+"}");
        sb.AppendLine("return function(fn,i) task.spawn(fn,scripts[i]) end");
        Check(StartPlay(sb.ToString()));Active=true;Terrain.Send(place.Terrain);
        var errors=new StringBuilder();
        for(int i=0;i<place.Scripts.Count;i++){
            var s=place.Scripts[i];if(!s.Enabled||s.ServerOnly)continue;
            var error=RunScript("="+s.Name,s.Source,i+1);
            if(error!=IntPtr.Zero)errors.AppendLine(Marshal.PtrToStringUTF8(error));
        }
        Step(0,0,0);
        return errors.ToString()+Output();
    }
}

sealed partial class PlayWindow:Form {
    readonly Viewport view=new(){Dock=DockStyle.Fill};
    readonly RichTextBox log=new(){Dock=DockStyle.Bottom,Height=96,ReadOnly=true,Font=new Font("Consolas",10),BackColor=Color.White,DetectUrls=false};
    readonly System.Windows.Forms.Timer timer=new(){Interval=15};
    readonly Stopwatch watch=new();
    double elapsed;
    int keys,simTicks;
    bool jump,shiftDown;
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr hwnd,int msg,IntPtr key,IntPtr flags);
    protected override bool ProcessCmdKey(ref Message msg,Keys key){
        if(key==Keys.Escape||key==Keys.Enter){
            if((Runtime.PlayHud(3,(int)key)&4)!=0)Close();return true;
        }
        if(key==Keys.Tab){Runtime.PlayHud(3,9);return true;}
        if(key==(Keys.Shift|Keys.F5)){Close();return true;}
        return base.ProcessCmdKey(ref msg,key);
    }
    static int Bit(Keys key)=>key switch{Keys.W=>1,Keys.S=>2,Keys.A=>4,Keys.D=>8,Keys.Space=>16,Keys.C=>128,_=>0};
    void Print(string text){
        if(string.IsNullOrEmpty(text))return;
        if(log.TextLength>32000)log.Clear();
        log.AppendText(text);log.ScrollToCaret();
    }
    public static int PlayPublished(Place scene,bool check){
        if(check)Application.SetUnhandledExceptionMode(UnhandledExceptionMode.ThrowException);
        using var window=new PlayWindow(scene,check);
        if(check)window.Shown+=(s,e)=>window.BeginInvoke(()=>{
            if(!window.timer.Enabled)throw new Exception(window.log.Text);
            var start=Runtime.Step(window.view.Heading,0,4);
            var end=Runtime.Step(window.view.Heading,1,20);
            if((end-start).Length()<1)throw new Exception("No movement");
            using var frame=new Bitmap(window.view.Width,window.view.Height);
            window.view.RefreshScene();window.view.DrawToBitmap(frame,new Rectangle(Point.Empty,frame.Size));
            frame.Save("published-test.png");
            if(Environment.GetEnvironmentVariable("PB_CHECK_HILLS")=="1"){
                if(scene.Terrain==null||scene.Scripts.Count!=0)throw new Exception("Unexpected published scene");
                var crest=Runtime.Step(window.view.Heading,1,60);
                if(crest.Y<=10||Runtime.LandState()!=1)throw new Exception("Missing crest "+crest);
                for(int i=0;i<8;i++)Runtime.Step(window.view.Heading,1,20);
                var lake=Runtime.Step(window.view.Heading,1,7);
                if(Runtime.LandState()!=2||lake.Y>=-2)throw new Exception("Missing lake "+lake);
                window.view.RefreshScene();window.view.DrawToBitmap(frame,new Rectangle(Point.Empty,frame.Size));
                frame.Save("published-lake.png");
                File.WriteAllText("published-hills.log",$"{scene.Parts.Count} parts, crest {crest}, swimming {lake}");
            }
            window.Close();
        });
        try{Application.Run(window);return 0;}
        finally{Runtime.EndPreview();}
    }
    public PlayWindow(Place place,bool diagnostic,Room room=null){
        Text="Polyblock Player";
        KeyPreview=true;
        ShowInTaskbar=!diagnostic;
        StartPosition=FormStartPosition.CenterScreen;
        Size=diagnostic?new Size(900,650):new Size(1024,720);
        Controls.Add(view);
        if(diagnostic)Controls.Add(log);
        view.BeginPlay();
        Shown+=(s,e)=>{
            view.Focus();
            try{Print("Play started\n"+Runtime.Start(place));view.SpawnView(Runtime.SpawnYaw());watch.Start();timer.Start();}
            catch(Exception ex){if(diagnostic)throw;MessageBox.Show(ex.Message,"Play failed");Close();}
        };
        KeyDown+=(s,e)=>{
            if(e.KeyCode==Keys.F5&&e.Shift){Close();return;}
            if(e.KeyCode==Keys.ShiftKey&&shiftDown)return;
            if(e.KeyCode==Keys.ShiftKey)shiftDown=true;
            int before=Runtime.PlayHud(),state=Runtime.PlayHud(3,(int)e.KeyCode);
            if((state&4)!=0){Close();return;}
            if((before&2)!=0&&(state&2)!=0&&e.KeyCode!=Keys.Back)return;
            e.SuppressKeyPress=true;
            if(((state|before)&3)!=0){keys=0;jump=false;return;}
            if(e.KeyCode==Keys.R)keys|=64;
            if(e.KeyCode==Keys.Space)jump=true;
            keys|=Bit(e.KeyCode);
        };
        KeyPress+=(s,e)=>{Runtime.PlayHud(4,e.KeyChar);e.Handled=true;};
        KeyUp+=(s,e)=>{Runtime.PlayHud(7,(int)e.KeyCode);keys&=~Bit(e.KeyCode);if(e.KeyCode==Keys.ShiftKey)shiftDown=false;};
        view.LostFocus+=(s,e)=>{if(diagnostic)return;Runtime.PlayHud(9);keys=0;jump=shiftDown=false;};
        view.LeaveGame=Close;
        timer.Tick+=(s,e)=>{

            if(!diagnostic&&(!view.Focused||(Runtime.PlayHud()&3)!=0)){keys=0;jump=false;}
            elapsed+=Math.Min(.12,watch.Elapsed.TotalSeconds);watch.Restart();
            int ticks=(int)(elapsed*60);if(ticks<1)return;
            elapsed-=ticks/60.0;simTicks+=ticks;
            try{
                room?.Sync();
                Runtime.Step(view.Heading,keys|(jump?16:0)|((Runtime.PlayHud()&8)!=0?32:0),ticks,view.Pitch);
                keys&=~64;jump=false;
                view.FollowCar(ticks);
                var cursor=Runtime.PlayHud(5) switch{1=>Cursors.Hand,2=>Cursors.Cross,_=>Cursors.Default};
                if(view.Cursor!=cursor)view.Cursor=cursor;
                Print(Runtime.Output());view.RefreshScene();
                if(!diagnostic)view.Update();
            }catch(Exception ex){timer.Stop();if(diagnostic)throw;MessageBox.Show(ex.Message,"Disconnected");Close();}
        };
        FormClosed+=(s,e)=>timer.Dispose();
    }
    public static int PlayOnline(Room room,bool diagnostic){
        if(diagnostic)Application.SetUnhandledExceptionMode(UnhandledExceptionMode.ThrowException);
        var scene=Place.Load("TeamArena.bplace");
        using var window=new PlayWindow(scene,diagnostic,room);
        if(diagnostic)window.CombatTest(room);
        try{Application.Run(window);return 0;}
        finally{Runtime.EndPreview();}
    }
}
