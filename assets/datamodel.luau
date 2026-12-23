-- Authoring model for trusted local places. The native loader retains the
-- finalizer and runs it once, after the place returns its landing callback.
local emit,live,audio,interact = ...
local sit
local mechanism={WeldConstraint=1,HingeConstraint=2,SpringConstraint=3,RopeConstraint=4,BallSocketConstraint=5}
local records, objects = {}, {}
local locked = false
local methods, meta = {}, {}
local function record(object)
    local r = records[object]
    assert(r and not r.dead, "Invalid or destroyed instance")
    return r
end

local function signal()
    local listeners = {}
    local function connect(_, fn)
        assert(type(fn) == "function", "Expected a listener")
        local token = {}
        listeners[token] = fn
        return table.freeze({Disconnect = function() listeners[token] = nil end})
    end
    return table.freeze({Connect = connect}), function(...)
        for token, fn in table.clone(listeners) do
            if listeners[token] then
                if live then task.spawn(fn,...) else fn(...) end
            end
        end
    end
end

function methods:GetChildren()
    return table.clone(record(self).children)
end
function methods:FindFirstChild(name)
    for _, item in record(self).children do
        if item.Name == name then return item end
    end
end
function methods:IsDescendantOf(ancestor)
    local item = record(self).parent
    while item do
        if item == ancestor then return true end
        item = record(item).parent
    end
    return false
end
function methods:IsA(class)
    local kind = record(self).class
    return class == kind or class == "Instance" or (class == "Part" and (kind == "SpawnLocation" or kind=="Seat" or kind=="VehicleSeat"))
end
function methods:GetFullName()
    local names, item = {}, self
    while item do
        table.insert(names, 1, item.Name)
        item = item.Parent
    end
    return table.concat(names, ".")
end
local function move(object, parent)
    local r = record(object)
    local old = r.parent
    if old == parent then return end
    if parent ~= nil then
        record(parent)
        assert(parent ~= object and not parent:IsDescendantOf(object), "Parent cycle")
    end
    if old then
        local list = record(old).children
        table.remove(list, table.find(list, object))
    end
    r.parent = parent
    if parent then table.insert(record(parent).children, object) end
    if old then record(old).fireRemoved(object) end
    if parent and r.parent == parent then record(parent).fireAdded(object) end
    r.fireChanged("Parent")
end
function methods:Destroy()
    local r = record(self)
    assert(not locked and not r.fixed and not r.removing, "Cannot destroy instance")
    r.removing = true
    move(self,nil)
    for _, child in self:GetChildren() do child:Destroy() end
    if r.class=="Sound" then r.props.Stop() end
    r.dead = true
end
function meta.__index(self,key)
    local r = record(self)
    if mechanism[r.class] and (key=="Attachment0" or key=="Attachment1") then return r[key] end
    if key=="Occupant" and (r.class=="Seat" or r.class=="VehicleSeat") then return r.occupant end
    if key == "ClassName" then return r.class end
    if key == "Parent" then return r.parent end
    if methods[key] then return methods[key] end
    if key=="SparkleColor" and r.class=="Sparkles" then return r.props.Color end
    if r.props[key] ~= nil then return r.props[key] end
    return self:FindFirstChild(key)
end
local function number(v)
    return type(v) == "number" and math.abs(v) <= 5000
end
local vectorMeta={}
local function vector(x,y,z)
    assert(number(x) and number(y) and number(z), "Invalid Vector3")
    return table.freeze(setmetatable({X=x,Y=y,Z=z},vectorMeta))
end
function vectorMeta.__add(a,b) return vector(a.X+b.X,a.Y+b.Y,a.Z+b.Z) end
function vectorMeta.__sub(a,b) return vector(a.X-b.X,a.Y-b.Y,a.Z-b.Z) end
function vectorMeta.__unm(a) return vector(-a.X,-a.Y,-a.Z) end
function vectorMeta.__mul(a,b)
    if type(a)=="number" then a,b=b,a end
    return vector(a.X*b,a.Y*b,a.Z*b)
end
function vectorMeta.__div(a,b) return vector(a.X/b,a.Y/b,a.Z/b) end
table.freeze(vectorMeta)
Vector3 = table.freeze({new=vector,zero=vector(0,0,0)})
local materials = table.freeze({Plastic=0,Grass=7,Wood=8,Concrete=9,Brick=10,Metal=11,
    Rock=12,Planks=13,Snow=14,Sand=15,Leaves=16,DiamondPlate=17})
local faces=table.freeze({Right=0,Top=1,Back=2,Left=3,Bottom=4,Front=5})
local effects={PointLight=true,SpotLight=true,SurfaceLight=true,ParticleEmitter=true,Fire=true,Smoke=true,Sparkles=true}
Enum = table.freeze({
    KeyCode=table.freeze({E="E",F="F",Q="Q",X="X",G="G"}),
    EasingStyle=table.freeze({Linear="Linear",Quad="Quad",Sine="Sine",Cubic="Cubic"}),
    EasingDirection=table.freeze({In="In",Out="Out",InOut="InOut"}),
    PlaybackState=table.freeze({Begin="Begin",Playing="Playing",Delayed="Delayed",Paused="Paused",Cancelled="Cancelled",Completed="Completed"}),
    NormalId=faces,Material=materials,Surface=table.freeze({Smooth=0,Stud=1,Decor=2,
    Water=3,Ferry=4,Finish=5,Trigger=6})})
local presets={Click=1,Chime=2,Door=3,Success=4,Hum=5,Splash=6,PaddleA=7,PaddleB=8,Jump=9,Land=10,Footstep=11}
local sounds={}
local function setupSound(obj,r,p)
    local id=#objects
    p.SoundId,p.Volume,p.PlaybackSpeed,p.Looped="Click",.6,1,false
    p.Playing,p.IsPlaying,p.IsPaused=false,false,false
    p.TimePosition,p.TimeLength=0,audio(id,0,1,1,1,false)
    local function command(cmd)
        local duration=audio(id,cmd,presets[p.SoundId],p.Volume,p.PlaybackSpeed,p.Looped)
        assert(duration>0,"Cannot play sound (32 simultaneous voices)")
        p.TimeLength=duration
    end
    local function state(playing,paused)
        p.Playing,p.IsPlaying,p.IsPaused=playing,playing,paused
        sounds[obj]=(playing or paused) and r or nil
    end
    for _,name in {"Ended","Played","Paused","Resumed","Stopped","DidLoop"} do
        p[name],r[name]=signal()
    end
    function p.Play()
        command(1)
        p.TimePosition=0
        state(true,false)
        r.Played(p.SoundId)
    end
    function p.Pause()
        if p.Playing then command(3) state(false,true) r.Paused(p.SoundId) end
    end
    function p.Resume()
        if p.IsPaused then command(4) state(true,false) r.Resumed(p.SoundId) end
    end
    function p.Stop()
        command(2)
        p.TimePosition=0
        state(false,false)
        r.Stopped(p.SoundId)
    end
    function r.updateSound(key)
        if key=="SoundId" or key=="Looped" then
            if p.Playing then p.Play() else
                if p.IsPaused then p.Stop() end
                command(0)
            end
        elseif p.Playing or p.IsPaused then command(5) end
    end
    function r.advance(dt)
        if not p.Playing then return end
        p.TimePosition+=dt*p.PlaybackSpeed
        if p.TimePosition>=p.TimeLength then
            if p.Looped then
                p.TimePosition%=p.TimeLength
                r.DidLoop(p.SoundId)
            else
                command(2)
                state(false,false)
                p.TimePosition=0
                r.Ended(p.SoundId)
            end
        end
    end
end
function meta.__newindex(self,key,value)
    local r = record(self)
    if r.localPlayer and key=="Team" then
        assert(value==nil or (record(value).class=="Team" and value.Parent==game.Teams),"Expected a team in Teams")
        if value~=r.props.Team then r.props.Team=value r.fireChanged("Team") end
        return
    end
    assert(not locked and not r.fixed and not r.removing, "Instance is read-only")
    if key == "Parent" then
        if value ~= nil then assert(not record(value).removing,"Parent is being destroyed") end
        move(self,value)
        return
    end
    local props = r.props
    if key=="SparkleColor" and r.class=="Sparkles" then key="Color" end
    if mechanism[r.class] and (key=="Attachment0" or key=="Attachment1") then
        assert(value==nil or record(value).class=="Attachment","Expected Attachment")
        r[key]=value
        r.fireChanged(key)
        return
    end
    assert(props[key] ~= nil, "Unknown property")
    if key=="Value" and r.class=="IntValue" then
        assert(type(value)=="number" and value%1==0 and math.abs(value)<=9007199254740991,"Expected integer")
    elseif key == "Name" then
        assert(type(value) == "string" and #value > 0 and #value <= 100,"Invalid name")
    elseif key=="SpawnTeam" then
        assert(type(value)=="string" and #value<=400,"Invalid team name")
    elseif key=="ActionText" or key=="ObjectText" or key=="ToolTip" then
        assert(type(value)=="string" and #value<=240,"Text too long")
    elseif key=="KeyboardKeyCode" then
        assert(Enum.KeyCode[value],"Unsupported prompt key")
    elseif key=="HoldDuration" then
        assert(number(value) and value>=0 and value<=60,"Invalid duration")
    elseif key=="Sword" or key=="Disabled" or key=="RequiresLineOfSight" or key=="RequiresHandle" or key=="ManualActivationOnly" then
        assert(type(value)=="boolean","Expected boolean")
    elseif key=="Joint" then
        assert(value=="None" or value=="Weld" or value=="DriveWheel" or value=="SteeringWheel","Invalid joint")
    elseif key=="HeadsUpDisplay" then
        assert(type(value)=="boolean","Expected boolean")
    elseif key=="AssemblyLinearVelocity" or key=="AssemblyAngularVelocity" or key=="Axis" then
        value=vector(value.X,value.Y,value.Z)
        if key=="Axis" then assert(value.X^2+value.Y^2+value.Z^2>.000001,"Zero axis")
        elseif key=="AssemblyLinearVelocity" then r.writeV=true else r.writeW=true end
    elseif key=="BreakForce" or key=="Length" or key=="FreeLength" or key=="Damping" or key=="Stiffness" or key=="MotorMaxTorque" then
        assert(type(value)=="number" and value>=0 and value<=1000000,"Invalid constraint setting")
    elseif key=="AngularVelocity" then
        assert(number(value) and math.abs(value)<=500,"Invalid angular velocity")
    elseif key=="PhysicalWheels" or key=="DamageEnabled" then
        assert(type(value)=="boolean","Expected boolean")
    elseif key=="TireGrip" then
        assert(number(value) and value>=0 and value<=3,"Invalid tire grip")
    elseif key=="Torque" or key=="MaxSpeed" or key=="TurnSpeed" then
        assert(number(value) and value>=0 and value<=({Torque=500,MaxSpeed=180,TurnSpeed=6})[key],"Invalid drive setting")
    elseif key=="ThrottleFloat" or key=="SteerFloat" or key=="Throttle" or key=="Steer" then
        assert(number(value) and math.abs(value)<=1,"Expected input from -1 to 1")
        if key=="ThrottleFloat" or key=="Throttle" then r.throttle=value else r.steer=value end
    elseif key=="Playing" then
        assert(type(value)=="boolean","Expected boolean")
        if value then props.Play() else props.Stop() end
        return
    elseif key=="CursorIcon" then
        assert(value=="Hand" or value=="Cross" or value=="Arrow","Unsupported cursor")
    elseif key=="SoundId" then
        assert(presets[value],"Unknown built-in SoundId")
    elseif key=="MaxActivationDistance" then
        assert(number(value) and value>=0,"Invalid activation distance")
    elseif key=="PlaybackSpeed" then
        assert(number(value) and value>=.25 and value<=4,"Invalid playback speed")
    elseif key=="Volume" then
        assert(number(value) and value>=0 and value<=10,"Invalid volume")
    elseif key=="Enabled" or key=="CanCollide" or key=="Looped" then
        assert(type(value)=="boolean","Expected boolean")
    elseif key=="Face" then
        assert(number(value) and value%1==0 and value>=0 and value<=5,"Invalid face")
    elseif key=="Heat" or key=="RiseVelocity" then
        assert(number(value) and math.abs(value)<=25,"Invalid velocity")
    elseif key=="SecondaryColor" then
        assert(type(value)=="number" and value%1==0 and value>=0 and value<=0xffffff,"Invalid color")
    elseif key=="Brightness" or key=="Range" or key=="Rate" or key=="Lifetime" or key=="Speed" or key=="Angle" or key=="Opacity" or (key=="Size" and effects[r.class]) then
        local limit=({Brightness=20,Range=100,Rate=100,Lifetime=10,Speed=100,Size=r.class=="ParticleEmitter" and 10 or 30,Angle=180,Opacity=1})[key]
        assert(number(value) and value>=0 and value<=limit,"Effect value out of range")
    elseif key=="Shape" then
        assert(value==0 or value==1 or value==2,"Unsupported shape")
    elseif key == "Position" or key == "Size" or key=="Orientation" then
        value = vector(value.X,value.Y,value.Z)
        if key == "Size" then assert(math.min(value.X,value.Y,value.Z)>0,"Invalid size") end
    elseif key == "Anchored" then
        assert(type(value)=="boolean","Expected boolean")
    elseif key == "TeamColor" or key == "Color" or key == "Material" or key == "Surface" or key == "Tag" then
        local max = ({TeamColor=0xffffff,Color=0xffffff,Material=17,Surface=6,Tag=2147483647})[key]
        assert(type(value)=="number" and value%1==0 and value>=0 and value<=max,"Invalid number")
        if key == "Material" then assert(value==0 or value>=7,"Invalid material") end
    else
        error("Read-only property")
    end
    if props[key] ~= value then
        props[key]=value
        if r.updateSound then r.updateSound(key) end
        r.fireChanged(key)
    end
end
meta.__metatable = "Instance"
local function make(class,parent,fixed)
    assert(not locked and #objects<12000,"Place locked or too large")
    local obj = setmetatable({},meta)
    local props = {Name=class}
    local r = {props=props,class=class,children={},fixed=fixed}
    records[obj]=r
    table.insert(objects,obj)
    props.ChildAdded,r.fireAdded=signal()
    props.ChildRemoved,r.fireRemoved=signal()
    props.Changed,r.fireChanged=signal()
    if class=="Team" then
        props.TeamColor=0x557587
        props.GetPlayers=function()
            local list={}
            for _,p in game.Players:GetPlayers() do if p.Team==obj then table.insert(list,p) end end
            return list
        end
    elseif class=="IntValue" then props.Value=0
    elseif class=="Attachment" then
        props.Position,props.Axis=Vector3.zero,vector(1,0,0)
    elseif mechanism[class] then
        props.Enabled,props.BreakForce,props.IsBroken,props.CurrentLength=true,0,false,0
        props.Broken,r.breakJoint=signal()
        if class=="HingeConstraint" then props.AngularVelocity,props.MotorMaxTorque=0,0 end
        if class=="RopeConstraint" then props.Length=5 end
        if class=="SpringConstraint" then props.FreeLength,props.Stiffness,props.Damping=3,600,35 end
    elseif class=="Sound" then setupSound(obj,r,props)
    elseif class=="ProximityPrompt" then
        props.Enabled,props.ActionText,props.ObjectText=true,"Interact",""
        props.MaxActivationDistance,props.HoldDuration,props.KeyboardKeyCode,props.RequiresLineOfSight=10,0,"E",true
        for _,name in {"Triggered","TriggerEnded","PromptShown","PromptHidden","PromptButtonHoldBegan","PromptButtonHoldEnded"} do
            props[name],r[name]=signal()
        end
    elseif class=="Tool" then
        props.Enabled,props.RequiresHandle,props.ManualActivationOnly,props.ToolTip=true,true,false,""
        for _,name in {"Equipped","Unequipped","Activated","Deactivated"} do
            props[name],r[name]=signal()
        end
        props.Sword=false
        function props.Activate()
            if not r.active and props.Enabled and r.parent and record(r.parent).props.Humanoid then
                r.active=true
                if props.Sword then interact(16) end
                r.Activated()
            end
        end
        function props.Deactivate()
            if r.active then r.active=false r.Deactivated() end
        end
    elseif class=="ClickDetector" then
        props.CursorIcon,props.MaxActivationDistance="Hand",32
        for _,name in {"MouseClick","RightMouseClick","MouseHoverEnter","MouseHoverLeave"} do
            props[name],r[name]=signal()
        end
    elseif class=="PointLight" or class=="SpotLight" or class=="SurfaceLight" then
        props.Enabled,props.Color,props.Brightness,props.Range=true,0xffffff,2,12
        if class~="PointLight" then props.Face,props.Angle=faces.Bottom,class=="SpotLight" and 60 or 100 end
    elseif class=="Fire" then
        props.Enabled,props.Color,props.SecondaryColor,props.Size,props.Heat=true,0xff7318,0xffd34c,4,7
    elseif class=="Smoke" then
        props.Enabled,props.Color,props.Size,props.RiseVelocity,props.Opacity=true,0x777d88,3,3,.45
    elseif class=="Sparkles" then
        props.Enabled,props.Color=true,0xffdd55
    elseif class=="ParticleEmitter" then
        props.Enabled,props.Color,props.Rate,props.Lifetime,props.Speed,props.Size=true,0xffffff,18,1.6,4,.55
    elseif obj:IsA("Part") then
        props.Position,props.Size=vector(0,0,0),vector(4,1,2)
        props.CanCollide,props.Shape,props.Orientation=true,0,vector(0,0,0)
        props.AssemblyLinearVelocity,props.AssemblyAngularVelocity=Vector3.zero,Vector3.zero
        props.Joint="None"
        if class=="VehicleSeat" then
            props.MaxSpeed,props.Torque,props.TurnSpeed=48,24,1.6
            props.HeadsUpDisplay,props.AreHingesDetected,props.Speed=true,0,0
            props.ThrottleFloat,props.SteerFloat,props.Throttle,props.Steer=0,0,0,0
            props.PhysicalWheels,props.DamageEnabled,props.Damage=false,false,0
            props.TireGrip=1
        end
        if class=="Seat" or class=="VehicleSeat" then
            props.Disabled=false
            props.Size=vector(2,1,2)
            props.Sit=function(_,humanoid) sit(obj,humanoid) end
        end
        if class=="SpawnLocation" then props.SpawnTeam="" end
        props.Touched,r.touch=signal()
        props.Anchored,props.Color,props.Material,props.Surface,props.Tag=class~="VehicleSeat",0xffffff,0,0,0
    end
    if parent ~= nil then move(obj,parent) end
    return obj
end
Instance = table.freeze({new=function(class,parent)
    assert(class=="Part" or class=="SpawnLocation" or class=="Folder" or class=="Model" or (live and (class=="Team" or class=="IntValue" or class=="Attachment" or mechanism[class] or class=="ProximityPrompt" or class=="VehicleSeat" or class=="Seat" or class=="Tool" or class=="Script" or class=="Sound" or class=="ClickDetector" or effects[class])),"Unsupported class")
    return make(class,parent,false)
end})
game = make("DataModel",nil,true)
local services={}
for _, class in {"Workspace","Players","Teams","Lighting","ReplicatedStorage","ServerStorage",
    "ServerScriptService","StarterGui","StarterPack","StarterPlayer","SoundService"} do
    services[class]=make(class,game,true)
end
workspace=services.Workspace
make("Camera",workspace,true)
function methods:GetService(name)
    assert(self==game and services[name],"Unknown service")
    return services[name]
end

-- Compatibility helper. Existing geometry now goes through the same tree.
function box(x,y,z,w,h,d,rgb,surface,tag,material)
    local part=Instance.new("Part")
    part.Position,part.Size=vector(x,y,z),vector(w,h,d)
    part.Color,part.Tag=rgb,tag or 0
    part.Surface=surface==7 and 0 or surface or 0
    part.Material=surface==7 and 7 or material or 0
    part.Parent=workspace
    return part
end

if live then
    local clock, queue, visible = 0, {}, {}
    local run=make("RunService",game,true)
    services.RunService=run
    local heartbeat,fire=signal()
    record(run).props.Heartbeat=heartbeat
    local function resume(thread,...)
        local ok,delay=coroutine.resume(thread,...)
        if not ok then warn(delay)
        elseif coroutine.status(thread)~="dead" then
            assert(#queue<4096,"Too many scheduled tasks")
            table.insert(queue,{thread,clock+math.max(tonumber(delay) or 0,0),clock})
        end
    end
    task=table.freeze({
        spawn=function(fn,...) local t=coroutine.create(fn) resume(t,...) return t end,
        wait=function(seconds) return coroutine.yield(seconds or 0) end,
    })
    wait=task.wait
    Color3=table.freeze({
        fromRGB=function(r,g,b)
            local function byte(v) return math.clamp(math.round(v),0,255) end
            return byte(r)*65536+byte(g)*256+byte(b)
        end,
        new=function(r,g,b) return Color3.fromRGB(r*255,g*255,b*255) end,
    })
    local backpack=make("Backpack",nil,true)
    local character=make("Model",nil,true)
    local _,replica=interact(17)
    local hp,maxHp=100,100
    local changed,healthChanged=signal()
    local died,death=signal()
    local humanoid={Name="Humanoid",ClassName="Humanoid",Parent=character,Sit=false,HealthChanged=changed,Died=died}
    local function setHealth(n)
        local value=math.clamp(n,0,maxHp)
        if value==hp then return end
        hp=value
        healthChanged(value)
        if value==0 then death() end
    end
    function humanoid:TakeDamage(n)
        assert(type(n)=="number" and n>=0,"Expected nonnegative damage")
        setHealth(hp-n)
    end
    setmetatable(humanoid,{
        __metatable="Humanoid",
        __index=function(_,key)
            if key=="Health" then return hp elseif key=="MaxHealth" then return maxHp end
        end,
        __newindex=function(self,key,n)
            if key=="MaxHealth" then
                assert(number(n) and n>0,"Invalid MaxHealth")
                maxHp=n
                setHealth(hp)
            elseif key=="Health" then
                assert(type(n)=="number" and n==n,"Invalid Health")
                setHealth(n)
            else rawset(self,key,n) end
        end
    })
    record(character).props.Humanoid=humanoid
    local player=make("Player",services.Players,true)
    local info=record(player).props
    local id,paired=interact(11)
    record(player).localPlayer=true
    info.Name,info.UserId,info.Character,info.Backpack="Player"..id,id,character,backpack
    local players=record(services.Players).props
    local teams=record(services.Teams).props
    local peer
    local added,removed
    players.PlayerAdded,added=signal()
    players.PlayerRemoving,removed=signal()
    players.GetPlayers=function()
        if not peer then return {player} end
        return if id==1 then {player,peer} else {peer,player}
    end
    teams.GetTeams=function()
        local list={}
        for _,t in record(services.Teams).children do
            if t:IsA("Team") then table.insert(list,t) end
        end
        return list
    end
    local function syncPeer(team,health,maximum,x,y,z,...)
        if not team then
            if peer then
                local old=peer
                peer=nil
                removed(old)
                move(old,nil)
            end
            return
        end
        local joining=not peer
        if joining then
            peer=make("Player",nil,true)
            local p=record(peer).props
            p.Name,p.UserId="Player"..(3-id),3-id
            p.Character=make("Model",nil,true)
            record(p.Character).props.Humanoid={Name="Humanoid",ClassName="Humanoid",
                TakeDamage=function(_,n)  end}
            local stats=make("Folder",peer,true)
            record(stats).props.Name="leaderstats"
        end
        local p=record(peer).props
        local nextTeam=services.Teams:FindFirstChild(team)
        if p.Team~=nextTeam then p.Team=nextTeam record(peer).fireChanged("Team") end
        p.Character.Humanoid.Health,p.Character.Humanoid.MaxHealth=health,maximum
        record(p.Character).props.Position=table.freeze({X=x,Y=y,Z=z})
        local values={...}
        local folder=peer.leaderstats
        local children=record(folder).children
        for i=1,#values,2 do
            local stat=children[(i+1)/2] or make("IntValue",folder,true)
            local r=record(stat)
            r.props.Name=values[i]
            local n=tonumber(values[i+1]) or 0
            if r.props.Value~=n then r.props.Value=n r.fireChanged("Value") end
        end
        while #children>#values/2 do move(children[#children],nil) end
        if joining then move(peer,services.Players) added(peer) end
    end
    local columns={}
    local function updateHud()
        if paired then syncPeer(interact(12)) end
        local health,kills,outs,otherKills,otherOuts=interact(15)
        if health then
            setHealth(health)
            local function scores(p,k,w)
                if not p then return end
                local folder=p:FindFirstChild("leaderstats")
                if not folder then return end
                local function assign(name,n)
                    local stat=folder:FindFirstChild(name)
                    if stat and stat:IsA("IntValue") then
                        local r=record(stat)
                        if r.props.Value~=n then r.props.Value=n r.fireChanged("Value") end
                    end
                end
                assign("KOs",k) assign("WOs",w)
            end
            scores(player,kills,outs)
            scores(peer,otherKills,otherOuts)
        end
        table.clear(columns)
        local folder=player:FindFirstChild("leaderstats")
        if folder and folder:IsA("Folder") then
            for _,stat in record(folder).children do
                if stat:IsA("IntValue") then
                    table.insert(columns,stat.Name)
                    table.insert(columns,tostring(stat.Value))
                    if #columns==8 then break end
                end
            end
        end
        interact(10,hp/maxHp,table.unpack(columns))
        if info.Team and (records[info.Team].dead or info.Team.Parent~=services.Teams) then player.Team=nil end
        interact(13,info.Team and info.Team.Name or "",hp,maxHp,info.Team and info.Team.TeamColor or -1)
        local all=players.GetPlayers()
        local groups=teams.GetTeams()
        local function row(name,color,userId,members)
            local cells={}
            for i=1,#columns,2 do
                local total
                for _,member in members do
                    local stats=member:FindFirstChild("leaderstats")
                    local v=stats and stats:FindFirstChild(columns[i])
                    if v and v:IsA("IntValue") then total=(total or 0)+v.Value end
                end
                table.insert(cells,total and tostring(total) or "")
            end
            interact(14,name,color,userId,table.unpack(cells))
        end
        local function group(team)
            local members={}
            for _,member in all do if member.Team==team then table.insert(members,member) end end
            if team then row(team.Name,team.TeamColor,0,members)
            elseif #groups>0 and #members>0 then row("Neutral",0x596a75,0,members) end
            for _,member in members do row(member.Name,0,member.UserId,{member}) end
        end
        for _,team in groups do group(team) end
        group(nil)
    end
    record(services.Players).props.LocalPlayer=player
    local seated,cooldown=nil,{}
    local function stand()
        if not seated then return end
        local old=seated
        seated=nil
        humanoid.Sit=false
        humanoid.SeatPart=nil
        cooldown[old]=clock+3
        local r=records[old]
        r.occupant=nil
        if not r.dead then r.fireChanged("Occupant") end
    end
    sit=function(part,who)
        local r=record(part)
        if who~=humanoid or r.props.Disabled or seated==part or (cooldown[part] or 0)>clock then return end
        stand()
        seated=part
        humanoid.Sit=true
        humanoid.SeatPart=part
        r.occupant=humanoid
        r.fireChanged("Occupant")
    end
    local slots,equipped={},nil
    local function unequip()
        if not equipped then return end
        local r=records[equipped]
        local previous=equipped
        equipped=nil
        if r.dead then return end
        r.props.Deactivate()
        if r.parent==character then move(previous,backpack) end
        r.Unequipped()
    end
    local function handle(tool)
        local h=tool:FindFirstChild("Handle")
        if h and h:IsA("Part") then return h end
    end
    function humanoid:EquipTool(tool)
        if not tool or tool==equipped or tool.ClassName~="Tool" then return end
        if tool.RequiresHandle and not handle(tool) then return end
        unequip()
        equipped=tool
        move(tool,character)
        record(tool).Equipped()
    end
    function humanoid:UnequipTools() unequip() end
    local shown,holding,triggered,elapsed
    local function endHold()
        if shown and not shown.dead then
            if holding and shown.props.HoldDuration>0 then shown.PromptButtonHoldEnded(player) end
            if triggered then shown.TriggerEnded(player) end
        end
        holding,triggered,elapsed=false,false,0
    end
    local function present(dt,ground,button)
        local slot,release,jump,reset=interact(0)
        if reset then unequip() if not interact(15) then setHealth(maxHp) end end
        updateHud()
        if seated and (reset or jump or records[seated].dead or seated.Disabled or not humanoid.Sit) then stand() end
        local hit=visible[ground]
        if not seated and not jump and not reset and hit and (records[hit].class=="Seat" or records[hit].class=="VehicleSeat") then sit(hit,humanoid) end
        local index=seated and table.find(visible,seated)
        if index then
            local p=seated.Position
            interact(1,true,p.X,p.Y+seated.Size.Y/2,p.Z,seated.Orientation.Y,index,seated.Orientation.X,seated.Orientation.Z,seated.Size.Y/2)
        else
            stand()
            interact(1,false)
        end
        if equipped and (records[equipped].dead or equipped.Parent~=character or (equipped.RequiresHandle and not handle(equipped))) then unequip() end
        table.clear(slots)
        for _,tool in objects do
            local r=records[tool]
            if not r.dead and r.class=="Tool" then
                if r.parent==services.StarterPack then move(tool,backpack) end
                if (r.parent==backpack or r.parent==character) and #slots<9 then table.insert(slots,tool) end
            end
        end
        if hp<=0 then slot=0 unequip() end
        if slots[slot] then
            if slots[slot]==equipped then unequip() else humanoid:EquipTool(slots[slot]) end
        end
        if equipped then
            if button==1 and not equipped.ManualActivationOnly then equipped:Activate() end
            if release or not equipped.Enabled then equipped:Deactivate() end
        end
        for i,tool in slots do
            if not records[tool].dead then
                local h=handle(tool)
                local size=h and h.Size or Vector3.zero
                interact(2,i,tool.Name,tool.ToolTip,tool==equipped,size.X,size.Y,size.Z,h and h.Color or 0,tool.Sword and tool.Enabled)
            end
        end
        local nearest,best=nil,math.huge
        for i,part in visible do
            for _,child in records[part].children do
                local r=records[child]
                if r.class=="ProximityPrompt" and r.props.Enabled then
                    local d=interact(3,i,r.props.MaxActivationDistance,r.props.RequiresLineOfSight)
                    if d and d<best then nearest,best=r,d end
                end
            end
        end
        if nearest~=shown then
            endHold()
            if shown and not shown.dead then shown.PromptHidden() end
            shown=nearest
            if shown then shown.PromptShown("Keyboard") end
        end
        if shown and not shown.dead then
            local p=shown.props
            local down=interact(4,string.byte(p.KeyboardKeyCode),p.ObjectText,p.ActionText,
                p.HoldDuration>0 and math.min(elapsed/p.HoldDuration,1) or 0)
            if down then
                if not holding and p.HoldDuration>0 then shown.PromptButtonHoldBegan(player) end
                holding=true
                elapsed+=dt
                if not triggered and elapsed>=p.HoldDuration then
                    triggered=true
                    shown.Triggered(player)
                end
            else endHold() end
        end
    end
    local tweens={}
    local service=make("TweenService",game,true)
    services.TweenService=service
    TweenInfo=table.freeze({new=function(duration,style,direction,repeats,reverses,delay)
        duration,style,direction=duration or 1,style or "Quad",direction or "Out"
        repeats,delay=repeats or 0,delay or 0
        assert(number(duration) and duration>=0 and number(delay) and delay>=0,"Invalid duration")
        assert(number(repeats) and repeats%1==0 and repeats>=-1,"Invalid repeat count")
        assert(Enum.EasingStyle[style] and Enum.EasingDirection[direction],"Unsupported easing")
        return table.freeze({Time=duration,EasingStyle=style,EasingDirection=direction,
            RepeatCount=repeats,Reverses=reverses or false,DelayTime=delay})
    end})
    local function ease(t,style,direction)
        local function curve(a)
            if style=="Sine" then return 1-math.cos(a*math.pi/2) end
            if style=="Quad" then return a*a end
            if style=="Cubic" then return a*a*a end
            return a
        end
        if direction=="Out" then return 1-curve(1-t) end
        if direction=="InOut" then return t<.5 and curve(t*2)/2 or 1-curve(2-t*2)/2 end
        return curve(t)
    end
    record(service).props.GetValue=function(_,alpha,style,direction)
        return ease(math.clamp(alpha,0,1),style,direction)
    end
    local function interpolate(k,a,b,t)
        if t==1 then return b end
        if t==0 then return a end
        if k=="Color" or k=="SecondaryColor" or k=="SparkleColor" then
            local function channel(scale)
                local x,y=math.floor(a/scale)%256,math.floor(b/scale)%256
                return x+(y-x)*t
            end
            return Color3.fromRGB(channel(65536),channel(256),channel(1))
        end
        return a+(b-a)*t
    end
    record(service).props.Create=function(_,target,info,goals)
        record(target)
        assert(type(info)=="table" and info.Time and type(goals)=="table" and next(goals),"Invalid tween")
        goals=table.clone(goals)
        for key,value in goals do
            local current=target[key]
            assert((type(current)=="number" and number(value)) or
                ((key=="Color" or key=="SecondaryColor" or key=="SparkleColor") and type(value)=="number") or
                (getmetatable(current)==vectorMeta and getmetatable(value)==vectorMeta),"Unsupported tween property "..tostring(key))
        end
        local complete,notify=signal()
        local tween={Completed=complete,PlaybackState="Begin",Instance=target,TweenInfo=info}
        local time,cycle,start=0,0,{}
        function tween:Cancel()
            if not tweens[self] and self.PlaybackState~="Paused" then return end
            tweens[self]=nil
            self.PlaybackState="Cancelled"
            notify("Cancelled")
        end
        function tween:Pause()
            if tweens[self] then tweens[self]=nil self.PlaybackState="Paused" end
        end
        local function step(dt)
            if records[target].dead then tween:Cancel() return end
            time+=dt
            if time<info.DelayTime then return end
            local phase=info.Time==0 and (info.Reverses and 2 or 1) or (time-info.DelayTime)/info.Time
            local done=phase>=(info.Reverses and 2 or 1)
            local t=math.clamp(info.Reverses and phase>1 and 2-phase or phase,0,1)
            local alpha=ease(t,info.EasingStyle,info.EasingDirection)
            tween.PlaybackState="Playing"
            for key,value in goals do target[key]=interpolate(key,start[key],value,alpha) end
            if done and tweens[tween] then
                if cycle<info.RepeatCount or info.RepeatCount==-1 then
                    cycle+=1
                    time=0
                else
                    tweens[tween]=nil
                    tween.PlaybackState="Completed"
                    notify("Completed")
                end
            end
        end
        function tween:Play()
            if tweens[self] then return end
            for other,job in table.clone(tweens) do
                if other.Instance==target then
                    for k in goals do if job.goals[k]~=nil then other:Cancel() break end end
                end
            end
            if self.PlaybackState~="Paused" then
                time,cycle=0,0
                for key in goals do start[key]=target[key] end
            end
            self.PlaybackState=time<info.DelayTime and "Delayed" or "Playing"
            tweens[self]={step=step,goals=goals}
        end
        return tween
    end
    local last,hovered
    -- Parent joints bind in world space on the first simulation step.
    local joints={None=0,Weld=1,DriveWheel=2,SteeringWheel=3}
    local function anchorPoint(a)
        local parent=a.Parent
        local o,p=parent.Orientation,a.Position
        local x,y,z=math.rad(o.X),math.rad(o.Y),math.rad(o.Z)
        local u,v=p.X*math.cos(z)-p.Y*math.sin(z),p.Y*math.cos(z)+p.X*math.sin(z)
        local w=p.Z*math.cos(x)+v*math.sin(x)
        local t=parent.Position
        return t.X+u*math.cos(y)+w*math.sin(y),t.Y+v*math.cos(x)-p.Z*math.sin(x),t.Z+w*math.cos(y)-u*math.sin(y)
    end
    local function drawLinks(links)
        local budget=2000-#visible
        for _,r in links do
            if not r.props.Enabled or r.dead or not r.Attachment0 or not r.Attachment1 then continue end
            local spring=r.class=="SpringConstraint"
            if not spring and r.class~="RopeConstraint" then continue end
            local x,y,z=anchorPoint(r.Attachment0)
            local u,v,w=anchorPoint(r.Attachment1)
            local dx,dy,dz=u-x,v-y,w-z
            local len=math.sqrt(dx*dx+dy*dy+dz*dz)
            if len<.1 then continue end
            local hx,hz=dz,-dx
            local n=math.sqrt(hx*hx+hz*hz)
            if n<.001 then hx,hz=1,0 else hx,hz=hx/n,hz/n end
            local sag=math.sqrt(math.max(0,(r.props.Length or 0)^2-len^2))*.42
            local count=spring and 24 or 8
            local a,b,c=x,y,z
            for k=1,count do
                if budget<=0 then return end
                local t=k/count
                local side=spring and k<count and .18*(-1)^k or 0
                local l,m,h=x+t*dx+side*hx,y+t*dy-4*t*(1-t)*sag,z+t*dz+side*hz
                local i,j,o=l-a,m-b,h-c
                local length=math.sqrt(i*i+j*j+o*o)
                if length>.001 then
                    emit((l+a)/2,(m+b)/2,(h+c)/2,.08,.08,length+.06,-math.deg(math.asin(math.clamp(j/length,-1,1))),math.deg(math.atan2(i,o)),0,spring and 0x41658e or 0x875625,0,0,false,false)
                    budget-=1
                end
                a,b,c=l,m,h
            end
        end
    end
    local function assemblies(dt)
        local parts,links={},{}
        for id,obj in objects do
            local r=records[obj]
            r.physicsId=nil
            if not r.dead and mechanism[r.class] and r.props.Enabled and not r.props.IsBroken and obj:IsDescendantOf(workspace) then
                r.physicsId=id
                table.insert(links,r)
            elseif not r.dead and obj:IsA("Part") and obj:IsDescendantOf(workspace) then
                r.physicsId=id
                if r.class=="VehicleSeat" then r.props.AreHingesDetected=0 end
                table.insert(parts,obj)
            end
        end
        for _,obj in parts do
            local r=records[obj]
            local v=r.props
            local root,wheel=obj,0
            while root.Joint~="None" and root.Parent and root.Parent:IsA("Part") and root.ClassName~="VehicleSeat" do
                if joints[root.Joint]>=2 then wheel=records[root].physicsId end
                root=root.Parent
            end
            local vehicle=r.class=="VehicleSeat"
            if joints[v.Joint]>=2 and root.ClassName=="VehicleSeat" then records[root].props.AreHingesDetected+=1 end
            local t,s=0,0
            if vehicle then
                if not v.Disabled then
                    if seated==obj then t,s=interact(5) end
                    t,s=r.throttle or t,r.steer or s
                end
                r.throttle,r.steer=nil,nil
                v.ThrottleFloat,v.SteerFloat=t,s
                v.Throttle,v.Steer=math.round(t),math.round(s)
            end
            local p,a,d=v.Position,v.Orientation,v.Size
            local u,w=v.AssemblyLinearVelocity,v.AssemblyAngularVelocity
            interact(7,p.X,p.Y,p.Z,a.X,a.Y,a.Z,d.X,d.Y,d.Z,r.physicsId,records[root].physicsId,wheel,
                joints[v.Joint],v.Shape,v.CanCollide and v.Surface~=3 and 1 or 0,v.Anchored and 1 or 0,
                vehicle and 1 or 0,t,s,v.MaxSpeed or 0,v.Torque or 0,v.TurnSpeed or 0,v.TireGrip or 1,
                u.X,u.Y,u.Z,w.X,w.Y,w.Z,(r.writeV and 1 or 0)+(r.writeW and 2 or 0),v.PhysicalWheels and 1 or 0,v.DamageEnabled and 1 or 0,v.Damage or 0)
            r.writeV,r.writeW=nil,nil
        end
        local active={}
        for _,r in links do
            local a,b=records[r.Attachment0],records[r.Attachment1]
            local x,y=a and records[a.parent],b and records[b.parent]
            if x and y and x.physicsId and y.physicsId and x.props.Size and y.props.Size then
                local p,q,d=a.props.Position,b.props.Position,a.props.Axis
                local v=r.props
                interact(7,p.X,p.Y,p.Z,q.X,q.Y,q.Z,d.X,d.Y,d.Z,-r.physicsId,x.physicsId,y.physicsId,
                    mechanism[r.class],v.Length or 0,v.FreeLength or 0,v.Stiffness or 0,v.Damping or 0,
                    v.BreakForce,v.AngularVelocity or 0,v.MotorMaxTorque or 0,0,0,0,0,0,0,0,0,0,0,0,0,0)
                table.insert(active,r)
            end
        end
        interact(8,dt)
        for i,r in active do
            local length,broken=interact(9,#parts+i)
            r.props.CurrentLength=length
            if broken==1 then
                r.props.IsBroken=true
                r.props.Enabled=false
                r.breakJoint()
            end
        end
        for i,obj in parts do
            local r=records[obj]
            local v=r.props
            if not v.Anchored or v.Joint~="None" or r.class=="VehicleSeat" then
                local x,y,z,rx,ry,rz,speed,vx,vy,vz,wx,wy,wz,damage=interact(9,i)
                v.AssemblyLinearVelocity=vector(vx,vy,vz)
                v.AssemblyAngularVelocity=vector(wx,wy,wz)
                v.Position=vector(x,y,z)
                v.Orientation=vector(rx,ry,rz)
                if r.class=="VehicleSeat" then
                    if damage~=v.Damage then v.Damage=damage r.fireChanged("Damage") end
                    v.Speed=math.abs(speed)
                    if seated==obj and not v.Disabled then
                        interact(6,v.HeadsUpDisplay,speed,v.MaxSpeed,v.AreHingesDetected,speed*v.ThrottleFloat<0,v.Damage)
                    end
                end
            end
        end
        return active
    end
    local function detector(index,distance)
        local part=visible[index]
        if part and not records[part].dead then
            for _,child in records[part].children do
                local r=records[child]
                if r.class=="ClickDetector" and distance<=r.props.MaxActivationDistance then return r end
            end
        end
    end
    return function(delta,ground,hover,distance,click,clickDistance,button)
        if delta>0 then
            clock+=delta
            local now=detector(hover,distance)
            if hovered~=now then
                if hovered and not hovered.dead then hovered.MouseHoverLeave(player) end
                hovered=now
                if now and not now.dead then now.MouseHoverEnter(player) end
            end
            local receiver=detector(click,clickDistance)
            if receiver and not equipped then
                if button==1 then receiver.MouseClick(player) else receiver.RightMouseClick(player) end
            end
            for _,r in table.clone(sounds) do r.advance(delta) end
            for tw,job in table.clone(tweens) do
                if tweens[tw]==job then
                    local ok,err=pcall(job.step,delta)
                    if not ok then tw:Cancel() warn(err) end
                end
            end
            local hit=visible[ground]
            if hit and hit~=last and not records[hit].dead then record(hit).touch(player) end
            last=hit
            local pending=queue
            queue={}
            for _, job in pending do
                if job[2]<=clock then resume(job[1],clock-job[3]) else table.insert(queue,job) end
            end
            fire(delta)
        end
        local activeLinks=if replica then {} else assemblies(delta)
        table.clear(visible)
        for _,part in objects do
            if not records[part].dead and part:IsA("Part") and part:IsDescendantOf(workspace) then
                if replica then
                    local x,y,z,a,b,c,w,h,d,color,mode,solid,vx,vy,vz,wx,wy,wz=interact(18,#visible+1)
                    if x then
                        local props=record(part).props
                        props.Position,props.Orientation,props.Size=vector(x,y,z),vector(a,b,c),vector(w,h,d)
                        props.AssemblyLinearVelocity=vector(vx,vy,vz)
                        props.AssemblyAngularVelocity=vector(wx,wy,wz)
                        props.Color,props.CanCollide=color,solid==1
                        props.Material,props.Surface=if mode>=7 then mode else 0,if mode<7 then mode else 0
                    end
                end
                local p,s,o=part.Position,part.Size,part.Orientation
                table.insert(visible,part)
                emit(p.X,p.Y,p.Z,s.X,s.Y,s.Z,o.X,o.Y,o.Z,part.Color,
                    part.Material==0 and part.Surface or part.Material,part.Shape,
                    part.ClassName=="SpawnLocation",part.CanCollide,
                    part.SpawnTeam=="" and 1 or (info.Team and not records[info.Team].dead and part.SpawnTeam==info.Team.Name) and 2 or 0)
                for _,child in records[part].children do
                    local fx=records[child].props
                    local kind=records[child].class
                    if fx.Enabled and (kind=="SpotLight" or kind=="SurfaceLight") then
                        emit(p.X,p.Y,p.Z,fx.Range,fx.Brightness,fx.Angle,fx.Face,0,0,fx.Color,kind=="SpotLight" and -3 or -4,#visible-1)
                    elseif fx.Enabled and kind=="Fire" then
                        emit(p.X,p.Y+s.Y*.5,p.Z,fx.Size,fx.Heat,0,0,0,0,fx.Color,-5,fx.SecondaryColor)
                    elseif fx.Enabled and kind=="Smoke" then
                        emit(p.X,p.Y+s.Y*.5,p.Z,fx.Size,fx.RiseVelocity,fx.Opacity,0,0,0,fx.Color,-6,0)
                    elseif fx.Enabled and kind=="Sparkles" then
                        emit(p.X,p.Y,p.Z,s.X,s.Y,s.Z,0,0,0,fx.Color,-7,0)
                    elseif fx.Enabled and kind=="PointLight" then
                        emit(p.X,p.Y,p.Z,fx.Range,fx.Brightness,0,0,0,0,fx.Color,-1,0)
                    elseif fx.Enabled and records[child].class=="ParticleEmitter" then
                        emit(p.X,p.Y+s.Y*.5,p.Z,fx.Rate,fx.Lifetime,fx.Speed,fx.Size,0,0,fx.Color,-2,0)
                    end
                end
            end
        end
        drawLinks(activeLinks)
        present(delta,ground,button)
        return hovered and not hovered.dead and ({Hand=1,Cross=2,Arrow=3})[hovered.props.CursorIcon] or 0
    end
end

return function(x,y,z,callback)
    locked=true
    local spawn
    for _, obj in objects do
        if not records[obj].dead and obj:IsA("Part") and obj:IsDescendantOf(workspace) then
            local p,s=obj.Position,obj.Size
            local grass=obj.Material==7
            assert(not grass or obj.Surface==0,"Grass requires a smooth solid part")
            emit(p.X,p.Y,p.Z,s.X,s.Y,s.Z,obj.Color,grass and 7 or obj.Surface,obj.Tag,grass and 0 or obj.Material)
            if obj.ClassName=="SpawnLocation" then
                assert(not spawn,"Only one spawn is supported")
                spawn=obj
            end
        end
    end
    if spawn then
        local p=spawn.Position
        x,y,z=p.X,p.Y+spawn.Size.Y*.5,p.Z
    end
    return x,y,z,callback
end
