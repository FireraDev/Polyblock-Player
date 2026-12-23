using System.Net.WebSockets;
using System.Threading.Channels;
sealed partial class Room {
    ClientWebSocket socket;
    readonly Channel<byte[]> pending=Channel.CreateBounded<byte[]>(new BoundedChannelOptions(1){FullMode=BoundedChannelFullMode.DropOldest});
    Room(int id,ClientWebSocket connected){
        Id=id;socket=connected;
        identity=new byte[105];
        System.Text.Encoding.ASCII.GetBytes(id==1?"Blue":"Red").CopyTo(identity,0);
        BitConverter.GetBytes(id==1?0x296ca1:0xae2935).CopyTo(identity,101);
        RoomIdentity(id);NetMode(2);
        _=Task.Run(CloudRead);_=Task.Run(CloudWrite);
    }
    async Task CloudWrite(){
        try{
            await foreach(var control in pending.Reader.ReadAllAsync()){
                await socket.SendAsync(control.AsMemory(),WebSocketMessageType.Binary,true,CancellationToken.None);
                await Task.Delay(32);
            }
        }catch(Exception ex){failure=ex.Message;}
    }
    static async Task ReceivePacket(ClientWebSocket ws,Memory<byte> buffer,CancellationToken ct){
        int pos=0;
        while(pos<buffer.Length){
            var part=await ws.ReceiveAsync(buffer[pos..],ct);
            if(part.MessageType!=WebSocketMessageType.Binary)throw new IOException("Game closed");
            pos+=part.Count;
            if(part.EndOfMessage&&pos==buffer.Length)return;
            if(part.EndOfMessage)break;
        }
        throw new InvalidDataException("Invalid arena update");
    }
    async Task CloudRead(){
        try{
            var packet=new byte[2*OutfitBytes+ChatSize+82*4];
            while(true){
                using var deadline=new CancellationTokenSource(10000);
                await ReceivePacket(socket,packet,deadline.Token);
                appearances=packet[..56];remoteChat=packet[56..222];
                var frame=new float[82];Buffer.BlockCopy(packet,222,frame,0,328);
                CheckFrame(frame);latest=frame;
            }
        }catch(Exception ex){failure="Arena disconnected. "+ex.Message;pending.Writer.TryComplete();}
    }
    static async Task<Room> OpenCloud(Uri api,string ticket){
        var ws=new ClientWebSocket();
        try{
            ws.Options.SetRequestHeader("X-Play",ticket);
            using var timeout=new CancellationTokenSource(12000);
            var uri=new UriBuilder(api){Scheme=api.Scheme=="https"?"wss":"ws",Port=api.Port,Path="/api/socket"};
            await ws.ConnectAsync(uri.Uri,timeout.Token);
            var id=new byte[1];await ReceivePacket(ws,id,timeout.Token);
            if(id[0] is not (1 or 2))throw new InvalidDataException("No player slot");
            return new Room(id[0],ws);
        }catch{ws.Dispose();throw;}
    }
}
