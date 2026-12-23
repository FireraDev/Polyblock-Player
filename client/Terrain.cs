using System.Numerics;
using System.Runtime.InteropServices;
using V=System.Numerics.Vector3;
using P=System.Numerics.Vector2;

sealed class Terrain {
    public const int N=97;
    public float[] Heights{get;set;}=new float[N*N];
    public byte[] Materials{get;set;}=Enumerable.Repeat((byte)Material.Grass,N*N).ToArray();
    public float Lake{get;set;}=-200;
    public bool Valid()=>Heights?.Length==N*N&&Materials?.Length==N*N&&Heights.All(x=>x is >=-60 and <=90)
        &&Materials.All(x=>x is 7 or 9 or 12 or 15)&&(Lake==-200||Lake is >=-50 and <=60);
    [DllImport("PolyView.dll")] static extern void SetLand(float[] heights,byte[] materials,int side,float level);
    public static void Send(Terrain t)=>SetLand(t?.Heights,t?.Materials,t==null?0:N,t?.Lake??-200);
    public static float Coord(int k)=>(k-N/2)*3;
    public float Height(float x,float z){
        x=Math.Clamp(x/3+48,0,95.999f);z=Math.Clamp(z/3+48,0,95.999f);
        int i=(int)z*N+(int)x;
        float u=x-(int)x,v=z-(int)z;
        var h=Heights;
        return u+v<=1?h[i]*(1-u-v)+h[i+1]*u+h[i+N]*v:h[i+N+1]*(u+v-1)+h[i+1]*(1-v)+h[i+N]*(1-u);
    }
}
