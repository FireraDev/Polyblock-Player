using System.Diagnostics;
sealed partial class PlayWindow {
    void CombatTest(Room room){
        string file="duel-"+room.Id;
        var clock=Stopwatch.StartNew();
        int[] v=new int[21];
        int phase=0,next=0,mine=(room.Id-1)*6;
        int lastHp=-1,lastEnemy=-1;
        bool wounded=false,dead=false,airborne=false,landed=false;
        if(room.Network)File.WriteAllText(file+"-physics.log","");
        void Key(Keys key,bool down)=>PostMessageW(view.Handle,down?0x100:0x101,(int)key,1);
        void Slash(){
            int point=(view.Height/2<<16)|view.Width/2;
            PostMessageW(view.Handle,0x201,1,point);
            PostMessageW(view.Handle,0x202,0,point);
            next=v[12]+34;
        }
        void Capture(string name){
            using var frame=new Bitmap(view.Width,view.Height);
            view.RefreshScene();view.DrawToBitmap(frame,new Rectangle(Point.Empty,frame.Size));
            frame.Save(file+"-"+name+".png");
        }
        File.WriteAllText(file+".log","");
        timer.Tick+=(s,e)=>{
            Room.ArenaInfo(v);
            void Trace(string name)=>File.AppendAllText(file+".log",name+" "+string.Join(" ",v)+"\n");
            if(clock.Elapsed.TotalSeconds>24)throw new Exception("Duel timeout "+phase+" "+string.Join(" ",v)+log.Text);
            if((!room.Online&&phase<10)||v[12]==0)return;
            if(phase>=5&&phase<=9&&!v.Skip(13).SequenceEqual(new[]{v[1],v[2],v[1],v[2],v[7],v[8],v[7],v[8]}))
                throw new Exception("Leaderboard mismatch "+string.Join(" ",v));
            if(lastHp!=v[0]||lastEnemy!=v[6]){
                Trace("Health");lastHp=v[0];lastEnemy=v[6];
            }
            if(room.Network){
                Runtime.Probe(FormattableString.Invariant($"local c=workspace.SupplyCrate assert(math.abs(c.Position.Y-({room.CrateY:R}))<0.001 and c.Color=={room.CrateColor:R},'World mismatch')"));
                File.AppendAllText(file+"-physics.log",$"{room.NetworkTick} {room.CrateY:R} {room.CrateColor}\n");
                if(!airborne&&room.CrateY>10){airborne=true;Capture("drop");}
                if(airborne&&room.CrateY<2)landed=true;
            }
            if(phase==0){
                if(room.Network){
                    Runtime.PlayHud(3,191);
                    foreach(char c in "Ready"+room.Id)Runtime.PlayHud(4,c);
                    Runtime.PlayHud(3,13);
                }
                Key(Keys.D1,true);Key(Keys.D1,false);phase++;
            }else if(phase==1&&v[mine+4]==1){
                Slash();phase++;
            }else if(phase==2&&v[12]>=next){
                if(v[0]!=100||v[6]!=100)throw new Exception("Out of range damage");
                Key(Keys.W,true);phase++;
            }else if(phase==3&&Math.Abs(v[mine+3])<345){
                Key(Keys.W,false);phase++;next=v[12]+15;
            }else if(phase==4&&Math.Abs(v[3]-v[9])<640&&v[12]>=next){
                Trace("In range");phase++;
            }else if(phase==5){
                if(room.Id==2&&v[0]==100&&v[12]>=next)Slash();
                if(v[0]==75&&v[6]>0&&room.Id==1&&v[12]>=next)Slash();
                if(v[6]==75&&!wounded){
                    wounded=true;Capture("hit");
                    Runtime.Probe("local a,b=table.unpack(game.Players:GetPlayers()) assert(a.Character.Humanoid.Health==75 and b.Character.Humanoid.Health==75) print('Both damaged')");
                }
                if(v[6]==0){
                    if(v[1]!=1||v[8]!=1||v[2]!=0||v[7]!=0)throw new Exception("Incorrect points");
                    dead=true;phase++;next=v[12]+15;
                }
            }else if(phase==6&&v[12]>=next){
                Capture("ko");
                Runtime.Probe("local a,b=table.unpack(game.Players:GetPlayers()) assert(b.Character.Humanoid.Health==0 and a.leaderstats.KOs.Value==1 and b.leaderstats.WOs.Value==1) print('KO verified')");
                phase++;
            }else if(phase==7&&v[6]==100&&v[9]>3100){
                phase++;next=v[12]+12;
            }else if(phase==8&&v[12]>=next){
                Runtime.Probe("local a,b=table.unpack(game.Players:GetPlayers()) assert(a.Character.Humanoid.Health==75 and b.Character.Humanoid.Health==100 and a.leaderstats.KOs.Value==1 and b.leaderstats.WOs.Value==1) print('Respawn verified')");
                Capture("respawn");phase++;
            }else if(phase==9&&v[12]>=next+10){
                if((room.Network&&(!landed||log.Text.Contains("World mismatch")))||log.Text.Contains("SupplyDrop running")||!wounded||!dead||!log.Text.Contains("Both damaged")||!log.Text.Contains("KO verified")||!log.Text.Contains("Respawn verified"))throw new Exception(log.Text);
                Trace("PASS");phase++;next=v[12]+50;
            }else if(phase==10&&v[12]>=next)Close();
        };
    }
}
