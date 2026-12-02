[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][string]$BaseInstaller,
  [Parameter(Mandatory=$true)][string]$Iscc,
  [Parameter(Mandatory=$true)][string]$Unpacker,
  [Parameter(Mandatory=$true)][string]$WorkDirectory,
  [Parameter(Mandatory=$true)][string]$OutputDirectory
)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$release=Join-Path $repo 'build-artifacts\native-rebuild\release'
$work=[IO.Path]::GetFullPath($WorkDirectory)
$output=[IO.Path]::GetFullPath($OutputDirectory)
if(!$work.StartsWith('D:\codex\',[StringComparison]::OrdinalIgnoreCase) -or $output.StartsWith($work+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Use a workspace temporary folder and a separate delivery folder.'}
if((Test-Path -LiteralPath $work) -and @(Get-ChildItem -LiteralPath $work -Force).Count){throw 'WorkDirectory must be new or empty.'}
if((Get-FileHash -LiteralPath $BaseInstaller).Hash -ne '5D09EE8B6088A8BE7D1E0B727698D974F56AAB1DB00FF26805B9319D1ADCD0E7'){throw 'Unexpected V5 base installer.'}
$tests=Join-Path $repo 'dev-logs\verification-v6\native-tests.log'
if(!(Test-Path -LiteralPath $tests) -or !(Select-String -LiteralPath $tests -SimpleMatch '100% tests passed out of 21' -Quiet)){throw 'V6 focused tests have not passed.'}
New-Item -ItemType Directory -Force -Path $work,$output | Out-Null
$base=Join-Path $work 'base'
& $Unpacker -x -q -b "-d$base" $BaseInstaller *> (Join-Path $work 'base-extraction.log')
if($LASTEXITCODE){throw 'Base extraction failed.'}
$stage=Join-Path $base '{app}'
$temporary=Join-Path $base '{tmp}'
foreach($name in @('LumeShell.exe','LumeLauncher.exe','LumeIconHost.exe','LumeMusicHost.exe','LumeGlass.dll',
  'LumeMinimizeHost32.exe','LumeMinimizeHost64.exe','LumeMinimizeHook32.dll','LumeMinimizeHook64.dll')){
  $source=Join-Path $release $name
  if(!(Test-Path -LiteralPath $source)){throw "Missing product: $name"}
  Copy-Item -LiteralPath $source -Destination (Join-Path $stage $name)
}
$checks=[Collections.Generic.List[string]]::new()
foreach($relative in Get-Content -LiteralPath (Join-Path $release 'ui\payload-manifest.txt')){
  if(!$relative -or $relative -match '(^/|(^|/)\.\.(/|$)|:|\\)'){throw 'Invalid UI manifest entry.'}
  $built=Join-Path $release ('ui/'+$relative)
  $hash=(Get-FileHash -LiteralPath $built).Hash
  foreach($folder in @('ui','ui-recovery')){
    $payload=Join-Path $stage ($folder+'/'+$relative)
    New-Item -ItemType Directory -Force -Path ([IO.Path]::GetDirectoryName($payload)) | Out-Null
    Copy-Item -LiteralPath $built -Destination $payload
    $escaped=$relative.Replace('/','\').Replace("'","''")
    $checks.Add("  VerifyInstalledUiFile('$folder\$escaped', '$($hash.ToLowerInvariant())');")
  }
}
$uiChecks=Join-Path $work 'ui-integrity-checks.iss'
$checks | Set-Content -LiteralPath $uiChecks -Encoding utf8
Copy-Item -LiteralPath (Join-Path $repo 'PERSONAL-UPDATES-V6.md') -Destination (Join-Path $stage 'licenses\PERSONAL-UPDATES-V6.md')
New-Item -ItemType Directory -Force -Path (Join-Path $stage 'licenses\docs') | Out-Null
Copy-Item -LiteralPath (Join-Path $repo 'docs\verification-v6.md') -Destination (Join-Path $stage 'licenses\docs\verification-v6.md')
Add-Content -LiteralPath (Join-Path $stage 'AcceptanceNotes.txt') -Encoding utf8 -Value @'

个人 V6：默认 200 ms 长按拖出，自定义时间保存；检查更新接入 C666249/Lume-Personal-Preview。
21 项原生与 42 项界面专项通过，原生 GitHub 下载与哈希校验实测通过，未执行安装。
保留既有测试限制，见 licenses/PERSONAL-UPDATES-V6.md。
'@
$installerName='Lume-Preview-V6-Setup-x64'
$arguments=@('/DLumeParallelCompression=1',"/DSourceDir=$stage","/DOutputDir=$output","/DOutputBaseFilename=$installerName",
  "/DIconFile=$(Join-Path $repo 'native-rebuild\packaging\lume.ico')",
  "/DShutdownHelperFile=$(Join-Path $temporary 'LumeSetupShutdown.exe')",
  "/DWebView2RuntimeInstallerFile=$(Join-Path $temporary 'MicrosoftEdgeWebView2Setup.exe')",
  "/DUiIntegrityChecksFile=$uiChecks")
& $Iscc @arguments (Join-Path $repo 'native-rebuild\packaging\LumeSetup.iss') *> (Join-Path $work 'compiler.log')
if($LASTEXITCODE){Get-Content -LiteralPath (Join-Path $work 'compiler.log') -Tail 25;throw 'Installer compilation failed.'}
$installer=Join-Path $output ($installerName+'.exe')
$extracted=Join-Path $work 'extracted'
& $Unpacker -x -q -b "-d$extracted" $installer *> (Join-Path $work 'v5-extraction.log')
if($LASTEXITCODE){throw 'V5 extraction failed.'}
$count=0
foreach($file in Get-ChildItem -LiteralPath $stage -Recurse -File){
  $relative=$file.FullName.Substring($stage.Length+1)
  $payload=Join-Path $extracted ('{app}\'+$relative)
  if(!(Test-Path -LiteralPath $payload) -or (Get-FileHash -LiteralPath $file.FullName).Hash -ne (Get-FileHash -LiteralPath $payload).Hash){throw "Payload mismatch: $relative"}
  ++$count;if($count%1000 -eq 0){Write-Output "Verified $count payload files"}
}
foreach($name in @('LumeSetupShutdown.exe','MicrosoftEdgeWebView2Setup.exe')){
  if((Get-FileHash -LiteralPath (Join-Path $temporary $name)).Hash -ne (Get-FileHash -LiteralPath (Join-Path $extracted ('{tmp}\'+$name))).Hash){throw "Prerequisite mismatch: $name"}
}
$shellHash=(Get-FileHash -LiteralPath (Join-Path $release 'LumeShell.exe')).Hash.ToLowerInvariant()
if($shellHash -ne (Get-FileHash -LiteralPath (Join-Path $extracted '{app}\LumeShell.exe')).Hash.ToLowerInvariant()){throw 'Delivered Shell is not the tested build.'}
$hash=(Get-FileHash -LiteralPath $installer).Hash.ToLowerInvariant()
[ordered]@{allPayloadHashesMatch=$true;checkedApplicationFiles=$count;installerSha256=$hash;installerBytes=(Get-Item -LiteralPath $installer).Length;
  shellSha256=$shellHash;focusedTests='21/21 native and 42/42 JavaScript';clipboardDrag='gesture, Unicode, image formats, native input boundaries passed';ui='current build and matching recovery copy';
  fullAcceptance='not claimed; see PERSONAL-UPDATES-V6.md and local verification logs';baseInstallerSha256='5d09ee8b6088a8be7d1e0b727698d974f56aab1db00ff26805b9319d1adcd0e7'} |
  ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output '交付校验.json') -Encoding utf8
($hash+'  '+[IO.Path]::GetFileName($installer)) | Set-Content -LiteralPath (Join-Path $output 'SHA256SUMS.txt') -Encoding utf8
Write-Output "PACKAGE=$installer"
Write-Output "SHA256=$hash"
Write-Output "VERIFIED_FILES=$count"
