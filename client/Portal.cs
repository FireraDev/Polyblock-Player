using System.Net.Http.Json;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
sealed partial class Room {
    const int OutfitBytes=28;
    [DllImport("PolyView.dll")] static extern void NetLooks(byte[] looks);
    volatile byte[] appearances;
    byte[] appliedLooks;
    record Destination(string Host,string Invite,string Scene);
    internal static int Portal(string url,bool check){
        try{
            var match=Regex.Match(url,@"\Apolyblock://play/([a-f0-9]{64})/?\z");
            if(!match.Success)throw new Exception("Invalid Play link.");
            var api=new Uri(File.ReadAllText("portal.txt").Trim());
            if(api.AbsoluteUri!="https://play.polyblock-games.workers.dev/"&&!(check&&api.IsLoopback&&api.Scheme=="http"))throw new Exception("Invalid portal address.");
            using var http=new HttpClient(new HttpClientHandler{AllowAutoRedirect=false}){Timeout=TimeSpan.FromSeconds(12)};
            using var content=new StringContent(System.Text.Json.JsonSerializer.Serialize(new{id=match.Groups[1].Value,version=3}),System.Text.Encoding.UTF8,"application/json");
            using var reply=http.PostAsync(new Uri(api,"/api/redeem"),content).GetAwaiter().GetResult();
            if(reply.StatusCode==System.Net.HttpStatusCode.Conflict)throw new Exception("Update Polyblock Player from the website and press Play again.");
            if(!reply.IsSuccessStatusCode)throw new Exception("Play link expired or already used. Press Play again.");
            var destination=reply.Content.ReadFromJsonAsync<Destination>().GetAwaiter().GetResult();
            if(destination.Host=="solo"){
                var source=Place.Decode(destination.Scene);
                if(source.Parts.Count<1)throw new InvalidDataException("Empty game.");
                var scene=new Place{Terrain=source.Terrain};
                foreach(var p in source.Parts){
                    var block=new Part{Name=p.Name,
                        Position=p.Position,Orientation=p.Orientation,Size=p.Size,Shape=p.Shape,
                        Material=p.Material,RGB=p.RGB,CanCollide=p.CanCollide,SpawnLocation=p.SpawnLocation,Anchored=true};
                    scene.Parts.Add(block);
                }
                if(!scene.Valid())throw new InvalidDataException("Unsupported game.");
                return PlayWindow.PlayPublished(scene,check);
            }
            if(destination.Host=="worker"){
                using var room=OpenCloud(api,destination.Invite).GetAwaiter().GetResult();
                return PlayWindow.PlayOnline(room,check);
            }
            throw new InvalidDataException("Unsupported game service.");
        }catch(Exception ex){
            if(check)File.WriteAllText($"launch-error-{Environment.ProcessId}.log",ex.Message);
            else MessageBox.Show(ex.Message,"Polyblock Player");
            return 1;
        }
    }
}
