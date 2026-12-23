using System.ComponentModel;
using System.Globalization;
using System.Text.Json.Serialization;
using V=System.Numerics.Vector3;

sealed class Attachment:Item {
    [TypeConverter(typeof(Triple))] public V Position{get;set;}
    [TypeConverter(typeof(Triple))] public V Axis{get;set;}=V.UnitX;
}
enum Mechanism { WeldConstraint=1,HingeConstraint,SpringConstraint,RopeConstraint,BallSocketConstraint }
sealed class Connection:Item {
    [Browsable(false)] public Mechanism Kind{get;set;}
    [Category("Connection")] public Guid Attachment0{get;set;}
    [Category("Connection")] public Guid Attachment1{get;set;}
    public bool Enabled{get;set;}=true;
    [Description("Maximum load in force units. Zero is unbreakable.")] public float BreakForce{get;set;}
    [Category("Hinge")] public float AngularVelocity{get;set;}
    [Category("Hinge")] public float MotorMaxTorque{get;set;}
    [Category("Spring")] public float FreeLength{get;set;}=3;
    [Category("Spring")] public float Stiffness{get;set;}=600;
    [Category("Spring")] public float Damping{get;set;}=35;
    [Category("Rope")] public float Length{get;set;}=5;
    [Category("Connection"),JsonIgnore] public string ClassName=>Kind.ToString();

    public bool Valid(Dictionary<Guid,Item> map){
        bool End(Guid id)=>id==Guid.Empty||map.GetValueOrDefault(id) is Attachment;
        return Enum.IsDefined(Kind)&&End(Attachment0)&&End(Attachment1)&&Math.Abs(AngularVelocity)<=500&&
            new[]{BreakForce,MotorMaxTorque,FreeLength,Stiffness,Damping,Length}.All(x=>x>=0&&x<=1000000);
    }
}
