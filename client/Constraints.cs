using Jitter2.Dynamics;
using Jitter2.Dynamics.Constraints;
using Jitter2.Collision.Shapes;
using V=System.Numerics.Vector3;
using Q=System.Numerics.Quaternion;
static unsafe partial class Physics {
    static readonly Dictionary<float,Joint> links=new();
    static readonly Dictionary<float,(Assembly body,Link part)> endpoints=new();
    public static int PhysicalCount;
    public static float Damage,WheelRate;
    sealed class Joint {
        public Row Spec;
        public RigidBody A,B;
        public V LocalA,LocalB;
        public int Index;
        BallSocket pivot;
        AngularMotor motor;
        DistanceLimit rope;
        FixedAngle weld;
        HingeAngle hinge;
        public bool Broken;
        public float Length,Load;
        public void Remove(){
            foreach(var item in new Constraint[]{pivot,motor,rope,weld,hinge})
                if(item!=null)world.Remove(item);
        }
        public void Create(Row r,Link a,Link b){
            Spec=r;
            LocalA=a.Offset+Rotate(r.P,a.Angle);
            LocalB=b.Offset+Rotate(r.A,b.Angle);
            V x=(V)A.Position+Rotate(LocalA,A.Orientation),y=(V)B.Position+Rotate(LocalB,B.Orientation);
            if(r.Joint==4){
                rope=world.CreateConstraint<DistanceLimit>(A,B);
                rope.Initialize(J(x),J(y),new LinearLimit(0,r.Shape));
                rope.TargetDistance=0;
            }else if(r.Joint!=3){
                pivot=world.CreateConstraint<BallSocket>(A,B);
                pivot.Initialize(J(x));
                if(r.Joint!=1)pivot.Anchor2=J(y);
                if(r.Joint==1){
                    weld=world.CreateConstraint<FixedAngle>(A,B);
                    weld.Initialize();
                }else if(r.Joint==2){
                    V axis=Rotate(V.Normalize(r.Size),(Q)A.Orientation*a.Angle);
                    hinge=world.CreateConstraint<HingeAngle>(A,B);
                    hinge.Initialize(J(axis),AngularLimit.Full);
                    motor=world.CreateConstraint<AngularMotor>(A,B);
                    motor.Initialize(J(axis));
                }
            }
        }
        public void Before(float dt){
            V ra=Rotate(LocalA,A.Orientation),rb=Rotate(LocalB,B.Orientation);
            V x=(V)A.Position+ra,y=(V)B.Position+rb;
            Length=V.Distance(x,y);
            if(motor!=null){
                motor.MaximumTorque=Spec.Limit;
                motor.TargetVelocity=Spec.Steer;
                if(Spec.Limit>0&&Spec.Steer!=0)B.SetActivationState(true);
            }
            if(Spec.Joint!=3||Length<.00001f)return;
            V dir=(y-x)/Length;
            V rel=(V)B.Velocity+V.Cross(B.AngularVelocity,rb)-(V)A.Velocity-V.Cross(A.AngularVelocity,ra);
            // Implicit spring along the current line between both attachments.
            float inv=(A.MotionType==MotionType.Static?0:1/A.Mass)+(B.MotionType==MotionType.Static?0:1/B.Mass);
            float damping=Spec.Vehicle+dt*Spec.Fixed;
            float f=((Length-Spec.Solid)*Spec.Fixed+V.Dot(rel,dir)*damping)/(1+dt*damping*inv);
            Load=Math.Abs(f);
            V impulse=dir*(dt*f);
            if(A.MotionType==MotionType.Dynamic)A.ApplyImpulse(J(impulse),J(x));
            if(B.MotionType==MotionType.Dynamic)B.ApplyImpulse(J(-impulse),J(y));
        }
        public void After(float dt){
            if(pivot!=null)Load=((V)pivot.Impulse).Length()/dt;
            if(rope!=null)Load=Math.Abs(rope.Impulse)/dt;
            if(Spec.Throttle>0&&Load>Spec.Throttle){Remove();Broken=true;}
        }
    }
    static void SyncLinks(Row* rows,int count){
        endpoints.Clear();
        foreach(var b in bodies.Values)foreach(var l in b.Parts.Values)endpoints[l.Last.Id]=(b,l);
        foreach(var j in links.Values)j.Index=-1;
        for(int i=0;i<count;i++){
            Row r=rows[i];if(r.Id>=0)continue;
            rows[i].P=default;
            if(!endpoints.TryGetValue(r.Root,out var a)||!endpoints.TryGetValue(r.Wheel,out var b)||
               a.body==b.body||a.body.Root.Fixed+b.body.Root.Fixed==2)continue;
            if(links.TryGetValue(r.Id,out var old)){
                var s=old.Spec;
                if(s.Root!=r.Root||s.Wheel!=r.Wheel||s.P!=r.P||s.A!=r.A||s.Size!=r.Size||s.Shape!=r.Shape){
                    old.Remove();links.Remove(r.Id);
                }
            }
            if(!links.TryGetValue(r.Id,out var joint)){
                joint=new Joint{A=a.body.Body,B=b.body.Body};
                joint.Create(r,a.part,b.part);links.Add(r.Id,joint);
            }
            joint.Spec=r;joint.Index=i;
        }
        foreach(var (id,j) in links)if(j.Index<0){j.Remove();links.Remove(id);}
    }
    static void Release(Assembly b){
        foreach(var (id,j) in links)if(j.A==b.Body||j.B==b.Body){j.Remove();links.Remove(id);}
        foreach(var wheel in b.Wheels)if(wheel.Tire!=null){world.Remove(wheel.Tire);wheel.Tire=null;}
        world.Remove(b.Body);
    }
    static void Mount(Assembly b,Link l){
        var tire=l.Tire=world.CreateRigidBody();
        var p=l.Last;
        V axle=(V)b.Body.Position+Rotate(l.Offset,b.Body.Orientation);
        tire.Position=J(axle);tire.Orientation=J((Q)b.Body.Orientation*l.Angle);
        tire.AddShape(new CylinderShape(p.Size.Y,p.Size.X/2));
        tire.SetMassInertia(b.Body.Mass*.055f);
        tire.Friction=1.5f;tire.Restitution=.04f;tire.Velocity=b.Body.Velocity;
        var guide=world.CreateConstraint<PointOnLine>(b.Body,tire);
        guide.Initialize(J(Rotate(V.UnitY,b.Body.Orientation)),J(axle),J(axle),new LinearLimit(-.4f,.58f));
    }
    static void Axle(Assembly car,Link l,float dt,Q turn,V up,V axle,float speed){
        var tire=l.Tire;
        var body=car.Body;
        var root=car.Root;
        float radius=l.Last.Size.X*.5f;
        float lift=V.Dot((V)tire.Position-axle,up);
        V relative=(V)tire.Velocity-body.Velocity-V.Cross(body.AngularVelocity,axle-body.Position);
        float force=Math.Clamp((.38f+lift)*Gravity/.38f+V.Dot(relative,up)*12,-150,400);
        V impulse=up*(force*dt*body.Mass/car.Wheels.Count);
        body.ApplyImpulse(J(impulse),J(axle));tire.ApplyImpulse(J(-impulse));
        V axis=Rotate(V.UnitX,(Q)body.Orientation*turn);
        float rate=V.Dot((V)tire.AngularVelocity-body.AngularVelocity,axis);
        float t=root.Damage>=100?0:root.Throttle;
        bool braking=t*speed<-.2f;
        if(braking||t==0||l.Last.Joint==2){
            float target=braking?0:t*root.Limit/radius;
            float accel=t==0?8:braking?root.Torque*2:root.Torque;
            float share=braking||t==0?car.Wheels.Count:Math.Max(1,car.Driven);
            float change=dt*accel*2*body.Mass/(share*tire.Mass*radius);
            rate+=Math.Clamp(target-rate,-change,change);
        }
        tire.Friction=Math.Clamp(root.Grip*1.5f,0,3);
        l.Spin=(l.Spin+rate*dt)%(2*MathF.PI);
        l.Motion=turn*Q.CreateFromAxisAngle(V.UnitX,l.Spin);
        tire.Orientation=J((Q)body.Orientation*l.Motion*l.Angle);
        tire.AngularVelocity=J((V)body.AngularVelocity+axis*rate);
        WheelRate=Math.Max(WheelRate,Math.Abs(rate));
        Travel=Math.Max(Travel,Math.Abs(lift));
        if(tire.Contacts.Count>0){
            Grounded++;
            // Suppress low-speed sideways scrub when a cylinder is resting on an edge.
            float slip=V.Dot(tire.Velocity,axis);
            float correction=Math.Clamp(slip*dt*24,-dt*40,dt*40)*Math.Min(1,root.Grip);
            tire.ApplyImpulse(J(axis*(-correction*tire.Mass)));
        }
    }
}
