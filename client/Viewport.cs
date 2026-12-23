using System.Numerics;
using System.Drawing.Drawing2D;
using V=System.Numerics.Vector3;
using P=System.Numerics.Vector2;

sealed partial class Viewport:Panel {
    internal Action LeaveGame;
    internal float Heading=>yaw;
    internal float Pitch=>pitch;
    bool driving;
    float previousZoom;
    internal void FollowCar(int ticks){
        bool active=Runtime.VehicleState(out float angle,out float speed)!=0;
        if(active&&!driving){previousZoom=zoom;zoom=19;pitch=.32f;}
        if(!active&&driving)zoom=previousZoom;
        driving=active;
        if(active&&button!=MouseButtons.Right&&speed>1){
            yaw+=MathF.IEEERemainder(angle-yaw,MathF.Tau)*(1-MathF.Exp(-.13f*ticks));
        }
    }
    internal void SpawnView(float angle){yaw=angle;RefreshScene();}
    float yaw=.55f,pitch=.215f,zoom=24;
    Bitmap image;
    bool dirty=true;
    public void RefreshScene(){dirty=true;Invalidate();}
    MouseButtons button;
    P start,last;
    public Viewport(){DoubleBuffered=true;ResizeRedraw=true;TabStop=true;SetStyle(ControlStyles.Selectable,true);}
    internal void BeginPlay(){yaw=0;pitch=.24f;zoom=13;RefreshScene();}
    protected override void Dispose(bool disposing){if(disposing)image?.Dispose();base.Dispose(disposing);}
    protected override void OnPaint(PaintEventArgs e){
        if(Width<2||Height<2)return;
        if(image==null||image.Size!=ClientSize){image?.Dispose();image=new Bitmap(Width,Height);dirty=true;}
        if(dirty){Engine.Draw(image,yaw,pitch,zoom);dirty=false;}
        var g=e.Graphics;g.DrawImageUnscaled(image,0,0);g.SmoothingMode=SmoothingMode.AntiAlias;
    }
    protected override void OnMouseDown(MouseEventArgs e){
        Focus();
        if(e.Button==MouseButtons.Left){
            Capture=true;
            if((Runtime.PlayHud(2,e.X,e.Y)&4)!=0)LeaveGame?.Invoke();
            return;
        }
        Capture=true;button=e.Button;start=last=new P(e.X,e.Y);
    }
    protected override void OnMouseMove(MouseEventArgs e){
        P pos=new(e.X,e.Y),delta=pos-last;last=pos;
        int state=Runtime.PlayHud(1,e.X,e.Y);
        if((state&3)!=0||button!=MouseButtons.Right&&((state&8)==0||!Focused))return;
        float speed=Runtime.LookSpeed();
        yaw+=delta.X*.006f*Math.Abs(speed);pitch=Math.Clamp(pitch+delta.Y*.006f*speed,-1.5f,1.5f);
        RefreshScene();
    }
    protected override void OnMouseLeave(EventArgs e){
        Runtime.PlayHud(1,-1,-1);
        base.OnMouseLeave(e);
    }
    protected override void OnMouseUp(MouseEventArgs e){
        if(e.Button==MouseButtons.Left)Runtime.PlayHud(8);
        if(button==MouseButtons.Right&&e.Button==MouseButtons.Right&&P.Distance(start,new P(e.X,e.Y))<4)
            Runtime.PlayHud(6,e.X,e.Y);
        Capture=false;EndDrag();
    }
    protected override void OnMouseCaptureChanged(EventArgs e){if(!Capture)EndDrag();}
    void EndDrag(){
        button=MouseButtons.None;
    }
    protected override void OnMouseWheel(MouseEventArgs e){zoom=Math.Clamp(zoom-e.Delta/60f,0,60);RefreshScene();}
}
