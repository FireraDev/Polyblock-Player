using System.Runtime.InteropServices;
sealed partial class Room : IDisposable {
    const int MaxFloats=64+2000*18;
    const int ChatSize=166,ControlSize=28+ChatSize;
    [DllImport("PolyView.dll")] static extern uint NetChat([Out] byte[] output,byte[] input,uint serial);
    volatile byte[] remoteChat=new byte[ChatSize];
    [DllImport("PolyView.dll")] static extern void NetMode(int mode);
    [DllImport("PolyView.dll")] static extern int NetReceive(float[] frame,int count,byte[] peer);
    byte[] identity;
    volatile float[] latest;
    volatile string failure;
    static void CheckFrame(float[] frame){
        if(frame.Length<64||frame.Length>MaxFloats||(frame.Length-64)%18!=0)throw new InvalidDataException("Bad world size");
        for(int i=64;i<frame.Length;i+=18){
            for(int j=0;j<9;j++)if(!float.IsFinite(frame[i+j])||Math.Abs(frame[i+j])>9000)throw new InvalidDataException("Invalid transform");
            if(frame[i+6]<.049f||frame[i+7]<.049f||frame[i+8]<.049f||frame[i+9]<0||frame[i+9]>16777215||frame[i+10]<0||frame[i+10]>17)
                throw new InvalidDataException("Invalid part");
        }
    }
    int applied=-1;
    public int NetworkTick=>applied;
    public float CrateY,CrateColor;
    public void Sync(){
        if(failure!=null)throw new IOException(failure);
        var control=new byte[ControlSize];ArenaInput(control);
        var chat=remoteChat;
        var body=new byte[162];
        uint serial=NetChat(body,chat[4..],BitConverter.ToUInt32(chat));
        BitConverter.TryWriteBytes(control.AsSpan(28),serial);body.CopyTo(control,32);
        pending.Writer.TryWrite(control);
        var looks=appearances;
        if(looks!=null&&(appliedLooks==null||!looks.AsSpan().SequenceEqual(appliedLooks))){
            NetLooks(looks);appliedLooks=looks;
        }
        var frame=latest;
        if(frame==null||applied==(int)frame[0])return;
        if(NetReceive(frame,frame.Length,identity)==0)throw new InvalidDataException("Invalid simulation frame");
        applied=(int)frame[0];Online=(int)frame[1]==3;
        if(frame.Length>=82){CrateY=frame[65];CrateColor=frame[73];}
    }
    [DllImport("PolyView.dll")] static extern void RoomIdentity(int id);
    public readonly int Id;
    public bool Online;
    [DllImport("PolyView.dll")] static extern void ArenaInput([Out] byte[] command);
    [DllImport("PolyView.dll")] internal static extern void ArenaInfo([Out] int[] values);
    public bool Network=>true;
    public void Dispose(){pending.Writer.TryComplete();socket.Dispose();}
}
