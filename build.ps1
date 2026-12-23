param([string]$LuauSource,[switch]$SkipInstaller,[string]$Out=(Join-Path $PSScriptRoot 'out'))
$ErrorActionPreference='Stop'
$Out=[IO.Path]::GetFullPath($Out)
$work=Join-Path $Out 'work'
$payload=Join-Path $work ('payload-'+[guid]::NewGuid())
New-Item -ItemType Directory -Path $payload -Force | Out-Null
function Invoke-BuildTool($tool,[string[]]$arguments){
    & $tool @arguments
    if($LASTEXITCODE -ne 0){throw "$tool failed with $LASTEXITCODE"}
}
$settings=@('-S',$PSScriptRoot,'-B',"$work/native",'-G','Visual Studio 17 2022','-A','x64')
if($LuauSource){
    $LuauSource=(Resolve-Path $LuauSource).Path
    $revision=git -C $LuauSource rev-parse HEAD
    if($revision -ne 'e190754565fd9aae95d81007902fe184193b0689' -or (git -C $LuauSource status --porcelain)){throw 'Expected a clean pinned Luau checkout'}
    $settings+="-DFETCHCONTENT_SOURCE_DIR_LUAU=$LuauSource"
}else{$settings+='-DFETCHCONTENT_SOURCE_DIR_LUAU='}
Invoke-BuildTool cmake $settings
Invoke-BuildTool cmake @('--build',"$work/native",'--config','Release','--target','PolyView','--parallel','6')
$project="$PSScriptRoot/client/PolyblockPlayer.csproj"
Invoke-BuildTool dotnet @('restore',$project,'--locked-mode')
Invoke-BuildTool dotnet @('build',$project,'-c','Release','--no-restore','-o',"$work/managed")
foreach($name in 'PolyblockPlayer.exe','PolyblockPlayer.dll','PolyblockPlayer.deps.json','PolyblockPlayer.runtimeconfig.json','Jitter2.dll'){
    Copy-Item -LiteralPath "$work/managed/$name" -Destination $payload
}
Copy-Item -LiteralPath "$work/native/Release/PolyView.dll","$work/native/Luau-LICENSE.txt","$work/native/Lua-LICENSE.txt","$PSScriptRoot/PRIVACY.txt","$PSScriptRoot/LICENSE","$PSScriptRoot/NOTICES.md" -Destination $payload
foreach($name in (Get-Content "$PSScriptRoot/assets.txt")){
    if($name -notmatch '^[a-zA-Z0-9._-]+$'){throw "Invalid asset name"}
    Copy-Item -LiteralPath "$PSScriptRoot/assets/$name" -Destination $payload
}
foreach($name in 'PolyblockPlayer.exe','PolyblockPlayer.dll','PolyView.dll'){
    $info=(Get-Item -LiteralPath "$payload/$name").VersionInfo
    if($info.ProductName -ne 'Polyblock Player' -or $info.ProductVersion -notmatch '^0\.4\.0($|\+)'){throw "Unexpected product metadata in $name"}
}
Compress-Archive -Path "$payload/*" -DestinationPath "$Out/PolyblockPlayer.zip" -Force
if(!$SkipInstaller){
    $compiler=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Inno Setup 6/ISCC.exe'
    if(!(Test-Path $compiler)){$compiler=(Get-Command ISCC.exe).Source}
    Invoke-BuildTool $compiler @('/Qp',"/DPayload=$payload","/O$Out","$PSScriptRoot/Player.iss")
}
