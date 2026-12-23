param([string]$Out=(Join-Path $PSScriptRoot 'out'))
$ErrorActionPreference='Stop'
$dir=Join-Path $Out ('test-'+[guid]::NewGuid())
Expand-Archive -LiteralPath (Join-Path $Out 'PolyblockPlayer.zip') -DestinationPath $dir
$expected=@('Jitter2.dll','PolyblockPlayer.dll','PolyblockPlayer.exe','PolyView.dll')
$files=Get-ChildItem $dir -File -Recurse
$actual=$files | Where-Object Extension -In '.exe','.dll' | ForEach-Object Name
if(Compare-Object $expected $actual){throw 'Unexpected binaries'}
$arena=Get-Content (Join-Path $dir 'TeamArena.bplace') -Raw | ConvertFrom-Json
if($arena.Scripts|Where-Object ServerOnly){throw 'Unexpected script'}
& (Join-Path $dir 'PolyblockPlayer.exe') --self-test | Out-Null
if($LASTEXITCODE -ne 0){throw "Player self-test failed with $LASTEXITCODE"}
Write-Output 'Player package smoke test passed'
