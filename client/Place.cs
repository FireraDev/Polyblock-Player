using System.ComponentModel;
using System.Numerics;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Globalization;
using System.Drawing.Imaging;
using V=System.Numerics.Vector3;

enum Shape { Block, Ball, Cylinder }
enum Material { Plastic, Studs, Water=3, Grass=7,Wood,Concrete,Brick,Metal,Rock,Planks,Snow,Sand,Leaves,DiamondPlate }


sealed class Triple : TypeConverter {
    public override bool CanConvertFrom(ITypeDescriptorContext c, Type t)=>t==typeof(string)||base.CanConvertFrom(c,t);
    public override object ConvertFrom(ITypeDescriptorContext c, CultureInfo ci,object value){
        var a=value.ToString().Split(',').Select(x=>float.Parse(x,CultureInfo.InvariantCulture)).ToArray();
        if(a.Length!=3)throw new FormatException("Enter three coordinates, e.g. 0, 1, 0");
        return new V(a[0],a[1],a[2]);
    }
    public override object ConvertTo(ITypeDescriptorContext c,CultureInfo ci,object value,Type type){
        if(type==typeof(string)&&value is V v)return FormattableString.Invariant($"{v.X:0.###}, {v.Y:0.###}, {v.Z:0.###}");
        return base.ConvertTo(c,ci,value,type);
    }
}
abstract class Item {
    [Browsable(false)] public Guid Id{get;set;}=Guid.NewGuid();
    [Browsable(false)] public Guid Owner{get;set;}
    [Category("Data")] public string Name{get;set;}="Part";
    [Category("Data"),JsonIgnore] public string Parent{get;internal set;}="Workspace";
}
sealed class Folder:Item { [Browsable(false)] public bool IsModel{get;set;} }
sealed class ScriptItem:Item {
    [Category("Execution"),Description("Run once on the network host. Also runs in solo Play.")]
    public bool ServerOnly{get;set;}
    [Browsable(false)] public string Source{get;set;}="print(\"Hello from Polyblock!\")";
    public bool Enabled{get;set;}=true;
}
enum PromptKey { E,F,Q,X,G }
sealed class ProximityPrompt:Item {
    public string ActionText{get;set;}="Interact";
    public string ObjectText{get;set;}="";
    public bool Enabled{get;set;}=true;
    public bool RequiresLineOfSight{get;set;}=true;
    public float HoldDuration{get;set;}
    public float MaxActivationDistance{get;set;}=10;
    public PromptKey KeyboardKeyCode{get;set;}=PromptKey.E;
}
sealed class ToolItem:Item {
    public bool Sword{get;set;}
    public static ToolItem Blade()=>new(){Name="Sword",Owner=Place.Pack,Sword=true,RGB=0xd5e9f6,
        HandleSize=new(.34f,4,.18f),ToolTip="Click to slash. 25 damage per hit."};
    public bool Enabled{get;set;}=true;
    public bool ManualActivationOnly{get;set;}
    public bool RequiresHandle{get;set;}=true;
    public string ToolTip{get;set;}="";
    [Browsable(false)] public int RGB{get;set;}=0xffbc34;
    [JsonIgnore] public Color HandleColor{
        get=>Color.FromArgb(RGB|unchecked((int)0xff000000));
        set=>RGB=value.ToArgb()&0xffffff;
    }
    [TypeConverter(typeof(Triple))] public V HandleSize{get;set;}=new(.45f,2,.45f);
}
enum JointType { None,Weld,DriveWheel,SteeringWheel }
sealed class VehicleSeat:Seat {
    [Category("Vehicle")] public bool PhysicalWheels{get;set;}
    [Category("Vehicle")] public bool DamageEnabled{get;set;}
    public VehicleSeat(){Anchored=false;}
    [Category("Vehicle"),Description("Tire traction multiplier, 0 to 3.")] public float TireGrip{get;set;}=1;
    [Category("Vehicle")] public float MaxSpeed{get;set;}=48;
    [Category("Vehicle")] public float TurnSpeed{get;set;}=1.6f;
    [Category("Vehicle")] public float Torque{get;set;}=24;
    [Category("Vehicle")] public bool HeadsUpDisplay{get;set;}=true;
    [JsonIgnore,Category("Vehicle")] public int AreHingesDetected{get;internal set;}
}
class Seat:Part {
    public bool Disabled{get;set;}
}
[JsonDerivedType(typeof(Seat),"Seat")]
[JsonDerivedType(typeof(VehicleSeat),"VehicleSeat")]
class Part:Item {
    [Category("Appearance")] public Shape Shape{get;set;}
    [Category("Appearance")] public Material Material{get;set;}
    [Browsable(false)] public int RGB{get;set;}=0xa3a2a5;
    [Category("Appearance"),JsonIgnore] public Color Color{
        get=>Color.FromArgb(RGB|unchecked((int)0xff000000));
        set=>RGB=value.ToArgb()&0xffffff;
    }
    [Category("Transform"),TypeConverter(typeof(Triple))] public V Position{get;set;}
    [Category("Transform"),TypeConverter(typeof(Triple))] public V Size{get;set;}=new(4,1,2);
    [Category("Transform"),TypeConverter(typeof(Triple))] public V Orientation{get;set;}
    [Category("Assembly"),Description("Connection to the parent part. Wheels use the X diameter and local Y axle of a cylinder.")]
    public JointType Joint{get;set;}
    [Category("Behavior")] public bool Locked{get;set;}
    [Category("Assembly"),Description("Fix this assembly in place. Only the root setting applies.")] public bool Anchored{get;set;}=true;
    [Category("Behavior")] public bool CanCollide{get;set;}=true;
    [Category("Behavior")] public bool SpawnLocation{get;set;}
    [Category("Behavior"),Description("Exact team name for this spawn. Leave blank for neutral.")]
    public string SpawnTeam{get;set;}="";
    public Part Copy()=>(Part)MemberwiseClone();
    public Matrix4x4 Rotation(){
        V a=Orientation*(MathF.PI/180);
        return Matrix4x4.CreateRotationZ(a.Z)*Matrix4x4.CreateRotationX(a.X)*Matrix4x4.CreateRotationY(a.Y);
    }
    public bool Valid(){
        if(string.IsNullOrWhiteSpace(Name)||Name.Length>100||Name.Any(char.IsControl)||RGB<0||RGB>0xffffff||!Enum.IsDefined(Shape)||!Enum.IsDefined(Material))return false;
        for(int i=0;i<3;i++)if(!(Size[i]>=.05f&&Size[i]<=5000&&Math.Abs(Position[i])<=5000&&Math.Abs(Orientation[i])<=36000))return false;
        return true;
    }
}
[JsonDerivedType(typeof(PointLight),"PointLight")]
[JsonDerivedType(typeof(ParticleEmitter),"ParticleEmitter")]
[JsonDerivedType(typeof(SpotLight),"SpotLight")]
[JsonDerivedType(typeof(SurfaceLight),"SurfaceLight")]
[JsonDerivedType(typeof(Fire),"Fire")]
[JsonDerivedType(typeof(Smoke),"Smoke")]
[JsonDerivedType(typeof(Sparkles),"Sparkles")]
abstract class Effect:Item {
    public bool Enabled{get;set;}=true;
    [Browsable(false)] public int RGB{get;set;}=0xffffff;
    [JsonIgnore] public Color Color{
        get=>Color.FromArgb(RGB|unchecked((int)0xff000000));
        set=>RGB=value.ToArgb()&0xffffff;
    }
    public abstract bool Valid();
}
abstract class LightEffect:Effect {
    public float Brightness{get;set;}=2;
    public float Range{get;set;}=12;
    public override bool Valid()=>Brightness is >=0 and <=20&&Range is >=0 and <=100;
}
sealed class PointLight:LightEffect {}
enum NormalId { Right,Top,Back,Left,Bottom,Front }
abstract class FaceLight:LightEffect {
    public NormalId Face{get;set;}=NormalId.Bottom;
    public float Angle{get;set;}=60;
    public override bool Valid()=>base.Valid()&&Enum.IsDefined(Face)&&Angle is >=0 and <=180;
}
sealed class SpotLight:FaceLight {}
sealed class SurfaceLight:FaceLight {public SurfaceLight(){Angle=100;}}
sealed class Fire:Effect {
    public Fire(){RGB=0xff7318;}
    public float Size{get;set;}=4;
    public float Heat{get;set;}=7;
    [Browsable(false)] public int SecondaryRGB{get;set;}=0xffd34c;
    [JsonIgnore] public Color SecondaryColor{
        get=>Color.FromArgb(SecondaryRGB|unchecked((int)0xff000000));
        set=>SecondaryRGB=value.ToArgb()&0xffffff;
    }
    public override bool Valid()=>SecondaryRGB is >=0 and <=0xffffff&&Size is >=0 and <=30&&Math.Abs(Heat)<=25;
}
sealed class Smoke:Effect {
    public Smoke(){RGB=0x777d88;}
    public float Size{get;set;}=3;
    public float RiseVelocity{get;set;}=3;
    public float Opacity{get;set;}=.45f;
    public override bool Valid()=>Size is >=0 and <=30&&Math.Abs(RiseVelocity)<=25&&Opacity is >=0 and <=1;
}
sealed class Sparkles:Effect {public Sparkles(){RGB=0xffdd55;} public override bool Valid()=>true;}
sealed class ParticleEmitter:Effect {
    public float Rate{get;set;}=18;
    public float Speed{get;set;}=4;
    public float Lifetime{get;set;}=1.6f;
    public float Size{get;set;}=.55f;
    public override bool Valid()=>Rate is >=0 and <=100&&Speed is >=0 and <=100&&Lifetime is >=0 and <=10&&Size is >=0 and <=10;
}
enum PointerIcon { Hand,Cross,Arrow }
enum SoundCue { Click,Chime,Door,Success,Hum,Splash,PaddleA,PaddleB,Jump,Land,Footstep }
sealed class ClickDetector:Item {
    public float MaxActivationDistance{get;set;}=32;
    public PointerIcon CursorIcon{get;set;}=PointerIcon.Hand;
}
sealed class Sound:Item {
    public SoundCue SoundId{get;set;}=SoundCue.Click;
    public float Volume{get;set;}=.6f;
    public float PlaybackSpeed{get;set;}=1;
    public bool Looped{get;set;}
    public bool Playing{get;set;}
}
sealed class Place {
    public List<Attachment> Attachments{get;set;}=new();
    public List<Connection> Connections{get;set;}=new();
    public List<ClickDetector> Detectors{get;set;}=new();
    public List<Sound> Sounds{get;set;}=new();
    public List<Effect> Effects{get;set;}=new();
    public Terrain Terrain{get;set;}
    public int Version{get;set;}=2;
    public List<Folder> Folders{get;set;}=new();
    public List<ScriptItem> Scripts{get;set;}=new();
    public List<ProximityPrompt> Prompts{get;set;}=new();
    public List<ToolItem> Tools{get;set;}=new();
    public static readonly Guid Pack=new("00000000-0000-0000-0000-000000000002");
    public static readonly Guid Server=new("00000000-0000-0000-0000-000000000001");
    public IEnumerable<Item> Items()=>Folders.Cast<Item>().Concat(Parts).Concat(Scripts).Concat(Effects).Concat(Attachments).Concat(Connections).Concat(Detectors).Concat(Sounds).Concat(Prompts).Concat(Tools);
    public bool Valid(){
        if(Terrain!=null&&!Terrain.Valid())return false;
        if(Prompts==null||Tools==null||Tools.Count>9||Prompts.Count>512)return false;
        if(Attachments==null||Connections==null||Connections.Count>512||Attachments.Count>2000)return false;
        if(Detectors==null||Sounds==null||Detectors.Count>2000||Sounds.Count>512)return false;
        if(Effects==null||Effects.Count>128||Effects.OfType<LightEffect>().Count()>16||Parts==null||Scripts==null||Folders==null||Parts.Count>2000||Scripts.Count>100||Folders.Count>500)return false;
        var map=new Dictionary<Guid,Item>();
        foreach(var item in Items()){
            if(item==null||string.IsNullOrWhiteSpace(item.Name)||item.Name.Length>100||item.Name.Any(char.IsControl)||
                item.Id==Guid.Empty||item.Id==Server||item.Id==Pack||!map.TryAdd(item.Id,item))return false;
        }
        foreach(var node in map.Values){
            var id=node.Owner;
            if(node is Effect fx&&(map.GetValueOrDefault(id) is not Part||fx.RGB is <0 or >0xffffff||!fx.Valid()))return false;
            if(node is Connection link&&(map.GetValueOrDefault(id) is not Part||!link.Valid(map)))return false;
            if(node is Attachment anchor&&(map.GetValueOrDefault(id) is not Part||!(anchor.Position.Length()<=5000&&anchor.Axis.Length() is >.001f and <=5000)))return false;
            if(node is ClickDetector cd&&(map.GetValueOrDefault(id) is not Part||!Enum.IsDefined(cd.CursorIcon)||cd.MaxActivationDistance is <0 or >5000))return false;
            if(node is Sound sound&&(map.GetValueOrDefault(id) is not Part||!Enum.IsDefined(sound.SoundId)||sound.Volume is <0 or >10||sound.PlaybackSpeed is <.25f or >4))return false;
            if(node is Part pad&&(pad.SpawnTeam==null||pad.SpawnTeam.Length>100||pad.SpawnTeam.Any(char.IsControl)))return false;
            if(node is Seat{SpawnLocation:true})return false;
            if(node is Part linked&&(!Enum.IsDefined(linked.Joint)||linked.Joint!=JointType.None&&map.GetValueOrDefault(id) is not Part))return false;
            if(node is VehicleSeat car&&(!(car.TireGrip is >=0 and <=3)||car.Joint!=JointType.None||!(car.MaxSpeed is >=0 and <=180)||!(car.Torque is >=0 and <=500)||!(car.TurnSpeed is >=0 and <=6)))return false;
            if(node is ToolItem tool){
                if(id!=Pack||tool.ToolTip==null||System.Text.Encoding.UTF8.GetByteCount(tool.ToolTip)>240||tool.RGB is <0 or >0xffffff)return false;
                for(int i=0;i<3;i++)if(!(tool.HandleSize[i] is >=.05f and <=20))return false;
            }else if(id==Pack)return false;
            if(node is ProximityPrompt prompt&&(map.GetValueOrDefault(id) is not Part||
                prompt.ActionText==null||prompt.ObjectText==null||!Enum.IsDefined(prompt.KeyboardKeyCode)||
                System.Text.Encoding.UTF8.GetByteCount(prompt.ActionText)>240||System.Text.Encoding.UTF8.GetByteCount(prompt.ObjectText)>240||
                !(prompt.MaxActivationDistance is >=0 and <=5000)||!(prompt.HoldDuration is >=0 and <=60)))return false;
            if(map.GetValueOrDefault(id) is ToolItem or ProximityPrompt && node is not ScriptItem)return false;
            int depth=0;
            while(id!=Guid.Empty&&id!=Server&&id!=Pack){
                if(++depth>32||!map.TryGetValue(id,out var parent)||parent is Attachment or Connection or ScriptItem or Effect or Sound or ClickDetector)return false;
                id=parent.Owner;
            }
            if(id==Server&&node is Part)return false;
        }
        return Parts.All(p=>p.Valid())&&Parts.Count(p=>p.Shape!=Shape.Block)<=350
            &&Scripts.All(s=>s.Source!=null&&s.Source.Length<=64000&&!s.Source.Contains('\0'))&&Scripts.Sum(s=>s.Source.Length)<=500000;
    }
    public List<Part> Parts{get;set;}=new();
    static readonly JsonSerializerOptions options=new(){IncludeFields=true,WriteIndented=true,Converters={new JsonStringEnumConverter()}};
    public string Encode()=>JsonSerializer.Serialize(this,options);
    public static Place Decode(string text){
        var place=JsonSerializer.Deserialize<Place>(text,options);
        if(place==null||place.Version is not (1 or 2)||!place.Valid())
            throw new InvalidDataException("Invalid or unsupported Polyblock place.");
        place.Version=2;return place;
    }
    public static Place Load(string path){
        if(new FileInfo(path).Length>12000000)throw new InvalidDataException("File too large");
        return Decode(File.ReadAllText(path));
    }
}
static class Engine {
    [DllImport("PolyView.dll",ExactSpelling=true)]
    static extern IntPtr DrawPlayer(int w,int h,IntPtr buffer,int stride,float yaw,float pitch,float zoom);
    public static void Draw(Bitmap bmp,float yaw,float pitch,float zoom){
        var data=bmp.LockBits(new Rectangle(Point.Empty,bmp.Size),ImageLockMode.WriteOnly,PixelFormat.Format32bppRgb);
        try{
            var err=DrawPlayer(bmp.Width,bmp.Height,data.Scan0,data.Stride,yaw,pitch,zoom);
            if(err!=IntPtr.Zero)throw new Exception(Marshal.PtrToStringAnsi(err));
        }finally{bmp.UnlockBits(data);}
    }
}
