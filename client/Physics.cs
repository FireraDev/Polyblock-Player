using System.Runtime.InteropServices;
using Jitter2;
using Jitter2.Dynamics;
using Jitter2.Collision.Shapes;
using Jitter2.LinearMath;
using V=System.Numerics.Vector3;
using Q=System.Numerics.Quaternion;

// One physics world per Play session. The callback runs synchronously during refreshWorld.
static unsafe partial class Physics {
    [StructLayout(LayoutKind.Sequential)]
    struct Row {
        public V P,A,Size;
        public float Id,Root,Wheel,Joint,Shape,Solid,Fixed,Vehicle,Throttle,Steer,Limit,Torque,Turn,Grip;
        public V Linear,Angular;
        public float Write,Physical,DamageEnabled,Damage;
        public readonly Q Rotation=>Q.CreateFromYawPitchRoll(A.Y*Rad,A.X*Rad,A.Z*Rad);
    }
    const float Rad=MathF.PI/180,Gravity=72;
    delegate int Solver(Row* rows,int count,float dt);
    static readonly Solver callback=Step;
    [DllImport("PolyView.dll")] static extern void BindPhysics(Solver solve);
    static World world;
    static readonly Dictionary<float,Assembly> bodies=new();
    public static float Height,Up,Side,Slip,Compression,Travel,LooseDistance,LooseRotation;
    public static int Grounded;
    public static void Start(Terrain terrain){
        world?.Dispose();
        bodies.Clear();links.Clear();PhysicalCount=0;Damage=WheelRate=0;
        world=new World{Gravity=new(0,-Gravity,0)};
        if(terrain!=null){
            const int n=Terrain.N;
            var triangles=new List<JTriangle>(2*(n-1)*(n-1));
            JVector Point(int x,int z)=>new(Terrain.Coord(x),terrain.Heights[z*n+x],Terrain.Coord(z));
            for(int z=0;z<n-1;z++)for(int x=0;x<n-1;x++){
                var a=Point(x,z);var b=Point(x+1,z);var c=Point(x,z+1);var d=Point(x+1,z+1);
                triangles.Add(new JTriangle(a,c,b));triangles.Add(new JTriangle(d,b,c));
            }
            var mesh=new TriangleMesh(triangles);
            var ground=world.CreateRigidBody();
            ground.MotionType=MotionType.Static;
            ground.AddShapes(Enumerable.Range(0,triangles.Count).Select(i=>new TriangleShape(mesh,i)),MassInertiaUpdateMode.Preserve);
        }
        BindPhysics(callback);
        Height=Side=Slip=Compression=Travel=LooseDistance=LooseRotation=0;
        Up=1;Grounded=0;
    }
    static JVector J(V a)=>new(a.X,a.Y,a.Z);
    static JQuaternion J(Q a)=>new(a.X,a.Y,a.Z,a.W);
    static V Rotate(V v,Q q)=>V.Transform(v,q);
    static V Euler(Q q){
        var f=Rotate(V.UnitZ,q);
        var r=Rotate(V.UnitX,q);
        var u=Rotate(V.UnitY,q);
        float c=MathF.Sqrt(f.X*f.X+f.Z*f.Z);
        return new V(MathF.Atan2(-f.Y,c),c<.00001f?MathF.Atan2(-r.Z,r.X):MathF.Atan2(f.X,f.Z),
            c<.00001f?0:MathF.Atan2(r.Y,u.Y))/Rad;
    }
    class Link {
        public RigidBody Tire;
        public Row Last;
        public V Offset;
        public Q Angle,Motion=Q.Identity;
        public float Lift,Spin;
        public int Index;
        public bool Bound;
    }
    class Assembly {
        public RigidBody Body;
        public readonly Dictionary<float,Link> Parts=new();
        public readonly List<Link> Wheels=new();
        public Row Root;
        public int Count,Driven;
        public bool Dirty=true;
        public float Steering;
        public V Spawn,Before;
        public Q Initial;
        public void Register(Row r,int index){
            Count++;
            if(!Parts.TryGetValue(r.Id,out var l)){
                Parts.Add(r.Id,l=new Link());
                Dirty=true;
            }
            var old=l.Last;
            if(old.Size!=r.Size||old.Shape!=r.Shape||old.Solid!=r.Solid||old.Wheel!=r.Wheel||old.Joint!=r.Joint)Dirty=true;
            if(r.Id==r.Root){
                Root=r;
                if(old.Fixed!=r.Fixed||old.Physical!=r.Physical)Dirty=true;
                if(Body!=null&&(old.P!=r.P||old.A!=r.A)){
                    Body.Position=J(r.P);Body.Orientation=J(r.Rotation);
                }
            }
            l.Index=index;l.Last=r;
        }
        public void Build(){
            if(Count!=Parts.Count){
                foreach(var key in Parts.Where(x=>x.Value.Index<0).Select(x=>x.Key).ToArray())Parts.Remove(key);
                Dirty=true;
            }
            if(!Dirty)return;
            Dirty=false;
            V v=default,w=default;
            if(Body!=null){
                v=Body.Velocity;w=Body.AngularVelocity;
                Release(this);
            }else{Spawn=Root.P;Initial=Root.Rotation;}
            Body=world.CreateRigidBody();
            Body.Position=J(Root.P);Body.Orientation=J(Root.Rotation);
            Body.Friction=.62f;Body.Restitution=.12f;
            Body.Damping=(0f,.002f);
            Wheels.Clear();Driven=0;
            var shapes=new List<RigidBodyShape>();
            var inv=Q.Conjugate(Root.Rotation);
            foreach(var l in Parts.Values){
                var p=l.Last;
                if(!l.Bound){
                    l.Bound=true;
                    l.Offset=Rotate(p.P-Root.P,inv);
                    l.Angle=inv*p.Rotation;
                }
                if(Root.Vehicle!=0&&p.Wheel!=0){
                    if(p.Wheel==p.Id){
                        Wheels.Add(l);
                        if(p.Joint==2)Driven++;
                    }
                    continue;
                }
                if(p.Solid==0)continue;
                V s=p.Size;
                RigidBodyShape shape=p.Shape switch{
                    1=>new SphereShape(s.X/2),
                    2=>new CylinderShape(s.Y,s.X/2),
                    _=>new BoxShape(s.X,s.Y,s.Z)
                };
                if(p.Id!=Root.Id)shape=new TransformedShape(shape,J(l.Offset),JMatrix.CreateFromQuaternion(J(l.Angle)));
                shapes.Add(shape);
            }
            if(shapes.Count>0){
                Body.AddShapes(shapes);
                if(Root.Vehicle!=0)Body.SetMassInertia(Body.Mass*2.5f);
            }
            if(Root.Fixed!=0)Body.MotionType=MotionType.Static;
            else{
                Body.Velocity=J(v);Body.AngularVelocity=J(w);
                if(Root.Physical!=0)foreach(var wheel in Wheels)Mount(this,wheel);
            }
        }
        public void Forces(float dt){
            if(Root.Vehicle==0||Root.Fixed!=0||Wheels.Count==0)return;
            Q q=Body.Orientation;
            V up=Rotate(V.UnitY,q),front=Rotate(V.UnitZ,q),vel=Body.Velocity,center=Body.Position;
            float speed=V.Dot(vel,front),t=Root.Damage>=100?0:Root.Throttle;
            float angle=MathF.Min(.54f,MathF.Atan2(Root.Turn*5.1f,Math.Abs(speed)));
            Steering+=Math.Clamp(Root.Steer*angle-Steering,-dt*3.5f,dt*3.5f);
            V omega=Body.AngularVelocity;
            float quarter=Body.Mass/Wheels.Count;
            Grounded=0;
            foreach(var wheel in Wheels){
                var p=wheel.Last;
                float radius=p.Size.X/2;
                float steer=p.Joint==3?Steering:0;
                var turn=Q.CreateFromAxisAngle(V.UnitY,steer);
                V axle=center+Rotate(wheel.Offset,q);
                if(wheel.Tire!=null){Axle(this,wheel,dt,turn,up,axle,speed);continue;}
                float droop=.38f;
                wheel.Lift=-droop;
                float roll=speed;
                // Spring length is measured along the chassis normal, including during inversion.
                if(world.DynamicTree.RayCast(J(axle+up*radius),J(-up),2*radius+droop,
                    proxy=>proxy is RigidBodyShape s&&s.RigidBody!=Body,null,out var proxy,out var normal,out var distance)
                    &&proxy is RigidBodyShape surface&&V.Dot(normal,up)>.35f){
                    Grounded++;
                    V n=normal,point=axle+up*(radius-distance);
                    var other=surface.RigidBody;
                    V relative=vel+V.Cross(omega,point-center)-(V)other.Velocity-
                        V.Cross(other.AngularVelocity,point-(V)other.Position);
                    wheel.Lift=Math.Clamp(2*radius-distance,-droop,.68f);
                    Compression=MathF.Max(Compression,wheel.Lift);
                    Travel=MathF.Max(Travel,Math.Abs(wheel.Lift));
                    float load=Math.Clamp((droop+wheel.Lift)*Gravity/droop-23*V.Dot(relative,n),0,Gravity*6);
                    V right=V.Normalize(V.Cross(n,Rotate(V.UnitZ,q*turn)));
                    V forward=V.Cross(right,n);
                    roll=V.Dot(relative,forward);
                    float lateral=V.Dot(relative,right);
                    Slip=MathF.Max(Slip,Math.Abs(lateral));
                    float drive=0;
                    if(t==0)drive=Math.Clamp(-roll/dt,-9,9);
                    else if(speed*t<-.15f)drive=-MathF.CopySign(MathF.Min(MathF.Max(36,2*Root.Torque),Math.Abs(speed)/dt),speed);
                    else if(p.Joint==2&&Driven>0)
                        drive=Math.Clamp((t*Root.Limit-speed)/dt,-Root.Torque,Root.Torque)*Wheels.Count/Driven;
                    // Longitudinal and lateral forces share the available tire friction.
                    V tire=forward*drive-right*(lateral*32);
                    float grip=load*1.5f*Root.Grip;
                    if(tire.LengthSquared()>grip*grip)tire=V.Normalize(tire)*grip;
                    V impulse=(n*load+tire)*(quarter*dt);
                    Body.ApplyImpulse(J(impulse),J(point));
                    if(other.MotionType==MotionType.Dynamic)other.ApplyImpulse(J(-impulse),J(point));
                }
                wheel.Spin=(wheel.Spin+dt*roll/radius)%(2*MathF.PI);
                wheel.Motion=turn*Q.CreateFromAxisAngle(V.UnitX,wheel.Spin);
            }
        }
        public void Publish(Row* rows){
            V center=Body.Position;
            Q q=Body.Orientation;
            if(Root.Fixed==0&&(center.Y< -200||Math.Abs(center.X)>4500||Math.Abs(center.Z)>4500)){
                Body.Position=J(center=Spawn);Body.Orientation=J(q=Initial);
                Body.Velocity=Body.AngularVelocity=default;
                foreach(var l in Wheels)if(l.Tire!=null){
                    l.Tire.Position=J(center+Rotate(l.Offset,q));
                    l.Tire.Velocity=l.Tire.AngularVelocity=default;
                }
            }
            if(Root.Vehicle!=0){
                Height=center.Y;Up=Rotate(V.UnitY,q).Y;Side=Rotate(V.UnitX,q).Y;
            }else if(Root.Fixed==0){
                LooseDistance=Math.Max(LooseDistance,V.Distance(center,Spawn));
                LooseRotation=Math.Max(LooseRotation,1-Math.Abs(Q.Dot(q,Initial)));
            }
            foreach(var l in Parts.Values){
                ref var r=ref rows[l.Index];
                l.Index=-1;
                r.Linear=Body.Velocity;r.Angular=Body.AngularVelocity;
                if(r.Id==Root.Id){
                    r.Damage=Root.Damage;
                    if(r.Fixed==0){r.P=center;r.A=Euler(q);}
                    r.Throttle=V.Dot(Body.Velocity,Rotate(V.UnitZ,q));
                }else{
                    V offset=l.Offset;
                    Q angle=l.Angle;
                    if(Root.Vehicle!=0&&r.Wheel!=0){
                        var w=Parts[r.Wheel];
                        offset=w.Offset+V.UnitY*w.Lift+Rotate(offset-w.Offset,w.Motion);
                        if(w.Tire!=null){r.Linear=w.Tire.Velocity;r.Angular=w.Tire.AngularVelocity;}
                        if(w.Tire!=null)offset=Rotate((V)w.Tire.Position-center,Q.Conjugate(q))+Rotate(l.Offset-w.Offset,w.Motion);
                        angle=w.Motion*angle;
                    }
                    r.P=center+Rotate(offset,q);r.A=Euler(q*angle);
                }
                l.Last=r;
            }
        }
    }
    static int Step(Row* rows,int count,float dt){
        try{
            foreach(var b in bodies.Values)b.Count=0;
            for(int i=0;i<count;i++){
                var r=rows[i];if(r.Id<0)continue;
                if(!bodies.TryGetValue(r.Root,out var b))bodies.Add(r.Root,b=new Assembly());
                b.Register(r,i);
            }
            foreach(var (key,b) in bodies){
                if(b.Count==0){Release(b);bodies.Remove(key);}
                else b.Build();
            }
            SyncLinks(rows,count);
            PhysicalCount=0;
            foreach(var b in bodies.Values){
                if(b.Root.Fixed!=0)continue;
                foreach(var l in b.Parts.Values){
                    if(l.Tire!=null)PhysicalCount++;
                    if(((int)l.Last.Write&1)!=0)b.Body.Velocity=J(l.Last.Linear);
                    if(((int)l.Last.Write&2)!=0)b.Body.AngularVelocity=J(l.Last.Angular);
                }
                b.Before=b.Body.Velocity;
            }
            if(dt>0)for(int i=0;i<4;i++){
                foreach(var j in links.Values)if(!j.Broken)j.Before(dt/4);
                foreach(var b in bodies.Values)b.Forces(dt/4);
                world.Step(dt/4,false);

                foreach(var j in links.Values)if(!j.Broken)j.After(dt/4);
            }
            foreach(var (id,j) in links){
                rows[j.Index].P=new V(j.Length,j.Broken?1:0,0);
                if(j.Broken)links.Remove(id);
            }
            foreach(var b in bodies.Values){
                if(b.Root.DamageEnabled!=0&&dt>0&&b.Body.Contacts.Count>0){
                    float impact=V.Distance(b.Before,b.Body.Velocity);
                    b.Root.Damage=Math.Min(100,b.Root.Damage+Math.Max(0,impact-9)*2.8f);
                    Damage=b.Root.Damage;
                }
                b.Publish(rows);
            }
            return 1;
        }catch(Exception ex){
            try{File.WriteAllText("physics-error.log",ex.ToString());}catch{}
            return 0;
        }
    }
}

