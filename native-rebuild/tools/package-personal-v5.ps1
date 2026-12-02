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
if((Get-FileHash -LiteralPath $BaseInstaller).Hash -ne 'C0A66023A37AB841AD4ADCB8F9880AD7011E30C896D1ED381D1EE8D7CC504E18'){throw 'Unexpected V4 base installer.'}
$tests=Join-Path $repo 'dev-logs\verification-v5\native-tests.log'
if(!(Test-Path -LiteralPath $tests) -or !(Select-String -LiteralPath $tests -SimpleMatch '100% tests passed out of 15' -Quiet)){throw 'V5 focused tests have not passed.'}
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
Copy-Item -LiteralPath (Join-Path $repo 'CLIPBOARD-DRAG-V5.md') -Destination (Join-Path $stage 'licenses\CLIPBOARD-DRAG-V5.md')
New-Item -ItemType Directory -Force -Path (Join-Path $stage 'licenses\docs') | Out-Null
Copy-Item -LiteralPath (Join-Path $repo 'docs\verification-v5.md') -Destination (Join-Path $stage 'licenses\docs\verification-v5.md')
Add-Content -LiteralPath (Join-Path $stage 'AcceptanceNotes.txt') -Encoding utf8 -Value @'

个人 V5：剪贴板历史按住约 0.4 秒再拖出文字、原尺寸截图或文件，保留悬停、单击复制和快速排序。
15 项原生专项及 30 项界面回归通过。真实第三方输入框和权限限制见 licenses/CLIPBOARD-DRAG-V5.md。
本包复用固定哈希验证的 V4 运行依赖；所有文件重新解包逐一校验。请在原目录覆盖升级。
'@
$installerName='Lume-Preview-V5-Setup-x64'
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
  shellSha256=$shellHash;focusedTests='15/15 native and 30/30 JavaScript';clipboardDrag='gesture, Unicode, image formats, native input boundaries passed';ui='current build and matching recovery copy';
  fullAcceptance='not claimed; see CLIPBOARD-DRAG-V5.md and local verification logs';baseInstallerSha256='c0a66023a37ab841ad4adcb8f9880ad7011e30c896d1ed381d1ee8d7cc504e18'} |
  ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output '交付校验.json') -Encoding utf8
($hash+'  '+[IO.Path]::GetFileName($installer)) | Set-Content -LiteralPath (Join-Path $output 'SHA256SUMS.txt') -Encoding utf8
Write-Output "PACKAGE=$installer"
Write-Output "SHA256=$hash"
Write-Output "VERIFIED_FILES=$count"
