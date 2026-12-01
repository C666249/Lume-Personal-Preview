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
if((Get-FileHash -LiteralPath $BaseInstaller).Hash -ne '17B1917931554F41DD1AA974ABB953D6E9C58C4513DECCBC170C6634BC80C3EC'){throw 'Unexpected V2 base installer.'}
$tests=Join-Path $repo 'dev-logs\verification-v3\native-tests.log'
if(!(Test-Path -LiteralPath $tests) -or !(Select-String -LiteralPath $tests -SimpleMatch '100% tests passed out of 11' -Quiet)){throw 'V3 focused tests have not passed.'}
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
    if(!(Test-Path -LiteralPath $payload) -or (Get-FileHash -LiteralPath $payload).Hash -ne $hash){throw "UI changed since the verified V2 base: $relative"}
    $escaped=$relative.Replace('/','\').Replace("'","''")
    $checks.Add("  VerifyInstalledUiFile('$folder\$escaped', '$($hash.ToLowerInvariant())');")
  }
}
$uiChecks=Join-Path $work 'ui-integrity-checks.iss'
$checks | Set-Content -LiteralPath $uiChecks -Encoding utf8
Copy-Item -LiteralPath (Join-Path $repo 'CLIPBOARD-WECHAT-V3.md') -Destination (Join-Path $stage 'licenses\CLIPBOARD-WECHAT-V3.md')
Add-Content -LiteralPath (Join-Path $stage 'AcceptanceNotes.txt') -Encoding utf8 -Value @'

个人 V3：修复微信摘要内换行导致的胶囊文字裁切；新增第四个原生应用网格页。
11 项专项测试通过。本包复用经固定哈希验证的 V2 音乐、壁纸与界面依赖，并对整个 V3 安装包重新解包、逐文件校验。
不代表全量验收通过：V2 的界面缩放测试未通过，后续广泛测试未完成。请按原安装目录覆盖升级，勿同时运行两份。
'@
$installerName='Lume-Preview-V3-Setup-x64'
$arguments=@('/DLumeParallelCompression=1',"/DSourceDir=$stage","/DOutputDir=$output","/DOutputBaseFilename=$installerName",
  "/DIconFile=$(Join-Path $repo 'native-rebuild\packaging\lume.ico')",
  "/DShutdownHelperFile=$(Join-Path $temporary 'LumeSetupShutdown.exe')",
  "/DWebView2RuntimeInstallerFile=$(Join-Path $temporary 'MicrosoftEdgeWebView2Setup.exe')",
  "/DUiIntegrityChecksFile=$uiChecks")
& $Iscc @arguments (Join-Path $repo 'native-rebuild\packaging\LumeSetup.iss') *> (Join-Path $work 'compiler.log')
if($LASTEXITCODE){Get-Content -LiteralPath (Join-Path $work 'compiler.log') -Tail 25;throw 'Installer compilation failed.'}
$installer=Join-Path $output ($installerName+'.exe')
$extracted=Join-Path $work 'extracted'
& $Unpacker -x -q -b "-d$extracted" $installer *> (Join-Path $work 'v3-extraction.log')
if($LASTEXITCODE){throw 'V3 extraction failed.'}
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
  shellSha256=$shellHash;focusedTests='11/11 passed';ui='byte-identical to V2';
  fullAcceptance='not claimed; V2 interface-scale-window test failed';baseInstallerSha256='17b1917931554f41dd1aa974abb953d6e9c58c4513deccbc170c6634bc80c3ec'} |
  ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output '交付校验.json') -Encoding utf8
($hash+'  '+[IO.Path]::GetFileName($installer)) | Set-Content -LiteralPath (Join-Path $output 'SHA256SUMS.txt') -Encoding utf8
Write-Output "PACKAGE=$installer"
Write-Output "SHA256=$hash"
Write-Output "VERIFIED_FILES=$count"
